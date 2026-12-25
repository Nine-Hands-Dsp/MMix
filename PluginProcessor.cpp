#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

//==============================================================================
const std::vector<LoudmixProcessor::Target>& LoudmixProcessor::targets()
{
    static const std::vector<Target> t = {
        { "Spotify / Tidal  -14 LUFS", "Spotify / Tidal", -14.0f, -1.0f },
        { "Apple Music  -16 LUFS", "Apple Music", -16.0f, -1.0f },
        { "YouTube  -14 LUFS", "YouTube", -14.0f, -1.0f },
        { "Amazon Music  -14 LUFS", "Amazon Music", -14.0f, -2.0f },
        { "Deezer  -15 LUFS", "Deezer", -15.0f, -1.0f },
        { "SoundCloud  -14 LUFS", "SoundCloud", -14.0f, -1.0f },
        { "Podcast  -16 LUFS", "Podcast", -16.0f, -1.0f },
        { "CD / Club  -9 LUFS", "CD / Club", -9.0f, -0.3f },
        { "EBU R128 broadcast  -23 LUFS", "EBU R128", -23.0f, -1.0f },
        { "ATSC A/85  -24 LKFS", "ATSC A/85", -24.0f, -2.0f },
    };
    return t;
}

const LoudmixProcessor::Target& LoudmixProcessor::currentTarget() const
{
    return targets()[(size_t) jlimit (0, (int) targets().size() - 1, (int) prm.target->load())];
}

AudioProcessorValueTreeState::ParameterLayout LoudmixProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    StringArray tn; for (auto& t : targets()) tn.add (t.name);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "target", 1 }, "Target", tn, 0));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "freeze", 1 }, "Freeze", false));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "reset", 1 }, "Reset", false));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "pause", 1 }, "Pause When Stopped", true));
    l.add (std::make_unique<AudioParameterBool>   (ParameterID { "autoReset", 1 }, "Reset On Play", false));
    return l;
}

//==============================================================================
LoudmixProcessor::LoudmixProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LOUDMIX", createLayout())
{
    auto g = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    prm = { g ("target"), g ("freeze"), g ("reset"), g ("pause"), g ("autoReset") };
    for (auto& v : tpPeak) v = -1.0f;                          // -1 = aucun bloc audio depuis la dernière lecture
    for (auto& v : tpMax) v = 0.0f;
    for (int i = 0; i < 128; ++i) { ccMap[i] = -1; ccMin[i] = 127; ccMax[i] = 0; }
    for (int i = 0; i < kMaxParams; ++i) { pendingValue[i] = 0.0f; pendingSet[i] = false; }
    jassert (getParameters().size() <= kMaxParams);
    startTimerHz (60);
}

LoudmixProcessor::~LoudmixProcessor() { stopTimer(); }

bool LoudmixProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void LoudmixProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    currentRate = sampleRate;
    channels = jlimit (1, 2, getTotalNumInputChannels());
    meter.prepare (sr, channels.load());
    aCorr = 1.0 - std::exp (-1.0 / (0.3 * sr));
    cLL = cRR = cLR = cMM = cSS = 0;
    histTp = 0;
    resetCount.fetch_add (1);
}

//==============================================================================
void LoudmixProcessor::Fifo::pushBlock (const float* x, const float* y, int n)
{
    int s1, n1, s2, n2;
    fifo.prepareToWrite (n, s1, n1, s2, n2);
    if (n1 > 0) { std::copy (x, x + n1, a.begin() + s1); std::copy (y, y + n1, b.begin() + s1); }
    if (n2 > 0) { std::copy (x + n1, x + n1 + n2, a.begin() + s2); std::copy (y + n1, y + n1 + n2, b.begin() + s2); }
    fifo.finishedWrite (n1 + n2);
}

int LoudmixProcessor::Fifo::pull (float* dx, float* dy, int n)
{
    int s1, n1, s2, n2;
    fifo.prepareToRead (n, s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) { dx[i] = a[(size_t) (s1 + i)]; dy[i] = b[(size_t) (s1 + i)]; }
    for (int i = 0; i < n2; ++i) { dx[n1 + i] = a[(size_t) (s2 + i)]; dy[n1 + i] = b[(size_t) (s2 + i)]; }
    fifo.finishedRead (n1 + n2);
    return n1 + n2;
}

