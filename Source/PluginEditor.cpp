#include "PluginEditor.h"

using namespace juce;
using namespace hitr;
using i18n::tr;

String hui::u (const char* s) { return String::fromUTF8 (s); }

void hui::glowBlob (Graphics& g, Colour col, float x, float y, float rad)
{
    g.setGradientFill (ColourGradient (col, x, y, col.withAlpha (0.f), x + rad, y, true));
    g.fillEllipse (x - rad, y - rad, rad * 2.f, rad * 2.f);
}
using hui::glowBlob;
using hui::u;

static float param (HitrProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
static int currentModeIndex (HitrProcessor& p) { return jlimit (0, numModes - 1, (int) param (p, "mode")); }
static const Mode& currentMode (HitrProcessor& p) { return modes()[(size_t) currentModeIndex (p)]; }
static int layerIndex (HitrProcessor& p, int n)   // couche 2 ou 3 -> index de substance, -1 si vide
{
    const int v = (int) param (p, n == 2 ? "mode2" : "mode3") - 1;
    return (v >= 0 && v < numModes && v != currentModeIndex (p)) ? v : -1;
}

//==============================================================================
ModeTile::ModeTile (int i) : Button (String (i)), index (i) {}

void ModeTile::mouseDown (const MouseEvent& e)
{
    layerGesture = e.mods.isPopupMenu() || e.mods.isShiftDown();
    if (layerGesture)
    {
        if (onPick) onPick (true);
        return;
    }
    Button::mouseDown (e);
}

// pendant un clic droit, le moindre glissé repasserait le bouton en "enfoncé" et le
// relâchement déclencherait un clic normal (qui remplaçait la substance principale)
void ModeTile::mouseDrag (const MouseEvent& e)
{
    if (! layerGesture) Button::mouseDrag (e);
}

void ModeTile::mouseUp (const MouseEvent& e)
{
    if (layerGesture)
    {
        layerGesture = false;
        repaint();
        return;
    }
    Button::mouseUp (e);
}

// 2.0 : tuile VENOM (matière noire, pastille arrondie) ; la couleur de la substance reste l'indicateur
void ModeTile::paintButton (Graphics& g, bool hover, bool down)
{
    const auto& m = modes()[(size_t) index];
    const Colour c (m.c1), c2 (m.c2);
    auto r = getLocalBounds().toFloat().reduced (2.5f);
    const float rad = jmin (8.f, r.getHeight() * 0.3f);

    if (role == 1)
    {
        glowBlob (g, c.withAlpha (0.22f), r.getCentreX(), r.getCentreY(), r.getWidth() * 0.6f);
        g.setGradientFill (ColourGradient (c, r.getX(), r.getY(), c2.interpolatedWith (c, 0.4f), r.getRight(), r.getBottom(), false));
        g.fillRoundedRectangle (r, rad);
    }
    else
    {
        g.setColour (Colour (0xff0e0e11).brighter (hover ? 0.22f : 0.f));
        g.fillRoundedRectangle (r, rad);
        g.setColour (role >= 2 ? c : (hover ? c.withAlpha (0.7f) : Colour (0xff2e2e35)));
        g.drawRoundedRectangle (r.reduced (0.5f), rad, role >= 2 ? 1.6f : 1.f);
        // point de couleur de la substance
        const float d = jmax (4.f, r.getHeight() * 0.11f);
        g.setColour (c.withAlpha (role >= 2 || hover ? 1.f : 0.75f));
        g.fillEllipse (r.getX() + d * 1.1f, r.getY() + d * 1.1f, d, d);
        if (role >= 2)
        {
            const float bs = jmax (12.f, r.getHeight() * 0.3f);
            auto badge = Rectangle<float> (bs, bs).withPosition (r.getRight() - bs - 3.f, r.getY() + 3.f);
            g.setColour (c);
            g.fillEllipse (badge);
            g.setColour (c.getPerceivedBrightness() > 0.55f ? Colours::black : Colours::white);
            g.setFont (venom::font (bs * 0.62f, true));
            g.drawText (String (role), badge, Justification::centred);
        }
    }
    if (down) { g.setColour (Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (r, rad); }
    const bool dark = role == 1 && c.getPerceivedBrightness() > 0.6f;
    g.setColour (role == 1 ? (dark ? Colour (0xff050507) : Colours::white) : venom::text.withAlpha (0.88f));
    g.setFont (venom::font (jlimit (9.f, 15.f, r.getHeight() * 0.27f)));
    g.drawFittedText (venom::lower (i18n::modeShort (index)), r.reduced (5.f, 2.f).toNearestInt(), Justification::centred, 1, 0.65f);
}

//==============================================================================
LayerChip::LayerChip (HitrProcessor& p, int n) : proc (p), num (n)
{
    setName ("layer" + String (n));
    blend.setSliderStyle (Slider::LinearHorizontal);
    blend.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    addAndMakeVisible (blend);
    att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, n == 2 ? "blend2" : "blend3", blend);
    removeBtn.onClick = [this] { proc.undo.beginNewTransaction(); proc.setParam (num == 2 ? "mode2" : "mode3", 0.f); };
    removeBtn.getProperties().set ("keepCase", true);
    addAndMakeVisible (removeBtn);
    applyLanguage();
    refresh (true);
}

void LayerChip::applyLanguage()
{
    blend.setTooltip (tr ("layer.blend.tip"));
    blend.getProperties().set ("title", tr ("layer.blend"));
    removeBtn.setTooltip (tr ("layer.remove.tip"));
    removeBtn.getProperties().set ("title", tr ("layer.remove"));
    repaint();
}

void LayerChip::refresh (bool force)
{
    const int idx = layerIndex (proc, num);
    if (idx == shown && ! force) return;
    shown = idx;
    blend.setVisible (idx >= 0);
    removeBtn.setVisible (idx >= 0);
    if (idx >= 0)
    {
        const Colour c (modes()[(size_t) idx].c1);
        blend.setColour (Slider::thumbColourId, c);
        removeBtn.setColour (TextButton::buttonOnColourId, c);
    }
    repaint();
}

void LayerChip::resized()
{
    auto r = getLocalBounds().reduced (4);
    removeBtn.setBounds (r.removeFromRight (r.getHeight()).reduced (1));
    blend.setBounds (r.removeFromRight (r.getWidth() * 45 / 100).reduced (4, 0));
}

void LayerChip::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.f);
    const float rad = r.getHeight() * 0.5f;
    const int idx = layerIndex (proc, num);
    if (idx < 0)
    {
        Path p;
        p.addRoundedRectangle (r, rad);
        Path dashed;
        const float dash[] = { 4.f, 4.f };
        PathStrokeType (1.f).createDashedStroke (dashed, p, dash, 2);
        g.setColour (venom::dim.withAlpha (0.6f));
        g.fillPath (dashed);
        g.setFont (venom::font (jlimit (9.f, 14.f, r.getHeight() * 0.34f)));
        g.drawFittedText (venom::lower (tr ("layer.empty").replace ("%1", String (num))), r.reduced (14.f, 2.f).toNearestInt(),
                          Justification::centred, 1, 0.6f);
        return;
    }
    const Colour c (modes()[(size_t) idx].c1);
    g.setColour (Colour (0xff0e0e11));
    g.fillRoundedRectangle (r, rad);
    g.setColour (c.withAlpha (0.85f));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.2f);
    const float d = r.getHeight() * 0.28f;
    g.setColour (c);
    g.fillEllipse (Rectangle<float> (d, d).withCentre ({ r.getX() + rad, r.getCentreY() }));
    g.setColour (venom::text);
    g.setFont (venom::font (jlimit (9.f, 14.f, r.getHeight() * 0.36f)));
    auto text = r.withTrimmedLeft (rad + d).withRight (blend.getX() - 4.f);
    g.drawFittedText (venom::lower ("+ " + i18n::modeName (idx)), text.toNearestInt(), Justification::centredLeft, 1, 0.6f);
}

