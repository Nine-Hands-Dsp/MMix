#include "PluginEditor.h"
#include "NineHandsStatusText.h"
#include "BinaryData.h"

using namespace juce;
using namespace LoudmixUi;
using LoudmixMenu::fnt;

//==============================================================================
namespace
{
    double nowS() { return Time::getMillisecondCounterHiRes() * 0.001; }
    String signedStr (double v, int dec = 1) { return (v > 0.0 ? "+" : "") + String (v, dec); }
    String durStr (double sec)
    {
        const int t = (int) sec, h = t / 3600, m = (t / 60) % 60, se = t % 60;
        return h > 0 ? String::formatted ("%d:%02d:%02d", h, m, se) : String::formatted ("%02d:%02d", m, se);
    }

    // lumière d'ambiance de la façade : source sur la diagonale haut gauche (45°)
    void paintFacade (Graphics& g, Rectangle<float> r)
    {
        g.setColour (col::bg); g.fillRect (r);
        const float d = r.getWidth() + r.getHeight();
        ColourGradient lit (Colours::white.withAlpha (0.045f), r.getX(), r.getY(), Colours::black.withAlpha (0.12f), r.getX() + d * 0.5f, r.getY() + d * 0.5f, false);
        g.setGradientFill (lit); g.fillRect (r);
        const float c = d * 0.36f;
        ColourGradient sat (Colours::transparentWhite, r.getX() + c * 0.5f - d * 0.08f, r.getY() + c * 0.5f - d * 0.08f,
                            Colours::transparentWhite, r.getX() + c * 0.5f + d * 0.08f, r.getY() + c * 0.5f + d * 0.08f, false);
        sat.addColour (0.5, Colours::white.withAlpha (0.03f));
        g.setGradientFill (sat); g.fillRect (r);
    }

    void paintPanel (Graphics& g, Rectangle<float> r, float s, Colour top = col::panelTop, Colour bottom = col::panelBottom)
    {
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (1.5f * s, 2.0f * s), 7.0f * s);
        ColourGradient bg (top, r.getX(), r.getY(), bottom, r.getRight(), r.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (r, 7.0f * s);
        g.setColour (Colours::white.withAlpha (0.04f));                // arête éclairée (lumière haut gauche), sans cadre
        g.drawLine (r.getX() + 8 * s, r.getY() + 1.0f, r.getRight() - 8 * s, r.getY() + 1.0f, 1.0f);
    }

    // pastille / bouton segmenté
    void paintChip (Graphics& g, Rectangle<float> r, const String& t, bool on, float s, const Font& f, float glow, bool dimText = false)
    {
        g.setColour (col::segBg);
        g.fillRoundedRectangle (r, 4.0f * s);
        if (on)
        {
            g.setColour (col::accent.withAlpha (0.10f * glow)); g.fillRoundedRectangle (r.expanded (2.5f * s), 6.0f * s);
            g.setColour (col::accentDeep); g.fillRoundedRectangle (r, 4.0f * s);
        }
        g.setColour (on ? Colours::white : dimText ? col::dim : Colour (0xffc3cad3));
        g.setFont (f);
        g.drawFittedText (t, r.toNearestInt(), Justification::centred, 1, 0.8f);
    }

    void panelTitle (Graphics& g, LoudmixEditor& ed, const String& t, Rectangle<float> r)
    {
        const float s = ed.sc();
        g.setFont (ed.font (2, 7.6f * s).withExtraKerningFactor (0.18f));
        g.setColour (col::dim);
        g.drawText (t, r, Justification::centredLeft, false);
    }

    Path dashed (const Path& p, float dash, float gap, float thickness)
    {
        Path out; const float d[2] = { dash, gap };
        PathStrokeType (thickness).createDashedStroke (out, p, d, 2);
        return out;
    }

    // couleur d'une valeur de sonie par rapport à la cible
    Colour targetColour (double v, double target)
    {
        if (v <= -199.0) return col::text;
        if (v > target + 3.0) return col::hot;
        if (v > target + 1.0) return col::amber;
        if (v >= target - 1.0) return col::accentHi;
        return col::text;
    }

    // icône de remise à zéro : flèche circulaire
    void drawResetIcon (Graphics& g, Rectangle<float> r, Colour c, float th)
    {
        const auto ctr = r.getCentre();
        const float rad = r.getWidth() * 0.5f;
        Path arc; arc.addCentredArc (ctr.x, ctr.y, rad, rad, 0.0f, 0.55f, MathConstants<float>::twoPi - 0.35f, true);
        g.setColour (c);
        g.strokePath (arc, PathStrokeType (th, PathStrokeType::curved, PathStrokeType::rounded));
        const float a = 0.55f;
        const Point<float> tip (ctr.x + rad * std::sin (a), ctr.y - rad * std::cos (a));
        Path head;
        head.addTriangle (tip.x - th * 0.6f, tip.y - th * 2.3f, tip.x + th * 2.3f, tip.y + th * 0.2f, tip.x - th * 1.5f, tip.y + th * 1.4f);
        g.fillPath (head);
    }
}

//==============================================================================
//  Historique de la sonie
//==============================================================================
History::History (LoudmixEditor& e) : ed (e) {}

void History::clear()
{
    std::fill (ring.begin(), ring.end(), Pt { -200.0f, -200.0f, -200.0f, -200.0f, 1 });
    ringPos = 0;
    repaint();
}

// 0 PLATFORMS, 1 LU, 2..5 durées, 6 FREEZE (calées à droite)
Rectangle<float> History::chip (int i) const
{
    const float s = ed.sc();
    static const float w[7] = { 62, 24, 26, 26, 30, 30, 40 };
    static const float gapBefore[7] = { 0, 3, 12, 3, 3, 3, 12 };   // écart avec la pastille de gauche
    float x = (float) getWidth() - 29.0f * s;
    for (int k = 6; k >= 0; --k)
    {
        x -= w[k] * s;
        if (k == i) break;
        x -= gapBefore[k] * s;
    }
    return { x, 12.0f * s, w[i] * s, 14.0f * s };
}

Rectangle<float> History::plot() const
{
    const float s = ed.sc();
    return { 2.0f * s, 38.0f * s, (float) getWidth() - 42.0f * s, (float) getHeight() - 38.0f * s - 28.0f * s };
}

// échelles : 0 large (cible +9 / -27, par défaut), 1 EBU +9, 2 absolue 0 à -60 LUFS, 3 EBU +18 (EBU Tech 3341)
void History::range (float& hi, float& lo, float& step) const
{
    const float t = ed.proc.currentTarget().lufs;
    switch (ed.proc.scaleIdx.load())
    {
        case 1:  hi = t + 9.0f;  lo = t - 18.0f; step = 3.0f; break;
        case 2:  hi = 0.0f;      lo = -60.0f;    step = 6.0f; break;
        case 3:  hi = t + 18.0f; lo = t - 36.0f; step = 6.0f; break;
        default: hi = t + 9.0f;  lo = t - 27.0f; step = 3.0f; break;
    }
}

float History::yOf (float lufs) const
{
    float hi, lo, st; range (hi, lo, st);
    const auto p = plot();
    return p.getY() + jlimit (-0.02f, 1.05f, (hi - lufs) / (hi - lo)) * p.getHeight();
}

void History::tick (double integratedNow)
{
    const int n = ed.proc.pullHistory (tmp.data(), (int) tmp.size());
    if (n <= 0) return;
    if (ed.proc.prm.freeze->load() < 0.5f)
    {
        for (int i = 0; i < n; ++i)
        {
            const auto& h = tmp[(size_t) i];
            ring[(size_t) ringPos] = { h.m, h.s, h.tpDb, (float) integratedNow, h.running };
            ringPos = (ringPos + 1) % kRing;
        }
        // PSR : true peak des 3 dernières secondes moins le court terme
        float tp3 = -200.0f;
        for (int i = 1; i <= 3 * LoudmixProcessor::kHistRate; ++i) tp3 = jmax (tp3, ring[(size_t) ((ringPos - i + kRing) % kRing)].tp);
        const float S = ed.proc.shortTerm.load();
        ed.psr = (S > -199.0f && tp3 > -150.0f) ? (double) (tp3 - S) : -200.0;
        ed.askRepaint (getBoundsInParent());
    }
}

// normalisation des plateformes : gain appliqué à la lecture, selon les règles publiées ou observées
namespace
{
    struct Platform { const char* name; float target; int rule; };   // rule : 0 baisse seulement, 1 monte jusqu'au true peak -1 dBTP, 2 limiteur
    const Platform kPlatforms[] = { { "Spotify", -14.0f, 1 }, { "Spotify Loud", -11.0f, 2 }, { "Apple Music", -16.0f, 1 }, { "YouTube", -14.0f, 0 },
                                    { "Tidal", -14.0f, 0 }, { "Amazon Music", -14.0f, 0 }, { "Deezer", -15.0f, 0 }, { "SoundCloud", -14.0f, 0 } };
}

