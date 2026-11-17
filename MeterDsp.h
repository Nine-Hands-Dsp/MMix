#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

//==============================================================================
//  LoudMix (NINE HANDS | DSP) : moteur de mesure
//
//  Sonie   : ITU-R BS.1770-4 / EBU R128 (EBU Tech 3341, mode EBU) : filtre K, blocs de 400 ms
//            avec 75 % de recouvrement, gating absolu -70 LUFS et relatif -10 LU, calcul exact
//            sur tous les blocs mesurés (pas d'histogramme, donc pas d'arrondi).
//  LRA     : EBU Tech 3342 : court terme (3 s) toutes les 100 ms, gating absolu -70 et relatif -20 LU,
//            écart entre les centiles 10 et 95.
//  True peak : BS.1770-4 annexe 2, suréchantillonnage 4x (filtre officiel à 48 taps).
//  Affichage : momentané et court terme recalculés toutes les 20 ms (50 points par seconde),
//            les blocs qui servent au calcul restent exactement ceux de la norme (pas de 100 ms).
//==============================================================================
namespace loudmix
{
    constexpr double kPi = 3.14159265358979323846;
    inline double gainToDb (double g) { return 20.0 * std::log10 (std::max (g, 1.0e-12)); }
    inline double lufsOf (double p) { return p > 1.0e-30 ? -0.691 + 10.0 * std::log10 (p) : -200.0; }
    inline double powerOf (double l) { return std::pow (10.0, (l + 0.691) / 10.0); }

    //------------------------------------------------------------------ true peak : filtre officiel BS.1770-4 (4 phases x 12 taps)
    struct ItuTruePeak
    {
        static constexpr int kTaps = 12;
        // crête maximale entre xs[5] et xs[6] ; xs = 12 échantillons, du plus ancien au plus récent
        static double peakBetween (const float* xs)
        {
            static const float h[4][kTaps] = {
                { 0.0017089843750f, 0.0109863281250f, -0.0196533203125f, 0.0332031250000f, -0.0594482421875f, 0.1373291015625f, 0.9721679687500f, -0.1022949218750f, 0.0476074218750f, -0.0266113281250f, 0.0148925781250f, -0.0083007812500f },
                { -0.0291748046875f, 0.0292968750000f, -0.0517578125000f, 0.0891113281250f, -0.1665039062500f, 0.4650878906250f, 0.7797851562500f, -0.2003173828125f, 0.1015625000000f, -0.0582275390625f, 0.0330810546875f, -0.0189208984375f },
                { -0.0189208984375f, 0.0330810546875f, -0.0582275390625f, 0.1015625000000f, -0.2003173828125f, 0.7797851562500f, 0.4650878906250f, -0.1665039062500f, 0.0891113281250f, -0.0517578125000f, 0.0292968750000f, -0.0291748046875f },
                { -0.0083007812500f, 0.0148925781250f, -0.0266113281250f, 0.0476074218750f, -0.1022949218750f, 0.9721679687500f, 0.1373291015625f, -0.0594482421875f, 0.0332031250000f, -0.0196533203125f, 0.0109863281250f, 0.0017089843750f } };
            float m = 0;
            for (int ph = 0; ph < 4; ++ph)
            {
                float acc = 0;
                for (int k = 0; k < kTaps; ++k) acc += h[ph][k] * xs[kTaps - 1 - k];
                m = std::max (m, std::abs (acc));
            }
            return m;
        }
    };