int LoudmixProcessor::pullHistory (HistPoint* dst, int maxN)
{
    int s1, n1, s2, n2;
    histFifo.prepareToRead (maxN, s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) dst[i] = histData[(size_t) (s1 + i)];
    for (int i = 0; i < n2; ++i) dst[n1 + i] = histData[(size_t) (s2 + i)];
    histFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

//==============================================================================
void LoudmixProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = jmin (2, buffer.getNumChannels());
    if (n <= 0 || numCh <= 0) return;

    //-------------------------------------------------------------- MIDI : Learn + CC appris (file vers le thread de messages)
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isController()) continue;
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        const int lp = learnParam.load();
        if (lp >= 0)
        {
            for (auto& x : ccMap) if (x.load() == lp) x = -1;
            ccMap[cc] = lp; learnParam = -1; lastLearnedCc = cc;
            ccMin[cc] = v; ccMax[cc] = v;
        }
        const int pi = ccMap[cc].load();
        if (pi < 0 || pi >= kMaxParams) continue;
        if (v < ccMin[cc].load()) ccMin[cc] = v;
        if (v > ccMax[cc].load()) ccMax[cc] = v;
        const int lo = ccMin[cc].load(), hi = ccMax[cc].load();
        float x = (float) v / 127.0f;
        if (hi - lo >= 64) x = jlimit (0.0f, 1.0f, ((float) (v - lo) - 1.0f) / jmax (1.0f, (float) (hi - lo) - 2.0f));
        pendingValue[pi] = x;
        pendingSet[pi] = true;
    }
    midi.clear();

    //-------------------------------------------------------------- transport : pause à l'arrêt, remise à zéro au départ
    bool run = true;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            const bool playing = pos->getIsPlaying() || pos->getIsRecording();
            if (playing && ! wasPlaying && prm.autoReset->load() > 0.5f) resetMeters = true;
            wasPlaying = playing;
            if (! playing && prm.pause->load() > 0.5f) run = false;
        }
    running = run;
    if (resetMeters.exchange (false))
    {
        meter.resetAll();
        for (auto& v : tpMax) v = 0.0f;
        maxM = -200.0f; maxS = -200.0f;
        resetCount.fetch_add (1);
    }

    //-------------------------------------------------------------- mesure (le son n'est pas touché)
    meter.setHighPrecision (tpMode.load() == 0);
    meter.setPrecisionFloor (Decibels::decibelsToGain (currentTarget().tp - 1.0));   // précision complète dès 1 dB sous la limite de la cible
    const float* L = buffer.getReadPointer (0);
    const float* R = numCh > 1 ? buffer.getReadPointer (1) : L;
    constexpr int kChunk = 1024;
    float bm[kChunk], bs[kChunk];                                   // mid / side du morceau en cours (vers l'analyseur)
    for (int start = 0; start < n; start += kChunk)
    {
        const int len = jmin (kChunk, n - start);
        for (int j = 0; j < len; ++j)
        {
            const int i = start + j;
            const double l = L[i], r = numCh > 1 ? (double) R[i] : 0.0;
            if (meter.process (l, r, run))
            {
                const double t0 = meter.takeBlockTp (0), t1 = numCh > 1 ? meter.takeBlockTp (1) : t0;
                int s1i, n1, s2i, n2;
                histFifo.prepareToWrite (1, s1i, n1, s2i, n2);
                if (n1 > 0) histData[(size_t) s1i] = { (float) meter.momentary, (float) meter.shortTerm, (float) loudmix::gainToDb (jmax (t0, t1)), (uint8_t) (run ? 1 : 0) };
                histFifo.finishedWrite (n1);
            }
            // stéréo : corrélation, équilibre, niveau de side (moyennes de 300 ms)
            const double rr = numCh > 1 ? r : l;
            const double mid = 0.5 * (l + rr), side = 0.5 * (l - rr);
            cLL += (l * l - cLL) * aCorr; cRR += (rr * rr - cRR) * aCorr; cLR += (l * rr - cLR) * aCorr;
            cMM += (mid * mid - cMM) * aCorr; cSS += (side * side - cSS) * aCorr;
            bm[j] = (float) mid; bs[j] = (float) side;
        }
        // un seul passage par FIFO pour tout le morceau (au lieu d'un par échantillon)
        specFifo.pushBlock (bm, bs, len);
        scopeFifo.pushBlock (L + start, R + start, len);
    }
    float tpk[2];
    for (int c = 0; c < 2; ++c) tpk[c] = (float) meter.takeBarTp (numCh > 1 ? c : 0);
    if (numCh == 1) meter.takeBarTp (1);

    //-------------------------------------------------------------- vers l'interface
    auto maxAtomic = [] (std::atomic<float>& a, float v) { float o = a.load(); while (v > o && ! a.compare_exchange_weak (o, v)) {} };
    for (int c = 0; c < 2; ++c) maxAtomic (tpPeak[c], tpk[c]);
    tpMax[0] = (float) meter.tpMax[0];
    tpMax[1] = (float) (numCh > 1 ? meter.tpMax[1] : meter.tpMax[0]);
    momentary = (float) meter.momentary; shortTerm = (float) meter.shortTerm;
    maxM = (float) meter.maxM; maxS = (float) meter.maxS;
    measuredSec = (float) ((double) meter.runSamples / sr);
    const double tiny = 1.0e-10;                                   // ~ -100 dBFS
    if (cLL + cRR > tiny)
    {
        // un canal muet : aucune relation de phase (0), et non ±1 par division presque nulle
        corr = (cLL > tiny && cRR > tiny) ? (float) jlimit (-1.0, 1.0, cLR / std::sqrt (cLL * cRR)) : 0.0f;
        balanceDb = (float) jlimit (-40.0, 40.0, 10.0 * std::log10 ((cLL + 1.0e-20) / (cRR + 1.0e-20)));
        sideDb = (float) jlimit (-100.0, 40.0, 10.0 * std::log10 ((cSS + 1.0e-20) / (cMM + 1.0e-20)));
    }
    hasSignal = cLL + cRR > 1.0e-9;
}

