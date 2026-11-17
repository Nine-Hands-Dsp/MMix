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

        std::cout << "== True peak : sinus de 50 Hz a 20 kHz, phases aleatoires, crete vraie 0 dBTP ==\n";
        for (int mode = 0; mode < 2; ++mode)
            for (double f0 : { 44100.0, 48000.0, 96000.0 })
            {
                std::mt19937 rg (7); std::uniform_real_distribution<double> U (0.0, 1.0);
                double worst = 0;
                for (double fr : { 50.0, 997.0, 3000.0, 5000.0, 8000.0, 10000.0, 12000.0, 15000.0, 18000.0, 19000.0, 20000.0 })
                    for (int t = 0; t < 12; ++t)
                    {
                        loudmix::Meter m; m.prepare (f0, 1); m.setHighPrecision (mode == 0);
                        const double ph = U (rg) * 6.283185307;
                        for (int i = 0; i < 6000; ++i) m.process (std::sin (2 * MathConstants<double>::pi * fr * i / f0 + ph), 0.0, i > 400);
                        worst = jmax (worst, std::abs (loudmix::gainToDb (m.tpMax[0])));
                    }
                const String nm = String (mode == 0 ? "Haute precision 8x" : "ITU-R BS.1770-4 4x") + " @ " + String ((int) f0) + " Hz : erreur maximale";
                if (mode == 0) check (nm, worst, 0.0, 0.0, 0.01);
                else std::cout << "  info  " << nm.paddedRight (' ', 58) << String (worst, 3).paddedLeft (' ', 9) << " dB (tolerance de la norme)\n";
            }

        std::cout << "== Cas limites ==\n";
        // fréquence d'échantillonnage dont fs / 50 n'est pas entier
        for (double f0 : { 11025.0, 37800.0 })
        {
            runSegments ({ { -23.0, 20.0 } }, f0, I, L, S, M);
            check ("Sinus -23 dBFS @ " + String ((int) f0) + " Hz (fs / 50 non entier) : I", I, -23.0, 0.1, 0.1);
        }
        // reprise après une pause : l'audio écouté transport arrêté n'entre pas dans la mesure
        {
            loudmix::Meter m; m.prepare (fs, 2);
            double ph = 0;
            auto play = [&] (double db, double secs, bool run)
            {
                const double g = Decibels::decibelsToGain (db);
                for (int i = 0; i < (int) (secs * fs); ++i) { const double v = g * std::sin (ph); ph += 2 * MathConstants<double>::pi * 1000.0 / fs; m.process (v, v, run); }
            };
            play (-23.0, 10.0, true); play (-10.0, 5.0, false); play (-23.0, 10.0, true);
            std::vector<float> sc;
            check ("Pause a -10 dBFS entre deux passages a -23 : I", loudmix::Stats::integrated (m.blocksM.data(), m.nM.load()), -23.0, 0.05, 0.05);
        }
        // un canal muet : corrélation 0 (et non +-1)
        {
            LoudmixProcessor p; p.setPlayConfigDetails (2, 2, fs, B); p.prepareToPlay (fs, B);
            AudioBuffer<float> x (2, B); x.clear();
            for (int k = 0; k < 100; ++k) { for (int i = 0; i < B; ++i) x.setSample (0, i, (float) (0.3 * std::sin (0.07 * (k * B + i)))); p.processBlock (x, midi); x.clear (1, 0, B); }
            check ("Canal droit muet : correlation", p.corr.load(), 0.0, 0.01, 0.01);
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
            std::cout << "  CPU (haute precision) : " << String ((Time::getMillisecondCounterHiRes() - t0) / 20000.0 * 100.0, 2) << " % d'un coeur (48 kHz, stereo)\n";
            p.tpMode = 1;
            const double t1 = Time::getMillisecondCounterHiRes();
            for (int k = 0; k < blocks; ++k)
            {
                for (int i = 0; i < B; ++i) { x.setSample (0, i, l[(size_t) (k * B + i)]); x.setSample (1, i, r[(size_t) (k * B + i)]); }
                p.processBlock (x, midi);
            }
            std::cout << "  CPU (ITU 4x)          : " << String ((Time::getMillisecondCounterHiRes() - t1) / 20000.0 * 100.0, 2) << " % d'un coeur (48 kHz, stereo)\n";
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