void History::paintPlatforms (Graphics& g, Rectangle<float> area)
{
    const float s = ed.sc();
    {
        Graphics::ScopedSaveState ss (g);
        g.setColour (col::screen);
        g.fillRoundedRectangle (area, 7.0f * s);                    // coins arrondis de l'écran conservés
    }
    const double I = ed.integrated;
    const double tpL = loudmix::gainToDb (ed.proc.tpMax[0].load()), tpR = loudmix::gainToDb (ed.proc.tpMax[1].load());
    const bool tpValid = ed.proc.tpMax[0].load() > 1.0e-6f || ed.proc.tpMax[1].load() > 1.0e-6f;
    const double tp = jmax (tpL, tpR);
    const float x0 = area.getX() + 24 * s, W = area.getWidth() - 48 * s;
    const float cx[5] = { x0, x0 + W * 0.28f, x0 + W * 0.43f, x0 + W * 0.60f, x0 + W * 0.76f };
    float y = area.getY() + 4 * s;
    g.setFont (ed.font (2, 7.0f * s).withExtraKerningFactor (0.14f));
    g.setColour (col::dim);
    const char* hd[5] = { "PLATFORM", "TARGET", "PLAYBACK GAIN", "PEAK AFTER", "RESULT" };
    for (int i = 0; i < 5; ++i) g.drawText (hd[i], Rectangle<float> (cx[i], y, 150 * s, 12 * s), Justification::centredLeft, false);
    y += 18 * s;
    if (I <= -199.0)
    {
        g.setFont (ed.font (1, 10.0f * s)); g.setColour (col::dim);
        g.drawText ("Play the song to measure its integrated loudness", area.withTrimmedTop (y - area.getY()).withHeight (40 * s), Justification::centred, false);
        return;
    }
    const float rowH = (area.getBottom() - y - 16 * s) / (float) std::size (kPlatforms);
    for (auto& pf : kPlatforms)
    {
        double gain = pf.target - I;
        String res; Colour rc = col::text;
        if (pf.rule == 0 && gain > 0.0) { gain = 0.0; res = "Unchanged (Quieter Than Target)"; rc = col::dim; }
        else if (pf.rule == 1 && gain > 0.0 && tpValid && tp + gain > -1.0)
        {
            gain = jmax (0.0, -1.0 - tp); res = "Raised " + String (gain, 1) + " dB, Limited By Peaks"; rc = col::amber;
        }
        else if (std::abs (gain) < 0.05) { res = "Unchanged (On Target)"; rc = col::accentHi; }
        else res = gain < 0 ? "Turned Down " + String (-gain, 1) + " dB" : "Turned Up " + String (gain, 1) + " dB";
        if (pf.rule == 2) res = (gain < 0 ? "Turned Down " + String (-gain, 1) + " dB" : "Turned Up " + String (gain, 1) + " dB, Limiter");
        const double after = tp + gain;
        // Spotify : au-dessus de -14 LUFS, true peak conseillé sous -2 dBTP
        const double lim = (String (pf.name) == "Spotify" && I > -14.0) ? -2.0 : -1.0;
        const Colour pc = ! tpValid ? col::dim : (pf.rule == 2 && after > -1.0) ? col::amber : after > lim + 1.0e-3 ? col::hot : col::text;
        const float yy = y;
        g.setColour (Colour (0xff141a21)); g.drawHorizontalLine ((int) (yy + rowH - 1), x0, x0 + W);
        g.setFont (ed.font (1, 9.5f * s)); g.setColour (col::text);
        g.drawText (pf.name, Rectangle<float> (cx[0], yy, 150 * s, rowH), Justification::centredLeft, false);
        g.setFont (ed.font (3, 10.0f * s)); g.setColour (col::dim);
        g.drawText (String ((int) pf.target) + " LUFS", Rectangle<float> (cx[1], yy, 120 * s, rowH), Justification::centredLeft, false);
        g.setColour (std::abs (gain) < 0.05 ? col::dim : col::text);
        g.drawText (signedStr (gain) + " dB", Rectangle<float> (cx[2], yy, 120 * s, rowH), Justification::centredLeft, false);
        g.setColour (pc);
        g.drawText (tpValid ? signedStr (after) + " dBTP" : String ("-.-"), Rectangle<float> (cx[3], yy, 120 * s, rowH), Justification::centredLeft, false);
        g.setFont (ed.font (1, 9.0f * s)); g.setColour (rc);
        g.drawText (res, Rectangle<float> (cx[4], yy, x0 + W - cx[4], rowH), Justification::centredLeft, false);
        y += rowH;
    }
    g.setFont (ed.font (0, 7.0f * s)); g.setColour (col::label);
    g.drawText ("Estimate from each platform's published or observed normalization. Peak After in red: risk of distortion after encoding.",
                Rectangle<float> (x0, area.getBottom() - 14 * s, W, 12 * s), Justification::centredLeft, false);
}

void History::paint (Graphics& g)
{
    const float s = ed.sc();
    const auto r = getLocalBounds().toFloat();
    g.setColour (col::screen);
    g.fillRoundedRectangle (r, 7.0f * s);

    const auto p = plot();
    float hi, lo, step; range (hi, lo, step);
    const auto& tg = ed.proc.currentTarget();
    const float plotR = p.getRight();
    const bool rel = ed.relative();

    // grille et échelle (LUFS, ou LU par rapport à la cible)
    for (float v = std::ceil ((lo - tg.lufs) / step) * step + tg.lufs; v <= hi + 0.01f; v += step)
    {
        const float y = yOf (v);
        g.setColour (col::grid);
        g.drawHorizontalLine ((int) y, p.getX(), plotR);
        const bool isT = std::abs (v - tg.lufs) < 0.01f;
        g.setColour (isT ? col::accent : col::label.withAlpha (0.85f));
        g.setFont (ed.font (isT ? 2 : 0, 7.6f * s));
        const String lab = rel ? (isT ? String ("0") : signedStr (v - tg.lufs, 0)) : String ((int) std::round (v));
        g.drawText (lab, Rectangle<float> (plotR + 5.0f * s, y - 6.0f * s, 30.0f * s, 12.0f * s), Justification::centredLeft, false);
    }
    for (float x = p.getX(); x < plotR; x += 62.5f * s) { g.setColour (col::grid); g.drawVerticalLine ((int) x, p.getY(), p.getBottom()); }

    // zone de la cible (± 1 LU)
    {
        const float y0 = yOf (tg.lufs + 1.0f), y1 = yOf (tg.lufs - 1.0f);
        g.setColour (col::accent.withAlpha (0.07f));
        g.fillRect (Rectangle<float> (p.getX(), y0, plotR - p.getX(), y1 - y0));
    }

    // points
    static const int secs[4] = { 10, 30, 60, 300 };
    const int N = secs[jlimit (0, 3, ed.proc.historyIdx.load())] * LoudmixProcessor::kHistRate;
    const float w = plotR - p.getX();
    const int cols = jmax (2, (int) (w / (1.0f * s)));
    const float yb = p.getBottom() + 2.0f * s;
    Path pm, ps, lm, ls, li;
    pm.startNewSubPath (p.getX(), yb); ps.startNewSubPath (p.getX(), yb);
    bool liStarted = false;
    std::vector<std::pair<float, float>> overs, paused;
    const float tpLim = tg.tp;
    for (int c = 0; c < cols; ++c)
    {
        const int i0 = N - 1 - (int) ((int64) (cols - c) * N / cols), i1 = N - 1 - (int) ((int64) (cols - c - 1) * N / cols);
        float vm = -200, vs = -200, vt = -200, vi = -200; int run = 1, cnt = 0, sCnt = 0; double sSum = 0;
        for (int i = jmax (0, i0 + 1); i <= i1; ++i)
        {
            const auto& q = ring[(size_t) ((ringPos - N + i + 2 * kRing) % kRing)];
            vm = jmax (vm, q.m); vt = jmax (vt, q.tp);
            if (q.s > -199.0f) { sSum += q.s; ++sCnt; }
            vi = q.i;
            if (! q.run) run = 0;
            ++cnt;
        }
        if (sCnt > 0) vs = (float) (sSum / sCnt);
        const float x = p.getX() + w * (float) c / (float) (cols - 1);
        const float ym = vm > -199.0f ? jmin (yb, yOf (vm)) : yb;
        const float ys = vs > -199.0f ? jmin (yb, yOf (vs)) : yb;
        pm.lineTo (x, ym); ps.lineTo (x, ys);
        if (c == 0) { lm.startNewSubPath (x, ym); ls.startNewSubPath (x, ys); } else { lm.lineTo (x, ym); ls.lineTo (x, ys); }
        if (vi > -199.0f) { const float yi = yOf (vi); if (! liStarted) { li.startNewSubPath (x, yi); liStarted = true; } else li.lineTo (x, yi); }
        else liStarted = false;
        if (cnt > 0 && vt > tpLim) overs.push_back ({ x, w / (float) cols });
        if (cnt > 0 && ! run) paused.push_back ({ x, w / (float) cols });
    }
    pm.lineTo (plotR, yb); pm.closeSubPath();
    ps.lineTo (plotR, yb); ps.closeSubPath();

    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (p.withTrimmedTop (-4.0f * s).toNearestInt());
        // momentané (gris)
        g.setGradientFill (ColourGradient (Colour (0x3a8d96a4), 0, yOf (tg.lufs + 6.0f), Colour (0x045d6675), 0, yb, false));
        g.fillPath (pm);
        g.setColour (Colour (0x998d96a4));
        g.strokePath (lm, PathStrokeType (0.9f * s));
        // court terme (vert)
        {
            ColourGradient sg (col::accent.withAlpha (0.20f), 0, yOf (tg.lufs + 3.0f), col::accent.withAlpha (0.0f), 0, yOf (tg.lufs - 14.0f), false);
            g.setGradientFill (sg);
            g.fillPath (ps);
            g.setColour (col::accent.withAlpha (0.25f * ed.glow()));
            g.strokePath (ls, PathStrokeType (4.5f * s, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (col::accentHi);
            g.strokePath (ls, PathStrokeType (1.6f * s, PathStrokeType::curved, PathStrokeType::rounded));
        }
        // intégrée (blanc)
        g.setColour (Colours::white.withAlpha (0.9f));
        g.strokePath (li, PathStrokeType (1.2f * s));
        // cible (pointillés)
        {
            const float yt = yOf (tg.lufs);
            Path pl; pl.startNewSubPath (p.getX(), yt); pl.lineTo (plotR, yt);
            g.setColour (col::accent.withAlpha (0.85f));
            g.fillPath (dashed (pl, 3.5f * s, 3.0f * s, 1.3f * s));
        }
        // mesure en pause (transport arrêté)
        for (auto& q : paused) { g.setColour (Colours::black.withAlpha (0.35f)); g.fillRect (Rectangle<float> (q.first - q.second * 0.5f, p.getY(), q.second + 0.5f, p.getHeight())); }
        // dépassements du true peak de la cible
        for (auto& q : overs) { g.setColour (col::hot); g.fillRect (Rectangle<float> (q.first - q.second * 0.5f, p.getY() - 3.0f * s, jmax (1.5f * s, q.second + 0.5f), 4.0f * s)); }
        // fondu à droite (arrivée des points)
        g.setGradientFill (ColourGradient (col::screen.withAlpha (0.0f), plotR - 45.0f * s, 0, col::screen, plotR, 0, false));
        g.fillRect (Rectangle<float> (plotR - 45.0f * s, p.getY() - 4.0f * s, 45.0f * s, p.getHeight() + 6.0f * s));
    }

    // normalisation des plateformes (par-dessus le graphique)
    const bool pfView = ed.proc.platformsView.load();
    if (pfView) paintPlatforms (g, Rectangle<float> (0.0f, p.getY() - 8 * s, r.getWidth(), r.getHeight() - p.getY() + 8 * s));

    // titre + durée mesurée
    g.setFont (ed.font (2, 7.6f * s).withExtraKerningFactor (0.18f));
    g.setColour (col::dim);
    const String title = pfView ? "PLATFORM NORMALIZATION" : "LOUDNESS HISTORY";
    const float tw = GlyphArrangement::getStringWidth (g.getCurrentFont(), title);
    g.drawText (title, Rectangle<float> (12.0f * s, 12.0f * s, tw + 4.0f, 14.0f * s), Justification::centredLeft, false);
    {
        g.setFont (ed.font (3, 8.6f * s));
        g.setColour (col::text.withAlpha (0.8f));
        g.drawText (durStr (ed.proc.measuredSec.load()), Rectangle<float> (12.0f * s + tw + 10.0f * s, 12.0f * s, 60.0f * s, 14.0f * s), Justification::centredLeft, false);
    }
    if (ed.proc.prm.freeze->load() > 0.5f || ! ed.proc.running.load())
    {
        const String st = ed.proc.prm.freeze->load() > 0.5f ? "FROZEN" : "PAUSED";
        g.setFont (ed.font (2, 7.6f * s).withExtraKerningFactor (0.18f));
        g.setColour (col::amber);
        g.drawText (st, Rectangle<float> (12.0f * s + tw + 62.0f * s, 12.0f * s, 120.0f * s, 14.0f * s), Justification::centredLeft, false);
    }

    // pastilles : plateformes, unités, durées, gel
    static const char* names[7] = { "PLATFORMS", "LU", "10 s", "30 s", "1 min", "5 min", "FREEZE" };
    const bool on[7] = { pfView, rel, ed.proc.historyIdx.load() == 0, ed.proc.historyIdx.load() == 1, ed.proc.historyIdx.load() == 2,
                         ed.proc.historyIdx.load() == 3, ed.proc.prm.freeze->load() > 0.5f };
    for (int i = 0; i < 7; ++i)
        paintChip (g, chip (i), names[i], on[i], s, ed.font (1, 8.0f * s), ed.glow(), true);

    if (pfView) return;
    // légende
    const float ly = r.getBottom() - 13.0f * s;
    g.setFont (ed.font (2, 7.4f * s).withExtraKerningFactor (0.14f));
    float lx = 12.0f * s;
    {
        Path d; d.startNewSubPath (lx, ly); d.lineTo (lx + 11.0f * s, ly);
        g.setColour (col::accent); g.fillPath (dashed (d, 3.0f * s, 2.0f * s, 1.3f * s));
        const String t = "TARGET  " + String ((int) tg.lufs) + " LUFS" + (rel ? "  =  0 LU" : "");
        g.drawText (t, Rectangle<float> (lx + 15.0f * s, ly - 6.0f * s, 160.0f * s, 12.0f * s), Justification::centredLeft, false);
        lx += 15.0f * s + GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 22.0f * s;
    }
    const std::pair<const char*, Colour> items[4] = { { "SHORT-TERM", col::accentHi }, { "MOMENTARY", Colour (0xff8d96a4) },
                                                      { "INTEGRATED", Colours::white }, { "TRUE PEAK OVER", col::hot } };
    for (auto& it : items)
    {
        g.setColour (it.second);
        g.fillRoundedRectangle (Rectangle<float> (lx, ly - 2.5f * s, 7.0f * s, 5.0f * s), 1.0f * s);
        g.setColour (Colour (0xffc9d0d9));
        const float iw = GlyphArrangement::getStringWidth (g.getCurrentFont(), it.first);
        g.drawText (it.first, Rectangle<float> (lx + 11.0f * s, ly - 6.0f * s, iw + 4.0f, 12.0f * s), Justification::centredLeft, false);
        lx += iw + 28.0f * s;
    }
}

void History::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (chip (6).expanded (2.0f).contains (e.position)) { ed.showParamMidiMenu ("freeze", "Freeze"); return; }
        ed.showMainMenu();
        return;
    }
    for (int i = 0; i < 7; ++i)
        if (chip (i).expanded (2.0f).contains (e.position))
        {
            if (i == 0) { ed.proc.platformsView = ! ed.proc.platformsView.load(); ed.showStatus (ed.proc.platformsView.load() ? "PLATFORM NORMALIZATION" : "LOUDNESS HISTORY"); }
            else if (i == 1) { ed.proc.unitsLU = ! ed.proc.unitsLU.load(); ed.showStatus (ed.proc.unitsLU.load() ? "UNITS  LU (RELATIVE TO TARGET)" : "UNITS  LUFS"); ed.readouts.repaint(); }
            else if (i < 6) { ed.proc.historyIdx = i - 2; static const char* t[4] = { "10 S", "30 S", "1 MIN", "5 MIN" }; ed.showStatus ("HISTORY  " + String (t[i - 2])); }
            else ed.toggleParam ("freeze");
            repaint();
            return;
        }
}