//==============================================================================
//  TRIP VIEW (code de 1.2 conservé : seuls les textes passent par les langues)
//==============================================================================
//==============================================================================
namespace
{
struct Ctx
{
    Graphics& g;
    Rectangle<float> r;
    float t, lv, dose;
    Colour c[3];
    float cx() const { return r.getCentreX(); }
    float cy() const { return r.getCentreY(); }
    float maxR() const { return std::hypot (r.getWidth(), r.getHeight()) * 0.5f; }
};

void drawSmoke (Ctx& k)
{
    for (int i = 0; i < 14; ++i)
    {
        const float fi = (float) i;
        const float x = k.r.getX() + k.r.getWidth() * (0.5f + 0.45f * std::sin (k.t * 0.07f * (fi * 0.3f + 1.f) + fi * 1.7f));
        const float y = k.r.getY() + k.r.getHeight() * (0.5f + 0.42f * std::cos (k.t * 0.05f * (fi * 0.25f + 1.f) + fi));
        const float rad = jmin (k.r.getWidth(), k.r.getHeight()) * (0.28f + 0.14f * std::sin (k.t * 0.1f + fi)) * (1.f + k.lv * 0.5f);
        glowBlob (k.g, k.c[i % 3].withAlpha (0.10f + 0.16f * k.dose), x, y, rad);
    }
}
void drawTunnel (Ctx& k)
{
    const float cx = k.cx() + std::sin (k.t * 0.3f) * k.r.getWidth() * 0.06f;
    const float cy = k.cy() + std::cos (k.t * 0.23f) * k.r.getHeight() * 0.05f;
    const int n = 26;
    for (int i = 0; i < n; ++i)
    {
        const float z = std::fmod ((float) i / (float) n + k.t * 0.07f, 1.f);
        const float rad = std::pow (z, 2.3f) * k.maxR() * 1.5f;
        const float squash = 1.f + 0.12f * std::sin (k.t * 0.8f + (float) i);
        k.g.setColour (k.c[i % 3].withAlpha (jmin (1.f, z * 1.2f) * (0.4f + 0.5f * k.dose)));
        k.g.drawEllipse (cx - rad * squash, cy - rad / squash, rad * 2.f * squash, rad * 2.f / squash, 1.f + z * 7.f + k.lv * 3.f);
    }
    glowBlob (k.g, k.c[2].withAlpha (0.6f), cx, cy, 40.f + k.lv * 60.f);
    glowBlob (k.g, Colours::black, cx, cy, 22.f);
}
void drawKaleido (Ctx& k)
{
    const float R = jmin (k.r.getWidth(), k.r.getHeight()) * 0.55f;
    const float hue = k.t * 0.04f;
    const int n = 12;
    for (int layer = 0; layer < 4; ++layer)
    {
        const float dir = (layer % 2) ? 1.f : -1.f;
        const float len = R * (0.35f + 0.22f * (float) layer) * (1.f + 0.18f * std::sin (k.t * 0.9f + (float) layer) + k.lv * 0.25f);
        for (int i = 0; i < n; ++i)
        {
            const float ang = (float) i * MathConstants<float>::twoPi / (float) n + dir * k.t * 0.12f + (float) layer * 0.26f;
            Path petal;
            petal.addEllipse (-len * 0.09f, -len, len * 0.18f, len);
            k.g.setColour (k.c[(size_t) ((i + layer) % 3)].withRotatedHue (hue + (float) layer * 0.07f).withAlpha (0.22f + 0.2f * k.dose));
            k.g.fillPath (petal, AffineTransform::rotation (ang).translated (k.cx(), k.cy()));
        }
    }
    glowBlob (k.g, Colours::white.withAlpha (0.5f), k.cx(), k.cy(), 30.f + k.lv * 50.f);
}
void drawWaves (Ctx& k)
{
    const int lines = 18;
    for (int i = 0; i < lines; ++i)
    {
        Path p;
        const float baseY = k.r.getY() + k.r.getHeight() * ((float) i + 0.5f) / (float) lines;
        const float amp = k.r.getHeight() * (0.03f + 0.05f * k.dose) * (1.f + k.lv);
        bool first = true;
        for (float x = k.r.getX() - 20.f; x <= k.r.getRight() + 20.f; x += 8.f)
        {
            const float y = baseY + amp * std::sin (x * 0.012f + k.t * 1.1f + (float) i * 0.5f)
                                  + amp * 0.6f * std::sin (x * 0.004f - k.t * 0.5f + (float) i);
            if (first) { p.startNewSubPath (x, y); first = false; } else p.lineTo (x, y);
        }
        k.g.setColour (k.c[i % 3].withAlpha (0.18f));
        k.g.strokePath (p, PathStrokeType (10.f + k.lv * 8.f, PathStrokeType::curved));
        k.g.setColour (k.c[i % 3].withAlpha (0.65f));
        k.g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved));
    }
}
void drawGeometry (Ctx& k)
{
    const float R = jmin (k.r.getWidth(), k.r.getHeight()) * 0.5f;
    for (int layer = 0; layer < 9; ++layer)
    {
        const int sides = 3 + layer % 4;
        const float rad = R * (0.12f + 0.11f * (float) layer) * (1.f + 0.07f * std::sin (k.t * 2.f + (float) layer) + k.lv * 0.25f);
        const float rot = k.t * (0.15f + 0.05f * (float) layer) * ((layer % 2) ? -1.f : 1.f);
        Path poly, star;
        for (int s = 0; s <= sides; ++s)
        {
            const float a = rot + (float) s * MathConstants<float>::twoPi / (float) sides;
            const Point<float> pt (k.cx() + rad * std::cos (a), k.cy() + rad * std::sin (a));
            if (s == 0) poly.startNewSubPath (pt); else poly.lineTo (pt);
            star.startNewSubPath (k.cx(), k.cy());
            star.lineTo (pt);
        }
        k.g.setColour (k.c[layer % 3].withAlpha (0.12f));
        k.g.strokePath (star, PathStrokeType (1.f));
        k.g.setColour (k.c[layer % 3].withAlpha (0.25f));
        k.g.strokePath (poly, PathStrokeType (7.f));
        k.g.setColour (k.c[layer % 3].withAlpha (0.9f));
        k.g.strokePath (poly, PathStrokeType (1.5f));
    }
}
void drawPulse (Ctx& k)
{
    const int n = 9;
    for (int i = 0; i < n; ++i)
    {
        const float ph = std::fmod (k.t * 0.45f + (float) i / (float) n, 1.f);
        const float rad = ph * k.maxR() * 1.2f;
        k.g.setColour (k.c[i % 3].withAlpha ((1.f - ph) * (0.35f + 0.4f * k.dose)));
        k.g.drawEllipse (k.cx() - rad, k.cy() - rad, rad * 2.f, rad * 2.f, 2.f + 12.f * (1.f - ph));
    }
    const float beat = std::pow (0.5f + 0.5f * std::sin (k.t * MathConstants<float>::twoPi * 2.f), 4.f);
    glowBlob (k.g, k.c[0].withAlpha (0.7f), k.cx(), k.cy(), 50.f + 60.f * beat + k.lv * 80.f);
    glowBlob (k.g, k.c[1].withAlpha (0.4f), k.cx(), k.cy(), 140.f + k.lv * 120.f);
}
void drawStrobe (Ctx& k)
{
    for (int i = 0; i < 48; ++i)
    {
        const float fi = (float) i;
        const float x = k.r.getX() + std::fmod (fi * 37.3f + k.t * 260.f * (float) (i % 3 + 1), k.r.getWidth());
        const float on = std::sin (fi * 12.9f + k.t * 22.f);
        if (on < 0.2f) continue;
        k.g.setColour ((i % 4 == 0 ? k.c[2] : k.c[i % 2]).withAlpha (on * (0.3f + 0.5f * k.dose)));
        k.g.fillRect (x, k.r.getY(), 1.f + (float) (i % 3) * 1.5f, k.r.getHeight());
    }
    const float scanY = k.r.getY() + std::fmod (k.t * 420.f, k.r.getHeight());
    k.g.setColour (Colours::white.withAlpha (0.6f));
    k.g.fillRect (k.r.getX(), scanY, k.r.getWidth(), 2.f);
    k.g.setColour (k.c[0].withAlpha (jmin (0.45f, k.lv * 0.9f)));
    k.g.fillRect (k.r);
}
void drawGlitch (Ctx& k)
{
    Random rng ((int64) (k.t * 12.0));
    for (int i = 0; i < 40; ++i)
    {
        const float w = rng.nextFloat() * k.r.getWidth() * 0.4f;
        const float h = 2.f + rng.nextFloat() * k.r.getHeight() * 0.12f;
        const float x = k.r.getX() + rng.nextFloat() * k.r.getWidth() - w * 0.3f;
        const float y = k.r.getY() + rng.nextFloat() * k.r.getHeight();
        k.g.setColour (k.c[(size_t) rng.nextInt (3)].withAlpha (0.2f + 0.45f * rng.nextFloat() * k.dose));
        k.g.fillRect (x, y, w, h);
        k.g.setColour (Colour (0xffff0040).withAlpha (0.25f));
        k.g.fillRect (x + 6.f, y, w * 0.6f, 1.f);
        k.g.setColour (Colour (0xff00e5ff).withAlpha (0.25f));
        k.g.fillRect (x - 6.f, y + h, w * 0.6f, 1.f);
    }
    for (int i = 0; i < 400; ++i)
    {
        k.g.setColour (Colours::white.withAlpha (rng.nextFloat() * 0.35f));
        k.g.fillRect (k.r.getX() + rng.nextFloat() * k.r.getWidth(), k.r.getY() + rng.nextFloat() * k.r.getHeight(), 1.5f, 1.5f);
    }
}
void drawMelt (Ctx& k)
{
    const int cols = 34;
    const float cw = k.r.getWidth() / (float) cols;
    for (int i = 0; i < cols; ++i)
    {
        const float fi = (float) i;
        const float len = k.r.getHeight() * (0.25f + 0.45f * (0.5f + 0.5f * std::sin (k.t * 0.35f + fi * 0.7f)))
                          * (0.7f + 0.3f * k.dose) * (1.f + k.lv * 0.3f);
        const float x = k.r.getX() + fi * cw;
        const auto col = k.c[i % 3];
        k.g.setGradientFill (ColourGradient (col.withAlpha (0.85f), x, k.r.getY(), col.withAlpha (0.05f), x, k.r.getY() + len, false));
        k.g.fillRoundedRectangle (x, k.r.getY() - cw, cw + 1.f, len + cw, cw * 0.5f);
        glowBlob (k.g, col.withAlpha (0.6f), x + cw * 0.5f, k.r.getY() + len, cw * 0.9f);
    }
}
void drawRays (Ctx& k)
{
    const int n = 36;
    const float R = k.maxR() * 1.3f;
    for (int i = 0; i < n; ++i)
    {
        const float a = (float) i * MathConstants<float>::twoPi / (float) n + k.t * 0.12f;
        const float half = MathConstants<float>::pi / (float) n * (0.5f + 0.3f * std::sin (k.t + (float) i));
        Path ray;
        ray.startNewSubPath (k.cx(), k.cy());
        ray.lineTo (k.cx() + R * std::cos (a - half), k.cy() + R * std::sin (a - half));
        ray.lineTo (k.cx() + R * std::cos (a + half), k.cy() + R * std::sin (a + half));
        ray.closeSubPath();
        k.g.setColour (k.c[i % 2].withAlpha (0.16f + 0.2f * k.dose));
        k.g.fillPath (ray);
    }
    glowBlob (k.g, k.c[2].withAlpha (0.9f), k.cx(), k.cy(), 70.f + k.lv * 90.f);
    glowBlob (k.g, k.c[0].withAlpha (0.4f), k.cx(), k.cy(), 180.f);
}
void drawVortex (Ctx& k)
{
    const int arms = 6;
    for (int a = 0; a < arms; ++a)
    {
        Path p;
        for (int s = 0; s < 140; ++s)
        {
            const float fs = (float) s;
            const float th = fs * 0.075f + (float) a * MathConstants<float>::twoPi / (float) arms + k.t * 0.6f;
            const float rad = 3.f * std::exp (fs * 0.034f) * (1.f + k.lv * 0.2f);
            const float x = k.cx() + rad * std::cos (th), y = k.cy() + rad * std::sin (th);
            if (s == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        k.g.setColour (k.c[a % 3].withAlpha (0.2f));
        k.g.strokePath (p, PathStrokeType (14.f, PathStrokeType::curved, PathStrokeType::rounded));
        k.g.setColour (k.c[a % 3].withAlpha (0.8f));
        k.g.strokePath (p, PathStrokeType (2.f + k.dose * 2.f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    glowBlob (k.g, Colours::black, k.cx(), k.cy(), 26.f);
}
// 1.2 : aurore boréale
void drawAurora (Ctx& k)
{
    for (int c = 0; c < 6; ++c)
    {
        Path p;
        const float baseY = k.r.getY() + k.r.getHeight() * (0.15f + 0.1f * (float) c);
        p.startNewSubPath (k.r.getX(), k.r.getBottom());
        for (float x = k.r.getX(); x <= k.r.getRight() + 10.f; x += 10.f)
        {
            const float y = baseY + 30.f * std::sin (x * 0.008f + k.t * (0.4f + 0.1f * (float) c) + (float) c)
                                  + 14.f * std::sin (x * 0.021f - k.t * 0.7f) * (1.f + k.lv);
            p.lineTo (x, y);
        }
        p.lineTo (k.r.getRight(), k.r.getBottom());
        p.closeSubPath();
        const auto col = k.c[c % 3];
        k.g.setGradientFill (ColourGradient (col.withAlpha (0.35f * (0.5f + 0.5f * k.dose)), 0, baseY - 30.f,
                                             col.withAlpha (0.0f), 0, baseY + k.r.getHeight() * 0.45f, false));
        k.g.fillPath (p);
    }
}
// 1.2 : grille qui se déforme
void drawLattice (Ctx& k)
{
    const int nx = 22, ny = 12;
    auto pt = [&] (int i, int j)
    {
        const float u0 = (float) i / (float) (nx - 1), v0 = (float) j / (float) (ny - 1);
        const float dx = 18.f * std::sin (v0 * 6.f + k.t * 1.3f) * (0.5f + k.dose) * (1.f + k.lv);
        const float dy = 14.f * std::cos (u0 * 7.f - k.t * 1.1f) * (0.5f + k.dose);
        return Point<float> (k.r.getX() + u0 * k.r.getWidth() + dx, k.r.getY() + v0 * k.r.getHeight() + dy);
    };
    for (int j = 0; j < ny; ++j)
    {
        Path p;
        for (int i = 0; i < nx; ++i) { auto q = pt (i, j); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); }
        k.g.setColour (k.c[j % 3].withAlpha (0.55f));
        k.g.strokePath (p, PathStrokeType (1.3f, PathStrokeType::curved));
    }
    for (int i = 0; i < nx; ++i)
    {
        Path p;
        for (int j = 0; j < ny; ++j) { auto q = pt (i, j); if (j == 0) p.startNewSubPath (q); else p.lineTo (q); }
        k.g.setColour (k.c[(i + 1) % 3].withAlpha (0.35f));
        k.g.strokePath (p, PathStrokeType (1.f, PathStrokeType::curved));
    }
    for (int i = 0; i < nx; i += 3)
        for (int j = 0; j < ny; j += 2)
        {
            auto q = pt (i, j);
            glowBlob (k.g, k.c[2].withAlpha (0.4f * (0.5f + 0.5f * std::sin (k.t * 3.f + (float) (i + j)))), q.x, q.y, 9.f);
        }
}
// 1.2 : mandala
void drawMandala (Ctx& k)
{
    const float R = jmin (k.r.getWidth(), k.r.getHeight()) * 0.5f;
    const int counts[] = { 6, 10, 14, 18, 24 };
    for (int ring = 0; ring < 5; ++ring)
    {
        const int n = counts[ring];
        const float rad = R * (0.18f + 0.17f * (float) ring) * (1.f + 0.05f * std::sin (k.t * 1.5f + (float) ring) + k.lv * 0.15f);
        const float rot = k.t * 0.1f * ((ring % 2) ? -1.f : 1.f) * (1.f + 0.3f * (float) ring);
        for (int i = 0; i < n; ++i)
        {
            const float a = rot + (float) i * MathConstants<float>::twoPi / (float) n;
            Path petal;
            const float pl = R * 0.16f, pw = pl * 0.45f;
            petal.addEllipse (-pw * 0.5f, -pl * 0.5f, pw, pl);
            const auto tr = AffineTransform::rotation (a + MathConstants<float>::halfPi)
                                .translated (k.cx() + rad * std::cos (a), k.cy() + rad * std::sin (a));
            k.g.setColour (k.c[(size_t) ((ring + i) % 3)].withAlpha (0.25f + 0.2f * k.dose));
            k.g.fillPath (petal, tr);
            k.g.setColour (k.c[(size_t) ((ring + 1) % 3)].withAlpha (0.7f));
            k.g.strokePath (petal, PathStrokeType (1.f), tr);
        }
        k.g.setColour (k.c[ring % 3].withAlpha (0.3f));
        k.g.drawEllipse (k.cx() - rad, k.cy() - rad, rad * 2.f, rad * 2.f, 1.f);
    }
    glowBlob (k.g, k.c[2].withAlpha (0.8f), k.cx(), k.cy(), 26.f + k.lv * 30.f);
}
// 1.2 : pluie et ondes
void drawRain (Ctx& k)
{
    Random rng (31);
    for (int i = 0; i < 90; ++i)
    {
        const float x = k.r.getX() + rng.nextFloat() * k.r.getWidth();
        const float sp = 80.f + rng.nextFloat() * 160.f;
        const float len = 20.f + rng.nextFloat() * 50.f;
        const float y = k.r.getY() - len + std::fmod (rng.nextFloat() * k.r.getHeight() + k.t * sp, k.r.getHeight() + len);
        k.g.setGradientFill (ColourGradient (k.c[i % 3].withAlpha (0.0f), x, y, k.c[i % 3].withAlpha (0.7f), x, y + len, false));
        k.g.fillRect (x, y, 1.4f, len);
    }
    for (int i = 0; i < 7; ++i)
    {
        const float ph = std::fmod (k.t * 0.35f + (float) i / 7.f, 1.f);
        const float x = k.r.getX() + k.r.getWidth() * (0.1f + 0.8f * std::fmod ((float) i * 0.37f, 1.f));
        const float y = k.r.getBottom() - k.r.getHeight() * 0.18f;
        const float rad = ph * 90.f * (1.f + k.lv);
        k.g.setColour (k.c[i % 3].withAlpha ((1.f - ph) * 0.6f));
        k.g.drawEllipse (x - rad, y - rad * 0.3f, rad * 2.f, rad * 0.6f, 1.5f);
    }
}
void drawFarLayer (Ctx& k)
{
    Random rng (4242);
    for (int i = 0; i < 140; ++i)
    {
        const float x = k.r.getX() + std::fmod (rng.nextFloat() * k.r.getWidth() + k.t * (4.f + rng.nextFloat() * 6.f), k.r.getWidth());
        const float y = k.r.getY() + rng.nextFloat() * k.r.getHeight();
        const float tw = 0.4f + 0.6f * (0.5f + 0.5f * std::sin (k.t * (1.5f + rng.nextFloat() * 4.f) + (float) i));
        const float s = 0.8f + rng.nextFloat() * 1.4f;
        k.g.setColour (k.c[i % 3].interpolatedWith (Colours::white, 0.6f).withAlpha (tw * 0.55f));
        k.g.fillEllipse (x, y, s, s);
    }
}
void drawNearLayer (Ctx& k)
{
    Random rng (777);
    for (int i = 0; i < 10; ++i)
    {
        const float sp = 10.f + rng.nextFloat() * 25.f;
        const float x = k.r.getX() - 60.f + std::fmod (rng.nextFloat() * (k.r.getWidth() + 120.f) + k.t * sp, k.r.getWidth() + 120.f);
        const float y = k.r.getY() + k.r.getHeight() * (0.1f + 0.8f * rng.nextFloat()) + std::sin (k.t * 0.6f + (float) i) * 12.f;
        const float rad = 14.f + rng.nextFloat() * 34.f + k.lv * 10.f;
        glowBlob (k.g, k.c[i % 3].withAlpha (0.10f + 0.10f * k.dose), x, y, rad);
        k.g.setColour (k.c[i % 3].withAlpha (0.08f));
        k.g.drawEllipse (x - rad * 0.6f, y - rad * 0.6f, rad * 1.2f, rad * 1.2f, 1.f);
    }
}
void drawVisual (Ctx& k, Visual v)
{
    switch (v)
    {
        case Visual::Smoke:    drawSmoke (k); break;
        case Visual::Tunnel:   drawTunnel (k); break;
        case Visual::Kaleido:  drawKaleido (k); break;
        case Visual::Waves:    drawWaves (k); break;
        case Visual::Geometry: drawGeometry (k); break;
        case Visual::Pulse:    drawPulse (k); break;
        case Visual::Strobe:   drawStrobe (k); break;
        case Visual::Glitch:   drawGlitch (k); break;
        case Visual::Melt:     drawMelt (k); break;
        case Visual::Rays:     drawRays (k); break;
        case Visual::Vortex:   drawVortex (k); break;
        case Visual::Aurora:   drawAurora (k); break;
        case Visual::Lattice:  drawLattice (k); break;
        case Visual::Mandala:  drawMandala (k); break;
        case Visual::Rain:     drawRain (k); break;
    }
}
} // namespace

void TripView::mouseMove (const MouseEvent& e)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    mouseTarget = { (e.position.x - c.x) / jmax (1.f, (float) getWidth()), (e.position.y - c.y) / jmax (1.f, (float) getHeight()) };
}

void TripView::timerCallback()
{
    const bool sober = param (proc, "sobriety") > 0.5f;
    const bool od = param (proc, "overdose") > 0.5f;
    const float speed = param (proc, "trip") * (od ? 1.8f : 1.f) * (sober ? 0.08f : 1.f);
    t += (1.0 / 40.0) * (double) speed;
    level += (jmin (1.f, proc.outputLevel.load() * 4.f) - level) * 0.25f;
    parallax += (mouseTarget - parallax) * 0.08f;
    if (isShowing()) repaint();   // 2.0 : rien a dessiner quand la fenetre est cachee
}

void TripView::paint (Graphics& g)
{
    const auto& m = currentMode (proc);
    const int idx = currentModeIndex (proc);
    const float dose = param (proc, "dose");
    const bool od = param (proc, "overdose") > 0.5f;
    const bool sober = param (proc, "sobriety") > 0.5f;
    const float doseV = jmin (1.5f, dose * (od ? 1.6f : 1.f));
    auto r = getLocalBounds().toFloat();

    g.fillAll (Colour (0xff020305));
    const Point<float> shake = od ? Point<float> ((rng.nextFloat() - 0.5f) * 10.f * (0.4f + level), (rng.nextFloat() - 0.5f) * 8.f * (0.4f + level)) : Point<float>();

    auto layer = [&] (float depth, const Mode& md, float alpha, auto&& fn)
    {
        Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (getLocalBounds());
        const float ox = -parallax.x * depth * 40.f + shake.x * depth, oy = -parallax.y * depth * 26.f + shake.y * depth;
        const float zoom = 1.f + depth * 0.04f + level * 0.03f * depth;
        g.addTransform (AffineTransform::scale (zoom, zoom, r.getCentreX(), r.getCentreY()).translated (ox, oy));
        if (alpha < 0.999f) g.beginTransparencyLayer (alpha);
        Ctx k { g, r, (float) t, level, doseV, { Colour (md.c1), Colour (md.c2), Colour (md.c3) } };
        fn (k);
        if (alpha < 0.999f) g.endTransparencyLayer();
    };

    layer (0.2f, m, 1.f, [] (Ctx& k) { drawFarLayer (k); });
    layer (0.6f, m, 1.f, [&] (Ctx& k) { drawVisual (k, m.visual); });
    // couches de mélange : leurs visuels se superposent
    String title = i18n::modeName (idx);
    for (int n = 2; n <= 3; ++n)
    {
        const int li = layerIndex (proc, n);
        if (li < 0) continue;
        const auto& lm = modes()[(size_t) li];
        const float a = jlimit (0.15f, 0.85f, param (proc, n == 2 ? "blend2" : "blend3") * 0.9f);
        layer (0.75f, lm, a, [&] (Ctx& k) { drawVisual (k, lm.visual); });
        title << " + " << i18n::modeName (li);
    }

    g.setGradientFill (ColourGradient (Colours::transparentBlack, r.getCentreX(), r.getCentreY(),
                                       Colours::black.withAlpha (0.88f), r.getX(), r.getY(), true));
    g.fillRect (r);
    layer (1.4f, m, 1.f, [] (Ctx& k) { drawNearLayer (k); });

    g.setColour (Colours::black.withAlpha (0.16f));
    for (float y = 0; y < r.getHeight(); y += 3.f)
        g.fillRect (0.f, y, r.getWidth(), 1.f);

    if (od)   // OVERDOSE : flash rouge qui bat, vignette sang
    {
        const float beat = std::pow (0.5f + 0.5f * std::sin ((float) t * 9.f), 3.f);
        g.setGradientFill (ColourGradient (Colours::transparentBlack, r.getCentreX(), r.getCentreY(),
                                           hui::danger.withAlpha (0.55f + 0.3f * beat), r.getX(), r.getY(), true));
        g.fillRect (r);
        g.setColour (hui::danger.withAlpha (0.08f * beat));
        g.fillRect (r);
    }
    if (sober)   // SOBRIÉTÉ : tout s'éteint, gris calme
    {
        g.setColour (Colour (0xff0b0d10).withAlpha (0.82f));
        g.fillRect (r);
    }

    // titre (substance ou mélange), en relief
    const bool merged = title.contains (" + ");
    auto nameArea = r.withSizeKeepingCentre (r.getWidth() - 40.f, r.getHeight() * 0.3f)
                     .translated (-parallax.x * 18.f + shake.x, -r.getHeight() * 0.05f - parallax.y * 12.f + shake.y);
    const String shownTitle = sober ? i18n::tr ("sobriety").toUpperCase() : title;
    const float fh = jmin (r.getHeight() * (merged ? 0.11f : 0.17f), r.getWidth() / (float) jmax (6, shownTitle.length()) * 1.25f);
    g.setFont (hui::font (fh, true, 0.18f));
    const Colour c1 (m.c1), c2 (m.c2);
    if (! sober)
    {
        const float wob = std::sin ((float) t * 1.7f) * 2.f * dose;
        for (int i = 6; i >= 1; --i)
        {
            g.setColour (c1.withAlpha (0.07f));
            g.drawText (shownTitle, nameArea.translated ((float) i * 0.8f + wob, 0), Justification::centred);
            g.drawText (shownTitle, nameArea.translated (-(float) i * 0.8f - wob, 0), Justification::centred);
        }
        for (int i = 5; i >= 1; --i)
        {
            g.setColour (c2.darker (0.6f).withAlpha (0.55f));
            g.drawText (shownTitle, nameArea.translated ((float) i * 0.7f + parallax.x * (float) i, (float) i * 0.9f + parallax.y * (float) i), Justification::centred);
        }
        if (od)   // aberration chromatique
        {
            g.setColour (Colour (0xffff0040).withAlpha (0.7f));
            g.drawText (shownTitle, nameArea.translated (-4.f, 0.f), Justification::centred);
            g.setColour (Colour (0xff00e5ff).withAlpha (0.7f));
            g.drawText (shownTitle, nameArea.translated (4.f, 0.f), Justification::centred);
        }
    }
    g.setColour (sober ? hui::text.withAlpha (0.7f) : Colours::white);
    g.drawText (shownTitle, nameArea, Justification::centred);

    g.setColour (hui::text.withAlpha (0.88f));
    g.setFont (hui::font (13.5f, false, 0.02f).italicised());
    g.drawFittedText (sober ? i18n::tr ("trip.sober") : i18n::modeDesc (idx),
                      r.reduced (40.f, 14.f).removeFromBottom (46.f).toNearestInt(), Justification::centred, 3, 0.9f);

    g.setFont (hui::font (11.f, true, 0.2f));
    g.setColour (hui::dim);
    g.drawText (String (idx + 1).paddedLeft ('0', 2) + " / " + String (numModes), r.reduced (14.f, 10.f), Justification::topLeft);
    g.setColour (od ? hui::danger : hui::dim);
    g.drawText (od ? String ("OVERDOSE  " + String (roundToInt (doseV * 100.f)) + " %") : "DOSE " + String (roundToInt (dose * 100.f)) + " %",
                r.reduced (14.f, 10.f), Justification::topRight);
    if (od && std::fmod (t * 2.0, 1.0) < 0.6)
    {
        g.setColour (hui::danger);
        g.setFont (hui::font (12.f, true, 0.5f));
        g.drawText (u (u8"⚠  OVERDOSE  ⚠"), r.withHeight (34.f), Justification::centred);
    }

    for (int i = 0; i < 10; ++i)
    {
        g.setColour (Colours::black.withAlpha (0.22f - (float) i * 0.02f));
        g.drawRect (r.reduced ((float) i), 1.f);
    }
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.07f), r.getX(), r.getY(),
                                       Colours::white.withAlpha (0.0f), r.getX() + r.getWidth() * 0.35f, r.getY() + r.getHeight() * 0.45f, false));
    Path glass;
    glass.addTriangle (r.getX(), r.getY(), r.getX() + r.getWidth() * 0.7f, r.getY(), r.getX(), r.getY() + r.getHeight() * 0.8f);
    g.fillPath (glass);
}

