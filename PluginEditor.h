#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "LoudmixMenu.h"
#include "WindowMinSize.h"
#include "NineHandsDefaultSize.h"

class LoudmixEditor;

namespace LoudmixUi
{
    using namespace juce;
    constexpr int kW = 960, kH = 540;            // taille par défaut, annoncée « 60 % »
    constexpr int kMaxW = 2400, kMaxH = 1350;    // 150 % (100 % = 1600 x 900)

    // thème Graphite (famille QMix / LMix), accent vert
    namespace col
    {
        const Colour bg (0xff0c0f13), panelTop (0xff12161c), panelBottom (0xff0d1014), panelBorder (0xff1f2630), screen (0xff06080b),
                     screenBorder (0xff1f2630), grid (0xff141a21), label (0xff5d6675), text (0xffe9eef4), dim (0xff8d96a4),
                     accent (0xff34d399), accentHi (0xff6ee7b7), accentDeep (0xff0d241b), face (0xff050608), pillBorder (0xff2a313b),
                     segBg (0xff0a0d10), segBorder (0xff2a313b), hot (0xffff5a5f), amber (0xffe8c45a), side (0xffd9b46a);
    }

    //------------------------------------------------------------------ écran : historique de la sonie
    class History : public Component
    {
    public:
        explicit History (LoudmixEditor& e);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void tick (double integratedNow);          // 30 Hz
        void clear();
        static constexpr int kRing = LoudmixProcessor::kHistRate * 300 + 8;
        Rectangle<float> chip (int i) const;
    private:
        void paintPlatforms (Graphics& g, Rectangle<float> area);
        struct Pt { float m, s, tp, i; uint8_t run; };
        LoudmixEditor& ed;
        std::vector<Pt> ring = std::vector<Pt> ((size_t) kRing, Pt { -200.0f, -200.0f, -200.0f, -200.0f, 1 });
        std::vector<LoudmixProcessor::HistPoint> tmp = std::vector<LoudmixProcessor::HistPoint> ((size_t) LoudmixProcessor::kHistFifo);
        int ringPos = 0;
        Rectangle<float> plot() const;
        void range (float& hi, float& lo, float& step) const;
        float yOf (float lufs) const;
    };

    //------------------------------------------------------------------ valeurs : intégrée, court terme, momentanée, LRA, true peak, PLR
    class Readouts : public Component
    {
    public:
        explicit Readouts (LoudmixEditor& e);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
    private:
        LoudmixEditor& ed;
    };

    //------------------------------------------------------------------ barres : true peak L / R, momentané, court terme
    class Levels : public Component
    {
    public:
        explicit Levels (LoudmixEditor& e);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void tick();
    private:
        LoudmixEditor& ed;
        float lv[2] { -100.0f, -100.0f }, hold[2] { -100.0f, -100.0f }; double holdT[2] {}, lastData[2] {};
        float lastM = -300.0f, lastS = -300.0f;
    };

    //------------------------------------------------------------------ analyseur de spectre (mid + side)
    class Spectrum : public Component
    {
    public:
        explicit Spectrum (LoudmixEditor& e);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void tick();
        Rectangle<float> chip (int i) const;
        void clearHold() { std::fill (hold.begin(), hold.end(), -150.0f); }
    private:
        LoudmixEditor& ed;
        static constexpr int kOrder = 13, kSize = 1 << kOrder, kPts = 220;
        dsp::FFT fft { kOrder };
        dsp::WindowingFunction<float> window { (size_t) kSize, dsp::WindowingFunction<float>::blackmanHarris };
        std::vector<float> ringM = std::vector<float> ((size_t) kSize, 0.0f), ringS = std::vector<float> ((size_t) kSize, 0.0f);
        std::vector<float> fftBuf = std::vector<float> ((size_t) kSize * 2, 0.0f), tx = std::vector<float> (8192), ty = std::vector<float> (8192);
        std::vector<float> specM = std::vector<float> ((size_t) kPts, -150.0f), specS = std::vector<float> ((size_t) kPts, -150.0f),
                           hold = std::vector<float> ((size_t) kPts, -150.0f), freqs = std::vector<float> ((size_t) kPts, 0.0f);
        int pos = 0;
        void analyse (const std::vector<float>& ring, std::vector<float>& spec);
        Rectangle<float> plot() const;
    };

