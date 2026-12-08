#include "I18n.h"
#include "../Modes.h"
#include <unordered_map>

namespace i18n
{
namespace
{
struct Entry { const char* key; const char* t[numLangs]; };
#include "Strings.inc"

Lang lang = en;

struct Table
{
    std::unordered_map<std::string, std::array<const char*, numLangs>> map;
    std::vector<std::string> order;
    Table()
    {
        for (auto& e : entries)
        {
            std::array<const char*, numLangs> a {};
            for (int i = 0; i < numLangs; ++i) a[(size_t) i] = e.t[i];
            map[e.key] = a;
            order.push_back (e.key);
        }
        // substances en francais : les textes d'origine de Modes.h (pas de copie)
        for (int i = 0; i < hitr::numModes; ++i)
        {
            const auto& m = hitr::modes()[(size_t) i];
            const std::string b = "mode." + std::to_string (i) + ".";
            map[b + "name"][fr] = m.name;
            map[b + "short"][fr] = m.shortName;
            map[b + "desc"][fr] = m.desc;
        }
    }
};
const Table& table() { static Table t; return t; }

const char* lookup (const char* key, Lang l)
{
    auto& m = table().map;
    auto it = m.find (key);
    if (it == m.end()) return nullptr;
    const char* s = it->second[(size_t) l];
    return (s != nullptr && *s != 0) ? s : nullptr;
}
}

Lang current() { return lang; }
void setLanguage (Lang l) { lang = (l >= en && l < numLangs) ? l : en; }

const char* code (Lang l)
{
    static const char* c[numLangs] = { "en", "fr", "de", "ja", "zh", "pt", "es", "nl" };
    return c[juce::jlimit (0, (int) numLangs - 1, (int) l)];
}

Lang fromCode (const juce::String& s)
{
    for (int i = 0; i < numLangs; ++i)
        if (s.trim().equalsIgnoreCase (code ((Lang) i))) return (Lang) i;
    return en;
}

juce::String endonym (Lang l)
{
    // noms des langues dans leur propre langue (pas une traduction : leur nom officiel)
    static const char* n[numLangs] = { "English", "Fran\xc3\xa7" "ais", "Deutsch", "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e",
                                       "\xe4\xb8\xad\xe6\x96\x87", "Portugu\xc3\xaas", "Espa\xc3\xb1ol", "Nederlands" };
    return juce::String::fromUTF8 (n[juce::jlimit (0, (int) numLangs - 1, (int) l)]);
}

bool has (const char* key, Lang l) { return lookup (key, l) != nullptr; }

juce::String tr (const char* key, Lang l)
{
    if (auto* s = lookup (key, l)) return juce::String::fromUTF8 (s);
    if (auto* s = lookup (key, en)) return juce::String::fromUTF8 (s);
    jassertfalse;   // cle absente de la table
    return juce::String (key);
}

juce::String tr (const char* key) { return tr (key, lang); }

static juce::String modeText (int i, const char* what)
{
    i = juce::jlimit (0, hitr::numModes - 1, i);
    return tr (("mode." + juce::String (i) + "." + what).toRawUTF8());
}
juce::String modeName (int i)  { return modeText (i, "name"); }
juce::String modeShort (int i) { return modeText (i, "short"); }
juce::String modeDesc (int i)  { return modeText (i, "desc"); }

int totalCount() { return (int) table().order.size(); }

juce::StringArray missingKeys (Lang l)
{
    juce::StringArray out;
    for (auto& k : table().order)
        if (! has (k.c_str(), l)) out.add (k);
    return out;
}

int missingCount (Lang l) { return missingKeys (l).size(); }

juce::String exportCsv()
{
    auto cell = [] (const char* s)
    {
        auto v = s != nullptr ? juce::String::fromUTF8 (s) : juce::String();
        return "\"" + v.replace ("\"", "\"\"") + "\"";
    };
    juce::String out ("key;en;fr;de;ja;zh;pt;es;nl\n");
    for (auto& k : table().order)
    {
        out << cell (k.c_str());
        for (int l = 0; l < numLangs; ++l) out << ";" << cell (lookup (k.c_str(), (Lang) l));
        out << "\n";
    }
    return out;
}
}