//==============================================================================
void EffectsView::paint (Graphics& g)
{
    const auto& m = currentMode (proc);
    const float dose = param (proc, "dose") * (param (proc, "overdose") > 0.5f ? 1.6f : 1.f);
    const float grain = param (proc, "grain");
    const bool transpose = param (proc, "transpose") > 0.5f;
    int layers[2] = { layerIndex (proc, 2), layerIndex (proc, 3) };
    float w[2] = { param (proc, "blend2"), param (proc, "blend3") };
    const auto v = mergeModes (currentModeIndex (proc), layers, w, 2);
    auto clamp01 = [] (float x) { return jlimit (0.f, 1.f, x); };

    struct Row { const char* label; float value; };
    const Row rows[] =
    {
        { "fx.pitch",      clamp01 ((transpose ? std::abs (v[PITCH]) / 5.f : 0.f) + v[SHIMMER] * 0.4f) },
        { "fx.time",        clamp01 (v[WOW] / 18.f + v[STUTTER] + v[DLY] * 0.5f) },
        { "fx.space",       clamp01 (v[VERB] + v[SHIMMER] * 0.5f + v[DLY] * 0.6f) },
        { "fx.colours",     clamp01 (v[PHASER] + v[CHORUS] * 0.6f + v[FLANGE] * 0.7f) },
        { "fx.filter",       clamp01 (v[LP] + v[HP] + v[FLFO]) },
        { "fx.grit",        clamp01 (v[DRIVE] + v[CRUSH] + v[RING]) },
        { "fx.granular",     clamp01 (v[G_MIX] * grain * 2.f / jmax (0.05f, dose)) },
        { "fx.pulse",    clamp01 (v[TREM] + v[PAN] * 0.7f) },
        { "fx.dissociation", clamp01 (v[DROPOUT] * 2.f + std::abs (v[WIDTH] - 1.f) * 0.4f + v[CHAOS] * 0.5f + v[STUTTER] * 0.3f) },
    };
    const int num = (int) (sizeof (rows) / sizeof (rows[0]));
    auto r = getLocalBounds().toFloat();
    const float rowH = r.getHeight() / (float) num;
    for (int i = 0; i < num; ++i)
    {
        auto row = r.removeFromTop (rowH).reduced (0.f, rowH * 0.2f);
        auto label = row.removeFromLeft (r.getWidth() * 0.25f);
        g.setColour (hui::text.withAlpha (0.75f));
        g.setFont (hui::font (jmin (12.f * venom::uiScale, rowH * 0.8f)));
        g.drawFittedText (venom::lower (i18n::tr (rows[i].label)), label.toNearestInt(), Justification::centredLeft, 1, 0.7f);
        auto bar = row.withTrimmedRight (4.f);
        g.setColour (Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle (bar.translated (0.f, -1.f), 3.f);
        g.setColour (hui::track);
        g.fillRoundedRectangle (bar.translated (0.f, 0.5f), 3.f);
        const float wiggle = 1.f + 0.04f * std::sin ((float) t * 3.f + (float) i * 1.3f);
        const float val = jlimit (0.f, 1.f, rows[i].value * dose * wiggle);
        if (val > 0.002f)
        {
            auto fillR = bar.withWidth (bar.getWidth() * val);
            g.setColour (Colour (m.c1).withAlpha (0.18f));
            g.fillRoundedRectangle (fillR.expanded (0.f, 2.f), 4.f);
            g.setGradientFill (ColourGradient (Colour (m.c2), fillR.getX(), 0, Colour (m.c1), fillR.getRight(), 0, false));
            g.fillRoundedRectangle (fillR, 3.f);
            g.setColour (Colours::white.withAlpha (0.25f));
            g.fillRect (fillR.withHeight (1.f).reduced (2.f, 0.f));
        }
    }
}

//==============================================================================
void ThermalView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (2.f);
    const float heat = jlimit (0.f, 1.f, param (proc, "heat") + (param (proc, "overdose") > 0.5f ? 0.35f : 0.f));
    const int type = (int) param (proc, "thermType");
    const float mod = proc.thermalMod.load();
    const Colour hot = Colour (0xffffb000).interpolatedWith (Colour (0xffff2a3d), heat);

    g.setColour (Colours::black.withAlpha (0.65f));
    g.fillRoundedRectangle (r, 8.f);
    // braises
    for (int i = 0; i < 18; ++i)
    {
        const float x = r.getX() + r.getWidth() * std::fmod ((float) i * 0.137f + 0.05f * std::sin ((float) t + (float) i), 1.f);
        const float y = r.getBottom() - std::fmod ((float) t * (20.f + (float) i * 3.f) + (float) i * 17.f, r.getHeight());
        glowBlob (g, hot.withAlpha (0.25f * heat), x, y, 6.f + 10.f * heat);
    }
    g.setColour (Colours::white.withAlpha (0.06f));
    for (int i = 1; i < 4; ++i)
    {
        g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4.f), r.getX(), r.getRight());
        g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4.f), r.getY(), r.getBottom());
    }
    Path curve, lin;
    const float h = jlimit (0.f, 1.5f, heat * (1.f + 0.6f * mod));
    for (int i = 0; i <= 120; ++i)
    {
        const float x = -1.f + 2.f * (float) i / 120.f;
        const float y = heat > 0.001f ? (float) gdsp::Thermal::curve (type, x, h) : x;
        const Point<float> p (r.getX() + (x + 1.f) * 0.5f * r.getWidth(), r.getCentreY() - y * r.getHeight() * 0.42f);
        if (i == 0) curve.startNewSubPath (p); else curve.lineTo (p);
        const Point<float> pl (p.x, r.getCentreY() - x * r.getHeight() * 0.42f);
        if (i == 0) lin.startNewSubPath (pl); else lin.lineTo (pl);
    }
    g.setColour (Colours::white.withAlpha (0.12f));
    g.strokePath (lin, PathStrokeType (1.f));
    g.setColour (hot.withAlpha (0.25f));
    g.strokePath (curve, PathStrokeType (8.f, PathStrokeType::curved));
    g.setColour (hot);
    g.strokePath (curve, PathStrokeType (2.f, PathStrokeType::curved));
    g.setColour (hui::text.withAlpha (0.8f));
    g.setFont (hui::font (12.f * venom::uiScale));
    g.drawText (HitrProcessor::thermalTypeNames()[jlimit (0, 5, type)] + "  " + String (roundToInt (heat * 100.f)) + " %",
                r.reduced (8.f, 6.f), Justification::topLeft);
    // jauge de mouvement
    auto mv = r.reduced (8.f).removeFromBottom (5.f);
    g.setColour (hui::track);
    g.fillRoundedRectangle (mv, 2.f);
    g.setColour (hot);
    const float cx = mv.getCentreX() + mod * mv.getWidth() * 0.5f;
    g.fillEllipse (cx - 4.f, mv.getCentreY() - 4.f, 8.f, 8.f);
}