//==============================================================================
//  Valeurs
//==============================================================================
Readouts::Readouts (LoudmixEditor& e) : ed (e) {}

void Readouts::paint (Graphics& g)
{
    const float s = ed.sc();
    const auto r = getLocalBounds().toFloat();
    paintPanel (g, r, s, Colour (0xff0b0e12), Colour (0xff090b0f));
    const auto& tg = ed.proc.currentTarget();
    const double I = ed.integrated;
    const float W = r.getWidth();
    const String unit = ed.relative() ? "LU" : "LUFS";

    // intégrée
    panelTitle (g, ed, "INTEGRATED", Rectangle<float> (12 * s, 9 * s, 120 * s, 10 * s));
    {
        const Colour c = targetColour (I, tg.lufs);
        if (I > -199.0 && c == col::accentHi)
        {
            Graphics::ScopedSaveState ss (g);
            g.setColour (col::accent.withAlpha (0.10f * ed.glow()));
            g.fillRoundedRectangle (Rectangle<float> (8 * s, 22 * s, W - 16 * s, 40 * s), 6 * s);
        }
        g.setFont (ed.font (3, 31.0f * s));
        g.setColour (c);
        g.drawText (ed.loudStr (I), Rectangle<float> (8 * s, 20 * s, W - 52 * s, 42 * s), Justification::centredRight, false);
        g.setFont (ed.font (1, 8.0f * s));
        g.setColour (col::dim);
        g.drawText (unit, Rectangle<float> (W - 42 * s, 42 * s, 34 * s, 12 * s), Justification::centredLeft, false);
    }
    // écart à la cible : texte + règle ± 6 LU
    {
        const float y = 66 * s;
        String t; Colour c = col::dim;
        if (I > -199.0)
        {
            const double d = I - tg.lufs;
            if (std::abs (d) <= 1.0) { t = "ON TARGET  " + signedStr (d) + " LU"; c = col::accentHi; }
            else { t = signedStr (d) + " LU  " + (d > 0 ? "ABOVE TARGET" : "BELOW TARGET"); c = d > 3.0 ? col::hot : d > 0 ? col::amber : col::text; }
        }
        else t = "WAITING FOR SIGNAL";
        g.setFont (ed.font (2, 7.0f * s).withExtraKerningFactor (0.12f));
        g.setColour (c);
        g.drawText (t, Rectangle<float> (12 * s, y, W - 24 * s, 10 * s), Justification::centredLeft, false);
        const auto bar = Rectangle<float> (12 * s, y + 15 * s, W - 24 * s, 5 * s);
        g.setColour (col::face); g.fillRoundedRectangle (bar, 2.5f * s);
        const float cx = bar.getCentreX(), k = bar.getWidth() / 12.0f;
        g.setColour (col::accent.withAlpha (0.35f));
        g.fillRect (Rectangle<float> (cx - k, bar.getY(), 2 * k, bar.getHeight()));
        g.setColour (col::label);
        for (int i = -6; i <= 6; i += 3) g.fillRect (Rectangle<float> (cx + i * k - 0.5f, bar.getBottom() + 1.5f * s, 1.0f, (i == 0 ? 4.0f : 2.5f) * s));
        if (I > -199.0)
        {
            const float x = cx + jlimit (-6.0f, 6.0f, (float) (I - tg.lufs)) * k;
            {
                Graphics::ScopedSaveState ss (g);
                g.setColour (c.withAlpha (0.35f * ed.glow())); g.fillEllipse (Rectangle<float> (11 * s, 11 * s).withCentre ({ x, bar.getCentreY() }));
            }
            g.setColour (c); g.fillEllipse (Rectangle<float> (6 * s, 6 * s).withCentre ({ x, bar.getCentreY() }));
        }
    }
    g.setColour (Colour (0xff1a2028)); g.drawHorizontalLine ((int) (98 * s), 10 * s, W - 10 * s);

    // lignes
    const double tpL = loudmix::gainToDb (ed.proc.tpMax[0].load()), tpR = loudmix::gainToDb (ed.proc.tpMax[1].load());
    const double tp = jmax (tpL, tpR);
    const bool tpValid = ed.proc.tpMax[0].load() > 1.0e-6f || ed.proc.tpMax[1].load() > 1.0e-6f;
    const double S = ed.proc.shortTerm.load(), M = ed.proc.momentary.load();
    // LRA : EBU Tech 3341, valeur instable pendant la première minute de mesure
    const bool lraStable = ed.proc.measuredSec.load() >= 60.0f;
    // limite de true peak : Spotify conseille -2 dBTP au-dessus de -14 LUFS intégrés
    const double tpLim = (String (tg.shortName).startsWith ("Spotify") && I > -14.0) ? -2.0 : (double) tg.tp;
    struct Row { const char* k; String v; String u; Colour c; String sub; Colour subC; };
    const Row rows[5] = {
        { "SHORT-TERM", ed.loudStr (S), unit, targetColour (S, tg.lufs), "MAX " + ed.loudStr (ed.proc.maxS.load()), col::label },
        { "MOMENTARY", ed.loudStr (M), unit, col::text, "MAX " + ed.loudStr (ed.proc.maxM.load()), col::label },
        { "RANGE (LRA)", I > -199.0 ? String (ed.lra, 1) : String ("-.-"), "LU", I > -199.0 && ! lraStable ? col::dim : col::text,
          I > -199.0 && ! lraStable ? String ("STABILIZING (FIRST MINUTE)") : String(), col::amber.withAlpha (0.8f) },
        { "TRUE PEAK", tpValid ? signedStr (tp) : String ("-.-"), "dBTP", tpValid && tp > tpLim + 1.0e-3 ? col::hot : col::text,
          tpValid ? "L " + signedStr (tpL) + "   R " + signedStr (tpR) : String(), col::label },
        { "PLR", I > -199.0 && tpValid ? String (tp - I, 1) : String ("-.-"), "dB", col::text,
          ed.psr > -199.0 ? "PSR " + String (ed.psr, 1) + " dB" : String(), col::label } };
    for (int i = 0; i < 5; ++i)
    {
        const float y = (104 + 40 * i) * s;
        g.setFont (ed.font (2, 6.9f * s).withExtraKerningFactor (0.14f));
        g.setColour (col::dim);
        g.drawText (rows[i].k, Rectangle<float> (12 * s, y + 3 * s, 100 * s, 9 * s), Justification::centredLeft, false);
        if (rows[i].sub.isNotEmpty())
        {
            g.setFont (ed.font (0, 6.8f * s));
            g.setColour (rows[i].subC);
            g.drawText (rows[i].sub, Rectangle<float> (12 * s, y + 21 * s, 130 * s, 10 * s), Justification::centredLeft, false);
        }
        const float uw = 24 * s;
        g.setFont (ed.font (3, 14.0f * s));
        g.setColour (rows[i].c);
        g.drawText (rows[i].v, Rectangle<float> (60 * s, y + 9 * s, W - 60 * s - uw - 10 * s, 18 * s), Justification::centredRight, false);
        g.setFont (ed.font (1, 6.6f * s));
        g.setColour (col::dim);
        g.drawText (rows[i].u, Rectangle<float> (W - uw - 8 * s, y + 14 * s, uw, 10 * s), Justification::centredLeft, false);
        if (i < 4) { g.setColour (Colour (0xff1a2028)); g.drawHorizontalLine ((int) (y + 36 * s), 10 * s, W - 10 * s); }
    }
}

