#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "ui/Venom.h"
#include "ui/I18n.h"
#include "ui/Appearance.h"
#include <eco_skin/eco_skin.h>

// Interface h.i.t.r 2.0 : charte VENOM de ravenn (noir, un accent par look, minuscules, potards VENOM),
// couleurs hybrides (le look structure l'interface ; les couleurs des substances restent sur les
// substances, les couches, le TRIP VIEW et les indicateurs), onglets + ligne d'aide en bas,
// panneau apparence (12 looks, looks perso, taille, langue). Taille de reference 1320 x 880.
namespace hui
{
// les 7 couleurs du hub (ids inchanges depuis 1.x) : ce sont les couleurs VENOM elles-memes
using venom::bg; using venom::panel; using venom::edge; using venom::track; using venom::text; using venom::dim; using venom::danger;
#define HITR_COLOURS(X) \
    X (bg,     "Fond",               "Fond") \
    X (panel,  "Panneaux",           "Fond") \
    X (edge,   "Bords",              "Fond") \
    X (track,  "Pistes des potards", "Fond") \
    X (text,   "Texte",              "Texte") \
    X (dim,    "Texte secondaire",   "Texte") \
    X (danger, "Alerte (overdose)",  "Accents")
inline juce::Font font (float h, bool bold = false, float kerning = 0.f) { return venom::font (h, bold, kerning); }
juce::String u (const char* s);
void glowBlob (juce::Graphics& g, juce::Colour col, float x, float y, float rad);
}

//==============================================================================
// Tuile d'une substance : clic = principale, clic droit / Maj+clic = couche de mélange
class ModeTile : public juce::Button
{
public:
    ModeTile (int index);
    void paintButton (juce::Graphics&, bool hover, bool down) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (bool layer)> onPick;
    int index;
    int role = 0;   // 0 rien, 1 principale, 2 couche 2, 3 couche 3
private:
    bool layerGesture = false;   // clic droit / Maj+clic en cours : le relâchement ne doit rien déclencher
};

// Couche de mélange : nom, dosage, retirer
class LayerChip : public juce::Component
{
public:
    LayerChip (HitrProcessor& p, int layerNumber);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh (bool force = false);
    void applyLanguage();
private:
    HitrProcessor& proc;
    int num;
    juce::Slider blend;
    juce::TextButton removeBtn { juce::String::fromUTF8 (u8"✕") };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    int shown = -2;
};

//==============================================================================
// TRIP VIEW : gardé intégralement depuis 1.2 (visuels, parallaxe, zoom audio, overdose, sobriété)
class TripView : public juce::Component, private juce::Timer
{
public:
    explicit TripView (HitrProcessor& p) : proc (p) { startTimerHz (40); setOpaque (true); }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent&) override { mouseTarget = {}; }
private:
    void timerCallback() override;
    HitrProcessor& proc;
    double t = 0.0;
    float level = 0.0f;
    juce::Point<float> mouseTarget, parallax;
    juce::Random rng;
};

