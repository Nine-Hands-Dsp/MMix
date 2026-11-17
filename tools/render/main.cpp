// Vérifications de la mesure (EBU Tech 3341 / 3342, true peak) + captures de l'interface de LoudMix (hors plugin) : tools/render
#include "PluginEditor.h"
#include <random>
using namespace juce;

//------------------------------------------------------------------ matière de test : batterie, basse, nappe, charlestons (stéréo)
struct TestMusic
{
    double fs; std::mt19937 rng { 11 }; std::normal_distribution<double> nd { 0.0, 1.0 };
    double t = 0, bassPh = 0, padPh[3] {}, snLp = 0, hatHp = 0, hatX = 0, bLp = 0, gtPh = 0, gtLp = 0, hatHp2 = 0, hatX2 = 0;
    std::vector<double> dl = std::vector<double> (4096, 0.0); int dp = 0;
    explicit TestMusic (double f) : fs (f) {}
    void next (float& L, float& R)
    {
        const double bpm = 124.0, beat = t * bpm / 60.0, b = std::fmod (beat, 1.0);
        const int bar16 = (int) std::floor (beat * 4.0) % 16;
        const double kick = std::exp (-b * 9.0) * std::sin (2 * MathConstants<double>::pi * (48.0 * b + 140.0 * (1 - std::exp (-b * 30.0)) / 30.0)) * 0.9;
        const int beatN = (int) std::floor (beat) % 4;
        double sn = 0;
        if (beatN == 1 || beatN == 3) { snLp += 0.35 * (nd (rng) - snLp); sn = (snLp * 0.9 + std::sin (2 * MathConstants<double>::pi * 190 * b) * 0.4) * std::exp (-b * 14.0) * 0.8; }
        const double h16 = std::fmod (beat * 4.0, 1.0);
        const double w = nd (rng); const double hp = w - hatX; hatX = w; hatHp = 0.6 * hatHp + 0.4 * hp;
        const double hat = hatHp * std::exp (-h16 * 30.0) * (bar16 % 2 ? 0.18 : 0.28);
        static const double notes[4] = { 41.2, 41.2, 49.0, 36.7 };
        bassPh += notes[(int) std::floor (beat / 4.0) % 4] / fs; bassPh -= std::floor (bassPh);
        const double saw = 2.0 * bassPh - 1.0; bLp += 0.08 * (saw - bLp);
        const double bass = bLp * 0.55 * (0.7 + 0.3 * std::exp (-h16 * 4.0));
        double pad = 0; static const double pf[3] = { 220.0, 277.2, 329.6 };
        for (int k = 0; k < 3; ++k) { padPh[k] += pf[k] / fs; pad += std::sin (2 * MathConstants<double>::pi * padPh[k]) * 0.06; }
        // guitare saturée (refrain, à partir de 16 s) : rend le passage plus fort
        double gt = 0;
        if (t > 16.0)
        {
            gtPh += notes[(int) std::floor (beat / 4.0) % 4] * 2.0 / fs; gtPh -= std::floor (gtPh);
            const double sq = std::tanh (6.0 * std::sin (2 * MathConstants<double>::pi * gtPh)); gtLp += 0.3 * (sq - gtLp);
            gt = gtLp * 0.22;
        }
        const bool brk = t > 25.0 && t < 28.5;                    // pont : batterie et guitare coupées
        const double intro = t < 6.0 ? 0.45 : brk ? 0.0 : 1.0;
        if (brk) gt = 0;
        const double w2 = nd (rng); const double hp2 = w2 - hatX2; hatX2 = w2; hatHp2 = 0.6 * hatHp2 + 0.4 * hp2;
        const double hat2 = hatHp2 * std::exp (-h16 * 30.0) * (bar16 % 2 ? 0.18 : 0.28);
        dl[(size_t) dp] = gt; const double gtD = dl[(size_t) ((dp - (int) (0.013 * fs) + 4096) % 4096)]; dp = (dp + 1) % 4096;
        const double padW = brk ? 2.2 : 1.0;
        const double m = (kick + sn + bass) * intro;
        const double l = m + (hat * 0.9 + hat2 * 0.3) * intro + pad * padW * 1.3 + gt * 1.0;
        const double r = m + (hat * 0.3 + hat2 * 0.9) * intro + pad * padW * 0.7 - pad * padW * 0.5 + gtD * 0.9;
        auto clip = [] (double x) { return std::tanh (1.25 * x) / 1.25; };
        L = (float) (0.98 * clip (0.80 * l));
        R = (float) (0.98 * clip (0.80 * r));
        t += 1.0 / fs;
    }
};

