#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "I18n.h"

// Preferences d'interface de h.i.t.r (propres a cet ordinateur, communes a toutes les instances) :
// look VENOM ou look perso, looks perso enregistres, taille de la fenetre, langue.
// Fichier : <donnees d'application>/hitr/appearance.xml. Rien de tout ca n'entre dans le projet DAW
// ni dans le traitement audio.
namespace appearance
{
    struct CustomLook
    {
        juce::String name;
        juce::Colour accent { 0xff8163ea };
        bool tint = false;      // matiere noire legerement teintee (comme les looks 9 a 12)
    };

    constexpr int customBase = 100;                 // look >= 100 : look perso (100 + index)
    constexpr int maxCustom = 24;
    constexpr int sizes[] = { 75, 90, 100, 115, 130, 150 };
    constexpr int numSizes = (int) (sizeof (sizes) / sizeof (sizes[0]));

    struct Prefs
    {
        int look = 0;
        std::vector<CustomLook> custom;
        int sizePercent = 0;                        // 0 = jamais choisi (taille de reference 1320 x 880)
        i18n::Lang lang = i18n::en;                 // anglais par defaut
    };

    Prefs& prefs();
    juce::File file();
    void setFileForTests (const juce::File&);       // tests : fichier temporaire
    void load();                                    // lit le fichier (valeurs par defaut s'il manque ou est abime)
    bool save();
    void apply();                                   // couleurs VENOM + langue ; incremente generation()
    void applyLookColours();                        // couleurs du look seulement (sans toucher generation())
    int generation();
    juce::Colour currentAccent();
    juce::String currentLookName();

    //==========================================================================
    // Panneau "apparence" (au-dessus de l'interface, comme la page des presets)
    class Panel : public juce::Component
    {
    public:
        Panel();
        void paint (juce::Graphics&) override;
        void resized() override;
        void refresh();                             // apres un changement (langue, look, liste)
        std::function<void()> onClose;
        std::function<void()> onAppearanceChanged;  // couleurs ou langue
        std::function<void (int percent)> onSize;
        int shownSize = 100;
    private:
        struct Swatch : public juce::Button
        {
            Swatch() : juce::Button ({}) {}
            void paintButton (juce::Graphics&, bool hover, bool down) override;
            juce::Colour colour;
            juce::String label;
            bool selected = false;
        };
        void selectLook (int look);
        void newCustom();
        void editColour();
        void renameCustom();
        void deleteCustom();
        void changed();
        void rebuildCustom();
        int selectedCustom() const;

        juce::TextButton closeBtn, newBtn, colourBtn, renameBtn, deleteBtn, tintBtn;
        juce::OwnedArray<Swatch> looks, customs;
        juce::OwnedArray<juce::TextButton> sizeBtns, langBtns;
        juce::Rectangle<int> panelR, looksR, customR, sizeR, langR;
    };
}
