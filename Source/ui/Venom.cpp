#include "Venom.h"
#include "I18n.h"

namespace venom
{
//==============================================================================
// looks et couleurs (formule de ravenn ui::applyTheme, styles VENOM)
juce::Colour lookAccent (int i)
{
    static const juce::uint32 c[numLooks] = { 0xff8163ea, 0xffdcdce4, 0xffd8333c, 0xff86f25a,
                                              0xff4a7dff, 0xffff7a3c, 0xffd6b26c, 0xff8fe0ff,
                                              0xffc8ff2e, 0xffff2d55, 0xffc86bff, 0xff2fe0c0 };
    return juce::Colour (c[juce::jlimit (0, numLooks - 1, i)]);
}

const char* lookName (int i)
{
    static const char* n[numLooks] = { "raven", "silver", "blood", "venom", "abyss", "ember",
                                       "gold", "ice", "toxic", "carnage", "nebula", "petrol" };
    return n[juce::jlimit (0, numLooks - 1, i)];
}

void applyAccent (juce::Colour a, bool tint)
{
    using juce::Colour;
    bg = Colour (0xff000000); panel = Colour (0xff0b0b0d); edge = Colour (0xff232328); track = Colour (0xff1c1c22);
    if (tint)
    {   // ravenn 2.8 : les looks 9 a 12 teintent legerement la matiere noire
        bg = bg.interpolatedWith (a, 0.025f); panel = panel.interpolatedWith (a, 0.05f);
        edge = edge.interpolatedWith (a, 0.18f); track = track.interpolatedWith (a, 0.08f);
    }
    text = Colour (0xffecebef); dim = Colour (0xff8a8a94);
    danger = Colour (0xffff2a3d);
    accent = a;
    cyan = a.interpolatedWith (juce::Colours::white, 0.35f);
    green = a.interpolatedWith (juce::Colours::white, 0.2f);
}

void setLook (int i)
{
    i = juce::jlimit (0, numLooks - 1, i);
    applyAccent (lookAccent (i), i >= 8);
}

//==============================================================================
juce::String lower (const juce::String& s)
{
    juce::String out;
    out.preallocateBytes (s.getNumBytesAsUTF8() + 4);
    for (auto p = s.getCharPointer(); ! p.isEmpty();)
    {
        auto c = p.getAndAdvance();
        if (c >= 'A' && c <= 'Z') c += 32;
        else if (c >= 0xC0 && c <= 0xDE && c != 0xD7) c += 32;
        else if (c == 0x152) c = 0x153;
        else if (c == 0x178) c = 0xFF;
        out += juce::String::charToString (c);
    }
    return out;
}

juce::Font font (float h, bool bold, float kerning)
{
    h *= fontScale;
    if (h < 15.5f * uiScale) { h *= 0.95f; kerning = juce::jmax (kerning, 0.03f); }
    const int style = bold ? juce::Font::bold : juce::Font::plain;
    auto opts = fontFamily.isEmpty() ? juce::FontOptions (juce::jmax (6.f, h), style)
                                     : juce::FontOptions (fontFamily, juce::jmax (6.f, h), style);
    return juce::Font (opts.withKerningFactor (kerning));
}

//==============================================================================
// ravenn ui::drawVenomKnob (sans le zoom, retire de toute la suite)
void drawKnob (juce::Graphics& g, juce::Rectangle<float> b, float pos, float zero, float a0, float a1, juce::Colour acc, float glow)
{
    using namespace juce;
    const float r = b.getWidth() * 0.5f;
    const auto c = b.getCentre();
    const float lw = jmax (1.6f, r * 0.05f);
    const float tr = r * 0.92f;
    Path trk; trk.addCentredArc (c.x, c.y, tr, tr, 0.f, a0, a1, true);
    g.setColour (track.brighter (0.06f));
    g.strokePath (trk, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    const float az = a0 + zero * (a1 - a0), ap = a0 + pos * (a1 - a0);
    if (std::abs (ap - az) > 0.002f)
    {
        Path v; v.addCentredArc (c.x, c.y, tr, tr, 0.f, jmin (az, ap), jmax (az, ap), true);
        if (glow > 0.f)
        {
            g.setColour (acc.withAlpha (0.16f * glow));
            g.strokePath (v, PathStrokeType (lw * 3.2f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        g.setColour (acc);
        g.strokePath (v, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    }
    const float kr = r * 0.72f;
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillEllipse (Rectangle<float> (kr * 2.f, kr * 2.f).withCentre (c.translated (0, kr * 0.08f)));
    g.setGradientFill (ColourGradient (Colour (0xff3a3a42).brighter (0.12f * glow), c.x - kr * 0.2f, c.y - kr * 0.44f, Colour (0xff0c0c0e), c.x + kr * 0.5f, c.y + kr, true));
    g.fillEllipse (Rectangle<float> (kr * 2.f, kr * 2.f).withCentre (c));
    g.setColour (Colour (0xff2c2c33));
    g.drawEllipse (Rectangle<float> (kr * 2.f, kr * 2.f).withCentre (c), 1.f);
    g.setColour (Colours::black.withAlpha (0.45f));
    for (int i = 0; i < 48; ++i)
    {
        const float a = (float) i * MathConstants<float>::twoPi / 48.f;
        g.drawLine ({ c.getPointOnCircumference (kr * 0.97f, a), c.getPointOnCircumference (kr * 0.86f, a) }, jmax (0.6f, r * 0.016f));
    }
    const float cr = kr * 0.75f;
    g.setColour (Colour (0xff16161a));
    g.fillEllipse (Rectangle<float> (cr * 2.f, cr * 2.f).withCentre (c));
    g.setColour (Colour (0xff26262c));
    g.drawEllipse (Rectangle<float> (cr * 2.f, cr * 2.f).withCentre (c), 1.f);
    const auto dp = c.getPointOnCircumference (cr * 0.78f, ap);
    g.setColour (acc);
    g.fillEllipse (Rectangle<float> (r * 0.09f, r * 0.09f).withCentre (dp));
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> a, float s)
{
    const float rad = 10.f * s;
    g.setColour (panel.darker (0.35f).withAlpha (0.96f));
    g.fillRoundedRectangle (a, rad);
    g.setColour (edge.darker (0.15f));
    g.drawRoundedRectangle (a.reduced (0.5f), rad, 1.f);
}

void drawPanelTitle (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& t, float s, juce::Colour dot)
{
    auto r = a.reduced (14.f * s, 10.f * s).removeFromTop (16.f * s);
    if (! dot.isTransparent())
    {
        g.setColour (dot);
        g.fillEllipse (juce::Rectangle<float> (6.f * s, 6.f * s).withCentre ({ r.getX() + 3.f * s, r.getCentreY() }));
        r.removeFromLeft (12.f * s);
    }
    g.setColour (text.withAlpha (0.92f));
    g.setFont (font (14.f * s));
    g.drawText (lower (t), r, juce::Justification::centredLeft);
}

// sous-panneau d'une page (titre discret en haut a gauche)
void drawSection (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& t, float s)
{
    g.setColour (panel.withAlpha (0.9f));
    g.fillRoundedRectangle (a, 8.f * s);
    g.setColour (edge.withAlpha (0.7f));
    g.drawRoundedRectangle (a.reduced (0.5f), 8.f * s, 1.f);
    if (t.isEmpty()) return;
    g.setColour (dim);
    g.setFont (font (12.f * s, false, 0.04f));
    g.drawText (lower (t), a.reduced (12.f * s, 7.f * s).removeFromTop (14.f * s), juce::Justification::centredLeft);
}

void drawBackground (juce::Graphics& g, juce::Rectangle<float> a, juce::Point<float> vp, float s)
{
    using namespace juce;
    g.setColour (bg);
    g.fillRect (a);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.022f), vp.x, vp.y, Colours::transparentWhite, vp.x + a.getWidth() * 0.4f, vp.y, true));
    g.fillRect (a);
    const float floorY = vp.y + a.getHeight() * 0.17f, ceilY = vp.y - a.getHeight() * 0.17f;
    for (int i = -12; i <= 12; ++i)
    {
        const float bx = vp.x + (float) i * a.getWidth() * 0.094f;
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.0f), 0, floorY, Colours::white.withAlpha (0.04f), 0, a.getBottom(), false));
        g.drawLine (vp.x + (float) i * 14.f * s, floorY, bx, a.getBottom(), 1.f);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.0f), 0, ceilY, Colours::white.withAlpha (0.018f), 0, a.getY(), false));
        g.drawLine (vp.x + (float) i * 14.f * s, ceilY, bx, a.getY(), 1.f);
    }
    for (int j = 1; j <= 9; ++j)
    {
        const float z = std::pow ((float) j / 9.f, 2.2f);
        g.setColour (Colours::white.withAlpha (0.006f + 0.018f * z));
        g.drawHorizontalLine (roundToInt (floorY + (a.getBottom() - floorY) * z), a.getX(), a.getRight());
        g.setColour (Colours::white.withAlpha (0.004f + 0.01f * z));
        g.drawHorizontalLine (roundToInt (ceilY - (ceilY - a.getY()) * z), a.getX(), a.getRight());
    }
}