    //------------------------------------------------------------------ calculs sur les blocs mesurés (fil de l'interface)
    struct Stats
    {
        // sonie intégrée : moyenne des blocs de 400 ms au-dessus de -70 LUFS puis au-dessus de (moyenne - 10 LU)
        static double integrated (const float* p, int n)
        {
            const double absGate = powerOf (-70.0);
            double sum = 0; int64_t cnt = 0;
            for (int i = 0; i < n; ++i) if (p[i] > absGate) { sum += p[i]; ++cnt; }
            if (cnt == 0) return -200.0;
            const double relGate = sum / (double) cnt * 0.1;          // -10 LU
            sum = 0; cnt = 0;
            for (int i = 0; i < n; ++i) if (p[i] > absGate && p[i] > relGate) { sum += p[i]; ++cnt; }
            return cnt ? lufsOf (sum / (double) cnt) : -200.0;
        }
        // LRA (EBU Tech 3342) : court terme au-dessus de -70 LUFS et de (moyenne - 20 LU), centiles 10 et 95
        static double range (const float* p, int n, std::vector<float>& scratch)
        {
            const double absGate = powerOf (-70.0);
            double sum = 0; int64_t cnt = 0;
            for (int i = 0; i < n; ++i) if (p[i] > absGate) { sum += p[i]; ++cnt; }
            if (cnt < 2) return 0.0;
            const double relGate = std::max (absGate, sum / (double) cnt * 0.01);   // -20 LU
            scratch.clear();
            for (int i = 0; i < n; ++i) if (p[i] > relGate) scratch.push_back (p[i]);
            if (scratch.size() < 2) return 0.0;
            auto pct = [&] (double q)
            {
                const size_t k = (size_t) std::lround (q * (double) (scratch.size() - 1));
                std::nth_element (scratch.begin(), scratch.begin() + (long) k, scratch.end());
                return lufsOf (scratch[k]);
            };
            const double lo = pct (0.10), hi = pct (0.95);
            return std::max (0.0, hi - lo);
        }
    };

    //------------------------------------------------------------------ moteur temps réel (fil audio)
    class Meter
    {
    public:
        static constexpr int kMaxBlocks = 12 * 3600 * 10;          // 12 heures de blocs (pas de 100 ms)
        static constexpr int kSubPerSec = 50;                       // points d'affichage par seconde (20 ms)

        Meter() : blocksM ((size_t) kMaxBlocks, 0.0f), blocksS ((size_t) kMaxBlocks, 0.0f) {}

        void prepare (double fs_, int channels)
        {
            fs = fs_; numCh = std::max (1, std::min (2, channels));
            // filtre K (pré-filtre plateau + passe-haut RLB), formules valables à toute fréquence d'échantillonnage
            {
                const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
                const double K = std::tan (kPi * f0 / fs), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
                const double a0 = 1.0 + K / Q + K * K;
                b1[0] = (Vh + Vb * K / Q + K * K) / a0; b1[1] = 2.0 * (K * K - Vh) / a0; b1[2] = (Vh - Vb * K / Q + K * K) / a0;
                a1[0] = 2.0 * (K * K - 1.0) / a0; a1[1] = (1.0 - K / Q + K * K) / a0;
            }
            {
                const double f0 = 38.13547087602444, Q = 0.5003270373238773, K = std::tan (kPi * f0 / fs);
                const double a0 = 1.0 + K / Q + K * K;
                b2[0] = 1.0; b2[1] = -2.0; b2[2] = 1.0;
                a2[0] = 2.0 * (K * K - 1.0) / a0; a2[1] = (1.0 - K / Q + K * K) / a0;
            }
            sub = std::max (1, (int) std::lround (fs / kSubPerSec));
            for (auto& s : z) for (auto& v : s) v = 0;
            for (int c = 0; c < 2; ++c) for (auto& v : tpHist[c]) v = 0;
            tpPos = 0;
            resetAll();
        }

        // remet toutes les mesures à zéro (fil audio)
        void resetAll()
        {
            for (auto& v : ring) v = 0;
            ringPos = 0; filled = 0; acc = 0; cnt = 0; phase5 = 0;
            nM.store (0, std::memory_order_release); nS.store (0, std::memory_order_release);
            momentary = shortTerm = -200; maxM = maxS = -200;
            tpMax[0] = tpMax[1] = 0; spMax[0] = spMax[1] = 0;
        }