void ClipMeter::timerCallback()
{
    if (! isShowing()) return;
    const float v = -proc.clipGrDb.load();
    disp = v > disp ? v : disp + (v - disp) * 0.15f;
    if (v >= hold) { hold = v; holdT = 40; }
    else if (--holdT < 0) hold += (v - hold) * 0.1f;
    repaint();
}

void ClipMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (hui::text.withAlpha (0.75f));
    g.setFont (hui::font (12.f * venom::uiScale));
    g.drawText ("gr  -" + String (disp, 1) + " db", r.removeFromTop (16.f * venom::uiScale), Justification::centredLeft);
    auto bar = r.reduced (0.f, 3.f);
    g.setColour (Colours::black.withAlpha (0.7f));
    g.fillRoundedRectangle (bar, 4.f);
    const float frac = jlimit (0.f, 1.f, disp / 12.f);
    auto f = bar.withWidth (bar.getWidth() * frac);
    g.setGradientFill (ColourGradient (Colour (0xffffb000), f.getX(), 0, hui::danger, bar.getRight(), 0, false));
    g.fillRoundedRectangle (f, 4.f);
    const float hx = bar.getX() + bar.getWidth() * jlimit (0.f, 1.f, hold / 12.f);
    g.setColour (Colours::white);
    g.fillRect (hx - 1.f, bar.getY(), 2.f, bar.getHeight());
    g.setColour (Colours::white.withAlpha (0.15f));
    for (int i = 1; i < 6; ++i) g.drawVerticalLine ((int) (bar.getX() + bar.getWidth() * (float) i / 6.f), bar.getY(), bar.getBottom());
}

//==============================================================================
// PAGE DES PRESETS (reprise de ravenn, style VENOM)
PresetBrowser::PresetBrowser (HitrProcessor& p) : proc (p)
{
    search.setFont (venom::font (15.f));
    search.onTextChange = [this] { rebuildTiles(); };
    addAndMakeVisible (search);
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    saveBtn.onClick = [this] { if (onSave) onSave(); };
    importBtn.onClick = [this] { if (onImport) onImport(); };
    exportBtn.onClick = [this] { if (onExport) onExport(); };
    folderBtn.onClick = [this] { proc.presets.openFolder(); };
    deleteBtn.onClick = [this] { if (onDelete) onDelete(); };
    for (auto* b : { &closeBtn, &saveBtn, &importBtn, &exportBtn, &folderBtn, &deleteBtn }) addAndMakeVisible (b);
    closeBtn.setToggleState (true, dontSendNotification);
    refresh();
}

void PresetBrowser::syncSelection()
{
    const auto cur = proc.presets.getCurrent();
    for (auto* t : tiles) t->setToggleState (t->getName() == cur, dontSendNotification);
}

void PresetBrowser::refresh()
{
    search.setTextToShowWhenEmpty (tr ("presets.search"), venom::dim);
    closeBtn.setButtonText (tr ("close"));
    saveBtn.setButtonText (tr ("save"));
    importBtn.setButtonText (tr ("presets.import"));
    exportBtn.setButtonText (tr ("presets.export"));
    folderBtn.setButtonText (tr ("presets.folder"));
    deleteBtn.setButtonText (tr ("presets.delete"));
    saveBtn.setTooltip (tr ("presets.save.tip"));
    importBtn.setTooltip (tr ("presets.import.tip"));
    exportBtn.setTooltip (tr ("presets.export.tip"));
    folderBtn.setTooltip (tr ("presets.folder.tip"));
    deleteBtn.setTooltip (tr ("presets.delete.tip"));

    catBtns.clear();
    StringArray cats { "*all*" };
    for (auto& [c, names] : proc.presets.getFactoryByCategory()) cats.add (c);
    if (! proc.presets.getUserNames().isEmpty()) cats.add ("*user*");
    if (! cats.contains (category)) category = "*all*";
    for (auto& c : cats)
    {
        auto* b = catBtns.add (new TextButton (c == "*all*" ? tr ("presets.all") : (c == "*user*" ? tr ("presets.user") : c)));
        b->setName (c);
        b->getProperties().set ("tab", true);
        b->setToggleState (c == category, dontSendNotification);
        b->onClick = [this, c] { category = c; for (auto* x : catBtns) x->setToggleState (x->getName() == c, dontSendNotification); rebuildTiles(); };
        addAndMakeVisible (b);
    }
    for (auto* b : { &closeBtn, &saveBtn, &importBtn, &exportBtn, &folderBtn, &deleteBtn })
        b->setColour (TextButton::buttonOnColourId, venom::accent);
    for (auto* b : catBtns) b->setColour (TextButton::buttonOnColourId, venom::accent);
    rebuildTiles();
}

void PresetBrowser::rebuildTiles()
{
    tiles.clear();
    const auto q = search.getText().trim().toLowerCase();
    auto addTile = [&] (const String& name, const String& cat)
    {
        if (category != "*all*" && category != cat) return;
        if (q.isNotEmpty() && ! name.toLowerCase().contains (q)) return;
        auto* b = tiles.add (new TextButton (name));
        b->setName (name);
        b->setColour (TextButton::buttonOnColourId, venom::accent);
        b->setToggleState (name == proc.presets.getCurrent(), dontSendNotification);
        b->setTooltip (cat == "*user*" ? tr ("presets.user") : cat);
        b->onClick = [this, name]
        {
            proc.undo.beginNewTransaction ("Preset");
            proc.presets.load (name);
            proc.undo.beginNewTransaction();
            syncSelection();
        };
        addAndMakeVisible (b);
    };
    for (auto& [c, names] : proc.presets.getFactoryByCategory())
        for (auto& n : names) addTile (n, c);
    for (auto& n : proc.presets.getUserNames()) addTile (n, "*user*");
    resized();
}

void PresetBrowser::resized()
{
    const float s = (float) getWidth() / 1320.f;
    auto px = [s] (float v) { return roundToInt (v * s); };
    panel = getLocalBounds().reduced (px (60), px (24));
    auto a = panel.reduced (px (18)).withTrimmedTop (px (30));
    auto top = a.removeFromTop (px (36));
    closeBtn.setBounds (top.removeFromRight (px (100)));
    top.removeFromRight (px (8));
    folderBtn.setBounds (top.removeFromRight (px (96)));
    deleteBtn.setBounds (top.removeFromRight (px (96)));
    exportBtn.setBounds (top.removeFromRight (px (90)));
    importBtn.setBounds (top.removeFromRight (px (90)));
    saveBtn.setBounds (top.removeFromRight (px (80)));
    top.removeFromRight (px (12));
    search.setBounds (top.reduced (0, px (2)));
    a.removeFromTop (px (12));
    auto left = a.removeFromLeft (px (210));
    for (auto* b : catBtns) { b->setBounds (left.removeFromTop (px (34))); left.removeFromTop (px (4)); }
    a.removeFromLeft (px (16));
    tileArea = a;
    const int cols = 3, th = px (38), gap = px (8);
    const int tw = (a.getWidth() - gap * (cols - 1)) / cols;
    for (int i = 0; i < tiles.size(); ++i)
        tiles[i]->setBounds (a.getX() + (i % cols) * (tw + gap), a.getY() + (i / cols) * (th + gap), tw, th);
}