//==============================================================================
LookAndFeel::LookAndFeel() { applyColours(); }

void LookAndFeel::applyColours()
{
    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, bg);
    setColour (Label::textColourId, text);
    setColour (Slider::rotarySliderFillColourId, accent);
    setColour (Slider::thumbColourId, accent);
    setColour (ComboBox::backgroundColourId, panel);
    setColour (ComboBox::outlineColourId, edge);
    setColour (ComboBox::textColourId, text);
    setColour (ComboBox::arrowColourId, dim);
    setColour (PopupMenu::backgroundColourId, Colour (0xff0e0e11));
    setColour (PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.35f));
    setColour (PopupMenu::textColourId, text);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (PopupMenu::headerTextColourId, dim);
    setColour (TextButton::buttonColourId, panel);
    setColour (TextButton::buttonOnColourId, accent);
    setColour (TextButton::textColourOffId, text.withAlpha (0.8f));
    setColour (TextButton::textColourOnId, Colours::white);
    setColour (TooltipWindow::backgroundColourId, Colour (0xff0e0e11));
    setColour (TooltipWindow::textColourId, text);
    setColour (TooltipWindow::outlineColourId, edge);
    setColour (AlertWindow::backgroundColourId, Colour (0xff0e0e11));
    setColour (AlertWindow::textColourId, text);
    setColour (AlertWindow::outlineColourId, edge);
    setColour (TextEditor::backgroundColourId, bg);
    setColour (TextEditor::textColourId, text);
    setColour (TextEditor::outlineColourId, edge);
    setColour (TextEditor::focusedOutlineColourId, accent);
    setColour (TextEditor::highlightColourId, accent.withAlpha (0.4f));
    setColour (CaretComponent::caretColourId, accent);
    setColour (ColourSelector::backgroundColourId, Colour (0xff0e0e11));
    setColour (ColourSelector::labelTextColourId, text);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                    float startAngle, float endAngle, juce::Slider& slider)
{
    using namespace juce;
    const float size = (float) jmin (w, h);
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).withSizeKeepingCentre (size, size).reduced (size * 0.05f);
    if (b.getWidth() < 16.f) return;
    float zero = 0.f;
    if (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0) zero = (float) slider.valueToProportionOfLength (0.0);
    const auto acc = slider.findColour (Slider::rotarySliderFillColourId);
    drawKnob (g, b, pos, zero, startAngle, endAngle, acc, slider.isMouseButtonDown() ? 1.f : (slider.isMouseOver() ? 0.35f : 0.f));
}