void Readouts::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { ed.showMainMenu(); return; }
    ed.resetAll();
}

//==============================================================================
//  Barres
//==============================================================================
Levels::Levels (LoudmixEditor& e) : ed (e) {}

void Levels::tick()
{
    const double t = nowS();
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        // -1 = aucun bloc audio depuis la dernière image (REAPER envoie l'audio par paquets) : on garde la valeur ~165 ms
        const float v = ed.proc.tpPeak[c].exchange (-1.0f);
        float db;
        if (v >= 0.0f) { db = (float) loudmix::gainToDb (v); lastData[c] = t; }
        else if (t - lastData[c] < 0.165) db = lv[c];
        else db = -100.0f;
        const float nl = db > lv[c] ? db : jmax (db, lv[c] - 0.75f);            // ~22 dB/s
        if (std::abs (nl - lv[c]) > 0.002f) { lv[c] = nl; changed = true; }
        if (db >= hold[c] || t - holdT[c] > 1.5) { if (std::abs (hold[c] - db) > 0.002f) changed = true; hold[c] = db; holdT[c] = t; }
    }
    const float m = ed.proc.momentary.load(), st = ed.proc.shortTerm.load();
    if (std::abs (m - lastM) > 0.002f || std::abs (st - lastS) > 0.002f) { lastM = m; lastS = st; changed = true; }
    if (changed) ed.askRepaint (getBoundsInParent());
}

void Levels::paint (Graphics& g)
{
    const float s = ed.sc();
    const auto r = getLocalBounds().toFloat();
    paintPanel (g, r, s);
    panelTitle (g, ed, "LEVELS", Rectangle<float> (12 * s, 7 * s, 100 * s, 12 * s));
    const auto& tg = ed.proc.currentTarget();

    const float top = 27 * s, h = 106 * s, bw = 11 * s;
    auto yDb = [&] (float db) { return top + jlimit (0.0f, 1.0f, -db / 60.0f) * h; };
    const float gx = (r.getWidth() - (4 * bw + 2 * 4 * s + 30 * s)) * 0.5f;
    const float xL = gx, xR = gx + bw + 4 * s, xScale = xR + bw, xM = xScale + 30 * s, xS = xM + bw + 4 * s;
    auto frame = [&] (float x)
    {
        const auto br = Rectangle<float> (x, top, bw, h);
        g.setColour (col::face); g.fillRoundedRectangle (br, 1.5f * s);
        return br;
    };
    // true peak L / R
    for (int c = 0; c < 2; ++c)
    {
        const auto br = frame (c == 0 ? xL : xR);
        if (lv[c] > -60.0f)
        {
            ColourGradient cg (col::hot, 0, top, Colour (0xff1f6b52), 0, top + h, false);
            cg.addColour (0.03, col::amber); cg.addColour (0.16, col::accent);
            g.setGradientFill (cg);
            g.fillRect (br.withTop (yDb (lv[c])).reduced (1.0f, 0.0f).withTrimmedBottom (1.0f));
        }
        if (hold[c] > -60.0f) { g.setColour (Colours::white.withAlpha (0.85f)); g.fillRect (Rectangle<float> (br.getX() + 1.0f, yDb (hold[c]) - 0.5f * s, bw - 2.0f, 1.2f * s)); }
    }
    // limite true peak de la cible
    g.setColour (col::hot);
    g.fillRect (Rectangle<float> (xL - 2 * s, yDb (tg.tp) - 0.6f * s, xR + bw - xL + 4 * s, 1.2f * s));
    // momentané / court terme
    const float lm[2] = { ed.proc.momentary.load(), ed.proc.shortTerm.load() };
    for (int k = 0; k < 2; ++k)
    {
        const auto br = frame (k == 0 ? xM : xS);
        if (lm[k] > -60.0f)
        {
            g.setGradientFill (ColourGradient (k == 0 ? Colour (0xffaab3bf) : col::accentHi, 0, top, k == 0 ? Colour (0xff3b424c) : Colour (0xff175a43), 0, top + h, false));
            g.fillRect (br.withTop (yDb (lm[k])).reduced (1.0f, 0.0f).withTrimmedBottom (1.0f));
        }
    }
    g.setColour (col::accent);
    g.fillRect (Rectangle<float> (xM - 2 * s, yDb (tg.lufs) - 0.6f * s, xS + bw - xM + 4 * s, 1.2f * s));
    // échelle
    g.setFont (ed.font (0, 6.8f * s));
    g.setColour (col::label);
    for (int db : { 0, -6, -12, -18, -24, -36, -48, -60 })
        g.drawText (String (db), Rectangle<float> (xScale, yDb ((float) db) - 5 * s, 30 * s, 10 * s), Justification::centred, false);
    // noms + valeurs
    g.setFont (ed.font (2, 7.0f * s));
    g.setColour (col::dim);
    const char* nm[4] = { "L", "R", "M", "S" };
    const float xs[4] = { xL, xR, xM, xS };
    for (int i = 0; i < 4; ++i) g.drawText (nm[i], Rectangle<float> (xs[i] - 2 * s, top + h + 3 * s, bw + 4 * s, 9 * s), Justification::centred, false);
    g.setFont (ed.font (3, 8.6f * s));
    g.setColour (col::text);
    const float pk = jmax (hold[0], hold[1]);
    g.drawText (pk <= -60.0f ? String ("-inf") : signedStr (pk), Rectangle<float> (xL - 12 * s, top + h + 13 * s, xR + bw - xL + 24 * s, 11 * s), Justification::centred, false);
    g.drawText (ed.loudStr (lm[1]), Rectangle<float> (xM - 12 * s, top + h + 13 * s, xS + bw - xM + 24 * s, 11 * s), Justification::centred, false);
}

void Levels::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { ed.showMainMenu(); return; }
    hold[0] = hold[1] = -100.0f; repaint();
}

//==============================================================================
//  Spectre
//==============================================================================
Spectrum::Spectrum (LoudmixEditor& e) : ed (e)
{
    for (int i = 0; i < kPts; ++i) freqs[(size_t) i] = (float) (20.0 * std::pow (1000.0, (double) i / (kPts - 1)));
}

Rectangle<float> Spectrum::chip (int i) const
{
    const float s = ed.sc();
    static const float w[3] = { 34, 30, 34 };
    float x = (float) getWidth() - 10.0f * s;
    for (int k = 2; k >= i; --k) x -= (w[k] + 3.0f) * s;
    return { x + 3.0f * s, 6.0f * s, w[i] * s, 13.0f * s };
}

Rectangle<float> Spectrum::plot() const
{
    const float s = ed.sc();
    return { 10.0f * s, 25.0f * s, (float) getWidth() - 20.0f * s, (float) getHeight() - 25.0f * s - 21.0f * s };
}

void Spectrum::analyse (const std::vector<float>& ring, std::vector<float>& spec)
{
    for (int i = 0; i < kSize; ++i) fftBuf[(size_t) i] = ring[(size_t) ((pos + i) % kSize)];
    std::fill (fftBuf.begin() + kSize, fftBuf.end(), 0.0f);
    window.multiplyWithWindowingTable (fftBuf.data(), (size_t) kSize);
    fft.performFrequencyOnlyForwardTransform (fftBuf.data(), true);
    const double fs = ed.proc.currentRate.load();
    const double binHz = fs / kSize;
    const float norm = 2.0f / ((float) kSize * 0.35875f);
    for (int i = 0; i < kPts; ++i)
    {
        const double f = freqs[(size_t) i];
        const double f0 = f * std::pow (1000.0, -0.5 / (kPts - 1)), f1 = f * std::pow (1000.0, 0.5 / (kPts - 1));
        const double b0 = f0 / binHz, b1 = f1 / binHz;
        float m = 0.0f;
        if (b1 - b0 < 1.0)
        {
            const double bf = f / binHz;
            const int k = jlimit (0, kSize / 2 - 2, (int) bf);
            const float t = (float) (bf - k);
            m = fftBuf[(size_t) k] * (1.0f - t) + fftBuf[(size_t) k + 1] * t;
        }
        else
            for (int k = jmax (0, (int) b0); k <= jmin (kSize / 2 - 1, (int) b1); ++k) m = jmax (m, fftBuf[(size_t) k]);
        float db = Decibels::gainToDecibels (m * norm, -150.0f) + 4.5f * (float) std::log2 (f / 1000.0);   // pente 4,5 dB/oct
        if (f > fs * 0.5) db = -150.0f;
        auto& o = spec[(size_t) i];
        o += (db - o) * (db > o ? 0.6f : 0.16f);
    }
}

void Spectrum::tick()
{
    bool got = false;
    for (;;)
    {
        const int n = ed.proc.specFifo.pull (tx.data(), ty.data(), (int) tx.size());
        if (n <= 0) break;
        got = true;
        for (int i = 0; i < n; ++i) { ringM[(size_t) pos] = tx[(size_t) i]; ringS[(size_t) pos] = ty[(size_t) i]; pos = (pos + 1) % kSize; }
    }
    if (! got || ed.proc.prm.freeze->load() > 0.5f) return;
    analyse (ringM, specM);
    if (ed.proc.specMode.load() == 0) analyse (ringS, specS);
    for (int i = 0; i < kPts; ++i) hold[(size_t) i] = jmax (specM[(size_t) i], hold[(size_t) i] - 0.08f);
    ed.askRepaint (getBoundsInParent());
}