void PresetBrowser::paint (Graphics& g)
{
    const float s = (float) getWidth() / 1320.f;
    g.fillAll (Colours::black.withAlpha (0.74f));
    venom::drawPanel (g, panel.toFloat(), s);
    venom::drawPanelTitle (g, panel.toFloat().withTrimmedTop (4.f * s), "presets", s, venom::accent);
    if (tiles.isEmpty())
    {
        g.setColour (venom::dim);
        g.setFont (venom::font (14.f * s));
        g.drawText (venom::lower (tr ("presets.none")), tileArea, Justification::centredTop);
    }
}

//==============================================================================
//  ÉDITEUR
//==============================================================================
static constexpr float baseW = 1320.f, baseH = 880.f;

HitrEditor::HitrEditor (HitrProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      dose (p.apvts, "dose", "DOSE"), trip (p.apvts, "trip", "TRIP"), mix (p.apvts, "mix", "MIX"),
      output (p.apvts, "output", "OUTPUT"), width (p.apvts, "width", "WIDTH"), widthFreq (p.apvts, "widthFreq", "W. FREQ"),
      overdose (p.apvts, "overdose", "OVERDOSE"), sobriety (p.apvts, "sobriety", u (u8"SOBRIÉTÉ")),
      noLatency (p.apvts, "noLatency", "NO LATENCY"), autoGain (p.apvts, "autoGain", "AUTO GAIN"),
      grain (p.apvts, "grain", "GRAIN"), gsize (p.apvts, "gsize", "SIZE"), gdens (p.apvts, "gdens", "DENSITY"),
      delayMs (p.apvts, "delayms", "TIME"),
      freeze (p.apvts, "freeze", "FREEZE"), transpose (p.apvts, "transpose", "GAMME LIBRE"),
      effects (p),
      heat (p.apvts, "heat", "HEAT"), thermMove (p.apvts, "thermMove", "MOVE"), thermTone (p.apvts, "thermTone", "TONE"),
      thermMix (p.apvts, "thermMix", "MIX"),
      thermType (p.apvts, "thermType", 3), thermRate (p.apvts, "thermRate", 3),
      thermalView (p),
      ottK (p.apvts, "ott", "DEPTH"), ottTime (p.apvts, "ottTime", "TIME"), ottLow (p.apvts, "ottLow", "LOW"),
      ottMid (p.apvts, "ottMid", "MID"), ottHigh (p.apvts, "ottHigh", "HIGH"),
      fatten (p.apvts, "fatten", "FATTEN"), fatColor (p.apvts, "fatColor", "COLOR"),
      tone (p.apvts, "tone", "TONE"), toneLow (p.apvts, "toneLow", "LOW"), toneAir (p.apvts, "toneAir", "AIR"),
      clip (p.apvts, "clip", "CLIPPER"), clipKnee (p.apvts, "clipKnee", "KNEE"), clipXLo (p.apvts, "clipXLo", "LOW | MID"),
      clipXHi (p.apvts, "clipXHi", "MID | HIGH"), inK (p.apvts, "in", "IN"),
      clipShape (p.apvts, "clipShape"), clipBand (p.apvts, "clipBand"), os (p.apvts, "os"),
      clipMS (p.apvts, "clipMS", "M/S"), body (p.apvts, "body", "BODY"), link (p.apvts, "link", "LINK"),
      clipMeter (p),
      layer2 (p, 2), layer3 (p, 3), tripView (p), browser (p)
{
    // préférences d'interface de cet ordinateur (look, looks perso, taille, langue)
    appearance::load();
    appearance::apply();
    shownGen = appearance::generation();

    setLookAndFeel (&lnf);
    setWantsKeyboardFocus (true);
    ravenImg = ImageCache::getFromMemory (BinaryData::raven_png, BinaryData::raven_pngSize);

    for (auto* c : std::initializer_list<Component*> { &dose, &trip, &mix, &output, &width, &widthFreq, &overdose, &sobriety,
                                                       &noLatency, &autoGain, &tripView, &layer2, &layer3, &help })
        addAndMakeVisible (c);

    // pages (même ordre qu'en 1.x : les ids du hub p<page>.<nom> restent identiques)
    for (auto* c : std::initializer_list<Component*> { &grain, &gsize, &gdens, &freeze, &transpose, &bpmBtn, &msBtn, &divisionBox, &delayMs, &effects })
        place (*c, 0);
    for (auto* c : std::initializer_list<Component*> { &heat, &thermMove, &thermTone, &thermMix, &thermType, &thermRate, &thermalView })
        place (*c, 1);
    for (auto* c : std::initializer_list<Component*> { &ottK, &ottTime, &ottLow, &ottMid, &ottHigh, &fatten, &fatColor, &tone, &toneLow, &toneAir })
        place (*c, 2);
    for (auto* c : std::initializer_list<Component*> { &clip, &clipKnee, &clipXLo, &clipXHi, &inK, &clipShape, &clipBand, &os, &clipMS, &body, &link, &clipMeter })
        place (*c, 3);

    // BPM / MS
    if (auto* prm = p.apvts.getParameter ("sync"))
        syncAtt = std::make_unique<ParameterAttachment> (*prm, [this] (float v)
        {
            bpmBtn.setToggleState (v > 0.5f, dontSendNotification);
            msBtn.setToggleState (v <= 0.5f, dontSendNotification);
            setPage (page);
        });
    bpmBtn.onClick = [this] { syncAtt->setValueAsCompleteGesture (1.0f); };
    msBtn.onClick  = [this] { syncAtt->setValueAsCompleteGesture (0.0f); };
    divisionBox.addItemList (HitrProcessor::divisionNames(), 1);
    divisionAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "division", divisionBox);

    // en-tête
    presetNameBtn.onClick = [this] { showPresetBrowser (! browser.isVisible()); };
    prevBtn.onClick = [this] { proc.undo.beginNewTransaction ("Preset"); proc.presets.previous(); proc.undo.beginNewTransaction(); };
    nextBtn.onClick = [this] { proc.undo.beginNewTransaction ("Preset"); proc.presets.next(); proc.undo.beginNewTransaction(); };
    saveBtn.onClick = [this] { savePreset(); };
    for (int i = 0; i < 4; ++i)
    {
        auto* b = slotBtns.add (new TextButton (String::charToString ((juce_wchar) ('A' + i))));
        b->getProperties().set ("keepCase", true);
        b->onClick = [this, i] { proc.selectSlot (i); };
        addAndMakeVisible (b);
    }
    copyBtn.setButtonText (u (u8"→"));
    copyBtn.onClick = [this]
    {
        const int cur = proc.getABSlot();
        PopupMenu m;
        m.addSectionHeader (tr ("slot.copyFrom").replace ("%1", String::charToString ((juce_wchar) ('A' + cur))));
        for (int i = 0; i < 4; ++i)
            if (i != cur) m.addItem (i + 1, String::charToString ((juce_wchar) ('A' + i)) + (proc.slotHasState (i) ? "  (" + tr ("slot.replaces") + ")" : String()));
        m.addSeparator();
        m.addItem (10, tr ("slot.allOthers"));
        Component::SafePointer<HitrEditor> safe (this);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&copyBtn), [safe, cur] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 10) { for (int i = 0; i < 4; ++i) if (i != cur) safe->proc.copySlotTo (i); }
            else safe->proc.copySlotTo (r - 1);
        });
    };
    undoBtn.getProperties().set ("icon", "undo");
    redoBtn.getProperties().set ("icon", "redo");
    undoBtn.onClick = [this] { proc.undo.undo(); };
    redoBtn.onClick = [this] { proc.undo.redo(); };
    randomBtn.onClick = [this] { proc.randomize(); };
    resetBtn.onClick = [this] { proc.resetAll(); };
    pageResetBtn.onClick = [this] { proc.resetPage (page); };
    lookBtn.onClick = [this] { showAppearance (! appearancePanel.isVisible()); };
    addAndMakeVisible (pageResetBtn);
    for (auto* b : { &prevBtn, &nextBtn, &presetNameBtn, &saveBtn, &copyBtn, &undoBtn, &redoBtn, &randomBtn, &resetBtn, &lookBtn })
        addAndMakeVisible (b);

    for (int i = 0; i < 4; ++i)
    {
        static const char* stable[4] = { "TRIP", "THERMAL", "DYNAMICS", "CLIPPER" };
        auto* t = tabs.add (new TextButton (stable[i]));
        t->setName (stable[i]);
        t->getProperties().set ("tab", true);
        t->onClick = [this, i] { setPage (i); };
        addAndMakeVisible (t);
    }

    for (int i = 0; i < numModes; ++i)
    {
        auto* t = tiles.add (new ModeTile (i));
        t->onClick = [this, i] { setMode (i); };
        t->onPick = [this, i] (bool) { proc.toggleLayer (i); };
        addAndMakeVisible (t);
    }

    addChildComponent (browser);
    browser.onClose = [this] { showPresetBrowser (false); };
    browser.onSave = [this] { savePreset(); };
    browser.onImport = [this] { importPresets(); };
    browser.onExport = [this] { exportPreset(); };
    browser.onDelete = [this]
    {
        if (proc.presets.remove (proc.presets.getCurrent())) refreshPresets();
    };

    addChildComponent (appearancePanel);
    appearancePanel.onClose = [this] { showAppearance (false); };
    appearancePanel.onAppearanceChanged = [this] { shownGen = appearance::generation(); applyColours(); applyLanguage(); };
    appearancePanel.onSize = [this] (int pct) { setUiSize (pct); };

    addMouseListener (this, true);   // ligne d'aide : survol de n'importe quel contrôle

    syncAtt->sendInitialUpdate();
    setResizable (true, true);
    setResizeLimits ((int) (baseW * 0.7f), (int) (baseH * 0.7f), (int) (baseW * 1.6f), (int) (baseH * 1.6f));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio (baseW / baseH);
    setupSkin();
    applyLanguage();
    // taille : celle de la skin du hub si elle en fixe une, sinon celle choisie dans "apparence"
    const int pct = appearance::prefs().sizePercent > 0 ? appearance::prefs().sizePercent : 100;
    const auto ws = skin.windowSize (roundToInt (baseW * (float) pct / 100.f), roundToInt (baseH * (float) pct / 100.f));
    setSize (ws.getWidth(), ws.getHeight());
    setPage (0);
    refreshPresets();
    applyColours();
    startTimerHz (20);
}