        // un échantillon ; running = la mesure intégrée avance (sinon seuls les afficheurs instantanés bougent)
        // renvoie true quand un nouveau point d'affichage (20 ms) est prêt
        bool process (double L, double R, bool running)
        {
            const double x[2] = { L, R };
            double e = 0;
            for (int c = 0; c < numCh; ++c)
            {
                double* s = z[c];
                const double y1 = b1[0] * x[c] + s[0];
                s[0] = b1[1] * x[c] - a1[0] * y1 + s[1];
                s[1] = b1[2] * x[c] - a1[1] * y1;
                const double y2 = b2[0] * y1 + s[2];
                s[2] = b2[1] * y1 - a2[0] * y2 + s[3];
                s[3] = b2[2] * y1 - a2[1] * y2;
                e += y2 * y2;                                    // canaux gauche / droit : pondération 1,0
                tpHist[c][tpPos] = (float) x[c];
                float xs[ItuTruePeak::kTaps];
                for (int k = 0; k < ItuTruePeak::kTaps; ++k) xs[k] = tpHist[c][(tpPos - (ItuTruePeak::kTaps - 1) + k + 32) & 31];
                const double tp = std::max ((double) std::abs (x[c]), ItuTruePeak::peakBetween (xs));
                blockTp[c] = std::max (blockTp[c], tp);
                blockSp[c] = std::max (blockSp[c], std::abs (x[c]));
                barTp[c] = std::max (barTp[c], tp);
                barSp[c] = std::max (barSp[c], std::abs (x[c]));
                if (running) { tpMax[c] = std::max (tpMax[c], tp); spMax[c] = std::max (spMax[c], std::abs (x[c])); }
            }
            tpPos = (tpPos + 1) & 31;
            acc += e; ++cnt;
            if (cnt < sub) return false;

            // nouveau pas de 20 ms
            ring[ringPos] = acc / cnt; ringPos = (ringPos + 1) % kRing; filled = std::min (kRing, filled + 1);
            acc = 0; cnt = 0;
            double m = 0; for (int i = 0; i < 20; ++i) m += ring[(ringPos - 1 - i + kRing) % kRing];
            m /= 20.0;                                            // 400 ms
            double sS = 0; for (int i = 0; i < kRing; ++i) sS += ring[i];
            sS /= (double) kRing;                                 // 3 s
            momentary = filled >= 20 ? lufsOf (m) : -200;
            shortTerm = filled >= kRing ? lufsOf (sS) : -200;
            phase5 = (phase5 + 1) % 5;
            if (running && phase5 == 0)                            // blocs de la norme : pas de 100 ms
            {
                if (filled >= 20)
                {
                    const int k = nM.load (std::memory_order_relaxed);
                    if (k < kMaxBlocks) { blocksM[(size_t) k] = (float) m; nM.store (k + 1, std::memory_order_release); }
                    maxM = std::max (maxM, momentary);
                }
                if (filled >= kRing)
                {
                    const int k = nS.load (std::memory_order_relaxed);
                    if (k < kMaxBlocks) { blocksS[(size_t) k] = (float) sS; nS.store (k + 1, std::memory_order_release); }
                    maxS = std::max (maxS, shortTerm);
                }
            }
            return true;
        }

        // crêtes du dernier pas (lues puis remises à zéro par le processeur)
        double takeBlockTp (int c) { const double v = blockTp[c]; blockTp[c] = 0; return v; }
        double takeBlockSp (int c) { const double v = blockSp[c]; blockSp[c] = 0; return v; }
        double takeBarTp (int c) { const double v = barTp[c]; barTp[c] = 0; return v; }
        double takeBarSp (int c) { const double v = barSp[c]; barSp[c] = 0; return v; }

        std::vector<float> blocksM, blocksS;                        // puissances des blocs (lecture par l'interface jusqu'à nM / nS)
        std::atomic<int> nM { 0 }, nS { 0 };
        double momentary = -200, shortTerm = -200, maxM = -200, maxS = -200;
        double tpMax[2] {}, spMax[2] {};
        int numCh = 2;

    private:
        static constexpr int kRing = 150;                           // 3 s de pas de 20 ms
        double fs = 48000, b1[3] {}, a1[2] {}, b2[3] {}, a2[2] {}, z[2][4] {};
        double ring[kRing] {}, acc = 0; int ringPos = 0, filled = 0, cnt = 0, sub = 960, phase5 = 0;
        float tpHist[2][32] {}; int tpPos = 0;
        double blockTp[2] {}, blockSp[2] {}, barTp[2] {}, barSp[2] {};
    };
}