void Spectrum::paint (Graphics& g)
{
    const float s = ed.sc();
    const auto r = getLocalBounds().toFloat();
    paintPanel (g, r, s);
    panelTitle (g, ed, "SPECTRUM", Rectangle<float> (12 * s, 7 * s, 100 * s, 12 * s));
    static const char* nm[3] = { "M + S", "MID", "HOLD" };
    const bool on[3] = { ed.proc.specMode.load() == 0, ed.proc.specMode.load() == 1, ed.proc.specHold.load() };
    for (int i = 0; i < 3; ++i) paintChip (g, chip (i), nm[i], on[i], s, ed.font (1, 7.2f * s), ed.glow(), true);

    const auto p = plot();
    g.setColour (col::screen); g.fillRoundedRectangle (p.expanded (2 * s), 5 * s);
    auto xOf = [&] (double f) { return p.getX() + p.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); };
    auto yOf = [&] (float db) { return p.getY() + p.getHeight() * jlimit (0.0f, 1.08f, (-db - 6.0f) / 84.0f); };
    // grille
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        const float x = xOf (f);
        g.setColour (col::grid); g.drawVerticalLine ((int) x, p.getY(), p.getBottom());
        g.setColour (col::label); g.setFont (ed.font (0, 6.8f * s));
        g.drawText (f >= 1000 ? String ((int) (f / 1000)) + "k" : String ((int) f), Rectangle<float> (x - 15 * s, p.getBottom() + 4 * s, 30 * s, 10 * s), Justification::centred, false);
    }
    for (int db = -18; db >= -78; db -= 12) { g.setColour (col::grid); g.drawHorizontalLine ((int) yOf ((float) db), p.getX(), p.getRight()); }

    const double nyq = ed.proc.currentRate.load() * 0.5;
    auto path = [&] (const std::vector<float>& sp, bool close)
    {
        Path pa; float lastX = p.getX();
        for (int i = 0; i < kPts; ++i)
        {
            if (freqs[(size_t) i] > nyq) break;
            const float x = p.getX() + p.getWidth() * (float) i / (kPts - 1), y = yOf (sp[(size_t) i]);
            if (i == 0) pa.startNewSubPath (x, y); else pa.lineTo (x, y);
            lastX = x;
        }
        if (close) { pa.lineTo (lastX, p.getBottom() + 2); pa.lineTo (p.getX(), p.getBottom() + 2); pa.closeSubPath(); }
        return pa;
    };
    g.saveState();
    g.reduceClipRegion (p.toNearestInt());
    g.setGradientFill (ColourGradient (col::accent.withAlpha (0.45f), 0, p.getY() + p.getHeight() * 0.15f, col::accent.withAlpha (0.04f), 0, p.getBottom(), false));
    g.fillPath (path (specM, true));
    g.setColour (col::accentHi.withAlpha (0.85f));
    g.strokePath (path (specM, false), PathStrokeType (1.1f * s));
    if (ed.proc.specMode.load() == 0)
    {
        g.setColour (col::side.withAlpha (0.75f));
        g.strokePath (path (specS, false), PathStrokeType (1.0f * s));
    }
    if (ed.proc.specHold.load())
    {
        g.setColour (Colours::white.withAlpha (0.45f));
        g.strokePath (path (hold, false), PathStrokeType (0.8f * s));
    }
    g.restoreState();
    // légende
    if (ed.proc.specMode.load() == 0)
    {
        g.setFont (ed.font (2, 6.8f * s).withExtraKerningFactor (0.12f));
        float lx = 78 * s;
        for (auto it : { std::make_pair ("MID", col::accentHi), std::make_pair ("SIDE", col::side) })
        {
            g.setColour (it.second); g.fillRoundedRectangle (Rectangle<float> (lx, 10.5f * s, 7 * s, 4 * s), 1 * s);
            g.setColour (col::dim); g.drawText (it.first, Rectangle<float> (lx + 10 * s, 7 * s, 40 * s, 11 * s), Justification::centredLeft, false);
            lx += 46 * s;
        }
    }
}

void Spectrum::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { ed.showMainMenu(); return; }
    for (int i = 0; i < 3; ++i)
        if (chip (i).expanded (2.0f).contains (e.position))
        {
            if (i < 2) ed.proc.specMode = i; else ed.proc.specHold = ! ed.proc.specHold.load();
            if (i == 2) clearHold();
            repaint();
            return;
        }
    clearHold(); repaint();
}

//==============================================================================
//  Stéréo : vectorscope + corrélation
//==============================================================================
Stereo::Stereo (LoudmixEditor& e) : ed (e) {}

Rectangle<float> Stereo::scopeArea() const { const float s = ed.sc(); return { 14 * s, 24 * s, 126 * s, 126 * s }; }

void Stereo::tick()
{
    int n = 0;
    for (;;)
    {
        const int got = ed.proc.scopeFifo.pull (tx.data() + n, ty.data() + n, (int) tx.size() - n);
        if (got <= 0) break;
        n += got;
        if (n >= (int) tx.size()) break;
    }
    const bool frozen = ed.proc.prm.freeze->load() > 0.5f;
    if (frozen) return;
    // zoom automatique (le nuage occupe environ la moitié du cadre)
    double e = 0; for (int i = 0; i < n; ++i) e += tx[(size_t) i] * tx[(size_t) i] + ty[(size_t) i] * ty[(size_t) i];
    if (n > 0 && e > 1.0e-9)
    {
        const float rms = (float) std::sqrt (e / (2.0 * n));
        const float want = jlimit (1.0f, 40.0f, 0.30f / rms);
        zoom += (want - zoom) * (want < zoom ? 0.35f : 0.05f);
    }
    bool any = false;
    for (auto& v : acc) { v *= 0.80f; if (v < 0.002f) v = 0.0f; else any = true; }
    const int step = jmax (1, n / 6000);
    const float half = kRes * 0.5f;
    for (int i = 0; i < n; i += step)
    {
        const float l = tx[(size_t) i], r = ty[(size_t) i];
        const float x = (r - l) * 0.7071f * zoom, y = (l + r) * 0.7071f * zoom;
        const int px = (int) (half + x * half * 0.92f), py = (int) (half - y * half * 0.92f);
        if (px >= 0 && px < kRes && py >= 0 && py < kRes) { auto& v = acc[(size_t) (py * kRes + px)]; v = jmin (8.0f, v + 0.55f); any = true; }
    }
    if (! any && ! scopeLit) return;                              // nuage éteint et rien de nouveau : aucun redessin
    scopeLit = any;
    {
        // table de couleurs (256 niveaux) et écriture directe des pixels : bien moins coûteux que setPixelColour
        if (lut.empty())
        {
            lut.resize (256);
            for (int k = 0; k < 256; ++k)
            {
                const float a = (float) k / 255.0f;
                lut[(size_t) k] = col::accentHi.withAlpha (a).brighter (jmax (0.0f, a - 0.7f)).getPixelARGB();
            }
        }
        Image::BitmapData bd (img, Image::BitmapData::writeOnly);
        for (int y = 0; y < kRes; ++y)
        {
            auto* line = bd.getLinePointer (y);
            for (int x = 0; x < kRes; ++x)
            {
                const float v = acc[(size_t) (y * kRes + x)];
                const int k = v <= 0.0f ? 0 : jmin (255, (int) (std::sqrt (v) * 0.85f * 255.0f));
                *reinterpret_cast<PixelARGB*> (line + x * bd.pixelStride) = lut[(size_t) k];
            }
        }
    }
    shownCorr += (ed.proc.corr.load() - shownCorr) * 0.35f;
    ed.askRepaint (getBoundsInParent());
}

void Stereo::paint (Graphics& g)
{
    const float s = ed.sc();
    const auto r = getLocalBounds().toFloat();
    paintPanel (g, r, s);
    panelTitle (g, ed, "STEREO", Rectangle<float> (12 * s, 7 * s, 100 * s, 12 * s));

    // vectorscope
    const auto a = scopeArea();
    g.setColour (col::screen); g.fillRoundedRectangle (a, 5 * s);
    {
        const auto c = a.getCentre(); const float rad = a.getWidth() * 0.46f;
        g.setColour (col::grid);
        g.drawEllipse (Rectangle<float> (rad * 2, rad * 2).withCentre (c), 1.0f);
        g.drawEllipse (Rectangle<float> (rad, rad).withCentre (c), 1.0f);
        g.drawLine (c.x, a.getY() + 4 * s, c.x, a.getBottom() - 4 * s, 1.0f);
        g.drawLine (a.getX() + 4 * s, c.y, a.getRight() - 4 * s, c.y, 1.0f);
        const float d = rad * 0.7071f;
        g.drawLine (c.x - d, c.y - d, c.x + d, c.y + d, 1.0f);
        g.drawLine (c.x + d, c.y - d, c.x - d, c.y + d, 1.0f);
        g.setFont (ed.font (2, 6.8f * s));
        g.setColour (col::label);
        g.drawText ("M", Rectangle<float> (c.x + 2 * s, a.getY() + 2 * s, 12 * s, 9 * s), Justification::centredLeft, false);
        g.drawText ("L", Rectangle<float> (c.x - d - 10 * s, c.y - d - 9 * s, 10 * s, 9 * s), Justification::centred, false);
        g.drawText ("R", Rectangle<float> (c.x + d, c.y - d - 9 * s, 10 * s, 9 * s), Justification::centred, false);
        g.drawText ("+S", Rectangle<float> (a.getX() + 3 * s, c.y - 10 * s, 14 * s, 9 * s), Justification::centredLeft, false);
        g.drawText ("-S", Rectangle<float> (a.getRight() - 17 * s, c.y - 10 * s, 14 * s, 9 * s), Justification::centredRight, false);
    }
    g.setOpacity (1.0f);
    g.drawImage (img, a.reduced (1.0f), RectanglePlacement::stretchToFit);

    // corrélation
    const float x0 = 158 * s, W = r.getWidth() - x0 - 14 * s;
    const bool sig = ed.proc.hasSignal.load();
    const float cv = shownCorr;
    panelTitle (g, ed, "CORRELATION", Rectangle<float> (x0, 26 * s, 100 * s, 10 * s));
    {
        const Colour c = ! sig ? col::dim : cv < 0.0f ? col::hot : cv < 0.3f ? col::amber : col::accentHi;
        g.setFont (ed.font (3, 20.0f * s));
        g.setColour (c);
        g.drawText (sig ? signedStr (cv, 2) : String ("-.--"), Rectangle<float> (x0, 22 * s, W, 24 * s), Justification::centredRight, false);
        const auto bar = Rectangle<float> (x0, 52 * s, W, 8 * s);
        g.setColour (col::face); g.fillRoundedRectangle (bar, 3 * s);
        g.setColour (col::hot.withAlpha (0.18f)); g.fillRect (bar.withWidth (bar.getWidth() * 0.5f).reduced (1.0f));
        const float cx = bar.getCentreX();
        g.setColour (col::label); g.fillRect (Rectangle<float> (cx - 0.5f, bar.getY() - 2 * s, 1.0f, bar.getHeight() + 4 * s));
        if (sig)
        {
            const float x = cx + cv * bar.getWidth() * 0.5f;
            const auto fillR = cv >= 0 ? Rectangle<float> (cx, bar.getY() + 1, x - cx, bar.getHeight() - 2) : Rectangle<float> (x, bar.getY() + 1, cx - x, bar.getHeight() - 2);
            g.setColour (c.withAlpha (0.55f)); g.fillRect (fillR);
            g.setColour (c.withAlpha (0.35f * ed.glow())); g.fillRoundedRectangle (Rectangle<float> (7 * s, 14 * s).withCentre ({ x, bar.getCentreY() }), 2 * s);
            g.setColour (Colours::white); g.fillRoundedRectangle (Rectangle<float> (2.5f * s, 12 * s).withCentre ({ x, bar.getCentreY() }), 1 * s);
        }
        g.setFont (ed.font (0, 6.6f * s)); g.setColour (col::label);
        g.drawText ("-1", Rectangle<float> (x0, bar.getBottom() + 3 * s, 20 * s, 9 * s), Justification::centredLeft, false);
        g.drawText ("0", Rectangle<float> (cx - 10 * s, bar.getBottom() + 3 * s, 20 * s, 9 * s), Justification::centred, false);
        g.drawText ("+1", Rectangle<float> (bar.getRight() - 20 * s, bar.getBottom() + 3 * s, 20 * s, 9 * s), Justification::centredRight, false);
    }
    // équilibre, side / mid, compatibilité mono
    {
        const float bal = ed.proc.balanceDb.load(), sd = ed.proc.sideDb.load();
        auto row = [&] (const String& k, const String& v, float y, Colour c)
        {
            g.setFont (ed.font (2, 6.9f * s).withExtraKerningFactor (0.14f)); g.setColour (col::dim);
            g.drawText (k, Rectangle<float> (x0, y, 100 * s, 12 * s), Justification::centredLeft, false);
            g.setFont (ed.font (3, 11.0f * s)); g.setColour (c);
            g.drawText (v, Rectangle<float> (x0, y - 2 * s, W, 16 * s), Justification::centredRight, false);
        };
        const String bt = ! sig ? String ("-.-") : std::abs (bal) < 0.05f ? String ("C  0.0 dB") : (bal > 0 ? "L  " : "R  ") + String (std::abs (bal), 1) + " dB";
        g.setColour (Colour (0xff1a2028)); g.drawHorizontalLine ((int) (79 * s), x0, x0 + W);
        row ("BALANCE", bt, 86 * s, std::abs (bal) > 1.5f && sig ? col::amber : col::text);
        g.setColour (Colour (0xff1a2028)); g.drawHorizontalLine ((int) (105 * s), x0, x0 + W);
        row ("SIDE / MID", sig ? (sd <= -60.0f ? String ("MONO") : String (sd, 1) + " dB") : String ("-.-"), 112 * s, sig && sd > -3.0f ? col::amber : col::text);
        // état mono
        const auto st = Rectangle<float> (x0, 134 * s, W, 16 * s);
        String t = "NO SIGNAL"; Colour c = col::dim;
        if (sig) { if (cv < 0.0f) { t = "PHASE PROBLEM  /  MONO LOSS"; c = col::hot; } else if (cv < 0.3f) { t = "VERY WIDE  /  CHECK MONO"; c = col::amber; } else { t = "MONO COMPATIBLE"; c = col::accentHi; } }
        {
            Graphics::ScopedSaveState ss (g);
            g.setColour (c.withAlpha (0.12f)); g.fillRoundedRectangle (st, 4 * s);
        }
        g.setFont (ed.font (2, 7.0f * s).withExtraKerningFactor (0.12f)); g.setColour (c);
        g.drawText (t, st, Justification::centred, false);
    }
}