class EffectsView : public juce::Component, private juce::Timer
{
public:
    explicit EffectsView (HitrProcessor& p) : proc (p) { startTimerHz (24); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { t += 1.0 / 24.0; if (isShowing()) repaint(); }
    HitrProcessor& proc;
    double t = 0.0;
};

// Courbe de transfert THERMAL + mouvement
class ThermalView : public juce::Component, private juce::Timer
{
public:
    explicit ThermalView (HitrProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { t += 1.0 / 30.0; if (isShowing()) repaint(); }
    HitrProcessor& proc;
    double t = 0.0;
};

// Réduction du clipper
class ClipMeter : public juce::Component, private juce::Timer
{
public:
    explicit ClipMeter (HitrProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    HitrProcessor& proc;
    float disp = 0.f, hold = 0.f; int holdT = 0;
};

//==============================================================================
// Page des presets (reprise de ravenn) : catégories, recherche, tuiles
class PresetBrowser : public juce::Component
{
public:
    explicit PresetBrowser (HitrProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void syncSelection();
    std::function<void()> onClose, onSave, onImport, onExport, onDelete;
private:
    void rebuildTiles();
    HitrProcessor& proc;
    juce::TextEditor search;
    juce::TextButton closeBtn, saveBtn, importBtn, exportBtn, folderBtn, deleteBtn;
    juce::OwnedArray<juce::TextButton> catBtns, tiles;
    juce::String category { "*all*" };   // "*all*", "*user*" ou une catégorie d'usine
    juce::Rectangle<int> panel, tileArea;
};

//==============================================================================
class HitrEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HitrEditor (HitrProcessor&);
    ~HitrEditor() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void setPage (int p);
    int getPage() const { return page; }
    void showPresetBrowser (bool show);
    void showAppearance (bool show);
    void setUiSize (int percent);
    // tests : chevauchements, contrôles hors de la fenêtre, textes coupés (liste vide = tout va bien)
    juce::StringArray checkLayout();

private:
    void timerCallback() override;
    void setMode (int idx);
    void applyColours();       // look VENOM, puis couleurs fixées par la skin du hub, puis substance
    void applyModeColours();
    void applyLanguage();
    void rebuildBackground();
    void refreshPresets();
    void savePreset();
    void importPresets();
    void exportPreset();
    void place (juce::Component& c, int page);
    void setupSkin();

    HitrProcessor& proc;
    venom::LookAndFeel lnf;
    eco::Skin skin { "hitr", "h.i.t.r", JucePlugin_VersionString }; // Ecosysteme hub : look + disposition

    // DOSAGE
    venom::Knob dose, trip, mix, output, width, widthFreq;
    venom::Pill overdose, sobriety, noLatency, autoGain;
    // TRIP
    venom::Knob grain, gsize, gdens, delayMs;
    venom::Pill freeze, transpose;
    juce::TextButton bpmBtn { "BPM" }, msBtn { "MS" };
    std::unique_ptr<juce::ParameterAttachment> syncAtt;
    juce::ComboBox divisionBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> divisionAtt;
    EffectsView effects;
    // THERMAL
    venom::Knob heat, thermMove, thermTone, thermMix;
    venom::Segmented thermType, thermRate;
    ThermalView thermalView;
    // DYNAMICS
    venom::Knob ottK, ottTime, ottLow, ottMid, ottHigh, fatten, fatColor, tone, toneLow, toneAir;
    // CLIPPER
    venom::Knob clip, clipKnee, clipXLo, clipXHi, inK;
    venom::Segmented clipShape, clipBand, os;
    venom::Pill clipMS, body, link;
    ClipMeter clipMeter;

    // en-tête
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, presetNameBtn, saveBtn, copyBtn,
                     undoBtn, redoBtn, randomBtn, resetBtn, pageResetBtn, lookBtn;
    juce::OwnedArray<juce::TextButton> slotBtns, tabs;
    std::unique_ptr<juce::FileChooser> chooser;

    // substances
    juce::OwnedArray<ModeTile> tiles;
    LayerChip layer2, layer3;
    TripView tripView;
    venom::HelpLine help;
    PresetBrowser browser;
    appearance::Panel appearancePanel;
    juce::TooltipWindow tooltips { this, 700 };

    std::vector<std::pair<juce::Component*, int>> pageOf;
    juce::Rectangle<int> header, logoArea, tripPanel, ctrlPanel, modesPanel, pagePanel, tabArea, mixStrip, infoArea;
    std::array<juce::Rectangle<int>, 4> sections;
    std::array<juce::String, 4> sectionNames;
    juce::Image background, ravenImg, ravenCrisp;   // logo : le corbeau de ravenn
    float bgScale = 1.f;                            // fond rendu à la résolution réelle de l'écran
    int shownMode = -1, page = 0, shownGen = -1;
    juce::String shownPreset, shownInfo, shownTimeText;
    bool shownOverdose = false, shownSober = false;
    float shownLevel = 0.f;
    double pulse = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HitrEditor)
};
