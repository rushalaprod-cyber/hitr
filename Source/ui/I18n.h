#pragma once
#include <juce_core/juce_core.h>

// h.i.t.r 2.0 : textes de l'interface en 8 langues (anglais par defaut).
// Regle de rush (8 dec. 2026) : aucune traduction approximative. Une chaine absente d'une langue
// s'affiche en anglais, et la liste des chaines manquantes est exportable (hitrTest --strings <fichier.csv>).
namespace i18n
{
    enum Lang { en = 0, fr, de, ja, zh, pt, es, nl, numLangs };

    Lang current();
    void setLanguage (Lang);
    Lang fromCode (const juce::String& code);       // "en", "fr"... (inconnu -> en)
    const char* code (Lang);
    juce::String endonym (Lang);                    // nom de la langue dans la langue elle-meme

    juce::String tr (const char* key);              // langue courante, sinon anglais, sinon la cle
    juce::String tr (const char* key, Lang);
    bool has (const char* key, Lang);

    // substances : nom / nom court / description dans la langue courante
    juce::String modeName (int index);
    juce::String modeShort (int index);
    juce::String modeDesc (int index);

    int totalCount();                               // nombre de chaines (substances comprises)
    int missingCount (Lang);
    juce::StringArray missingKeys (Lang);
    juce::String exportCsv();                       // cle;en;fr;de;ja;zh;pt;es;nl (UTF-8)
}