void Stereo::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { ed.showMainMenu(); return; }
}

//==============================================================================
//  Fenêtre
//==============================================================================
LoudmixEditor::LoudmixEditor (LoudmixProcessor& p)
    : AudioProcessorEditor (p), proc (p), history (*this), readouts (*this), levels (*this), spectrum (*this), stereo (*this)
{
    fonts.reg  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsRegular_ttf, BinaryData::PoppinsRegular_ttfSize);
    fonts.med  = Typeface::createSystemTypefaceFor (BinaryData::PoppinsMedium_ttf, BinaryData::PoppinsMedium_ttfSize);
    fonts.bold = Typeface::createSystemTypefaceFor (BinaryData::PoppinsBold_ttf, BinaryData::PoppinsBold_ttfSize);
    mono       = Typeface::createSystemTypefaceFor (BinaryData::IBMPlexMonoSemiBold_ttf, BinaryData::IBMPlexMonoSemiBold_ttfSize);
    menuLnf.f = fonts;
    logo = Drawable::createFromImageData (BinaryData::NineHandsLogoWhite_svg, BinaryData::NineHandsLogoWhite_svgSize);
    lraScratch.reserve ((size_t) loudmix::Meter::kMaxBlocks);

    setOpaque (true);
    for (auto* c : std::initializer_list<Component*> { &history, &readouts, &levels, &spectrum, &stereo }) addAndMakeVisible (c);

    setResizable (true, true);
    setResizeLimits (kW, kH, kMaxW, kMaxH);
    getConstrainer()->setFixedAspectRatio ((double) kW / kH);
    setScaleIndex (nhsize::openIndex ("LoudMix", proc.uiSizeIdx.load(), 3));   // taille de l'instance, sinon taille par défaut choisie

    for (auto* prm : proc.getParameters()) lastVals.push_back (prm->getValue());
    {   // la fenêtre était fermée : on jette ce qui s'est accumulé, l'historique repart de maintenant
        std::vector<LoudmixProcessor::HistPoint> h ((size_t) LoudmixProcessor::kHistFifo);
        while (proc.pullHistory (h.data(), (int) h.size()) > 0) {}
        std::vector<float> a ((size_t) LoudmixProcessor::kFifoSize), b ((size_t) LoudmixProcessor::kFifoSize);
        while (proc.specFifo.pull (a.data(), b.data(), (int) a.size()) > 0) {}
        while (proc.scopeFifo.pull (a.data(), b.data(), (int) a.size()) > 0) {}
    }
    lastResetCount = proc.resetCount.load();
    startTimerHz (30);
}

LoudmixEditor::~LoudmixEditor() { PopupMenu::dismissAllActiveMenus(); stopTimer(); hostLock.detach(); }

Font LoudmixEditor::font (int w, float h) const
{
    if (w == 3) return fnt (mono, h);
    return fnt (w == 0 ? fonts.reg : w == 1 ? fonts.med : fonts.bold, h);
}

int LoudmixEditor::scaleWidth (int idx)
{
    static const int ws[3] = { kW, 1200, 1600 };
    return ws[jlimit (0, 2, idx)];
}

void LoudmixEditor::setScaleIndex (int idx)
{
    const int w = scaleWidth (idx);
    setSize (w, w * kH / kW);
}

void LoudmixEditor::resized()
{
    const float s = sc();
    auto R = [s] (float x, float y, float w, float h) { return Rectangle<float> (x * s, y * s, w * s, h * s).toNearestInt(); };
    history.setBounds (R (10, 47, 750, 310));
    readouts.setBounds (R (768, 47, 182, 310));
    levels.setBounds (R (10, 365, 165, 165));
    spectrum.setBounds (R (183, 365, 402, 165));
    stereo.setBounds (R (593, 365, 357, 165));
    hostLock.setMinimumSize (kW, kH);
}

// ------------------------------------------------------------------ zones de la façade
Rectangle<float> LoudmixEditor::pill() const     { const float s = sc(); return Rectangle<float> (236 * s, 24 * s).withCentre ({ 480 * s, 23 * s }); }
Rectangle<float> LoudmixEditor::pillPrev() const { const auto p = pill(); return p.withWidth (p.getHeight() * 0.9f); }
Rectangle<float> LoudmixEditor::pillNext() const { const auto p = pill(); return p.withTrimmedLeft (p.getWidth() - p.getHeight() * 0.9f); }
Rectangle<float> LoudmixEditor::resetRect() const { const float s = sc(); return Rectangle<float> (24 * s, 24 * s).withCentre ({ 930 * s, 23 * s }); }