void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle, juce::Slider& s)
{
    using namespace juce;
    auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    auto trackR = r.withSizeKeepingCentre (r.getWidth(), 3.f);
    const auto c = s.findColour (Slider::thumbColourId);
    g.setColour (track.brighter (0.06f));
    g.fillRoundedRectangle (trackR, 1.5f);
    g.setColour (c);
    g.fillRoundedRectangle (trackR.withRight (pos), 1.5f);
    const float d = jlimit (8.f, 12.f, r.getHeight() * 0.5f);
    g.setColour (Colour (0xff16161a));
    g.fillEllipse (Rectangle<float> (d, d).withCentre ({ pos, r.getCentreY() }));
    g.setColour (c);
    g.drawEllipse (Rectangle<float> (d, d).withCentre ({ pos, r.getCentreY() }), 1.5f);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool down)
{
    using namespace juce;
    auto r = b.getLocalBounds().toFloat().reduced (3.f);
    const auto acc = b.findColour (TextButton::buttonOnColourId);
    const float alpha = b.isEnabled() ? 1.f : 0.35f;
    // onglets discrets ; pastilles arrondies ; actif = accent plein (ravenn VENOM)
    if (b.getProperties().contains ("tab"))
    {
        if (b.getToggleState() || hover)
        {
            g.setColour (Colour (0xff1a1a1e).withAlpha (b.getToggleState() ? 1.f : 0.6f));
            g.fillRoundedRectangle (r, jmin (8.f, r.getHeight() * 0.3f));
        }
        if (b.getToggleState())
        {
            g.setColour (acc);
            g.fillRoundedRectangle (r.withSizeKeepingCentre (jmin (28.f, r.getWidth() * 0.3f), 2.f).withY (r.getBottom() - 3.f), 1.f);
        }
        return;
    }
    const float pr = r.getHeight() * 0.5f;
    if (b.getToggleState())
    {
        g.setColour (acc.withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, pr);
    }
    else
    {
        g.setColour (Colour (0xff0e0e11).brighter (hover ? 0.25f : 0.f).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, pr);
        g.setColour ((hover ? acc.withAlpha (0.7f) : Colour (0xff2e2e35)).withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (r.reduced (0.5f), pr, 1.f);
    }
    if (down) { g.setColour (Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (r, pr); }
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    using namespace juce;
    if (b.getProperties().contains ("icon"))
    {
        // fleche courbe (undo vers la gauche, redo vers la droite) : ravenn 2.3
        const bool redo = b.getProperties()["icon"].toString() == "redo";
        auto r = b.getLocalBounds().toFloat().reduced ((float) b.getHeight() * 0.28f);
        const float sz = jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (sz, sz);
        Path p;
        const float cx = r.getCentreX(), cy = r.getCentreY() + sz * 0.08f, rad = sz * 0.34f;
        p.addCentredArc (cx, cy, rad, rad, 0.f, redo ? -1.9f : 1.9f, redo ? 1.2f : -1.2f, true);
        g.setColour ((b.isEnabled() ? text : dim).withMultipliedAlpha (b.isEnabled() ? 0.9f : 0.45f));
        g.strokePath (p, PathStrokeType (jmax (1.4f, sz * 0.09f), PathStrokeType::curved, PathStrokeType::rounded));
        const auto tip = Point<float> (cx, cy).getPointOnCircumference (rad, redo ? -1.9f : 1.9f);
        const float dir = redo ? -1.f : 1.f, hh = sz * 0.2f;
        Path head;
        head.addTriangle (tip.x - dir * hh * 0.15f, tip.y - hh, tip.x + dir * hh * 1.05f, tip.y - hh * 0.05f, tip.x - dir * hh * 0.1f, tip.y + hh * 0.85f);
        g.fillPath (head);
        return;
    }
    const bool tab = b.getProperties().contains ("tab");
    auto c = tab ? (b.getToggleState() ? text : dim)
                 : (b.getToggleState() ? (b.findColour (TextButton::buttonOnColourId).getPerceivedBrightness() > 0.45f ? Colours::black : Colours::white)
                                       : text.withAlpha (0.85f));
    g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.f : 0.4f));
    const float h = (float) b.getHeight();
    auto f = font (jlimit (8.f, 16.f, h * (tab ? 0.42f : 0.38f)), false, 0.02f);
    const auto t = b.getProperties().contains ("keepCase") ? b.getButtonText() : lower (b.getButtonText());
    const int padX = jmax (4, roundToInt (h * 0.22f));
    const float avail = (float) b.getWidth() - 2.f * (float) padX;
    GlyphArrangement ga; ga.addLineOfText (f, t, 0.f, 0.f);
    const float tw = ga.getBoundingBox (0, -1, true).getWidth();
    if (tw > avail && tw > 0.f) f = f.withHeight (jmax (7.f, f.getHeight() * avail / tw));
    g.setFont (f);
    g.drawFittedText (t, b.getLocalBounds().reduced (padX, 1), Justification::centred, 1, 0.8f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    using namespace juce;
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (3.f);
    const float rad = r.getHeight() * 0.5f;
    g.setColour (Colour (0xff0e0e11));
    g.fillRoundedRectangle (r, rad);
    g.setColour (box.isMouseOver (true) ? accent.withAlpha (0.8f) : Colour (0xff2e2e35));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.f);
    Path arrow;
    const float ax = r.getRight() - r.getHeight() * 0.5f - 6.f, ay = r.getCentreY();
    const float as = jmax (3.f, r.getHeight() * 0.12f);
    arrow.startNewSubPath (ax - as, ay - as * 0.5f);
    arrow.lineTo (ax, ay + as * 0.5f);
    arrow.lineTo (ax + as, ay - as * 0.5f);
    g.setColour (dim);
    g.strokePath (arrow, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (box.getLocalBounds().reduced (box.getHeight() / 2, 1).withTrimmedRight (box.getHeight() / 3));
    label.setFont (getComboBoxFont (box));
}

juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox& b) { return font (juce::jlimit (9.f, 18.f, (float) b.getHeight() * 0.42f)); }
juce::Font LookAndFeel::getPopupMenuFont() { return font (15.f); }
juce::Font LookAndFeel::getLabelFont (juce::Label& l) { return font (juce::jlimit (9.f, 22.f, (float) l.getHeight() * 0.7f)); }