//==============================================================================
void LoudmixProcessor::timerCallback()
{
    auto& params = getParameters();
    for (int i = 0; i < params.size() && i < kMaxParams; ++i)
        if (pendingSet[i].exchange (false))
        {
            auto* p = params[i];
            p->beginChangeGesture();
            p->setValueNotifyingHost (pendingValue[i].load());
            p->endChangeGesture();
        }
    // RESET : bouton momentané (souris, automation ou MIDI)
    if (prm.reset->load() > 0.5f)
    {
        resetMeters = true;
        if (auto* p = apvts.getParameter ("reset")) { p->beginChangeGesture(); p->setValueNotifyingHost (0.0f); p->endChangeGesture(); }
    }
}

void LoudmixProcessor::setParam (const char* id, float realValue)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        p->endChangeGesture();
    }
}

int LoudmixProcessor::paramIndexOf (const String& id) const
{
    auto& params = getParameters();
    for (int i = 0; i < params.size(); ++i)
        if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (params[i]))
            if (wp->paramID == id) return i;
    return -1;
}

int LoudmixProcessor::ccForParam (int pi) const
{
    for (int c = 0; c < 128; ++c) if (ccMap[c].load() == pi) return c;
    return -1;
}

void LoudmixProcessor::clearMidiFor (int pi)
{
    for (auto& x : ccMap) if (x.load() == pi) x = -1;
    if (learnParam.load() == pi) learnParam = -1;
}

//==============================================================================
void LoudmixProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("uiSize", uiSizeIdx.load(), nullptr);
    state.setProperty ("glow", glowIdx.load(), nullptr);
    state.setProperty ("history", historyIdx.load(), nullptr);
    state.setProperty ("scale", scaleIdx.load(), nullptr);
    state.setProperty ("specMode", specMode.load(), nullptr);
    state.setProperty ("specHold", specHold.load(), nullptr);
    state.setProperty ("tpMode", tpMode.load(), nullptr);
    state.setProperty ("unitsLU", unitsLU.load(), nullptr);
    state.setProperty ("platforms", platformsView.load(), nullptr);
    String map;
    for (int c = 0; c < 128; ++c)
        if (ccMap[c].load() >= 0)
            if (auto* wp = dynamic_cast<AudioProcessorParameterWithID*> (getParameters()[ccMap[c].load()]))
                map << c << "=" << wp->paramID << ";";
    state.setProperty ("midiMap", map, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void LoudmixProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto t = ValueTree::fromXml (*xml);
        if (! t.isValid()) return;
        apvts.replaceState (t);
        uiSizeIdx  = (int) t.getProperty ("uiSize", -1);
        uiSizeIdx = -1;   // NINEHANDS_SIZE_SESSION : la fenetre rouvre a la taille par defaut du plugin (taille de l'instance gardee pendant la session seulement)
        glowIdx    = jlimit (0, 3, (int) t.getProperty ("glow", 2));
        historyIdx = jlimit (0, 3, (int) t.getProperty ("history", 1));
        scaleIdx   = jlimit (0, 3, (int) t.getProperty ("scale", 0));
        specMode   = jlimit (0, 1, (int) t.getProperty ("specMode", 0));
        specHold   = (bool) t.getProperty ("specHold", true);
        tpMode     = jlimit (0, 1, (int) t.getProperty ("tpMode", 1));
        unitsLU    = (bool) t.getProperty ("unitsLU", false);
        platformsView = (bool) t.getProperty ("platforms", false);
        for (auto& x : ccMap) x = -1;
        for (auto& e : StringArray::fromTokens (t.getProperty ("midiMap").toString(), ";", ""))
        {
            const int c = e.upToFirstOccurrenceOf ("=", false, false).getIntValue();
            const int pi = paramIndexOf (e.fromFirstOccurrenceOf ("=", false, false));
            if (isPositiveAndBelow (c, 128) && pi >= 0) ccMap[c] = pi;
        }
    }
}

AudioProcessorEditor* LoudmixProcessor::createEditor() { return new LoudmixEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LoudmixProcessor(); }
