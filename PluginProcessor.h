#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include "MeterDsp.h"
#include "NineHandsSize.h"

//==============================================================================
//  LoudMix (NINE HANDS | DSP) : meter de sonie EBU R128 / BS.1770-4
//  Le son traverse le plugin sans aucune modification (bit à bit).
//==============================================================================
class LoudmixProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    LoudmixProcessor();
    ~LoudmixProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //------------------------------------------------------------------ paramètres
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    struct P { std::atomic<float> *target, *freeze, *reset, *pause, *autoReset; } prm {};
    float paramValue (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const char* id, float realValue);         // thread de messages uniquement

    struct Target { const char* name; const char* shortName; float lufs; float tp; };
    static const std::vector<Target>& targets();
    const Target& currentTarget() const;

    //------------------------------------------------------------------ mesures (fil audio -> interface, sans verrou)
    loudmix::Meter meter;
    struct HistPoint { float m, s, tpDb; uint8_t running; };
    static constexpr int kHistRate = loudmix::Meter::kSubPerSec;   // 50 points par seconde
    static constexpr int kHistFifo = 4096;
    juce::AbstractFifo histFifo { kHistFifo };
    std::array<HistPoint, kHistFifo> histData {};
    int pullHistory (HistPoint* dst, int maxN);

    static constexpr int kFifoSize = 1 << 15;
    struct Fifo
    {
        juce::AbstractFifo fifo { kFifoSize };
        std::vector<float> a = std::vector<float> ((size_t) kFifoSize, 0.0f), b = std::vector<float> ((size_t) kFifoSize, 0.0f);
        void pushBlock (const float* x, const float* y, int n);   // n couples (mid / side, ou gauche / droite)
        int  pull (float* dx, float* dy, int n);
    };
    Fifo specFifo, scopeFifo;

    std::atomic<float> tpPeak[2];                               // true peak depuis la dernière lecture (linéaire)
    std::atomic<float> momentary { -200.0f }, shortTerm { -200.0f }, maxM { -200.0f }, maxS { -200.0f };
    std::atomic<float> tpMax[2];                                // true peak maximal depuis la remise à zéro (linéaire)
    std::atomic<float> corr { 0.0f }, balanceDb { 0.0f }, sideDb { -100.0f };
    std::atomic<bool>  hasSignal { false }, running { true };
    std::atomic<bool>  resetMeters { false };
    std::atomic<float> measuredSec { 0.0f };                    // durée mesurée depuis la remise à zéro (s)
    std::atomic<int>   resetCount { 0 };                        // incrémenté à chaque remise à zéro (l'interface vide son historique)
    std::atomic<double> currentRate { 48000.0 };
    std::atomic<int>   channels { 2 };

    //------------------------------------------------------------------ réglages de l'interface (enregistrés avec le projet)
    NineHandsSize::OwnSize ownSize;          // taille choisie pour cette fenêtre, enregistrée avec le projet
    std::atomic<int>  glowIdx { 2 };          // 25 / 50 / 75 / 100 %
    std::atomic<int>  historyIdx { 1 };       // 10 s / 30 s / 1 min / 5 min
    std::atomic<int>  scaleIdx { 0 };         // cible +9 / -27, EBU +9, 0 à -60 LUFS
    std::atomic<int>  specMode { 0 };         // 0 mid + side, 1 mid
    std::atomic<bool> specHold { true };
    std::atomic<bool> unitsLU { false };      // affichage en LU (0 LU = cible) au lieu de LUFS
    std::atomic<bool> platformsView { false }; // tableau de normalisation des plateformes
    std::atomic<int>  tpMode { 1 };           // 0 haute précision (8x, 512 coefficients), 1 ITU-R BS.1770-4 (4x, conforme EBU Tech 3341, par défaut)

    //------------------------------------------------------------------ MIDI Learn (aucun CC par défaut)
    static constexpr int kMaxParams = 16;
    std::atomic<int> learnParam { -1 };
    std::atomic<int> ccMap[128];
    std::atomic<int> lastLearnedCc { -1 };
    int  paramIndexOf (const juce::String& id) const;
    int  ccForParam (int paramIndex) const;
    void clearMidiFor (int paramIndex);

private:
    void timerCallback() override;          // file MIDI -> setValueNotifyingHost ; bouton RESET (thread de messages)
    std::atomic<float> pendingValue[kMaxParams];
    std::atomic<bool>  pendingSet[kMaxParams];
    std::atomic<int>   ccMin[128], ccMax[128];

    double sr = 48000.0;
    double cLL = 0, cRR = 0, cLR = 0, cMM = 0, cSS = 0, aCorr = 0.0001;
    float histTp = 0;
    bool wasPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoudmixProcessor)
};