void LoudmixEditor::paint (Graphics& g)
{
    lastPaint = nowS(); pendingSince = 0;
    const float s = sc();
    g.fillAll (col::bg);
    paintFacade (g, getLocalBounds().toFloat());

    // en-tête : logo NINE HANDS | DSP + nom
    if (auto* lg = logo.get())
        lg->drawWithin (g, Rectangle<float> (18 * s, 17 * s, 132 * s, 12 * s), RectanglePlacement::xLeft | RectanglePlacement::yMid, 0.92f);
    g.setColour (col::text.withAlpha (0.18f));
    g.fillRect (Rectangle<float> (162 * s, 14 * s, 1.0f, 18 * s));
    g.setColour (col::text);
    g.setFont (font (2, 18 * s));
    const float nw = GlyphArrangement::getStringWidth (g.getCurrentFont(), "LoudMix");
    g.drawText ("LoudMix", Rectangle<float> (174 * s, 12 * s, nw + 4, 22 * s), Justification::centredLeft, false);
    g.setColour (col::dim);
    g.setFont (font (1, 8.0f * s).withExtraKerningFactor (0.2f));
    g.drawText ("LUFS METER", Rectangle<float> (174 * s + nw + 14 * s, 15 * s, 150 * s, 18 * s), Justification::centredLeft, false);

    // pastille cible / ligne d'état
    {
        const auto p = pill();
        g.setColour (Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (p.translated (0, 1.0f), p.getHeight() * 0.5f);
        g.setColour (col::pillBorder.darker (0.3f));
        g.fillRoundedRectangle (p.expanded (1.0f), p.getHeight() * 0.5f + 1.0f);
        g.setColour (col::face);
        g.fillRoundedRectangle (p, p.getHeight() * 0.5f);
        g.setColour (col::pillBorder);
        g.drawRoundedRectangle (p.reduced (0.5f), p.getHeight() * 0.5f, 1.0f);
        for (int side = 0; side < 2; ++side)
        {
            const auto rr = side == 0 ? pillPrev() : pillNext();
            const bool hl = hoverZone == (side == 0 ? 1 : 2);
            Path t;
            const float cx = rr.getCentreX() + (side == 0 ? 2.0f : -2.0f) * s, cy = rr.getCentreY(), h = 5.5f * 0.548f * s * 1.75f;
            if (side == 0) t.addTriangle (cx + h * 0.6f, cy - h, cx + h * 0.6f, cy + h, cx - h * 0.8f, cy);
            else           t.addTriangle (cx - h * 0.6f, cy - h, cx - h * 0.6f, cy + h, cx + h * 0.8f, cy);
            g.setColour (hl ? Colours::white : col::text.withAlpha (0.6f));
            g.fillPath (t);
        }
        if (statusAlpha > 0.0f)                                // la ligne d'état remplace le nom entre les flèches, toujours affichées
        {
            g.setFont (font (1, 12.0f * s));
            g.setColour (col::accentHi);
            nhstatus::draw (g, status, p.reduced (p.getHeight() * 0.95f, 0), Justification::centred);   // chiffres à chasse fixe
        }
        else
        {
            const auto& tg = proc.currentTarget();
            const String nm = tg.shortName, lu = "  " + String ((int) tg.lufs) + (String (tg.shortName).startsWith ("ATSC") ? " LKFS" : " LUFS");
            const auto f1 = font (1, 12.0f * s), f2 = font (0, 12.0f * s);
            const float w1 = GlyphArrangement::getStringWidth (f1, nm), w2 = GlyphArrangement::getStringWidth (f2, lu);
            const float x = p.getCentreX() - (w1 + w2) * 0.5f;
            g.setFont (f1); g.setColour (col::text);
            g.drawText (nm, Rectangle<float> (x, p.getY(), w1 + 2, p.getHeight()), Justification::centredLeft, false);
            g.setFont (f2); g.setColour (col::accentHi);
            g.drawText (lu, Rectangle<float> (x + w1, p.getY(), w2 + 2, p.getHeight()), Justification::centredLeft, false);
        }
    }

    // norme + état de la mesure
    {
        // un réglage hors norme (true peak haute précision) sort du mode EBU : il est signalé (EBU Tech 3341)
        const String dot = String::charToString (0xB7);
        const String l = (proc.tpMode.load() == 0 ? "TRUE PEAK 8X  " + dot + "  NOT EBU MODE  " : "EBU MODE  " + dot + "  BS.1770-5  ") + dot + "  ";
        const bool frozen = proc.prm.freeze->load() > 0.5f, run = proc.running.load();
        const String t = frozen ? "FROZEN" : run ? "MEASURING" : "PAUSED";
        const auto f = font (1, 7.6f * s).withExtraKerningFactor (0.2f);
        const float wT = GlyphArrangement::getStringWidth (f, t), wL = GlyphArrangement::getStringWidth (f, l);
        const float xr = 900 * s;
        g.setFont (f);
        g.setColour (col::dim);
        g.drawText (l, Rectangle<float> (xr - wT - wL - 2, 15 * s, wL + 2, 16 * s), Justification::centredRight, false);
        g.setColour (frozen || ! run ? col::amber : col::accent);
        g.drawText (t, Rectangle<float> (xr - wT - 1, 15 * s, wT + 2, 16 * s), Justification::centredLeft, false);
    }

    // bouton de remise à zéro
    {
        const auto r = resetRect();
        const float gl = 0.35f + 0.65f * resetFlash;
        ColourGradient halo (col::accent.withAlpha (0.35f * glow() * gl), r.getCentreX(), r.getCentreY(), col::accent.withAlpha (0.0f), r.getCentreX() + r.getWidth(), r.getCentreY(), true);
        g.setGradientFill (halo);
        g.fillEllipse (r.expanded (r.getWidth() * 0.5f));
        g.setColour (Colour (0xff161b22)); g.fillEllipse (r);
        drawResetIcon (g, r.reduced (7.0f * s), col::accent.interpolatedWith (Colours::white, resetFlash * 0.6f), 1.5f * s);
    }
}

void LoudmixEditor::mouseMove (const MouseEvent& e)
{
    const int z = pillPrev().contains (e.position) ? 1 : pillNext().contains (e.position) ? 2 : 0;
    if (z != hoverZone) { hoverZone = z; repaint (pill().expanded (4).toNearestInt()); }
}

bool LoudmixEditor::toggleParam (const char* id)
{
    auto* p = proc.apvts.getParameter (id);
    const bool on = p->getValue() < 0.5f;
    p->beginChangeGesture(); p->setValueNotifyingHost (on ? 1.0f : 0.0f); p->endChangeGesture();
    return on;
}

void LoudmixEditor::resetAll()
{
    proc.resetMeters = true;
    spectrum.clearHold();
    resetFlash = 1.0f;
    showStatus ("METERS RESET");
}

void LoudmixEditor::mouseDown (const MouseEvent& e)
{
    const auto p = e.position;
    if (e.mods.isPopupMenu())
    {
        if (pill().contains (p)) { showParamMidiMenu ("target", "Loudness Target"); return; }
        if (resetRect().contains (p)) { showParamMidiMenu ("reset", "Reset"); return; }
        showMainMenu();
        return;
    }
    if (pill().contains (p))
    {
        statusTime = -10.0;                                    // la ligne d'état ne bloque pas les clics
        const int n = (int) LoudmixProcessor::targets().size();
        const int cur = (int) proc.prm.target->load();
        if (pillPrev().contains (p)) proc.setParam ("target", (float) ((cur - 1 + n) % n));
        else if (pillNext().contains (p)) proc.setParam ("target", (float) ((cur + 1) % n));
        else showTargetMenu();
        repaint();
        return;
    }
    if (resetRect().contains (p)) { resetAll(); return; }
}

void LoudmixEditor::showStatus (const String& s) { status = s; statusTime = nowS(); }

// ------------------------------------------------------------------ menus (toujours ouverts là où on clique)
void LoudmixEditor::showParamMidiMenu (const char* id, const String& title)
{
    const int pi = proc.paramIndexOf (id);
    if (pi < 0) return;
    const int cc = proc.ccForParam (pi);
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    LoudmixMenu::addHeader (m, fonts, LoudmixMenu::icoMidi, col::accent, title, cc >= 0 ? "MIDI CC " + String (cc) : String ("No MIDI CC"));
    m.addItem (1, "MIDI Learn", true, proc.learnParam.load() == pi);
    if (cc >= 0) m.addItem (2, "Clear MIDI");
    if (proc.learnParam.load() >= 0) m.addItem (3, "Cancel MIDI Learn");
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [this, pi, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r == 1) proc.learnParam = pi;
        else if (r == 2) proc.clearMidiFor (pi);
        else if (r == 3) proc.learnParam = -1;
    });
}

void LoudmixEditor::showTargetMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    LoudmixMenu::addHeader (m, fonts, LoudmixMenu::icoAnalyzer, col::accent, "Loudness Target", "Integrated " + (integrated > -199 ? String (integrated, 1) + " LUFS" : String ("Not Measured Yet")));
    const auto& t = LoudmixProcessor::targets();
    for (int i = 0; i < (int) t.size(); ++i) m.addItem (100 + i, t[(size_t) i].name, true, (int) proc.prm.target->load() == i);
    m.showMenuAsync (NineHandsWindow::centredOn (m, menuLnf, localAreaToGlobal (pill().toNearestInt())), [this, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r >= 100) proc.setParam ("target", (float) (r - 100));
        repaint(); history.repaint(); readouts.repaint();
    });
}

// texte des mesures (copié dans le presse-papiers)
String LoudmixEditor::measurementsText() const
{
    const auto& tg = proc.currentTarget();
    const double tpL = loudmix::gainToDb (proc.tpMax[0].load()), tpR = loudmix::gainToDb (proc.tpMax[1].load());
    const bool tpValid = proc.tpMax[0].load() > 1.0e-6f || proc.tpMax[1].load() > 1.0e-6f;
    auto lu = [] (double v) { return v <= -199.0 ? String ("-") : String (v, 1); };
    String t;
    t << "LoudMix - Nine Hands DSP" << newLine
      << "Duration: " << durStr (proc.measuredSec.load()) << newLine
      << "Target: " << tg.name << " (True Peak " << String (tg.tp, 1) << " dBTP)" << newLine
      << "Integrated: " << lu (integrated) << " LUFS" << (integrated > -199.0 ? "  (" + signedStr (integrated - tg.lufs) + " LU)" : String()) << newLine
      << "Loudness Range (LRA): " << (integrated > -199.0 ? String (lra, 1) : String ("-")) << " LU" << newLine
      << "True Peak: " << (tpValid ? String (jmax (tpL, tpR), 1) : String ("-")) << " dBTP  (L " << (tpValid ? String (tpL, 1) : String ("-"))
      << ", R " << (tpValid ? String (tpR, 1) : String ("-")) << ")" << (proc.tpMode.load() == 0 ? "  [High Precision 8x]" : "  [ITU-R BS.1770 4x]") << newLine
      << "PLR: " << (integrated > -199.0 && tpValid ? String (jmax (tpL, tpR) - integrated, 1) : String ("-")) << " dB" << newLine
      << "Max Short-Term: " << lu (proc.maxS.load()) << " LUFS" << newLine
      << "Max Momentary: " << lu (proc.maxM.load()) << " LUFS" << newLine;
    return t;
}