void LookAndFeel::drawLabel (juce::Graphics& g, juce::Label& l)
{
    g.fillAll (l.findColour (juce::Label::backgroundColourId));
    if (l.isBeingEdited()) return;
    g.setColour (l.findColour (juce::Label::textColourId).withMultipliedAlpha (l.isEnabled() ? 1.f : 0.5f));
    if (auto* cb = dynamic_cast<juce::ComboBox*> (l.getParentComponent())) g.setFont (getComboBoxFont (*cb));   // texte d'une liste
    else g.setFont (getLabelFont (l));
    const auto area = getLabelBorderSize (l).subtractedFrom (l.getLocalBounds());
    g.drawFittedText (lower (l.getText()), area, l.getJustificationType(),
                      juce::jmax (1, (int) ((float) area.getHeight() / g.getCurrentFont().getHeight())), l.getMinimumHorizontalScale());
}

void LookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool sep, bool active, bool hl,
                                     bool ticked, bool sub, const juce::String& t, const juce::String& sc,
                                     const juce::Drawable* icon, const juce::Colour* tc)
{
    LookAndFeel_V4::drawPopupMenuItem (g, area, sep, active, hl, ticked, sub, lower (t), sc, icon, tc);
}

void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    auto r = juce::Rectangle<float> ((float) w, (float) h);
    g.setColour (juce::Colour (0xff0e0e11));
    g.fillRoundedRectangle (r, 6.f);
    g.setColour (juce::Colour (0xff2e2e35));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.f, 1.f);
    g.setColour (text);
    g.setFont (font (14.f));
    g.drawFittedText (lower (t), r.reduced (10.f, 6.f).toNearestInt(), juce::Justification::centredLeft, 4, 0.9f);
}

juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    const float sw = juce::GlyphArrangement::getStringWidth (font (14.f), lower (tip));
    const int w = juce::jmin (360, juce::roundToInt (sw) + 24);
    const int lines = juce::jmax (1, (int) std::ceil (sw / 336.f));
    const int h = 14 + lines * 18;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
}

//==============================================================================
void FineSlider::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) { juce::Slider::mouseDown (e); return; }
    juce::PopupMenu m;
    m.addSectionHeader (getProperties()["title"].toString());
    m.addItem (1, i18n::tr ("menu.typeValue"));
    m.addItem (2, i18n::tr ("menu.defaultValue") + " (" + getTextFromValue (defaultValue) + ")", std::abs (getValue() - defaultValue) > 1.0e-9);
    juce::Component::SafePointer<FineSlider> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        if (r == 1) safe->enterValue();
        else if (r == 2) safe->setValue (safe->defaultValue, juce::sendNotificationSync);
    });
}

void FineSlider::enterValue()
{
    auto* w = new juce::AlertWindow (getProperties()["title"].toString(), i18n::tr ("menu.exactValue"), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("v", getTextFromValue (getValue()));
    w->addButton (i18n::tr ("ok"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (i18n::tr ("cancel"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<FineSlider> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
    {
        if (r != 1 || safe == nullptr) return;
        const double v = safe->getValueFromText (w->getTextEditorContents ("v").replaceCharacter (',', '.'));
        safe->setValue (safe->snapValue (juce::jlimit (safe->getMinimum(), safe->getMaximum(), v), juce::Slider::notDragging), juce::sendNotificationSync);
    }), true);
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& stableName)
    : paramId (id), title (stableName)
{
    setName (stableName);       // identifiant du hub (inchange depuis 1.x)
    setComponentID (id);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setMouseDragSensitivity (220);
    slider.setPopupMenuEnabled (false);
    rep.c = this;
    slider.addListener (&rep);
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (auto* prm = s.getParameter (id))
    {
        slider.defaultValue = prm->convertFrom0to1 (prm->getDefaultValue());
        slider.setDoubleClickReturnValue (true, slider.defaultValue);
    }
    setTexts (stableName, {});
}

void Knob::setTexts (const juce::String& t, const juce::String& tip)
{
    title = t;
    slider.getProperties().set ("title", t);
    getProperties().set ("title", t);
    slider.setTooltip (tip);
    setTooltip (tip);
    repaint();
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (juce::jmax (24, getHeight() * 2 / 9));
    slider.setBounds (r);
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().removeFromBottom (juce::jmax (24, getHeight() * 2 / 9));
    const float lh = (float) r.getHeight() * 0.5f;
    g.setColour (text.withAlpha (0.9f));
    g.setFont (font (juce::jlimit (8.f, 14.f, lh * 0.82f)));
    g.drawFittedText (lower (title), r.removeFromTop ((int) lh), juce::Justification::centredBottom, 1, 0.75f);
    g.setColour (slider.isMouseButtonDown() ? text : dim);   // la valeur s'allume pendant le reglage
    g.setFont (font (juce::jlimit (7.5f, 12.f, lh * 0.7f)));
    g.drawFittedText (lower (slider.getTextFromValue (slider.getValue())), r, juce::Justification::centredTop, 1, 0.75f);
}

//==============================================================================
Segmented::Segmented (juce::AudioProcessorValueTreeState& s, const juce::String& id, int cols) : columns (cols)
{
    auto* prm = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id));
    jassert (prm != nullptr);
    setComponentID (id);
    setName (prm->getName (40));
    for (int i = 0; i < prm->choices.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (prm->choices[i]));
        b->setColour (juce::TextButton::buttonOnColourId, accent);
        b->onClick = [this, i] { attachment->setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    attachment = std::make_unique<juce::ParameterAttachment> (*prm, [this] (float v)
    {
        const int idx = juce::roundToInt (v);
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
    });
    attachment->sendInitialUpdate();
}

void Segmented::setTip (const juce::String& tip, const juce::String& title)
{
    for (auto* b : buttons) { b->setTooltip (tip); b->getProperties().set ("title", title); }
}

void Segmented::resized()
{
    const int n = buttons.size();
    if (n == 0) return;
    const int cols = columns > 0 ? columns : n;
    const int rows = (n + cols - 1) / cols;
    const int w = getWidth() / cols, h = getHeight() / juce::jmax (1, rows);
    for (int i = 0; i < n; ++i)
        buttons[i]->setBounds ((i % cols) * w, (i / cols) * h, w, h);
}

Pill::Pill (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& stableName)
{
    setComponentID (id);
    setName (stableName);
    button.setClickingTogglesState (true);
    button.setColour (juce::TextButton::buttonOnColourId, accent);
    addAndMakeVisible (button);
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, id, button);
    setTexts (stableName, {});
}

void Pill::setTexts (const juce::String& label, const juce::String& tip)
{
    button.setButtonText (label);
    button.setTooltip (tip);
    button.getProperties().set ("title", label);
}

//==============================================================================
void HelpLine::show (const juce::String& t, const juce::String& v, const juce::String& x)
{
    if (t == title && v == value && x == text) return;
    title = t; value = v; text = x;
    repaint();
}

void HelpLine::paint (juce::Graphics& g)
{
    using namespace juce;
    auto r = getLocalBounds().toFloat();
    auto a = r.reduced (4.f, 0.f);
    const float h = r.getHeight();
    if (title.isEmpty() && text.isEmpty())
    {
        g.setColour (dim);
        g.setFont (font (h * 0.42f));
        g.drawFittedText (lower (idleText), a.toNearestInt(), Justification::centredLeft, 1, 0.7f);
        return;
    }
    g.setFont (font (h * 0.44f));
    g.setColour (accent);
    const auto t = lower (title);
    const float tw = GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 12.f;
    g.drawText (t, a.removeFromLeft (tw), Justification::centredLeft);
    if (value.isNotEmpty())
    {
        g.setColour (venom::text);
        const auto v = lower (value);
        const float vw = GlyphArrangement::getStringWidth (g.getCurrentFont(), v) + 16.f;
        g.drawText (v, a.removeFromLeft (vw), Justification::centredLeft);
    }
    g.setColour (dim);
    g.setFont (font (h * 0.4f));
    g.drawFittedText (lower (text), a.toNearestInt(), Justification::centredLeft, 1, 0.6f);
}
}