    //------------------------------------------------------------------ stéréo : vectorscope, corrélation, équilibre
    class Stereo : public Component
    {
    public:
        explicit Stereo (LoudmixEditor& e);
        void paint (Graphics&) override;
        void mouseDown (const MouseEvent&) override;
        void tick();
        Rectangle<float> scopeArea() const;
    private:
        LoudmixEditor& ed;
        static constexpr int kRes = 320;
        std::vector<float> acc = std::vector<float> ((size_t) kRes * kRes, 0.0f);
        std::vector<float> tx = std::vector<float> (LoudmixProcessor::kFifoSize), ty = std::vector<float> (LoudmixProcessor::kFifoSize);
        Image img { Image::ARGB, kRes, kRes, true };
        float zoom = 3.0f, shownCorr = 0.0f;
        bool scopeLit = true;
        std::vector<PixelARGB> lut;
    };
}

//==============================================================================
class LoudmixEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LoudmixEditor (LoudmixProcessor&);
    ~LoudmixEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;

    LoudmixProcessor& proc;
    LoudmixMenu::Fonts fonts;
    LoudmixMenu::MenuLnf menuLnf;
    juce::Typeface::Ptr mono;
    juce::Font font (int weight, float h) const;   // 0 regular, 1 medium, 2 bold, 3 chiffres
    float sc() const { return (float) getWidth() / (float) LoudmixUi::kW; }
    float glow() const { return 0.25f * (float) (juce::jlimit (0, 3, proc.glowIdx.load()) + 1); }

    void showStatus (const juce::String& s);
    void showMainMenu();
    void showParamMidiMenu (const char* paramId, const juce::String& title);
    void showTargetMenu();
    void askRepaint (juce::Rectangle<int> r);
    bool toggleParam (const char* id);
    void resetAll();

    // mesures calculées sur tous les blocs (fil de l'interface)
    double integrated = -200.0, lra = 0.0, psr = -200.0;

    // unités : LUFS (absolu) ou LU (par rapport à la cible)
    bool relative() const { return proc.unitsLU.load(); }
    juce::String loudStr (double lufs) const
    {
        if (lufs <= -199.0) return "-.-";
        if (! relative()) return juce::String (lufs, 1);
        const double d = lufs - proc.currentTarget().lufs;
        return (d > 0.0 ? "+" : "") + juce::String (d, 1);
    }
    juce::String measurementsText() const;

    LoudmixUi::History history;
    LoudmixUi::Readouts readouts;
    LoudmixUi::Levels levels;
    LoudmixUi::Spectrum spectrum;
    LoudmixUi::Stereo stereo;

private:
    friend int main (int, char**);                       // outil de captures (tools/render)
    void timerCallback() override;
    void setScaleIndex (int idx);
    static int scaleWidth (int idx);               // largeur de la fenetre a chaque taille du menu
    void useSoftwareRenderer();
    void trackHostWindow();
    void computeStats();

    std::unique_ptr<juce::Drawable> logo;
    wiga::WindowMinSize hostLock;
    nhsize::SizeKeeper sizeKeeper;
    void* lastPeer = nullptr;
    double lastRendererCheck = 0, lastPaint = 0, pendingSince = 0;
    std::vector<float> lraScratch;
    int statsTick = 0, lastResetCount = -1;
    juce::int64 lastReadoutsSig = -1;

    // barre de cible / ligne d'état (même pastille)
    juce::String status;
    juce::String lastStatusDrawn;      // texte affiché au dernier dessin (redessin quand il change)
    double statusTime = -10.0;
    float statusAlpha = 0.0f;
    juce::Rectangle<float> pill() const, pillPrev() const, pillNext() const, resetRect() const;
    int hoverZone = 0;
    std::vector<float> lastVals;
    float resetFlash = 0.0f;
    int lastGlow = -1;
    bool lastRunning = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LoudmixEditor)
};
