#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Charte VENOM de la suite (ravenn 2.8, extraite de ddimensionss Source/ui/Venom.*), adaptee a h.i.t.r 2.0 :
// noir pur, panneaux 0b0b0d, un accent par look, textes en minuscules, potards VENOM, pastilles arrondies,
// onglets discrets, ligne d'aide en bas. Aucun zoom au survol (regle de la suite, 7 dec. 2026).
// Police : AUCUNE police embarquee (Aldine non distribuee tant que sa licence n'est pas verifiee,
// decision de rush). Police systeme sans serif, ou celle choisie dans le hub ; le repli automatique
// de JUCE 8 (Font::setFallbackEnabled, actif par defaut) affiche le japonais et le chinois.
namespace venom
{
    // ---- couleurs : posees par setLook() / applyAccent(), puis eventuellement par la skin du hub
    inline juce::Colour bg     { 0xff000000 };
    inline juce::Colour panel  { 0xff0b0b0d };
    inline juce::Colour edge   { 0xff232328 };
    inline juce::Colour track  { 0xff1c1c22 };
    inline juce::Colour text   { 0xffecebef };
    inline juce::Colour dim    { 0xff8a8a94 };
    inline juce::Colour danger { 0xffff2a3d };   // overdose / alertes (id de couleur "danger" du hub)
    inline juce::Colour accent { 0xff8163ea };
    inline juce::Colour cyan   { 0xffb3a1f1 };   // accent eclairci
    inline juce::Colour green  { 0xff9a82ee };

    // les 12 looks VENOM de ravenn : raven, silver, blood, venom, abyss, ember, gold, ice, toxic, carnage, nebula, petrol
    constexpr int numLooks = 12;
    juce::Colour lookAccent (int i);
    const char* lookName (int i);
    void setLook (int i);                              // meme formule que ravenn
    void applyAccent (juce::Colour accent, bool tintMatter);   // look perso : un accent, matiere teintee ou non

    inline float uiScale = 1.f;                        // echelle de la fenetre (posee par l'editeur)
    inline juce::String fontFamily;                    // police choisie dans le hub (vide = systeme)
    inline float fontScale = 1.f;                      // taille de police du hub

    juce::String lower (const juce::String& s);        // minuscules partout, accents compris
    inline juce::String lower (const char* s) { return lower (juce::String::fromUTF8 (s)); }
    inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

    juce::Font font (float h, bool bold = false, float kerning = 0.f);

    void drawKnob (juce::Graphics&, juce::Rectangle<float> bounds, float pos, float zeroPos,
                   float startAngle, float endAngle, juce::Colour accent, float glow = 0.f);
    void drawPanel (juce::Graphics&, juce::Rectangle<float>, float s);
    void drawPanelTitle (juce::Graphics&, juce::Rectangle<float>, const juce::String& title, float s, juce::Colour dot = {});
    void drawSection (juce::Graphics&, juce::Rectangle<float>, const juce::String& title, float s);
    void drawBackground (juce::Graphics&, juce::Rectangle<float> area, juce::Point<float> vanishing, float s);

    //==========================================================================
    class LookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LookAndFeel();
        void applyColours();
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider&) override;
        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool hover, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool hover, bool down) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        juce::Font getPopupMenuFont() override;
        juce::Font getLabelFont (juce::Label&) override;
        juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font ((float) h * 0.4f); }
        juce::Font getAlertWindowTitleFont() override { return font (17.f); }
        juce::Font getAlertWindowMessageFont() override { return font (15.f); }
        juce::Font getAlertWindowFont() override { return font (14.f); }
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        void drawLabel (juce::Graphics&, juce::Label&) override;
        void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted,
                                bool isTicked, bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                                const juce::Drawable* icon, const juce::Colour* textColour) override;
        void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
        juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override;
    };

    //==========================================================================
    // Potard precis (ravenn FineSlider) : glisser = regler ; Ctrl / Cmd / Shift + glisser = reglage fin ;
    // double-clic = valeur par defaut ; clic droit = menu (taper une valeur, valeur par defaut).
    class FineSlider : public juce::Slider
    {
    public:
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent& e) override
        {
            setMouseDragSensitivity (e.mods.isShiftDown() || e.mods.isCtrlDown() || e.mods.isCommandDown() ? 1600 : 220);
            juce::Slider::mouseDrag (e);
        }
        void enterValue();
        double defaultValue = 0.0;
    };

    // Potard VENOM : nom + valeur ecrits dessous, en minuscules.
    // Le nom du composant (setName) reste l'identifiant stable du hub ; le titre affiche est traduit.
    class Knob : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& stableName);
        void resized() override;
        void paint (juce::Graphics&) override;
        void setTexts (const juce::String& title, const juce::String& tip);
        void setAccent (juce::Colour c) { slider.setColour (juce::Slider::rotarySliderFillColourId, c); repaint(); }
        FineSlider slider;
        juce::String paramId, title;
    private:
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
        struct Rep : juce::Slider::Listener { juce::Component* c = nullptr; void sliderValueChanged (juce::Slider*) override { if (c) c->repaint(); } } rep;
    };

    // boutons d'un parametre "choice", cote a cote (ravenn Segmented), sur une ou plusieurs lignes
    class Segmented : public juce::Component
    {
    public:
        Segmented (juce::AudioProcessorValueTreeState&, const juce::String& id, int columns = 0);
        void resized() override;
        void setTip (const juce::String& tip, const juce::String& title);
        void setAccent (juce::Colour c) { for (auto* b : buttons) b->setColour (juce::TextButton::buttonOnColourId, c); }
        juce::OwnedArray<juce::TextButton> buttons;
    private:
        std::unique_ptr<juce::ParameterAttachment> attachment;
        int columns = 0;
    };

    // pastille on / off liee a un parametre booleen (ravenn Pill)
    class Pill : public juce::Component
    {
    public:
        Pill (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& stableName);
        void resized() override { button.setBounds (getLocalBounds()); }
        void setTexts (const juce::String& label, const juce::String& tip);
        juce::TextButton button;
    private:
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> att;
    };

    // ligne d'aide en bas de la fenetre (ravenn VhsInfo, style VENOM)
    class HelpLine : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override;
        void show (const juce::String& title, const juce::String& value, const juce::String& text);
        void clear() { show ({}, {}, {}); }
        juce::String idleText;
    private:
        juce::String title, value, text;
    };
}