HitrEditor::~HitrEditor()
{
    stopTimer();
    removeMouseListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
// Ecosysteme : couleurs, police, taille, et position / visibilite / nom de chaque controle.
// Ids identiques a 1.x (tab.N, slot.N, header.0..9, tile.N, layer2/3, tripview, p<page>.<id>) : les skins
// enregistrees restent valables. Nouveaux : header.look, footer.help.
void HitrEditor::setupSkin()
{
   #define HITR_ADD(n, label, group) skin.addColour (#n, String::fromUTF8 (label), venom::n, String::fromUTF8 (group));
    HITR_COLOURS (HITR_ADD)
   #undef HITR_ADD
    skin.addFont ("main", "Police");

    for (int i = 0; i < tabs.size(); ++i)
        skin.registerControl (*tabs[i], "tab." + String (i), tabs[i]->getName(), "Onglets");
    for (int i = 0; i < slotBtns.size(); ++i)
        skin.registerControl (*slotBtns[i], "slot." + String (i), {}, String::fromUTF8 ("En-tête"));
    int n = 0;
    const char* headerLabels[] = { "<", ">", "Preset", "Save", "Copy", "Undo", "Redo", "Random", "Reset", "Reset page" };
    for (auto* b : { &prevBtn, &nextBtn, &presetNameBtn, &saveBtn, &copyBtn, &undoBtn, &redoBtn, &randomBtn, &resetBtn, &pageResetBtn })
    {
        skin.registerControl (*b, "header." + String (n), headerLabels[n], String::fromUTF8 ("En-tête"));
        ++n;
    }
    skin.registerControl (lookBtn, "header.look", "Look", String::fromUTF8 ("En-tête"));
    skin.registerControl (help, "footer.help", "Aide", "Pied", eco::canMove | eco::canHide);
    for (int i = 0; i < tiles.size(); ++i)
        skin.registerControl (*tiles[i], "tile." + String (i), "Substance " + String (i + 1), "Substances", eco::canMove | eco::canHide);
    skin.registerControl (layer2, "layer2", "Couche 2", "Substances", eco::canMove | eco::canHide);
    skin.registerControl (layer3, "layer3", "Couche 3", "Substances", eco::canMove | eco::canHide);
    skin.registerControl (tripView, "tripview", "Visuel du trip", "Affichage", eco::canMove | eco::canHide);

    std::map<String, int> used;
    for (auto& [c, pg] : pageOf)
    {
        auto key = c->getComponentID().isNotEmpty() ? c->getComponentID() : c->getName();
        if (key.isEmpty()) key = "item";
        key = key.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
        auto id = "p" + String (pg) + "." + key;
        if (const int k = used[id]++; k > 0) id << "-" << k;
        const auto group = isPositiveAndBelow (pg, tabs.size()) ? tabs[pg]->getName() : "Page " + String (pg + 1);
        const bool hasText = dynamic_cast<Button*> (c) != nullptr || dynamic_cast<Label*> (c) != nullptr;
        skin.registerControl (*c, id, {}, group, hasText ? eco::allFlags : (eco::canMove | eco::canHide));
    }

    skin.onChange = [this]
    {
        venom::fontFamily = skin.fontFamily();
        venom::fontScale = skin.fontScale();
        applyColours();
    };
    skin.attach (*this);
}

// look VENOM (12 looks ou look perso), puis seulement les couleurs que la skin du hub fixe
void HitrEditor::applyColours()
{
    appearance::applyLookColours();
   #define HITR_SET(n, label, group) if (skin.hasColour (#n)) venom::n = skin.colour (#n);
    HITR_COLOURS (HITR_SET)
   #undef HITR_SET
    lnf.applyColours();
    applyModeColours();
    browser.refresh();
    appearancePanel.refresh();
    sendLookAndFeelChange();
    repaint();
}

void HitrEditor::applyLanguage()
{
    help.idleText = tr ("help.idle");
    help.clear();
    struct KT { venom::Knob* k; const char* key; };
    const KT knobs[] = { { &dose, "k.dose" }, { &trip, "k.trip" }, { &mix, "k.mix" }, { &output, "k.output" }, { &width, "k.width" },
                         { &widthFreq, "k.widthFreq" }, { &grain, "k.grain" }, { &gsize, "k.gsize" }, { &gdens, "k.gdens" },
                         { &delayMs, "k.delayms" }, { &heat, "k.heat" }, { &thermMove, "k.thermMove" }, { &thermTone, "k.thermTone" },
                         { &thermMix, "k.thermMix" }, { &ottK, "k.ott" }, { &ottTime, "k.ottTime" }, { &ottLow, "k.ottLow" },
                         { &ottMid, "k.ottMid" }, { &ottHigh, "k.ottHigh" }, { &fatten, "k.fatten" }, { &fatColor, "k.fatColor" },
                         { &tone, "k.tone" }, { &toneLow, "k.toneLow" }, { &toneAir, "k.toneAir" }, { &clip, "k.clip" },
                         { &clipKnee, "k.clipKnee" }, { &clipXLo, "k.clipXLo" }, { &clipXHi, "k.clipXHi" }, { &inK, "k.in" } };
    for (auto& k : knobs) k.k->setTexts (tr (k.key), tr ((String (k.key) + ".tip").toRawUTF8()));
    struct PT { venom::Pill* p; const char* key; };
    const PT pills[] = { { &overdose, "p.overdose" }, { &sobriety, "p.sobriety" }, { &noLatency, "p.noLatency" }, { &autoGain, "p.autoGain" },
                         { &freeze, "p.freeze" }, { &transpose, "p.transpose" }, { &clipMS, "p.clipMS" }, { &body, "p.body" }, { &link, "p.link" } };
    for (auto& p : pills) p.p->setTexts (tr (p.key), tr ((String (p.key) + ".tip").toRawUTF8()));
    struct ST { venom::Segmented* s; const char* key; };
    const ST segs[] = { { &thermType, "s.thermType" }, { &thermRate, "s.thermRate" }, { &clipShape, "s.clipShape" },
                        { &clipBand, "s.clipBand" }, { &os, "s.os" } };
    for (auto& s : segs) s.s->setTip (tr ((String (s.key) + ".tip").toRawUTF8()), tr (s.key));

    bpmBtn.setTooltip (tr ("bpm.tip"));
    msBtn.setTooltip (tr ("ms.tip"));
    divisionBox.setTooltip (tr ("division.tip"));
    divisionBox.getProperties().set ("title", tr ("division"));
    presetNameBtn.setTooltip (tr ("preset.open.tip"));
    presetNameBtn.getProperties().set ("title", "preset");
    prevBtn.setTooltip (tr ("preset.prev.tip"));
    nextBtn.setTooltip (tr ("preset.next.tip"));
    saveBtn.setButtonText (tr ("save"));
    saveBtn.setTooltip (tr ("preset.save.tip"));
    for (auto* b : slotBtns) { b->setTooltip (tr ("slot.tip")); b->getProperties().set ("title", tr ("slot")); }
    copyBtn.setTooltip (tr ("slot.copy.tip"));
    copyBtn.getProperties().set ("title", tr ("slot.copy"));
    undoBtn.setTooltip (tr ("undo.tip"));
    undoBtn.getProperties().set ("title", tr ("undo"));
    redoBtn.setTooltip (tr ("redo.tip"));
    redoBtn.getProperties().set ("title", tr ("redo"));
    randomBtn.setButtonText (tr ("random"));
    randomBtn.setTooltip (tr ("random.tip"));
    resetBtn.setButtonText (tr ("reset"));
    resetBtn.setTooltip (tr ("reset.tip"));
    pageResetBtn.setButtonText (tr ("reset"));
    pageResetBtn.setTooltip (tr ("reset.page.tip"));
    lookBtn.setButtonText (tr ("look"));
    lookBtn.setTooltip (tr ("look.tip"));
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setButtonText (tr (("tab." + String (i)).toRawUTF8()));
    for (auto* t : tiles) { t->setTooltip (i18n::modeName (t->index) + "  ·  " + tr ("tile.tip")); t->getProperties().set ("title", i18n::modeName (t->index)); }
    layer2.applyLanguage();
    layer3.applyLanguage();
    browser.refresh();
    appearancePanel.refresh();
    setPage (page);   // titres des sections
    skin.applyLayout();   // un nom donné dans le hub reste prioritaire sur la traduction
}

void HitrEditor::place (Component& c, int pg)
{
    addChildComponent (c);
    pageOf.push_back ({ &c, pg });
}

void HitrEditor::setPage (int pg)
{
    page = pg;
    const bool sync = param (proc, "sync") > 0.5f;
    for (auto& [c, p] : pageOf)
    {
        bool vis = p == page;
        if (c == &divisionBox) vis = vis && sync;
        if (c == &delayMs) vis = vis && ! sync;
        c->setVisible (vis);
    }
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState (i == page, dontSendNotification);
    static const char* titles[4][3] = { { "sec.granulizer", "sec.time", "sec.effects" },
                                        { "", "", "" },          // une seule section : le titre du panneau suffit
                                        { "sec.ott", "sec.fattener", "sec.tone" },
                                        { "", "", "" } };
    for (int i = 0; i < 3; ++i) sectionNames[(size_t) i] = *titles[pg][i] != 0 ? tr (titles[pg][i]) : String();
    sectionNames[3] = {};
    resized();
    repaint();
}

void HitrEditor::showPresetBrowser (bool show)
{
    if (show)
    {
        showAppearance (false);
        browser.refresh();
        browser.setBounds (getLocalBounds().withTrimmedTop (header.getBottom()));
        browser.toFront (false);
    }
    browser.setVisible (show);
}

void HitrEditor::showAppearance (bool show)
{
    if (show)
    {
        showPresetBrowser (false);
        appearancePanel.shownSize = roundToInt ((float) getWidth() / baseW * 100.f);
        appearancePanel.refresh();
        appearancePanel.setBounds (getLocalBounds().withTrimmedTop (header.getBottom()));
        appearancePanel.toFront (false);
    }
    appearancePanel.setVisible (show);
    lookBtn.setToggleState (show, dontSendNotification);
}

void HitrEditor::setUiSize (int percent)
{
    setSize (roundToInt (baseW * (float) percent / 100.f), roundToInt (baseH * (float) percent / 100.f));
    appearancePanel.shownSize = percent;
    appearancePanel.refresh();
}

void HitrEditor::setMode (int idx)
{
    proc.undo.beginNewTransaction ("Mode");
    proc.setParam ("mode", (float) idx);
    // si la substance était une couche, elle quitte le mélange
    for (int n = 2; n <= 3; ++n)
        if ((int) param (proc, n == 2 ? "mode2" : "mode3") - 1 == idx) proc.setParam (n == 2 ? "mode2" : "mode3", 0.f);
}

bool HitrEditor::keyPressed (const KeyPress& k)
{
    const auto mods = k.getModifiers();
    if (mods.isCommandDown() && k.getKeyCode() == 'Z' && ! mods.isShiftDown()) { proc.undo.undo(); return true; }
    if (mods.isCommandDown() && (k.getKeyCode() == 'Y' || (k.getKeyCode() == 'Z' && mods.isShiftDown()))) { proc.undo.redo(); return true; }
    if (k == KeyPress::escapeKey && (browser.isVisible() || appearancePanel.isVisible()))
    {
        showPresetBrowser (false);
        showAppearance (false);
        return true;
    }
    return false;
}

// ligne d'aide : nom, valeur et explication du contrôle survolé
void HitrEditor::mouseMove (const MouseEvent& e)
{
    // potard : nom + valeur + explication (le curseur interne est lui-même une bulle d'aide, il passe après)
    auto* k = dynamic_cast<venom::Knob*> (e.eventComponent);
    if (k == nullptr && e.eventComponent != nullptr) k = e.eventComponent->findParentComponentOfClass<venom::Knob>();
    if (k != nullptr)
    {
        help.show (k->title, k->slider.getTextFromValue (k->slider.getValue()), k->slider.getTooltip());
        return;
    }
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
    {
        if (auto* tc = dynamic_cast<SettableTooltipClient*> (c))
        {
            const auto tip = tc->getTooltip();
            if (tip.isEmpty()) continue;
            String title = c->getProperties()["title"].toString();
            if (title.isEmpty())
                if (auto* b = dynamic_cast<Button*> (c)) title = b->getButtonText();
            help.show (title, {}, tip);
            return;
        }
    }
    help.clear();
}

void HitrEditor::mouseExit (const MouseEvent& e)
{
    if (e.eventComponent == this) help.clear();
}

void HitrEditor::refreshPresets()
{
    shownPreset = proc.presets.getCurrent();
    presetNameBtn.setButtonText (shownPreset + u (u8"  ▾"));
    browser.refresh();
}

void HitrEditor::savePreset()
{
    auto* w = new AlertWindow (tr ("preset.save.title"), tr ("preset.save.prompt"), MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.presets.isFactory (proc.presets.getCurrent()) ? String() : proc.presets.getCurrent());
    w->addButton (tr ("ok"), 1, KeyPress (KeyPress::returnKey));
    w->addButton (tr ("cancel"), 0, KeyPress (KeyPress::escapeKey));
    Component::SafePointer<HitrEditor> safe (this);
    w->enterModalState (true, ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        if (safe->proc.presets.save (w->getTextEditorContents ("name")))
            safe->refreshPresets();
    }), true);
}

void HitrEditor::importPresets()
{
    chooser = std::make_unique<FileChooser> (tr ("presets.import.title"), File::getSpecialLocation (File::userHomeDirectory), "*.preset");
    Component::SafePointer<HitrEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [safe] (const FileChooser& fc)
    {
        if (safe == nullptr) return;
        if (safe->proc.presets.importFiles (fc.getResults()) > 0)
            safe->refreshPresets();
    });
}

void HitrEditor::exportPreset()
{
    chooser = std::make_unique<FileChooser> (tr ("presets.export.title"),
                                             File::getSpecialLocation (File::userDocumentsDirectory)
                                                 .getChildFile (File::createLegalFileName (proc.presets.getCurrent()) + ".preset"),
                                             "*.preset");
    Component::SafePointer<HitrEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const FileChooser& fc)
    {
        if (safe == nullptr) return;
        const auto f = fc.getResult();
        if (f != File()) safe->proc.presets.exportTo (f);
    });
}

