#include "Appearance.h"
#include "Venom.h"

namespace appearance
{
using namespace juce;
using i18n::tr;

static Prefs thePrefs;
static int gen = 0;
static File testFile;

Prefs& prefs() { return thePrefs; }
int generation() { return gen; }
void setFileForTests (const File& f) { testFile = f; }

File file()
{
    if (testFile != File()) return testFile;
    auto base = File::getSpecialLocation (File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("hitr").getChildFile ("appearance.xml");
}

void load()
{
    Prefs p;
    if (auto x = XmlDocument::parse (file()); x != nullptr && x->hasTagName ("HITR_APPEARANCE"))
    {
        for (auto* l : x->getChildWithTagNameIterator ("LOOK"))
        {
            if ((int) p.custom.size() >= maxCustom) break;
            CustomLook c;
            c.name = l->getStringAttribute ("name").trim().substring (0, 40);
            const auto hex = l->getStringAttribute ("accent");
            if (c.name.isEmpty() || hex.length() != 8 || ! hex.containsOnly ("0123456789abcdefABCDEF")) continue;
            c.accent = Colour ((uint32) hex.getHexValue32()).withAlpha (1.f);
            c.tint = l->getBoolAttribute ("tint", false);
            p.custom.push_back (c);
        }
        const int look = x->getIntAttribute ("look", 0);
        if (isPositiveAndBelow (look, venom::numLooks)) p.look = look;
        else if (look >= customBase && look - customBase < (int) p.custom.size()) p.look = look;
        const int sz = x->getIntAttribute ("size", 0);
        for (auto s : sizes) if (s == sz) p.sizePercent = sz;
        p.lang = i18n::fromCode (x->getStringAttribute ("lang", "en"));
    }
    thePrefs = p;
}

bool save()
{
    XmlElement x ("HITR_APPEARANCE");
    x.setAttribute ("version", 1);
    x.setAttribute ("look", thePrefs.look);
    x.setAttribute ("size", thePrefs.sizePercent);
    x.setAttribute ("lang", i18n::code (thePrefs.lang));
    for (auto& c : thePrefs.custom)
    {
        auto* l = x.createNewChildElement ("LOOK");
        l->setAttribute ("name", c.name);
        l->setAttribute ("accent", c.accent.toDisplayString (true).toLowerCase());
        l->setAttribute ("tint", c.tint);
    }
    const auto f = file();
    if (! f.getParentDirectory().createDirectory()) return false;
    // ecriture atomique : un plantage pendant l'ecriture ne laisse jamais un fichier a moitie ecrit
    auto tmp = f.getSiblingFile (f.getFileName() + ".tmp");
    return x.writeTo (tmp) && tmp.moveFileTo (f);
}

void applyLookColours()
{
    auto& p = thePrefs;
    if (p.look >= customBase && p.look - customBase < (int) p.custom.size())
    {
        const auto& c = p.custom[(size_t) (p.look - customBase)];
        venom::applyAccent (c.accent, c.tint);
    }
    else venom::setLook (jlimit (0, venom::numLooks - 1, p.look));
}

void apply()
{
    applyLookColours();
    i18n::setLanguage (thePrefs.lang);
    ++gen;
}

Colour currentAccent()
{
    auto& p = thePrefs;
    if (p.look >= customBase && p.look - customBase < (int) p.custom.size()) return p.custom[(size_t) (p.look - customBase)].accent;
    return venom::lookAccent (p.look);
}

String currentLookName()
{
    auto& p = thePrefs;
    if (p.look >= customBase && p.look - customBase < (int) p.custom.size()) return p.custom[(size_t) (p.look - customBase)].name;
    return venom::lookName (p.look);
}

//==============================================================================
void Panel::Swatch::paintButton (Graphics& g, bool hover, bool)
{
    auto r = getLocalBounds().toFloat().reduced (3.f);
    const float rad = r.getHeight() * 0.5f;
    g.setColour (Colour (0xff0e0e11).brighter (hover ? 0.2f : 0.f));
    g.fillRoundedRectangle (r, rad);
    g.setColour (selected ? colour : (hover ? colour.withAlpha (0.6f) : Colour (0xff2e2e35)));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, selected ? 1.6f : 1.f);
    const float d = r.getHeight() * 0.5f;
    auto dot = Rectangle<float> (d, d).withCentre ({ r.getX() + rad, r.getCentreY() });
    g.setColour (colour);
    g.fillEllipse (dot);
    g.setColour (selected ? venom::text : venom::text.withAlpha (0.75f));
    g.setFont (venom::font (jlimit (9.f, 15.f, r.getHeight() * 0.42f)));
    g.drawFittedText (venom::lower (label), r.withTrimmedLeft (rad + d * 0.5f + 6.f).withTrimmedRight (8.f).toNearestInt(),
                      Justification::centredLeft, 1, 0.7f);
}

Panel::Panel()
{
    for (int i = 0; i < venom::numLooks; ++i)
    {
        auto* s = looks.add (new Swatch());
        s->colour = venom::lookAccent (i);
        s->label = venom::lookName (i);
        s->onClick = [this, i] { selectLook (i); };
        addAndMakeVisible (s);
    }
    for (int i = 0; i < numSizes; ++i)
    {
        auto* b = sizeBtns.add (new TextButton (String (sizes[i]) + " %"));
        b->onClick = [this, i] { if (onSize) onSize (sizes[i]); prefs().sizePercent = sizes[i]; save(); refresh(); };
        addAndMakeVisible (b);
    }
    for (int i = 0; i < i18n::numLangs; ++i)
    {
        auto* b = langBtns.add (new TextButton (i18n::endonym ((i18n::Lang) i)));
        b->getProperties().set ("keepCase", true);
        b->onClick = [this, i] { prefs().lang = (i18n::Lang) i; changed(); };
        addAndMakeVisible (b);
    }
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    closeBtn.setToggleState (true, dontSendNotification);
    newBtn.onClick = [this] { newCustom(); };
    colourBtn.onClick = [this] { editColour(); };
    renameBtn.onClick = [this] { renameCustom(); };
    deleteBtn.onClick = [this] { deleteCustom(); };
    tintBtn.setClickingTogglesState (false);
    tintBtn.onClick = [this]
    {
        const int c = selectedCustom();
        if (c < 0) return;
        prefs().custom[(size_t) c].tint = ! prefs().custom[(size_t) c].tint;
        changed();
    };
    for (auto* b : { &closeBtn, &newBtn, &colourBtn, &renameBtn, &deleteBtn, &tintBtn }) addAndMakeVisible (b);
    refresh();
}

int Panel::selectedCustom() const
{
    const int i = prefs().look - customBase;
    return isPositiveAndBelow (i, (int) prefs().custom.size()) ? i : -1;
}

void Panel::changed()
{
    save();
    apply();
    if (onAppearanceChanged) onAppearanceChanged();
    refresh();
}

void Panel::selectLook (int look) { prefs().look = look; changed(); }

void Panel::rebuildCustom()
{
    customs.clear();
    for (int i = 0; i < (int) prefs().custom.size(); ++i)
    {
        auto* s = customs.add (new Swatch());
        s->colour = prefs().custom[(size_t) i].accent;
        s->label = prefs().custom[(size_t) i].name;
        s->selected = prefs().look == customBase + i;
        s->onClick = [this, i] { selectLook (customBase + i); };
        addAndMakeVisible (s);
    }
}

void Panel::refresh()
{
    closeBtn.setButtonText (tr ("close"));
    newBtn.setButtonText (tr ("app.new"));
    colourBtn.setButtonText (tr ("app.colour"));
    renameBtn.setButtonText (tr ("app.rename"));
    deleteBtn.setButtonText (tr ("app.delete"));
    tintBtn.setButtonText (tr ("app.tint"));
    newBtn.setTooltip (tr ("app.new.tip"));
    colourBtn.setTooltip (tr ("app.colour.tip"));
    renameBtn.setTooltip (tr ("app.rename.tip"));
    deleteBtn.setTooltip (tr ("app.delete.tip"));
    tintBtn.setTooltip (tr ("app.tint.tip"));
    const int c = selectedCustom();
    for (auto* b : { &colourBtn, &renameBtn, &deleteBtn, &tintBtn }) b->setEnabled (c >= 0);
    newBtn.setEnabled ((int) prefs().custom.size() < maxCustom);
    tintBtn.setToggleState (c >= 0 && prefs().custom[(size_t) c].tint, dontSendNotification);
    for (int i = 0; i < looks.size(); ++i) { looks[i]->selected = prefs().look == i; looks[i]->repaint(); }
    for (int i = 0; i < sizeBtns.size(); ++i)
        sizeBtns[i]->setToggleState (sizes[i] == shownSize, dontSendNotification);
    for (int i = 0; i < langBtns.size(); ++i)
    {
        langBtns[i]->setToggleState (i == (int) prefs().lang, dontSendNotification);
        const int miss = i18n::missingCount ((i18n::Lang) i);
        langBtns[i]->setTooltip (miss == 0 ? tr ("app.lang.complete")
                                           : tr ("app.lang.partial").replace ("%1", String (miss)).replace ("%2", String (i18n::totalCount())));
    }
    for (auto* b : { &closeBtn, &newBtn, &colourBtn, &renameBtn, &deleteBtn, &tintBtn })
        b->setColour (TextButton::buttonOnColourId, venom::accent);
    for (auto* b : sizeBtns) b->setColour (TextButton::buttonOnColourId, venom::accent);
    for (auto* b : langBtns) b->setColour (TextButton::buttonOnColourId, venom::accent);
    rebuildCustom();
    resized();
    repaint();
}

void Panel::newCustom()
{
    if ((int) prefs().custom.size() >= maxCustom) return;
    CustomLook c;
    c.accent = currentAccent();
    c.tint = prefs().look >= 8 && prefs().look < venom::numLooks;
    // nom libre : "look 1", "look 2"... (le premier qui n'existe pas)
    for (int n = 1;; ++n)
    {
        const auto name = "look " + String (n);
        bool used = false;
        for (auto& x : prefs().custom) used = used || x.name == name;
        if (! used) { c.name = name; break; }
    }
    prefs().custom.push_back (c);
    prefs().look = customBase + (int) prefs().custom.size() - 1;
    changed();
    editColour();
}

void Panel::editColour()
{
    const int c = selectedCustom();
    if (c < 0) return;
    struct Picker : public Component, private ChangeListener
    {
        Picker (Panel& p, int index) : panel (p), idx (index)
        {
            sel.setCurrentColour (prefs().custom[(size_t) idx].accent);
            sel.addChangeListener (this);
            addAndMakeVisible (sel);
            setSize (300, 280);
        }
        void resized() override { sel.setBounds (getLocalBounds()); }
        void changeListenerCallback (ChangeBroadcaster*) override
        {
            if (! isPositiveAndBelow (idx, (int) prefs().custom.size())) return;
            prefs().custom[(size_t) idx].accent = sel.getCurrentColour().withAlpha (1.f);
            panel.changed();
        }
        Panel& panel;
        int idx;
        ColourSelector sel { ColourSelector::showColourspace | ColourSelector::showSliders };
    };
    Component* target = colourBtn.isShowing() ? (Component*) &colourBtn : (Component*) this;
    CallOutBox::launchAsynchronously (std::make_unique<Picker> (*this, c), target->getScreenBounds(), nullptr);
}

void Panel::renameCustom()
{
    const int c = selectedCustom();
    if (c < 0) return;
    auto* w = new AlertWindow (tr ("app.rename"), tr ("app.rename.prompt"), MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", prefs().custom[(size_t) c].name);
    w->addButton (tr ("ok"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("cancel"), 0, KeyPress (KeyPress::escapeKey));
    Component::SafePointer<Panel> safe (this);
    w->enterModalState (true, ModalCallbackFunction::create ([safe, w, c] (int r)
    {
        if (r != 1 || safe == nullptr || ! isPositiveAndBelow (c, (int) prefs().custom.size())) return;
        const auto name = w->getTextEditorContents ("name").trim().substring (0, 40);
        if (name.isNotEmpty()) { prefs().custom[(size_t) c].name = name; safe->changed(); }
    }), true);
}

void Panel::deleteCustom()
{
    const int c = selectedCustom();
    if (c < 0) return;
    Component::SafePointer<Panel> safe (this);
    AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, tr ("app.delete"),
                                  tr ("app.delete.confirm").replace ("%1", prefs().custom[(size_t) c].name),
                                  tr ("app.delete"), tr ("cancel"), this,
                                  ModalCallbackFunction::create ([safe, c] (int r)
    {
        if (r == 0 || safe == nullptr || ! isPositiveAndBelow (c, (int) prefs().custom.size())) return;
        prefs().custom.erase (prefs().custom.begin() + c);
        prefs().look = 0;
        safe->changed();
    }));
}

void Panel::resized()
{
    const float s = (float) getWidth() / 1320.f;
    auto px = [s] (float v) { return roundToInt (v * s); };
    panelR = getLocalBounds().reduced (px (150), px (60));
    auto a = panelR.reduced (px (20)).withTrimmedTop (px (6));
    auto top = a.removeFromTop (px (34));
    closeBtn.setBounds (top.removeFromRight (px (100)));
    a.removeFromTop (px (10));

    auto left = a.removeFromLeft (a.getWidth() * 58 / 100);
    a.removeFromLeft (px (20));
    looksR = left.removeFromTop (px (170));
    {
        auto g = looksR.withTrimmedTop (px (26));
        const int cols = 4, rows = 3;
        const int w = g.getWidth() / cols, h = g.getHeight() / rows;
        for (int i = 0; i < looks.size(); ++i) looks[i]->setBounds (g.getX() + (i % cols) * w, g.getY() + (i / cols) * h, w, h);
    }
    left.removeFromTop (px (14));
    customR = left;
    {
        auto g = customR.withTrimmedTop (px (26));
        auto btns = g.removeFromBottom (px (34));
        const int bw = btns.getWidth() / 5;
        for (auto* b : { &newBtn, &colourBtn, &renameBtn, &tintBtn, &deleteBtn }) b->setBounds (btns.removeFromLeft (bw));
        g.removeFromBottom (px (8));
        const int cols = 4, h = px (46);
        const int w = g.getWidth() / cols;
        for (int i = 0; i < customs.size(); ++i)
        {
            auto r = Rectangle<int> (g.getX() + (i % cols) * w, g.getY() + (i / cols) * h, w, h);
            customs[i]->setBounds (r);
            customs[i]->setVisible (g.contains (r));   // au-dela de la place : jamais par-dessus les boutons
        }
    }
    sizeR = a.removeFromTop (px (130));
    {
        auto g = sizeR.withTrimmedTop (px (26));
        const int cols = 3, rows = 2;
        const int w = g.getWidth() / cols, h = jmin (px (40), g.getHeight() / rows);
        for (int i = 0; i < sizeBtns.size(); ++i) sizeBtns[i]->setBounds (g.getX() + (i % cols) * w, g.getY() + (i / cols) * h, w, h);
    }
    a.removeFromTop (px (14));
    langR = a;
    {
        auto g = langR.withTrimmedTop (px (26));
        const int cols = 2, h = px (38);
        const int w = g.getWidth() / cols;
        for (int i = 0; i < langBtns.size(); ++i) langBtns[i]->setBounds (g.getX() + (i % cols) * w, g.getY() + (i / cols) * h, w, h);
    }
}

void Panel::paint (Graphics& g)
{
    const float s = (float) getWidth() / 1320.f;
    g.fillAll (Colours::black.withAlpha (0.74f));
    venom::drawPanel (g, panelR.toFloat(), s);
    venom::drawPanelTitle (g, panelR.toFloat().withTrimmedTop (8.f * s), tr ("app.title"), s, venom::accent);
    auto label = [&] (Rectangle<int> r, const String& t)
    {
        g.setColour (venom::dim);
        g.setFont (venom::font (13.f * s));
        g.drawText (venom::lower (t), r.removeFromTop (roundToInt (22.f * s)), Justification::centredLeft);
    };
    label (looksR, tr ("app.looks"));
    label (customR, tr ("app.custom"));
    label (sizeR, tr ("app.size"));
    label (langR, tr ("app.language"));
    if (customs.isEmpty())
    {
        g.setColour (venom::dim.withAlpha (0.8f));
        g.setFont (venom::font (12.5f * s));
        g.drawFittedText (venom::lower (tr ("app.custom.empty")), customR.withTrimmedTop (roundToInt (30 * s)).withHeight (roundToInt (40 * s)),
                          Justification::centredLeft, 2, 0.8f);
    }
    // etat de la langue choisie : complete, ou nombre de textes encore en anglais
    const int miss = i18n::missingCount (prefs().lang);
    const auto note = miss == 0 ? tr ("app.lang.complete")
                                : tr ("app.lang.partial").replace ("%1", String (miss)).replace ("%2", String (i18n::totalCount()));
    auto nr = langR.withTrimmedTop (roundToInt (26 * s + 38 * s * 4 + 10 * s)).withHeight (roundToInt (40 * s));
    g.setColour (miss == 0 ? venom::dim : venom::accent);
    g.setFont (venom::font (12.5f * s));
    g.drawFittedText (venom::lower (note), nr, Justification::topLeft, 2, 0.8f);
}
}
