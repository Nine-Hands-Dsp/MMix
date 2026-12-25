#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

//==============================================================================
//  LoudMix (NINE HANDS | DSP) : moteur de mesure
//  Sonie   : ITU-R BS.1770-4 / EBU R128 (EBU Tech 3341, mode EBU) : filtre K, blocs de 400 ms
//            avec 75 % de recouvrement, gating absolu -70 LUFS et relatif -10 LU, calcul exact
//            sur tous les blocs mesurés (pas d'histogramme, donc pas d'arrondi).
//  LRA     : EBU Tech 3342 : court terme (3 s) toutes les 100 ms, gating absolu -70 et relatif -20 LU,
//            écart entre les centiles 10 et 95.
//  True peak : haute précision (par défaut) : interpolateur polyphase 8x de 512 coefficients (sinc + Kaiser)
//            avec affinage parabolique, erreur < 0,001 dB jusqu'à 20 kHz ; ou mode ITU (BS.1770-4 annexe 2,
//            4x, filtre officiel à 48 coefficients) pour retrouver exactement les outils conformes à la norme.
//  Mesure  : momentané et court terme recalculés toutes les 5 ms (maxima exacts, cas 13 / 14 de Tech 3341),
//            50 points d'affichage par seconde ; les blocs du calcul restent ceux de la norme (pas de 100 ms).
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

    //------------------------------------------------------------------ true peak haute précision : polyphase 8 x 64 (sinc + Kaiser β 9)
    struct HqTruePeak
    {
        static constexpr int L = 8, T = 64;
        struct Coefs
        {
            float h[L][T]; float gain = 1.0f;                    // gain = borne de |sortie| / max |entrée| (pour le saut)
            Coefs()
            {
                auto i0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
                const int N = L * T; const double c = (N - 1) * 0.5, beta = 9.0;
                std::vector<double> hh ((size_t) N);
                for (int n = 0; n < N; ++n)
                {
                    const double t = (n - c) / L, r = (n - c) / c;
                    const double sn = t == 0.0 ? 1.0 : std::sin (kPi * t) / (kPi * t);
                    hh[(size_t) n] = sn * i0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0 (beta);
                }
                gain = 0;
                for (int p = 0; p < L; ++p)
                {
                    double sum = 0, sa = 0;
                    for (int k = 0; k < T; ++k) sum += hh[(size_t) (p + L * k)];
                    for (int k = 0; k < T; ++k) { h[p][k] = (float) (hh[(size_t) (p + L * k)] / sum); sa += std::abs (hh[(size_t) (p + L * k)] / sum); }
                    gain = std::max (gain, (float) sa * 1.0001f);
                }
            }
        };
        static const Coefs& coefs() { static const Coefs c; return c; }

        float buf[2 * T] {}; int pos = 0; double y1 = 0, y2 = 0; bool have = false;
        void reset() { std::fill (buf, buf + 2 * T, 0.0f); pos = 0; y1 = y2 = 0; have = false; }

        // ajoute un échantillon ; renvoie la plus haute crête vraie trouvée, ou 0 si elle ne peut pas dépasser thr
        double push (float x, double thr)
        {
            buf[pos] = x; buf[pos + T] = x; pos = (pos + 1) & (T - 1);
            const float* w = buf + pos;                           // w[0] = plus ancien, w[T - 1] = plus récent
            const auto& C = coefs();
            float m = 0; for (int k = 0; k < T; ++k) m = std::max (m, std::abs (w[k]));
            if ((double) (m * C.gain) <= thr) { have = false; return 0.0; }
            double best = 0;
            for (int p = 0; p < L; ++p)
            {
                float acc = 0; const float* hp = C.h[p];
                for (int k = 0; k < T; ++k) acc += hp[k] * w[T - 1 - k];
                const double y = acc;
                if (have)
                {
                    const double A1 = std::abs (y1);
                    double pk = A1;
                    if (A1 >= std::abs (y2) && A1 >= std::abs (y) && y2 * y1 > 0 && y * y1 > 0)
                    {
                        const double den = y2 - 2 * y1 + y;
                        if (den != 0) { const double d = 0.5 * (y2 - y) / den; if (std::abs (d) <= 1.0) pk = std::abs (y1 - 0.25 * (y2 - y) * d); }
                    }
                    best = std::max (best, pk);
                }
                y2 = y1; y1 = y; have = true;
            }
            return best;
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
        static constexpr int kStepsPerSec = 200;                    // pas de mesure par seconde (5 ms)
        static constexpr int kStepsM = 80;                          // 400 ms
        static constexpr int kStepsPerBlock = 20;                   // 100 ms (blocs de la norme)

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
            for (auto& st : z) for (auto& v : st) v = 0;
            for (int c = 0; c < 2; ++c) { for (auto& v : tpHist[c]) v = 0; hq[c].reset(); }
            tpPos = 0;
            resetAll();
        }

        // remet toutes les mesures à zéro (fil audio)
        void resetAll()
        {
            restartWindows();
            nM.store (0, std::memory_order_release); nS.store (0, std::memory_order_release);
            momentary = shortTerm = -200; maxM = maxS = -200; runSamples = 0;
            tpMax[0] = tpMax[1] = 0;
        }

        // un échantillon ; running = la mesure intégrée avance (sinon seuls les afficheurs instantanés bougent)
        // renvoie true quand un nouveau point d'affichage (20 ms) est prêt
        bool process (double L, double R, bool running)
        {
            // reprise après une pause : les fenêtres repartent de zéro (aucun bloc ne mélange
            // de l'audio joué et de l'audio écouté transport arrêté)
            if (running && ! wasRunning) restartWindows();
            wasRunning = running;

            const double x[2] = { L, R };
            double e = 0;
            for (int c = 0; c < numCh; ++c)
            {
                double* st = z[c];
                const double y1 = b1[0] * x[c] + st[0];
                st[0] = b1[1] * x[c] - a1[0] * y1 + st[1];
                st[1] = b1[2] * x[c] - a1[1] * y1;
                const double y2 = b2[0] * y1 + st[2];
                st[2] = b2[1] * y1 - a2[0] * y2 + st[3];
                st[3] = b2[2] * y1 - a2[1] * y2;
                e += y2 * y2;                                    // canaux gauche / droit : pondération 1,0

                // true peak : le filtre ITU 4x (peu coûteux) tourne toujours et sert aux barres et à l'historique ;
                // l'interpolateur haute précision ne calcule que si une crête peut battre le maximum mesuré
                // ou approcher la limite de la cible (sinon il saute, sa borne de gain le garantit)
                const double ax = std::abs (x[c]);
                tpHist[c][tpPos] = tpHist[c][tpPos + 16] = (float) x[c];
                const double itu = std::max (ax, ItuTruePeak::peakBetween (tpHist[c] + tpPos + 16 - (ItuTruePeak::kTaps - 1)));
                double tp = itu;
                if (hqMode)
                {
                    const double thr = std::min (running ? tpMax[c] : 1.0e9, hqFloor);
                    const double h = hq[c].push ((float) x[c], thr);
                    if (h > 0.0) tp = std::max (ax, h);              // calculé : la valeur précise remplace l'ITU
                    else tp = std::min (tp, thr);                       // sauté : la crête vraie ne peut pas dépasser thr
                }
                if (tp > blockTp[c]) blockTp[c] = tp;
                if (tp > barTp[c]) barTp[c] = tp;
                if (running && tp > tpMax[c]) tpMax[c] = tp;
            }
            tpPos = (tpPos + 1) & 15;
            acc += e; ++cnt; ++sampleIdx;
            if (running) ++runSamples;
            if (sampleIdx < nextBoundary) return false;

            // nouveau pas de 5 ms (limites exactes, même si fs / 200 n'est pas entier)
            ++subIdx;
            nextBoundary = (int64_t) std::llround ((double) (subIdx + 1) * fs / kStepsPerSec);
            ringE[ringPos] = acc; ringN[ringPos] = cnt; ringPos = (ringPos + 1) % kRing; filled = std::min (kRing, filled + 1);
            acc = 0; cnt = 0;
            double eM = 0, eS = 0; int64_t nMw = 0, nSw = 0;
            for (int i = 0; i < kRing; ++i)
            {
                const int r = (ringPos - 1 - i + kRing) % kRing;
                if (i < kStepsM) { eM += ringE[r]; nMw += ringN[r]; }
                eS += ringE[r]; nSw += ringN[r];
            }
            const double m = nMw > 0 ? eM / (double) nMw : 0.0;             // 400 ms
            const double sS = nSw > 0 ? eS / (double) nSw : 0.0;            // 3 s
            momentary = filled >= kStepsM ? lufsOf (m) : -200;
            shortTerm = filled >= kRing ? lufsOf (sS) : -200;
            // maxima momentané et court terme : fenêtre glissante relevée toutes les 5 ms
            // (un relevé toutes les 100 ms pouvait manquer un son court de plus de 0,5 dB)
            if (running)
            {
                if (filled >= kStepsM) maxM = std::max (maxM, momentary);
                if (filled >= kRing)   maxS = std::max (maxS, shortTerm);
            }
            step20 = (step20 + 1) % kStepsPerBlock;
            if (running && step20 == 0)                            // blocs de la norme : pas de 100 ms
            {
                if (filled >= kStepsM)
                {
                    const int k = nM.load (std::memory_order_relaxed);
                    if (k < kMaxBlocks) { blocksM[(size_t) k] = (float) m; nM.store (k + 1, std::memory_order_release); }
                }
                if (filled >= kRing)
                {
                    const int k = nS.load (std::memory_order_relaxed);
                    if (k < kMaxBlocks) { blocksS[(size_t) k] = (float) sS; nS.store (k + 1, std::memory_order_release); }
                }
            }
            step4 = (step4 + 1) % (kStepsPerSec / kSubPerSec);
            return step4 == 0;                                      // un point d'affichage toutes les 20 ms
        }

        void setHighPrecision (bool on) { if (on != hqMode) { hqMode = on; for (auto& h : hq) h.reset(); } }
        // en dessous de ce niveau (linéaire), le true peak haute précision n'est calculé que pour battre le maximum
        void setPrecisionFloor (double lin) { hqFloor = lin; }

        // crêtes du dernier pas / du dernier bloc audio (lues puis remises à zéro par le processeur)
        double takeBlockTp (int c) { const double v = blockTp[c]; blockTp[c] = 0; return v; }
        double takeBarTp (int c)   { const double v = barTp[c];   barTp[c] = 0;   return v; }

        std::vector<float> blocksM, blocksS;                        // puissances des blocs (lecture par l'interface jusqu'à nM / nS)
        std::atomic<int> nM { 0 }, nS { 0 };
        double momentary = -200, shortTerm = -200, maxM = -200, maxS = -200;
        double tpMax[2] {};
        int64_t runSamples = 0;                                     // durée mesurée (échantillons) depuis la remise à zéro
        int numCh = 2;

    private:
        static constexpr int kRing = 600;                           // 3 s de pas de 5 ms
        void restartWindows()
        {
            for (auto& v : ringE) v = 0;
            for (auto& v : ringN) v = 0;
            ringPos = 0; filled = 0; acc = 0; cnt = 0; step20 = 0; step4 = 0;
            sampleIdx = 0; subIdx = 0; nextBoundary = (int64_t) std::llround (fs / kStepsPerSec);
        }
        double fs = 48000, b1[3] {}, a1[2] {}, b2[3] {}, a2[2] {}, z[2][4] {};
        double ringE[kRing] {}; int64_t ringN[kRing] {};
        double acc = 0; int64_t cnt = 0, sampleIdx = 0, subIdx = 0, nextBoundary = 240;
        int ringPos = 0, filled = 0, step20 = 0, step4 = 0;
        bool wasRunning = true, hqMode = true;
        double hqFloor = 0.8;
        HqTruePeak hq[2];
        float tpHist[2][32] {}; int tpPos = 0;
        double blockTp[2] {}, barTp[2] {};
    };
}