void LoudmixEditor::showMainMenu()
{
    PopupMenu m; m.setLookAndFeel (&menuLnf);
    LoudmixMenu::addHeader (m, fonts, LoudmixMenu::icoAnalyzer, col::accent, "LoudMix", "Loudness Meter");
    PopupMenu tgt, scale, hist, spec, midi, size, gl, units;
    const auto& t = LoudmixProcessor::targets();
    for (int i = 0; i < (int) t.size(); ++i) tgt.addItem (100 + i, t[(size_t) i].name, true, (int) proc.prm.target->load() == i);
    // échelles : indices enregistrés dans les projets (0 large, 1 EBU +9, 2 absolue, 3 EBU +18)
    const int order[4] = { 1, 3, 0, 2 };
    static const char* sn[4] = { "Wide (Target +9 / -27 LU)", "EBU +9 (Target +9 / -18 LU)", "0 To -60 LUFS", "EBU +18 (Target +18 / -36 LU)" };
    for (int k = 0; k < 4; ++k) scale.addItem (120 + order[k], sn[order[k]], true, proc.scaleIdx.load() == order[k]);
    static const char* hn[4] = { "10 Seconds", "30 Seconds", "1 Minute", "5 Minutes" };
    for (int i = 0; i < 4; ++i) hist.addItem (130 + i, hn[i], true, proc.historyIdx.load() == i);
    units.addItem (126, "LUFS (Absolute)", true, ! proc.unitsLU.load());
    units.addItem (127, "LU (Relative To Target)", true, proc.unitsLU.load());
    spec.addItem (140, "Mid + Side", true, proc.specMode.load() == 0);
    spec.addItem (141, "Mid Only", true, proc.specMode.load() == 1);
    spec.addSeparator();
    spec.addItem (142, "Peak Hold", true, proc.specHold.load());
    PopupMenu tpm;
    tpm.addItem (145, "ITU-R BS.1770 (4x, EBU Mode)", true, proc.tpMode.load() == 1);
    tpm.addItem (144, "High Precision (8x, < 0.001 dB)", true, proc.tpMode.load() == 0);
    midi.addItem (160, "Right-Click A Button To Learn", false, false);
    for (auto id : { "freeze", "reset", "pause", "autoReset" })
    {
        const int pi = proc.paramIndexOf (id);
        const int cc = proc.ccForParam (pi);
        midi.addItem (190 + pi, "MIDI Learn: " + proc.getParameters()[pi]->getName (40) + (cc >= 0 ? "  (CC " + String (cc) + ")" : String()), true, proc.learnParam.load() == pi);
    }
    if (proc.learnParam.load() >= 0) midi.addItem (161, "Cancel MIDI Learn");
    midi.addItem (162, "Clear All MIDI");
    static const char* sz[3] = { "60 %", "75 %", "100 %" };
    const int defSz = nhsize::defaultIndex ("LoudMix", 3);
    const int cur = nhsize::openIndex ("LoudMix", proc.uiSizeIdx.load(), 3);
    PopupMenu defSizes;
    for (int i = 0; i < 3; ++i)
    {
        size.addItem (170 + i, String (sz[i]) + (i == defSz ? "  (Default)" : ""), true, cur == i);
        defSizes.addItem (nhsize::idDefault + i, sz[i], true, i == defSz);
    }
    size.addSeparator();
    size.addSubMenu ("Default Size", defSizes);     // taille des nouvelles fenêtres, commune à toutes les instances
    for (int i = 0; i < 4; ++i) gl.addItem (180 + i, String ((i + 1) * 25) + " %", true, proc.glowIdx.load() == i);
    m.addSubMenu ("Loudness Target", tgt);
    m.addSeparator();
    m.addItem (150, "Reset Meters");
    m.addItem (151, "Freeze Display", true, proc.prm.freeze->load() > 0.5f);
    m.addItem (152, "Pause When Transport Stopped", true, proc.prm.pause->load() > 0.5f);
    m.addItem (153, "Reset On Playback Start", true, proc.prm.autoReset->load() > 0.5f);
    m.addItem (154, "Platform Normalization", true, proc.platformsView.load());
    m.addItem (155, "Copy Measurements");
    m.addSeparator();
    m.addSubMenu ("Units", units);
    m.addSubMenu ("True Peak", tpm);
    m.addSubMenu ("Display Range", scale);
    m.addSubMenu ("History Length", hist);
    m.addSubMenu ("Analyzer", spec);
    m.addSeparator();
    m.addSubMenu ("MIDI", midi);
    m.addSubMenu ("Plugin Size", size);
    m.addSubMenu ("Glow Intensity", gl);
    m.showMenuAsync (PopupMenu::Options().withMousePosition(), [this, alive = Component::SafePointer<Component> (this)] (int r)
    {
        if (alive == nullptr) return;
        if (r >= 100 && r < 120) proc.setParam ("target", (float) (r - 100));
        else if (r >= 120 && r < 124) proc.scaleIdx = r - 120;
        else if (r == 126 || r == 127) { proc.unitsLU = r == 127; showStatus (r == 127 ? "UNITS  LU (RELATIVE TO TARGET)" : "UNITS  LUFS"); }
        else if (r >= 130 && r < 134) proc.historyIdx = r - 130;
        else if (r == 140 || r == 141) proc.specMode = r - 140;
        else if (r == 142) { proc.specHold = ! proc.specHold.load(); spectrum.clearHold(); }
        else if (r == 144 || r == 145) { proc.tpMode = r - 144; showStatus (r == 144 ? "TRUE PEAK  HIGH PRECISION 8X" : "TRUE PEAK  ITU-R BS.1770 4X"); }
        else if (r == 150) resetAll();
        else if (r == 151) toggleParam ("freeze");
        else if (r == 152) toggleParam ("pause");
        else if (r == 153) toggleParam ("autoReset");
        else if (r == 154) proc.platformsView = ! proc.platformsView.load();
        else if (r == 155) { SystemClipboard::copyTextToClipboard (measurementsText()); showStatus ("MEASUREMENTS COPIED"); }
        else if (r == 161) proc.learnParam = -1;
        else if (r == 162) for (auto& x : proc.ccMap) x = -1;
        else if (r >= 170 && r < 173) { proc.uiSizeIdx = r - 170; setScaleIndex (r - 170); }
        else if (r >= nhsize::idDefault && r < nhsize::idDefault + 3) { nhsize::setDefaultIndex ("LoudMix", r - nhsize::idDefault); proc.uiSizeIdx = -1; setScaleIndex (r - nhsize::idDefault); }
        else if (r >= 180 && r < 184) proc.glowIdx = r - 180;
        else if (r >= 190 && r < 190 + LoudmixProcessor::kMaxParams) proc.learnParam = r - 190;
        repaint(); history.repaint(); readouts.repaint(); spectrum.repaint(); stereo.repaint(); levels.repaint();
    });
}

// ------------------------------------------------------------------ anti-gel v2
void LoudmixEditor::useSoftwareRenderer()
{
    auto* peer = getPeer();
    if ((void*) peer != lastPeer) { lastPeer = (void*) peer; repaint(); }
    lastRendererCheck = nowS();
   #if JUCE_WINDOWS
    if (peer != nullptr)
    {
        int sw = peer->getAvailableRenderingEngines().indexOf ("Software Renderer");
        if (sw < 0) sw = 0;
        if (peer->getCurrentRenderingEngine() != sw) peer->setCurrentRenderingEngine (sw);
    }
   #endif
}

void LoudmixEditor::trackHostWindow()
{
    if (auto* peer = getPeer())
    {
        void* handle = peer->getNativeHandle();
        if (handle != nullptr && ! hostLock.isAttachedTo (handle))
        {
            Component::SafePointer<Component> top (&peer->getComponent());
            hostLock.attach (handle, [top] { return top != nullptr ? top->getWidth() : 0; });
            hostLock.setMinimumSize (kW, kH);
            hostLock.setMaximumSize (kMaxW, kMaxH);
            hostLock.enforceNow();
        }
        if (getWidth() < kW - 2) hostLock.enforceNow();
    }
    else hostLock.detach();
}

void LoudmixEditor::parentHierarchyChanged() { useSoftwareRenderer(); trackHostWindow(); }
void LoudmixEditor::visibilityChanged()      { useSoftwareRenderer(); if (isShowing()) repaint(); }

void LoudmixEditor::askRepaint (Rectangle<int> r)
{
    if (pendingSince <= 0.0) pendingSince = nowS();
    repaint (r);
}

// ------------------------------------------------------------------ sonie intégrée et LRA, sur tous les blocs mesurés
void LoudmixEditor::computeStats()
{
    const int nM = proc.meter.nM.load (std::memory_order_acquire);
    const int nS = proc.meter.nS.load (std::memory_order_acquire);
    integrated = loudmix::Stats::integrated (proc.meter.blocksM.data(), nM);
    lra = loudmix::Stats::range (proc.meter.blocksS.data(), nS, lraScratch);
}

// ------------------------------------------------------------------ 30 Hz
void LoudmixEditor::timerCallback()
{
    const double t = nowS();
    if ((void*) getPeer() != lastPeer || t - lastRendererCheck > 1.0) { useSoftwareRenderer(); trackHostWindow(); }
    sizeKeeper.tick (*this, getWidth(), [this] { return scaleWidth (nhsize::openIndex ("LoudMix", proc.uiSizeIdx.load(), 3)); }, [this] (int) { setScaleIndex (nhsize::openIndex ("LoudMix", proc.uiSizeIdx.load(), 3)); });
    if (pendingSince > 0.0 && t - pendingSince > 1.5 && isShowing())                 // chien de garde
    {
        lastPeer = nullptr; useSoftwareRenderer(); repaint(); pendingSince = 0.0;
    }

    // remise à zéro (bouton, MIDI, automation, départ de la lecture)
    const int rc = proc.resetCount.load();
    if (rc != lastResetCount) { lastResetCount = rc; history.clear(); spectrum.clearHold(); integrated = -200.0; lra = 0.0; }

    if (++statsTick >= 6) { statsTick = 0; computeStats(); }
    {
        // valeurs affichées (au dixième près) : le panneau n'est redessiné que si l'une d'elles change
        auto q = [] (double v) { return (int64) std::llround (v * 10.0); };
        const double tp = jmax (proc.tpMax[0].load(), proc.tpMax[1].load());
        const int64 sig = q (proc.shortTerm.load()) * 31 + q (proc.momentary.load()) * 131 + q (integrated) * 1031 + q (lra) * 10007
                        + q (loudmix::gainToDb (proc.tpMax[0].load())) * 100003 + q (loudmix::gainToDb (proc.tpMax[1].load())) * 1000003
                        + q (proc.maxS.load()) * 7 + q (proc.maxM.load()) * 17 + q (psr) * 3 + (proc.measuredSec.load() >= 60.0f ? 1 : 0)
                        + (int64) proc.unitsLU.load() * 99991 + (int64) proc.prm.target->load() * 9973 + (tp > 0 ? 1 : 0);
        if (sig != lastReadoutsSig) { lastReadoutsSig = sig; askRepaint (readouts.getBoundsInParent()); }
    }

    // changements de réglages (souris, automation, MIDI) -> ligne d'état
    auto& params = proc.getParameters();
    bool facade = false;
    for (int i = 0; i < params.size() && i < (int) lastVals.size(); ++i)
    {
        const float v = params[i]->getValue();
        if (std::abs (v - lastVals[(size_t) i]) > 1.0e-5f)
        {
            lastVals[(size_t) i] = v;
            auto* rp = dynamic_cast<RangedAudioParameter*> (params[i]);
            if (rp == nullptr) continue;
            const String id = rp->paramID;
            if (id == "reset") { if (v > 0.5f) { resetFlash = 1.0f; showStatus ("METERS RESET"); } continue; }
            if (id == "target") { statusTime = -10.0; facade = true; continue; }     // la pastille montre déjà la nouvelle cible
            String txt = rp->getName (40).toUpperCase() + "  ";
            txt << (v > 0.5f ? "ON" : "OFF");
            showStatus (txt);
            facade = true;
        }
    }
    if (proc.glowIdx.load() != lastGlow) { lastGlow = proc.glowIdx.load(); facade = true; }
    if (proc.running.load() != lastRunning) { lastRunning = proc.running.load(); facade = true; }
    if (facade) askRepaint (getLocalBounds());

    // MIDI Learn
    const int lp = proc.learnParam.load();
    if (lp >= 0) showStatus ("MIDI LEARN  " + proc.getParameters()[lp]->getName (40));
    const int ll = proc.lastLearnedCc.exchange (-1);
    if (ll >= 0)
    {
        const int pi = proc.ccMap[ll].load();
        if (pi >= 0) showStatus ("CC " + String (ll) + "  " + proc.getParameters()[pi]->getName (40));
    }

    // fondus : ligne d'état et bouton de remise à zéro
    const float na = t - statusTime < 2.5 && status.isNotEmpty() ? 1.0f : 0.0f;       // ligne d'état sans fondu ; ensuite le nom revient, jamais d'écran vide
    if (std::abs (na - statusAlpha) > 0.001f || (na > 0.0f && status != lastStatusDrawn)) { statusAlpha = na; lastStatusDrawn = status; askRepaint (pill().expanded (4).toNearestInt()); }
    if (resetFlash > 0.0f) { resetFlash = jmax (0.0f, resetFlash - 0.08f); askRepaint (resetRect().expanded (resetRect().getWidth()).toNearestInt()); }

    history.tick (integrated);
    levels.tick();
    spectrum.tick();
    stereo.tick();
}