static void setP (LoudmixProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }

// sinus 1 kHz stéréo par segments (niveau dBFS, durée s) -> intégrée, LRA, court terme, momentané
struct Seg { double db, secs; };
static void runSegments (const std::vector<Seg>& segs, double fs, double& I, double& lra, double& S, double& M, double freq = 1000.0, bool mono = false)
{
    LoudmixProcessor p; p.setPlayConfigDetails (mono ? 1 : 2, mono ? 1 : 2, fs, 512); p.prepareToPlay (fs, 512);
    MidiBuffer midi; AudioBuffer<float> buf (mono ? 1 : 2, 512);
    double ph = 0; size_t si = 0; double left = segs[0].secs * fs; int64 total = 0, need = 0;
    for (auto& s : segs) need += (int64) std::llround (s.secs * fs);
    while (total < need)
    {
        const int n = (int) jmin ((int64) 512, need - total);
        AudioBuffer<float> b (buf.getArrayOfWritePointers(), buf.getNumChannels(), 0, n);
        for (int i = 0; i < n; ++i)
        {
            while (left <= 0.0 && si + 1 < segs.size()) { ++si; left += segs[si].secs * fs; }
            const float v = (float) (Decibels::decibelsToGain (segs[si].db) * std::sin (ph));
            ph += 2 * MathConstants<double>::pi * freq / fs; if (ph > 2 * MathConstants<double>::pi) ph -= 2 * MathConstants<double>::pi;
            for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, i, v);
            left -= 1.0;
        }
        p.processBlock (b, midi);
        total += n;
    }
    std::vector<float> scratch;
    I = loudmix::Stats::integrated (p.meter.blocksM.data(), p.meter.nM.load());
    lra = loudmix::Stats::range (p.meter.blocksS.data(), p.meter.nS.load(), scratch);
    S = p.shortTerm.load(); M = p.momentary.load();
}

static int fails = 0;
static void check (const String& name, double v, double want, double tolLo, double tolHi)
{
    const bool ok = v >= want - tolLo && v <= want + tolHi;
    if (! ok) ++fails;
    std::cout << (ok ? "  OK    " : "  ECHEC ") << name.paddedRight (' ', 58) << String (v, 3).paddedLeft (' ', 9) << "   (attendu " << String (want, 1) << ")\n";
}