void HitrEditor::timerCallback()
{
    pulse += 0.05;
    // une autre instance a changé le look ou la langue
    if (appearance::generation() != shownGen)
    {
        shownGen = appearance::generation();
        applyColours();
        applyLanguage();
    }
    if (currentModeIndex (proc) != shownMode) applyModeColours();
    for (int i = 0; i < tiles.size(); ++i)
    {
        int role = i == currentModeIndex (proc) ? 1 : (i == layerIndex (proc, 2) ? 2 : (i == layerIndex (proc, 3) ? 3 : 0));
        if (tiles[i]->role != role) { tiles[i]->role = role; tiles[i]->repaint(); }
    }
    layer2.refresh(); layer3.refresh();

    if (proc.presets.getCurrent() != shownPreset)
    {
        shownPreset = proc.presets.getCurrent();
        presetNameBtn.setButtonText (shownPreset + u (u8"  ▾"));
        browser.syncSelection();
    }
    const int slot = proc.getABSlot();
    for (int i = 0; i < slotBtns.size(); ++i)
    {
        slotBtns[i]->setToggleState (i == slot, dontSendNotification);
        slotBtns[i]->setAlpha (proc.slotHasState (i) ? 1.f : 0.5f);
    }

    // une étape d'undo par geste (rien tant que la souris est enfoncée)
    if (! ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        proc.undo.beginNewTransaction();
    undoBtn.setEnabled (proc.undo.canUndo());
    redoBtn.setEnabled (proc.undo.canRedo());

    const bool noLat = param (proc, "noLatency") > 0.5f;
    os.setEnabled (! noLat);
    os.setAlpha (noLat ? 0.45f : 1.f);

    // valeur dans la ligne d'aide pendant un réglage
    for (auto* c : getChildren())
        if (auto* k = dynamic_cast<venom::Knob*> (c); k != nullptr && k->isVisible() && k->slider.isMouseButtonDown())
            help.show (k->title, k->slider.getTextFromValue (k->slider.getValue()), k->slider.getTooltip());

    const bool sync = param (proc, "sync") > 0.5f;
    const String info = "ag " + String (proc.autoGainDb.load(), 1) + " db\nlat " + String ((double) proc.latencyShown.load() * 1000.0 / jmax (1.0, proc.getSampleRate()), 1) + " ms";
    const String timeTxt = (sync ? String (proc.hostBpm.load(), 1) + " bpm  ·  " : venom::lower (tr ("time.free")) + "  ·  ") + String (roundToInt (proc.delayMsShown.load())) + " ms";
    const bool od = param (proc, "overdose") > 0.5f, sober = param (proc, "sobriety") > 0.5f;
    if (info != shownInfo || timeTxt != shownTimeText || od != shownOverdose || sober != shownSober)
    {
        shownInfo = info; shownTimeText = timeTxt; shownOverdose = od; shownSober = sober;
        repaint();
    }
    else if (od)   // bord rouge qui bat : seulement les bords
    {
        const int b = 16;
        repaint (0, 0, getWidth(), b); repaint (0, getHeight() - b, getWidth(), b);
        repaint (0, 0, b, getHeight()); repaint (getWidth() - b, 0, b, getHeight());
    }
    // animation discrète : le point du TRIP VIEW respire avec le niveau de sortie
    const float lv = jmin (1.f, proc.outputLevel.load() * 4.f);
    if (std::abs (lv - shownLevel) > 0.02f)
    {
        shownLevel += (lv - shownLevel) * 0.5f;
        repaint (tripPanel.withHeight (roundToInt (40.f * (float) getWidth() / baseW)).withWidth (roundToInt (60.f * (float) getWidth() / baseW)));
    }
}

// couleurs hybrides : le look structure l'interface ; la substance colore DOSE, les tuiles, les couches, le TRIP VIEW
void HitrEditor::applyModeColours()
{
    shownMode = currentModeIndex (proc);
    const Colour c1 (modes()[(size_t) shownMode].c1);
    const auto acc = venom::accent;
    for (auto* c : getChildren())
        if (auto* k = dynamic_cast<venom::Knob*> (c)) k->setAccent (acc);
    dose.setAccent (c1);
    for (auto* b : { &prevBtn, &nextBtn, &presetNameBtn, &saveBtn, &copyBtn, &undoBtn, &redoBtn, &randomBtn, &resetBtn, &pageResetBtn, &bpmBtn, &msBtn, &lookBtn })
        b->setColour (TextButton::buttonOnColourId, acc);
    for (auto* b : { &freeze.button, &transpose.button, &noLatency.button, &autoGain.button, &clipMS.button, &body.button, &sobriety.button, &link.button })
        b->setColour (TextButton::buttonOnColourId, acc);
    overdose.button.setColour (TextButton::buttonOnColourId, venom::danger);
    for (auto* s : { &thermType, &thermRate, &clipShape, &clipBand, &os }) s->setAccent (acc);
    for (auto* b : slotBtns) b->setColour (TextButton::buttonOnColourId, acc);
    for (auto* t : tabs) t->setColour (TextButton::buttonOnColourId, acc);
    rebuildBackground();
    repaint();
}

void HitrEditor::rebuildBackground()
{
    if (getWidth() <= 0) return;
    const Colour c1 (modes()[(size_t) jmax (0, shownMode)].c1);
    // rendu aux pixels physiques de l'écran (Retina / 4K) : jamais flou
    background = Image (Image::ARGB, jmax (1, roundToInt ((float) getWidth() * bgScale)), jmax (1, roundToInt ((float) getHeight() * bgScale)), true);
    Graphics g (background);
    g.addTransform (AffineTransform::scale (bgScale));
    auto b = getLocalBounds().toFloat();
    const float s = b.getWidth() / baseW;
    venom::drawBackground (g, b, { b.getCentreX(), b.getHeight() * 0.46f }, s);
    // halo très discret de la substance derrière le TRIP VIEW (couleurs hybrides, pas d'arc-en-ciel)
    glowBlob (g, c1.withAlpha (0.07f), (float) tripPanel.getCentreX(), (float) tripPanel.getCentreY(), 520.f * s);
}

void HitrEditor::paint (Graphics& g)
{
    const auto& m = modes()[(size_t) jmax (0, shownMode)];
    const Colour c1 (m.c1), c2 (m.c2);
    const float sx = (float) getWidth() / baseW;
    const bool od = param (proc, "overdose") > 0.5f;

    const float px = jmax (1.f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (std::abs (px - bgScale) > 0.01f || ! background.isValid())
    {
        bgScale = px;
        rebuildBackground();
    }
    if (background.isValid())
        g.drawImageTransformed (background, AffineTransform::scale (1.f / bgScale));
    else g.fillAll (venom::bg);

    // en-tête
    auto h = header.toFloat();
    g.setColour (venom::bg.withAlpha (0.92f));
    g.fillRect (h);
    g.setColour (venom::edge.withAlpha (0.8f));
    g.fillRect (h.removeFromBottom (1.f));

    // LOGO : le corbeau de ravenn, à la taille exacte des pixels de l'écran (net, jamais pixellisé)
    float tx = (float) logoArea.getX();
    if (ravenImg.isValid())
    {
        const float rh = (float) logoArea.getHeight() * 0.92f;
        const float rw = rh * (float) ravenImg.getWidth() / (float) ravenImg.getHeight();
        const int tw = jmax (1, roundToInt (rw * px)), th = jmax (1, roundToInt (rh * px));
        const Rectangle<float> box (std::round ((float) logoArea.getX() * px) / px, std::round (((float) logoArea.getCentreY() - rh * 0.5f) * px) / px,
                                    (float) tw / px, (float) th / px);
        if (ravenCrisp.getWidth() != tw || ravenCrisp.getHeight() != th)
        {
            Image src = ravenImg.convertedToFormat (Image::ARGB);
            while (src.getWidth() > tw * 2 && src.getHeight() > th * 2)   // réduction par moitiés successives
                src = src.rescaled (src.getWidth() / 2, src.getHeight() / 2, Graphics::highResamplingQuality);
            ravenCrisp = src.rescaled (tw, th, Graphics::highResamplingQuality).convertedToFormat (Image::ARGB);
            Image::BitmapData bd (ravenCrisp, Image::BitmapData::readWrite);
            for (int y = 0; y < th; ++y)
                for (int x = 0; x < tw; ++x)
                {
                    const float a = jlimit (0.f, 1.f, (bd.getPixelColour (x, y).getFloatAlpha() - 0.03f) / 0.55f);
                    bd.setPixelColour (x, y, Colours::white.withAlpha (a * a * (3.f - 2.f * a)));
                }
        }
        g.drawImageTransformed (ravenCrisp, AffineTransform::scale (1.f / px).translated (box.getX(), box.getY()));
        tx = box.getRight() + 8.f * sx;
    }
    {
        const Rectangle<float> titleR (tx, (float) logoArea.getY() + 8.f * sx, (float) logoArea.getRight() - tx, 26.f * sx);
        g.setColour (venom::text);
        g.setFont (venom::font (26.f * sx));
        g.drawText ("h.i.t.r", titleR, Justification::bottomLeft);
        const String ver = "v" + String (JucePlugin_VersionString);
        const auto vf = venom::font (11.f * sx);
        GlyphArrangement ga; ga.addLineOfText (vf, ver, 0.f, 0.f);
        const float vw = ga.getBoundingBox (0, -1, true).getWidth() + 12.f * sx;
        const Rectangle<float> pill (tx, titleR.getBottom() + 5.f * sx, vw, 16.f * sx);
        g.setColour (venom::accent.withAlpha (0.85f));
        g.drawRoundedRectangle (pill.reduced (0.5f), pill.getHeight() * 0.5f, 1.f);
        g.setColour (venom::text);
        g.setFont (vf);
        g.drawText (ver, pill, Justification::centred);
        g.setColour (venom::dim);
        g.drawText ("psychoactive melody", Rectangle<float> (pill.getRight() + 7.f * sx, pill.getY(), (float) logoArea.getRight() - pill.getRight() - 7.f * sx, pill.getHeight()),
                    Justification::centredLeft);
    }

    // panneaux
    for (auto r : { tripPanel, modesPanel, ctrlPanel, pagePanel }) venom::drawPanel (g, r.toFloat(), sx);
    const float breathe = 0.55f + 0.45f * shownLevel;
    venom::drawPanelTitle (g, tripPanel.toFloat(), "trip view", sx, (od ? venom::danger : c1).withMultipliedAlpha (breathe));
    venom::drawPanelTitle (g, modesPanel.toFloat(), tr ("panel.substances"), sx, c1);
    venom::drawPanelTitle (g, ctrlPanel.toFloat(), tr ("panel.dosage"), sx, od ? venom::danger : venom::accent);
    venom::drawPanelTitle (g, pagePanel.toFloat(), tabs[page]->getButtonText(), sx, venom::accent);
    for (int i = 0; i < 4; ++i)
        if (! sections[(size_t) i].isEmpty()) venom::drawSection (g, sections[(size_t) i].toFloat(), sectionNames[(size_t) i], sx);

    // aide du mélange
    g.setColour (venom::dim);
    g.setFont (venom::font (12.f * sx));
    g.drawFittedText (venom::lower (tr ("substances.hint")),
                      modesPanel.withTrimmedTop (roundToInt (10 * sx)).withHeight (roundToInt (16 * sx)).withTrimmedLeft (roundToInt (160 * sx)).withTrimmedRight (roundToInt (14 * sx)),
                      Justification::centredRight, 1, 0.7f);
    // substance principale dans la bande de mélange
    {
        auto pr = mixStrip.toFloat().withWidth ((float) mixStrip.getWidth() * 0.3f).reduced (2.f);
        const float rad = pr.getHeight() * 0.5f;
        g.setGradientFill (ColourGradient (c1.withAlpha (0.4f), pr.getX(), pr.getY(), c2.withAlpha (0.18f), pr.getRight(), pr.getBottom(), false));
        g.fillRoundedRectangle (pr, rad);
        g.setColour (c1);
        g.drawRoundedRectangle (pr.reduced (0.5f), rad, 1.2f);
        g.setColour (venom::text);
        g.setFont (venom::font (14.f * sx));
        g.drawFittedText (venom::lower (i18n::modeName (shownMode)), pr.reduced (rad, 2.f).toNearestInt(), Justification::centred, 1, 0.6f);
    }

    // infos
    g.setColour (venom::dim);
    g.setFont (venom::font (11.5f * sx));
    g.drawFittedText (shownInfo, infoArea, Justification::centred, 2, 0.8f);
    if (page == 0 && ! sections[1].isEmpty())
        g.drawText (shownTimeText, sections[1].reduced (roundToInt (12 * sx), roundToInt (8 * sx)), Justification::bottomRight);
    auto tag = [&] (Component& c, const char* key)
    {
        if (! c.isVisible()) return;
        g.setColour (venom::dim);
        g.setFont (venom::font (11.5f * sx));
        g.drawFittedText (venom::lower (tr (key)), c.getBounds().translated (0, roundToInt (-17 * sx)).withHeight (roundToInt (15 * sx)).reduced (roundToInt (3 * sx), 0),
                          Justification::centredLeft, 1, 0.8f);
    };
    if (page == 1) { tag (thermType, "s.thermType"); tag (thermRate, "s.thermRate"); }
    if (page == 3) { tag (clipShape, "s.clipShape"); tag (clipBand, "s.clipBand"); tag (os, "s.os"); }
}

void HitrEditor::paintOverChildren (Graphics& g)
{
    const bool od = param (proc, "overdose") > 0.5f;
    const bool sober = param (proc, "sobriety") > 0.5f;
    auto b = getLocalBounds().toFloat();
    if (od)   // bord rouge qui bat
    {
        const float beat = 0.5f + 0.5f * std::sin ((float) pulse * 9.f);
        for (int i = 0; i < 14; ++i)
        {
            g.setColour (venom::danger.withAlpha ((0.16f - (float) i * 0.011f) * (0.5f + beat)));
            g.drawRect (b.reduced ((float) i), 1.f);
        }
    }
    if (sober && ! browser.isVisible() && ! appearancePanel.isVisible())   // voile sur les réglages (le plugin est en pause)
    {
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillRect (b.withTrimmedTop ((float) header.getBottom()).withTrimmedBottom ((float) (getHeight() - tabArea.getY())));
    }
}

void HitrEditor::resized()
{
    const float s = (float) getWidth() / baseW;
    venom::uiScale = s;
    auto S = [s] (float v) { return roundToInt (v * s); };
    // bords arrondis séparément : deux contrôles voisins ne se chevauchent jamais, à toutes les tailles
    auto R = [&] (float x, float y, float w, float h) { return Rectangle<int>::leftTopRightBottom (S (x), S (y), S (x + w), S (y + h)); };

    // ---- en-tête (mêmes repères que ravenn : logo à gauche, réglages de session à droite)
    header = R (0, 0, baseW, 70);
    logoArea = R (14, 6, 236, 58);
    undoBtn.setBounds (R (254, 18, 42, 34));
    redoBtn.setBounds (R (298, 18, 42, 34));
    resetBtn.setBounds (R (342, 18, 62, 34));
    prevBtn.setBounds (R (410, 18, 28, 34));
    presetNameBtn.setBounds (R (440, 18, 194, 34));
    nextBtn.setBounds (R (636, 18, 28, 34));
    saveBtn.setBounds (R (668, 18, 62, 34));
    randomBtn.setBounds (R (734, 18, 84, 34));
    noLatency.setBounds (R (830, 18, 114, 34));
    sobriety.setBounds (R (948, 18, 112, 34));
    for (int i = 0; i < slotBtns.size(); ++i) slotBtns[i]->setBounds (R (1066 + 29.f * (float) i, 18, 29, 34));
    copyBtn.setBounds (R (1184, 18, 36, 34));
    lookBtn.setBounds (R (1224, 18, 84, 34));

    // ---- colonne gauche : TRIP VIEW + substances
    tripPanel  = R (12, 80, 780, 384);
    modesPanel = R (12, 474, 780, 360);
    tripView.setBounds (R (22, 108, 760, 346));
    mixStrip = R (24, 504, 756, 40);
    layer2.setBounds (R (24 + 756 * 0.3f + 4, 504, 756 * 0.35f - 6, 40));
    layer3.setBounds (R (24 + 756 * 0.65f + 2, 504, 756 * 0.35f - 2, 40));
    {
        auto grid = R (24, 552, 756, 272);
        const int cols = 10, rows = 5;
        const float cw = (float) grid.getWidth() / (float) cols, ch = (float) grid.getHeight() / (float) rows;
        for (int i = 0; i < tiles.size(); ++i)
            tiles[i]->setBounds (roundToInt ((float) grid.getX() + (float) (i % cols) * cw), roundToInt ((float) grid.getY() + (float) (i / cols) * ch),
                                 roundToInt ((float) grid.getX() + (float) (i % cols + 1) * cw) - roundToInt ((float) grid.getX() + (float) (i % cols) * cw),
                                 roundToInt ((float) grid.getY() + (float) (i / cols + 1) * ch) - roundToInt ((float) grid.getY() + (float) (i / cols) * ch));
    }

    // ---- colonne droite : DOSAGE + page de l'onglet
    ctrlPanel = R (802, 80, 506, 270);
    dose.setBounds (R (812, 104, 176, 206));
    overdose.setBounds (R (826, 312, 148, 30));
    trip.setBounds (R (994, 100, 102, 116));
    mix.setBounds (R (1096, 100, 102, 116));
    width.setBounds (R (1198, 100, 102, 116));
    autoGain.setBounds (R (998, 236, 96, 30));
    infoArea = R (994, 270, 102, 40);
    output.setBounds (R (1096, 224, 102, 116));
    widthFreq.setBounds (R (1198, 224, 102, 116));

    pagePanel = R (802, 360, 506, 474);
    pageResetBtn.setBounds (R (1218, 366, 82, 28));

    // ---- bas : ligne d'aide + onglets
    help.setBounds (R (18, 844, 774, 30));
    // (s'arrêtent avant le coin de redimensionnement, en bas à droite)
    tabArea = R (802, 842, 492, 34);
    for (int i = 0; i < tabs.size(); ++i) tabs[i]->setBounds (R (802 + 123.f * (float) i, 842, 123.f, 34));   // bords communs

    for (auto& sct : sections) sct = {};
    switch (page)
    {
        case 0:
            sections[0] = R (814, 398, 482, 150);
            sections[1] = R (814, 556, 482, 104);
            sections[2] = R (814, 668, 482, 156);
            grain.setBounds (R (826, 422, 104, 118));
            gsize.setBounds (R (934, 422, 104, 118));
            gdens.setBounds (R (1042, 422, 104, 118));
            freeze.setBounds (R (1160, 462, 124, 32));
            bpmBtn.setBounds (R (826, 584, 64, 30));
            msBtn.setBounds (R (892, 584, 64, 30));
            transpose.setBounds (R (826, 620, 140, 30));
            divisionBox.setBounds (R (990, 596, 130, 34));
            delayMs.setBounds (R (990, 578, 96, 78));
            effects.setBounds (R (826, 692, 458, 124));
            break;
        case 1:
            sections[0] = R (814, 398, 482, 426);
            thermalView.setBounds (R (826, 426, 224, 190));
            thermType.setBounds (R (1062, 446, 222, 70));
            thermRate.setBounds (R (1062, 546, 222, 70));
            heat.setBounds (R (826, 650, 110, 150));
            thermMove.setBounds (R (940, 650, 110, 150));
            thermTone.setBounds (R (1054, 650, 110, 150));
            thermMix.setBounds (R (1168, 650, 110, 150));
            break;
        case 2:
            sections[0] = R (814, 398, 482, 170);
            sections[1] = R (814, 576, 237, 248);
            sections[2] = R (1059, 576, 237, 248);
            ottK.setBounds (R (822, 424, 92, 132));
            ottTime.setBounds (R (916, 424, 92, 132));
            ottLow.setBounds (R (1010, 424, 92, 132));
            ottMid.setBounds (R (1104, 424, 92, 132));
            ottHigh.setBounds (R (1198, 424, 92, 132));
            fatten.setBounds (R (826, 616, 106, 168));
            fatColor.setBounds (R (936, 616, 106, 168));
            tone.setBounds (R (1066, 636, 74, 132));
            toneLow.setBounds (R (1141, 636, 74, 132));
            toneAir.setBounds (R (1216, 636, 74, 132));
            break;
        case 3:
            sections[0] = R (814, 398, 482, 426);
            inK.setBounds (R (826, 446, 104, 130));
            clip.setBounds (R (934, 420, 160, 190));
            link.setBounds (R (834, 584, 88, 28));
            clipMeter.setBounds (R (1104, 426, 180, 40));
            clipShape.setBounds (R (1104, 496, 180, 32));
            clipBand.setBounds (R (1104, 552, 180, 32));
            clipMS.setBounds (R (1104, 592, 88, 28));
            body.setBounds (R (1196, 592, 88, 28));
            clipKnee.setBounds (R (826, 660, 104, 136));
            clipXLo.setBounds (R (932, 660, 104, 136));
            clipXHi.setBounds (R (1038, 660, 104, 136));
            os.setBounds (R (1150, 712, 134, 32));
            break;
        default: break;
    }

    if (browser.isVisible()) browser.setBounds (getLocalBounds().withTrimmedTop (header.getBottom()));
    if (appearancePanel.isVisible())
    {
        appearancePanel.shownSize = roundToInt (s * 100.f);
        appearancePanel.setBounds (getLocalBounds().withTrimmedTop (header.getBottom()));
    }
    rebuildBackground();
    skin.applyLayout(); // Ecosysteme, toujours en dernier
}

//==============================================================================
// Vérification de la mise en page (tests) : chaque contrôle visible doit être dans la fenêtre, ne pas
// chevaucher un autre contrôle, et son texte doit tenir sans être réduit à moins de 80 %.
StringArray HitrEditor::checkLayout()
{
    StringArray problems;
    const auto bounds = getLocalBounds();
    std::vector<Component*> vis;
    for (auto* c : getChildren())
        if (c->isVisible() && c != &browser && c != &appearancePanel && dynamic_cast<TooltipWindow*> (c) == nullptr)
            vis.push_back (c);
    auto nameOf = [] (Component* c)
    {
        if (auto* b = dynamic_cast<Button*> (c)) if (b->getButtonText().isNotEmpty()) return b->getButtonText();
        if (auto* k = dynamic_cast<venom::Knob*> (c)) return k->title;
        return c->getName().isNotEmpty() ? c->getName() : String ("?");
    };
    for (size_t i = 0; i < vis.size(); ++i)
    {
        if (! bounds.contains (vis[i]->getBounds())) problems.add ("hors fenetre : " + nameOf (vis[i]));
        for (size_t j = i + 1; j < vis.size(); ++j)
            if (vis[i]->getBounds().intersects (vis[j]->getBounds()))
                problems.add ("chevauchement : " + nameOf (vis[i]) + " / " + nameOf (vis[j]));
    }
    // panneaux ouverts par-dessus (presets, apparence) : leurs contrôles ne se chevauchent pas non plus
    for (auto* overlay : { (Component*) &browser, (Component*) &appearancePanel })
    {
        if (! overlay->isVisible()) continue;
        std::vector<Component*> ov;
        for (auto* c : overlay->getChildren()) if (c->isVisible()) ov.push_back (c);
        for (size_t i = 0; i < ov.size(); ++i)
        {
            if (! overlay->getLocalBounds().contains (ov[i]->getBounds())) problems.add ("hors panneau : " + nameOf (ov[i]));
            for (size_t j = i + 1; j < ov.size(); ++j)
                if (ov[i]->getBounds().intersects (ov[j]->getBounds()))
                    problems.add ("chevauchement (panneau) : " + nameOf (ov[i]) + " / " + nameOf (ov[j]));
        }
    }
    // textes des boutons (même calcul que venom::LookAndFeel::drawButtonText)
    std::function<void (Component&)> checkTexts = [&] (Component& parent)
    {
        for (auto* c : parent.getChildren())
        {
            if (! c->isVisible()) continue;
            if (auto* b = dynamic_cast<TextButton*> (c); b != nullptr && ! b->getProperties().contains ("icon") && b->getButtonText().isNotEmpty())
            {
                const float h = (float) b->getHeight();
                const bool tabb = b->getProperties().contains ("tab");
                const auto f = venom::font (jlimit (8.f, 16.f, h * (tabb ? 0.42f : 0.38f)), false, 0.02f);
                const auto t = b->getProperties().contains ("keepCase") ? b->getButtonText() : venom::lower (b->getButtonText());
                const float avail = (float) b->getWidth() - 2.f * (float) jmax (4, roundToInt (h * 0.22f));
                GlyphArrangement ga; ga.addLineOfText (f, t, 0.f, 0.f);
                const float tw = ga.getBoundingBox (0, -1, true).getWidth();
                if (tw > 0.f && avail / tw < 0.8f)
                    problems.add ("texte trop serre (" + String (roundToInt (100.f * avail / tw)) + " %) : " + t);
            }
            if (auto* k = dynamic_cast<venom::Knob*> (c))
            {
                const float lh = (float) jmax (24, k->getHeight() * 2 / 9) * 0.5f;
                const auto f = venom::font (jlimit (8.f, 14.f, lh * 0.82f));
                GlyphArrangement ga; ga.addLineOfText (f, venom::lower (k->title), 0.f, 0.f);
                const float tw = ga.getBoundingBox (0, -1, true).getWidth();
                if (tw > 0.f && (float) k->getWidth() / tw < 0.75f)
                    problems.add ("titre de potard coupe : " + k->title);
            }
            checkTexts (*c);
        }
    };
    checkTexts (*this);
    return problems;
}