static void snap (Component& c, const String& name, float scale)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
    File out = File::getCurrentWorkingDirectory().getChildFile (name);
    out.deleteFile();
    FileOutputStream os (out); PNGImageFormat png; png.writeImageToStream (img, os);
    std::cout << "ecrit " << out.getFullPathName() << " (" << img.getWidth() << "x" << img.getHeight() << ")\n";
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const bool shotsOnly = argc > 1 && String (argv[1]) == "shots";
    const double fs = 48000.0; const int B = 512;
    MidiBuffer midi;

    if (! shotsOnly)
    {
        double I, L, S, M;
        std::cout << "== EBU Tech 3341 (sonie, mode EBU) ==\n";
        for (double f : { 44100.0, 48000.0, 96000.0 })
        {
            const String r = " @ " + String ((int) f) + " Hz";
            runSegments ({ { -23.0, 20.0 } }, f, I, L, S, M);
            check ("Cas 1 : sinus 1 kHz -23 dBFS, 20 s : I" + r, I, -23.0, 0.1, 0.1);
            check ("Cas 1 : M" + r, M, -23.0, 0.1, 0.1);
            check ("Cas 1 : S" + r, S, -23.0, 0.1, 0.1);
        }
        runSegments ({ { -33.0, 20.0 } }, fs, I, L, S, M);           check ("Cas 2 : -33 dBFS, 20 s : I", I, -33.0, 0.1, 0.1);
        runSegments ({ { -36, 10 }, { -23, 60 }, { -36, 10 } }, fs, I, L, S, M);                         check ("Cas 3 : -36 / -23 / -36 dBFS : I", I, -23.0, 0.1, 0.1);
        runSegments ({ { -72, 10 }, { -36, 10 }, { -23, 60 }, { -36, 10 }, { -72, 10 } }, fs, I, L, S, M); check ("Cas 4 : -72 / -36 / -23 / -36 / -72 dBFS : I", I, -23.0, 0.1, 0.1);
        runSegments ({ { -26, 20 }, { -20, 20.1 }, { -26, 20 } }, fs, I, L, S, M);                       check ("Cas 5 : -26 / -20 / -26 dBFS : I", I, -23.0, 0.1, 0.1);
        runSegments ({ { -23.0, 20.0 } }, fs, I, L, S, M, 1000.0, true);  check ("Mono : sinus -23 dBFS sur une voie : I (BS.1770 : -26)", I, -26.0, 0.1, 0.1);

        std::cout << "== EBU Tech 3342 (LRA) ==\n";
        runSegments ({ { -20, 20 }, { -30, 20 } }, fs, I, L, S, M);   check ("Cas 1 : -20 / -30 dBFS : LRA", L, 10.0, 1.0, 1.0);
        runSegments ({ { -20, 20 }, { -15, 20 } }, fs, I, L, S, M);   check ("Cas 2 : -20 / -15 dBFS : LRA", L, 5.0, 1.0, 1.0);
        runSegments ({ { -40, 20 }, { -20, 20 } }, fs, I, L, S, M);   check ("Cas 3 : -40 / -20 dBFS : LRA", L, 20.0, 1.0, 1.0);
        runSegments ({ { -50, 20 }, { -35, 20 }, { -20, 20 }, { -35, 20 }, { -50, 20 } }, fs, I, L, S, M); check ("Cas 4 : -50 / -35 / -20 / -35 / -50 dBFS : LRA", L, 15.0, 1.0, 1.0);

        std::cout << "== True peak (BS.1770-4, 4x) ==\n";
        // sinus fs/4 déphasé de 45° : échantillons à 0,5 -> crête vraie 0,707 (-3,01 dBTP), crête d'échantillon -6,02 dB
        for (double off : { 0.25, 0.125 })
        {
            LoudmixProcessor p; p.setPlayConfigDetails (2, 2, fs, B); p.prepareToPlay (fs, B);
            AudioBuffer<float> x (2, B); int64 n0 = 0;
            const double f = fs / 4.0, amp = Decibels::decibelsToGain (-3.0103);
            for (int k = 0; k < 40; ++k)
            {
                for (int i = 0; i < B; ++i) { const float v = (float) (amp * std::sin (2 * MathConstants<double>::pi * (f * (double) (n0 + i) / fs + off))); x.setSample (0, i, v); x.setSample (1, i, v); }
                n0 += B; p.processBlock (x, midi);
            }
            check ("Sinus fs/4, crete vraie -3,01 dBTP (phase " + String (off, 3) + ")", loudmix::gainToDb (p.tpMax[0].load()), -3.01, 0.4, 0.2);
        }
        // sinus 997 Hz à 0 dBFS (crête d'échantillon presque égale à la crête vraie)
        {
            double Ix, Lx, Sx, Mx; ignoreUnused (Ix, Lx, Sx, Mx);
            LoudmixProcessor p; p.setPlayConfigDetails (2, 2, fs, B); p.prepareToPlay (fs, B);
            AudioBuffer<float> x (2, B); int64 n0 = 0;
            for (int k = 0; k < 40; ++k)
            {
                for (int i = 0; i < B; ++i) { const float v = (float) std::sin (2 * MathConstants<double>::pi * 997.0 * (double) (n0 + i) / fs); x.setSample (0, i, v); x.setSample (1, i, v); }
                n0 += B; p.processBlock (x, midi);
            }
            check ("Sinus 997 Hz 0 dBFS : true peak", loudmix::gainToDb (p.tpMax[0].load()), 0.0, 0.2, 0.2);
        }
        // le son ressort intact
        {
            LoudmixProcessor p; p.setPlayConfigDetails (2, 2, fs, B); p.prepareToPlay (fs, B);
            TestMusic tm (fs); AudioBuffer<float> x (2, B); double diff = 0;
            for (int k = 0; k < 200; ++k)
            {
                for (int i = 0; i < B; ++i) { float a, b; tm.next (a, b); x.setSample (0, i, a); x.setSample (1, i, b); }
                AudioBuffer<float> y; y.makeCopyOf (x);
                p.processBlock (y, midi);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < B; ++i) diff = jmax (diff, (double) std::abs (y.getSample (c, i) - x.getSample (c, i)));
            }
            check ("Son inchange (ecart maximal, bit a bit)", diff, 0.0, 0.0, 0.0);
        }
        // charge processeur
        {
            LoudmixProcessor p; p.setPlayConfigDetails (2, 2, fs, B); p.prepareToPlay (fs, B);
            TestMusic tm (fs); AudioBuffer<float> x (2, B);
            const int blocks = (int) (20.0 * fs / B);
            std::vector<float> l ((size_t) blocks * B), r ((size_t) blocks * B);
            for (size_t i = 0; i < l.size(); ++i) tm.next (l[i], r[i]);
            const double t0 = Time::getMillisecondCounterHiRes();
            for (int k = 0; k < blocks; ++k)
            {
                for (int i = 0; i < B; ++i) { x.setSample (0, i, l[(size_t) (k * B + i)]); x.setSample (1, i, r[(size_t) (k * B + i)]); }
                p.processBlock (x, midi);
            }
            std::cout << "  CPU : " << String ((Time::getMillisecondCounterHiRes() - t0) / 20000.0 * 100.0, 2) << " % d'un coeur (48 kHz, stereo)\n";
        }
        std::cout << (fails == 0 ? "TOUS LES TESTS SONT OK\n" : String (fails) + " ECHEC(S)\n");
    }

    //-------------------------------------------------------------- captures
    auto runWith = [&] (LoudmixProcessor& p, LoudmixEditor& ed, double secs)
    {
        TestMusic tm (fs); AudioBuffer<float> buf (2, B);
        const int blocks = (int) (secs * fs / B);
        for (int k = 0; k < blocks; ++k)
        {
            for (int i = 0; i < B; ++i) { float a, b; tm.next (a, b); buf.setSample (0, i, a); buf.setSample (1, i, b); }
            p.processBlock (buf, midi);
            if (k % 3 == 0) ed.timerCallback();
        }
        for (int i = 0; i < 8; ++i) ed.timerCallback();
    };
    {
        LoudmixProcessor p; p.setPlayConfigDetails (2, 2, fs, B);
        p.prepareToPlay (fs, B);
        LoudmixEditor ed (p); ed.setSize (960, 540);
        runWith (p, ed, 34.0);
        ed.statusTime = -10; ed.statusAlpha = 0;
        snap (ed, "loudmix_overview.png", 2.0f);
        ed.showStatus ("TARGET  SPOTIFY / TIDAL  -14 LUFS"); ed.statusAlpha = 1.0f;
        snap (ed, "loudmix_status.png", 2.0f);
    }
    return fails == 0 ? 0 : 1;
}
