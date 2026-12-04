#include "PluginEditor.h"
#include <cmath>
#include <iterator>

using namespace lowrey;
namespace sc = skin::colours;

namespace dims
{
// Tabs and their rails keep their size; only the gaps around the rows and groups are tight.
constexpr int stopW = 46, stopH = 108, rockW = 46, rockH = 86;
constexpr int railGap = 3, railPadX = 4, railPadTop = 3, railPadBottom = 7;
constexpr int groupGap = 8, rowGap = 6, silkH = 12, silkGap = 2, footH = 11, colGap = 12;
constexpr int panelPadX = 14, panelPadTop = 8, panelPadBottom = 10;
constexpr int frameX = 14, frameTop = 5, brandH = 36, frameBottom = 12, panelGap = 8;
} // namespace dims

namespace
{
struct Look { juce::Colour base, ink; float gloss; };

Look lookFor (const TabDef& d, bool effect, bool great, bool rocker, float age)
{
    switch (d.colour)
    {
        case TabColour::Ivory:
        {
            const auto base = sc::ivory.interpolatedWith (juce::Colour (0xffe3d1a6), age);
            const auto ink = effect ? sc::inkEffect : ((great || rocker) ? sc::inkGreat : sc::inkSwell);
            return { base, ink, 0.45f };
        }
        case TabColour::Bordo: return { sc::bordo, sc::inkLight, 0.85f };
        case TabColour::Black: return { sc::black, sc::inkLight, 1.0f };
        case TabColour::Slate: return { sc::slate, sc::inkLight, 0.85f };
    }
    return { sc::ivory, sc::inkGreat, 0.45f };
}

// a tablet seen in perspective: the end that swings away is narrower (insets per side)
juce::Path tabletPath (juce::Rectangle<float> f, float r, float insetTop, float insetBottom)
{
    const float x0t = f.getX() + insetTop, x1t = f.getRight() - insetTop;
    const float x0b = f.getX() + insetBottom, x1b = f.getRight() - insetBottom;
    const float y0 = f.getY(), y1 = f.getBottom();
    juce::Path p;
    p.startNewSubPath (x0t + r, y0);
    p.lineTo (x1t - r, y0);
    p.quadraticTo (x1t, y0, x1t, y0 + r);
    p.lineTo (x1b, y1 - r);
    p.quadraticTo (x1b, y1, x1b - r, y1);
    p.lineTo (x0b + r, y1);
    p.quadraticTo (x0b, y1, x0b, y1 - r);
    p.lineTo (x0t, y0 + r);
    p.quadraticTo (x0t, y0, x0t + r, y0);
    p.closeSubPath();
    return p;
}

// soft shadow without a blur pass: a few stacked translucent shapes
void softShadow (juce::Graphics& g, juce::Rectangle<float> f, float r, float drop, float alpha)
{
    for (int i = 1; i <= 4; ++i)
    {
        g.setColour (juce::Colours::black.withAlpha (alpha / 4.0f));
        g.fillRoundedRectangle (f.translated (0.0f, drop * (float) i / 4.0f).expanded ((float) i * 0.45f, 0.0f), r + (float) i * 0.4f);
    }
}

// Menu items whose actions run only while the editor still exists (a menu can outlive it).
struct SafeMenuItems
{
    juce::Component::SafePointer<juce::Component> owner;
    int nextId;

    void add (juce::PopupMenu& menu, const juce::String& text, bool enabled, bool ticked, std::function<void()> fn)
    {
        juce::PopupMenu::Item it (text);
        it.itemID = nextId++;
        it.isEnabled = enabled;
        it.isTicked = ticked;
        it.action = [o = owner, fn] { if (o != nullptr) fn(); };
        menu.addItem (std::move (it));
    }
};

juce::StringArray nameLines (const juce::String& name, const juce::Font& f, float width)
{
    juce::StringArray lines;
    const auto plain = name.removeCharacters ("-");
    if (name.contains ("-") && juce::GlyphArrangement::getStringWidth (f, plain) > width)
    {
        lines.add (name.upToFirstOccurrenceOf ("-", true, false));
        lines.add (name.fromFirstOccurrenceOf ("-", false, false));
    }
    else if (! name.contains ("-") && juce::GlyphArrangement::getStringWidth (f, name) > width && name.contains (" "))
    {
        lines.add (name.upToLastOccurrenceOf (" ", false, false));
        lines.add (name.fromLastOccurrenceOf (" ", false, false));
    }
    else lines.add (plain);
    return lines;
}
} // namespace

// ===================================================================================== TabButton

TabButton::TabButton (const TabDef& d, bool isRocker, bool isEffect, bool isGreat)
    : def (d), rocker (isRocker), effect (isEffect), great (isGreat)
{
    setRepaintsOnMouseActivity (true);
    setBufferedToImage (true); // a tab is redrawn only when it changes, not on every repaint around it
    setTitle (tabName (d));
    seed = (juce::uint32) juce::String (d.id).hashCode();
    age = (float) (seed % 1000u) / 1000.0f * 0.4f;
}

void TabButton::paint (juce::Graphics& g)
{
    const int state = getState ? getState() : 0;
    const bool two = *def.up != 0;
    // a tab with two printed words tips either way; Accomp 8' also has a level (off) position
    const bool three = isAccompTab (def.id);
    const int ends = three ? (state == 0 ? -1 : state - 1) : (state > 0 ? 1 : 0);

    // a rocker always has one end in: the first word (or "off") is the upper end
    if (! rocker) paintTablet (g, two ? ends : (state > 0 ? 2 : -1));
    else          paintRocker (g, state > 0 ? 1 : 0);
}

// The stop tabs of the Festival: long, thin tablets of glossy plastic, hinged so that they tip.
// mode: -1 level (off); 2 on: tipped down, the lower end swings in while the top stays put;
// 0 upper end pressed in, 1 lower end pressed in (two-word tabs, which rock about the middle).
void TabButton::paintTablet (juce::Graphics& g, int mode)
{
    const auto look = lookFor (def, effect, great, rocker, age);
    const auto b = getLocalBounds().toFloat();
    const float w = b.getWidth(), h = b.getHeight();
    const float r = w * 0.12f;
    const auto c = look.base;
    const auto shade = c.darker (1.2f);
    const auto full = juce::Rectangle<float> (b.getX() + 1.0f, b.getY() + 1.0f, w - 2.0f, h - 4.5f);

    // The end that swings away from the player looks narrower and a little shorter (perspective).
    float insetTop = 0.0f, insetBottom = 0.0f, dropTop = 0.0f, liftBottom = 0.0f;
    if (mode == 2) { insetBottom = w * 0.075f; liftBottom = h * 0.05f; }
    if (mode == 1) { insetBottom = w * 0.06f;  liftBottom = h * 0.03f; }
    if (mode == 0) { insetTop = w * 0.06f;     dropTop = h * 0.03f; }
    const auto face = full.withTrimmedTop (dropTop).withTrimmedBottom (liftBottom);
    const auto shape = tabletPath (face, r, insetTop, insetBottom);

    // a thin tablet casts only a thin shadow; an end that has swung in casts none
    if (mode != 2 && mode != 1)
    {
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillPath (shape, juce::AffineTransform::translation (0.0f, 3.0f));
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillPath (shape, juce::AffineTransform::translation (0.0f, 1.5f));
    }
    else
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillPath (shape, juce::AffineTransform::translation (0.0f, 0.8f));
    }

    // flat, even plastic, a touch darker towards the curled lower end
    juce::ColourGradient body (c.brighter (0.04f), 0, face.getY(), c.darker (0.10f), 0, face.getBottom(), false);
    body.addColour (0.80, c.darker (0.02f));
    g.setGradientFill (body);
    g.fillPath (shape);

    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (shape);

        // the end that has swung in falls into the shadow inside the console
        if (mode == 2 || mode == 1)
        {
            const float from = face.getY() + face.getHeight() * (mode == 2 ? 0.30f : 0.50f);
            g.setGradientFill (juce::ColourGradient (shade.withAlpha (0.0f), 0, from, shade.withAlpha (mode == 2 ? 0.70f : 0.55f), 0, face.getBottom(), false));
            g.fillRect (face.withTop (from));
        }
        else if (mode == 0)
        {
            const float to = face.getY() + face.getHeight() * 0.50f;
            g.setGradientFill (juce::ColourGradient (shade.withAlpha (0.55f), 0, face.getY(), shade.withAlpha (0.0f), 0, to, false));
            g.fillRect (face.withBottom (to));
        }

        // soft reflection of the light above: a tablet tipped down faces it more, so the
        // reflection gets brighter and moves up towards the hinge
        const float centre = mode == 2 ? 0.10f : (mode == 1 ? 0.14f : (mode == 0 ? 0.66f : 0.22f));
        const float bandH = face.getHeight() * (mode == 2 ? 0.24f : 0.30f);
        const float bandY = face.getY() + face.getHeight() * centre - bandH * 0.5f;
        juce::ColourGradient band (juce::Colours::transparentWhite, 0, bandY, juce::Colours::transparentWhite, 0, bandY + bandH, false);
        band.addColour (0.5, juce::Colours::white.withAlpha (look.gloss * (mode == 2 ? 0.20f : 0.11f) + (mode == 2 ? 0.05f : 0.0f)));
        g.setGradientFill (band);
        g.fillRect (face.withY (bandY).withHeight (bandH));

        // the curled lower end: a thin glint, then the edge turning away (dim once swung in)
        const float ly = face.getBottom() - juce::jmax (2.5f, face.getHeight() * 0.03f);
        const float glint = (mode == 2 || mode == 1) ? 0.3f : 1.0f;
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentWhite, 0, ly - 2.5f,
                                                 juce::Colours::white.withAlpha ((0.12f + 0.30f * look.gloss) * glint), 0, ly, false));
        g.fillRect (face.getX(), ly - 2.5f, face.getWidth(), 2.5f);
        g.setColour (c.darker (0.5f).withAlpha (0.85f));
        g.fillRect (face.getX(), ly + 0.5f, face.getWidth(), face.getBottom() - ly);

        // fine top edge: the hinge end catches the light; brightest when the tab tips down
        g.setColour (juce::Colours::white.withAlpha ((0.12f + 0.30f * look.gloss) * (mode == 0 ? 0.4f : (mode == 2 ? 1.3f : 1.0f))));
        g.drawLine (face.getX() + insetTop + r, face.getY() + 0.6f, face.getRight() - insetTop - r, face.getY() + 0.6f, 0.8f);
    }

    g.setColour (c.darker (0.8f).withAlpha (0.55f));
    g.strokePath (shape, juce::PathStrokeType (0.6f));
    if (isMouseOver())
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillPath (shape);
    }

    // the lettering follows the tablet: squeezed towards the end that swung away
    juce::Graphics::ScopedSaveState ss (g);
    const float sy = face.getHeight() / full.getHeight();
    if (mode == 0)
        g.addTransform (juce::AffineTransform::scale ((face.getWidth() - 1.6f * insetTop) / face.getWidth(), sy, face.getCentreX(), face.getBottom()));
    else if (mode != -1)
        g.addTransform (juce::AffineTransform::scale (1.0f, sy, face.getCentreX(), face.getY()));
    paintLabel (g, full, mode == 0 ? 1 : (mode == 1 ? 2 : 0));
}

// A rocker tab: the same flat, glossy tablet as the stop tabs, but it pivots about its middle
// and always has one end pressed in (mode 0: upper end in, 1: lower end in). The pressed end
// swings into the console: it looks narrower and shorter, slips under the rail and falls into
// shadow. The other end stands out towards the player and shows the edge of the plastic: lit
// from above at the top, in shade at the bottom.
void TabButton::paintRocker (juce::Graphics& g, int mode)
{
    const auto look = lookFor (def, effect, great, rocker, age);
    const auto b = getLocalBounds().toFloat();
    const float w = b.getWidth(), h = b.getHeight();
    const float r = w * 0.11f;
    const auto c = look.base;
    const auto shade = c.darker (1.2f);
    const bool upperIn = mode == 0;
    const auto full = juce::Rectangle<float> (b.getX() + 1.0f, b.getY() + 1.5f, w - 2.0f, h - 5.0f);

    const float inset = w * 0.055f, sink = h * 0.035f, edge = juce::jmax (2.5f, h * 0.035f);
    const auto face = upperIn ? full.withTrimmedTop (sink) : full.withTrimmedBottom (sink);
    const auto shape = tabletPath (face, r, upperIn ? inset : 0.0f, upperIn ? 0.0f : inset);

    // the end that stands out casts its shadow down onto the rail
    g.setColour (juce::Colours::black.withAlpha (upperIn ? 0.30f : 0.18f));
    g.fillPath (shape, juce::AffineTransform::translation (0.0f, upperIn ? 3.2f : 2.0f));
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillPath (shape, juce::AffineTransform::translation (0.0f, upperIn ? 1.6f : 1.0f));

    // flat, even plastic
    juce::ColourGradient body (c.brighter (0.04f), 0, face.getY(), c.darker (0.08f), 0, face.getBottom(), false);
    g.setGradientFill (body);
    g.fillPath (shape);

    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (shape);
        const float mid = face.getCentreY();

        // the pressed half falls into the shadow inside the console; the shade starts a little
        // before the pivot, as the tablet bends away there
        if (upperIn)
        {
            g.setGradientFill (juce::ColourGradient (shade.withAlpha (0.62f), 0, face.getY(), shade.withAlpha (0.0f), 0, mid + face.getHeight() * 0.04f, false));
            g.fillRect (face.withBottom (mid + face.getHeight() * 0.04f));
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (shade.withAlpha (0.0f), 0, mid - face.getHeight() * 0.04f, shade.withAlpha (0.62f), 0, face.getBottom(), false));
            g.fillRect (face.withTop (mid - face.getHeight() * 0.04f));
        }

        // the half that stands out faces the light above: a broad, soft reflection on it
        const float bandH = face.getHeight() * 0.30f;
        const float bandY = face.getY() + face.getHeight() * (upperIn ? 0.66f : 0.20f) - bandH * 0.5f;
        juce::ColourGradient band (juce::Colours::transparentWhite, 0, bandY, juce::Colours::transparentWhite, 0, bandY + bandH, false);
        band.addColour (0.5, juce::Colours::white.withAlpha (look.gloss * 0.17f + 0.02f));
        g.setGradientFill (band);
        g.fillRect (face.withY (bandY).withHeight (bandH));

        // the pivot: the two halves meet at a very slight angle, so a faint line of light
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.0f), 0, mid - 1.5f,
                                                 juce::Colours::white.withAlpha (0.05f + 0.07f * look.gloss), 0, mid, false));
        g.fillRect (face.getX(), mid - 1.5f, face.getWidth(), 1.5f);

        // the edge of the end that stands out
        if (upperIn)
        {
            // lower end out: its underside is in shade, with a thin glint where it turns
            const float ly = face.getBottom() - edge;
            g.setGradientFill (juce::ColourGradient (juce::Colours::transparentWhite, 0, ly - 2.5f,
                                                     juce::Colours::white.withAlpha (0.10f + 0.30f * look.gloss), 0, ly, false));
            g.fillRect (face.getX(), ly - 2.5f, face.getWidth(), 2.5f);
            g.setColour (c.darker (0.55f).withAlpha (0.9f));
            g.fillRect (face.getX(), ly + 0.5f, face.getWidth(), edge);
            // upper end in: only a dim line of light reaches its top edge
            g.setColour (juce::Colours::white.withAlpha (0.05f + 0.10f * look.gloss));
            g.drawLine (face.getX() + inset + r, face.getY() + 0.6f, face.getRight() - inset - r, face.getY() + 0.6f, 0.7f);
        }
        else
        {
            // upper end out: the top of the tablet faces the light, a bright rim of plastic
            g.setGradientFill (juce::ColourGradient (c.brighter (0.35f).withAlpha (0.95f), 0, face.getY(),
                                                     c.brighter (0.10f).withAlpha (0.0f), 0, face.getY() + edge + 1.5f, false));
            g.fillRect (face.withHeight (edge + 1.5f));
            g.setColour (juce::Colours::white.withAlpha (0.18f + 0.40f * look.gloss));
            g.drawLine (face.getX() + r, face.getY() + 0.7f, face.getRight() - r, face.getY() + 0.7f, 0.9f);
            g.setColour (juce::Colours::black.withAlpha (0.22f));
            g.drawLine (face.getX() + 1.0f, face.getY() + edge + 1.0f, face.getRight() - 1.0f, face.getY() + edge + 1.0f, 0.6f);
        }
    }

    g.setColour (c.darker (0.8f).withAlpha (0.55f));
    g.strokePath (shape, juce::PathStrokeType (0.6f));
    if (isMouseOver())
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillPath (shape);
    }

    // the lettering follows the tablet: squeezed towards the end that swung away
    juce::Graphics::ScopedSaveState ss (g);
    const float sy = face.getHeight() / full.getHeight();
    if (upperIn)
        g.addTransform (juce::AffineTransform::scale ((face.getWidth() - 1.2f * inset) / face.getWidth(), sy, face.getCentreX(), face.getBottom()));
    else
        g.addTransform (juce::AffineTransform::scale ((face.getWidth() - 1.2f * inset) / face.getWidth(), sy, face.getCentreX(), face.getY()));
    paintLabel (g, full, upperIn ? 1 : 2);
}

// Printed lettering. For tabs that rock, state 1 = upper word engaged, 2 = lower word engaged.
void TabButton::paintLabel (juce::Graphics& g, juce::Rectangle<float> face, int state)
{
    const auto look = lookFor (def, effect, great, rocker, age);
    const auto ink = look.ink;
    const bool two = *def.up != 0;
    auto area = face.reduced (2.5f, 0.0f);

    if (two && ! rocker)
    {
        // as printed on the tablets: small word at the top, name, small word near the lower end
        const float fsWord = 7.0f, fs = 7.8f;
        const auto wf = skin::sans (fsWord).withExtraKerningFactor (0.12f);
        auto top = area.withTrimmedTop (face.getHeight() * 0.05f).withHeight (fsWord + 3.0f);
        auto bottom = area.withTrimmedBottom (face.getHeight() * 0.12f);
        bottom = bottom.withTop (bottom.getBottom() - (fsWord + 3.0f));
        g.setFont (wf);
        g.setColour (ink.withAlpha (state == 1 ? 1.0f : 0.5f));
        g.drawFittedText (juce::String (def.up).toUpperCase(), top.toNearestInt(), juce::Justification::centred, 1, 0.7f);
        g.setColour (ink.withAlpha (state == 2 ? 1.0f : 0.5f));
        g.drawFittedText (juce::String (def.dn).toUpperCase(), bottom.toNearestInt(), juce::Justification::centred, 1, 0.7f);

        const auto nf = skin::sans (fs).withExtraKerningFactor (0.10f);
        juce::StringArray lines;
        lines.addTokens (juce::String (def.name).removeCharacters ("-"), " ", "");
        if (*def.foot != 0) lines.add (def.foot);
        auto text = area.withTrimmedTop (face.getHeight() * 0.20f);
        g.setFont (nf);
        g.setColour (ink);
        for (auto& l : lines)
            g.drawFittedText (l.toUpperCase(), text.removeFromTop (fs + 1.8f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        return;
    }

    if (two)
    {
        const float fsWord = 7.2f;
        const auto wf = skin::sans (fsWord).withExtraKerningFactor (0.06f);
        auto top = area.withTrimmedTop (face.getHeight() * 0.06f).withHeight (fsWord + 3.0f);
        auto bottom = area.withTrimmedBottom (face.getHeight() * 0.07f);
        bottom = bottom.withTop (bottom.getBottom() - (fsWord + 3.0f));
        g.setFont (wf);
        g.setColour (ink.withAlpha (state == 1 ? 1.0f : 0.42f));
        g.drawFittedText (juce::String (def.up).toUpperCase(), top.toNearestInt(), juce::Justification::centred, 1, 0.7f);
        g.setColour (ink.withAlpha (state == 2 ? 1.0f : 0.42f));
        g.drawFittedText (juce::String (def.dn).toUpperCase(), bottom.toNearestInt(), juce::Justification::centred, 1, 0.7f);

        const float fs = 7.6f;
        const auto nf = skin::sans (fs).withExtraKerningFactor (0.04f);
        auto mid = area.withTrimmedTop (top.getBottom() - area.getY()).withBottom (bottom.getY());
        juce::String name (def.name);
        name = name.removeCharacters ("-");
        if (*def.foot != 0) name << "\n" << def.foot;
        g.setFont (nf);
        g.setColour (ink);
        g.drawFittedText (name.toUpperCase(), mid.toNearestInt(), juce::Justification::centred, 4, 0.7f);
        return;
    }

    if (rocker)
    {
        // plain rocker (Swell Cancel, pedal tabs): name in the upper part
        const auto nf = skin::sans (7.6f).withExtraKerningFactor (0.04f);
        g.setFont (nf);
        g.setColour (ink);
        juce::String name = juce::String (def.name).removeCharacters ("-");
        g.drawFittedText (name.toUpperCase(), area.withTrimmedTop (face.getHeight() * 0.10f).withHeight (face.getHeight() * 0.58f).toNearestInt(),
                          juce::Justification::centred, 4, 0.7f);
        return;
    }

    // stop tablet: small, widely spaced capitals in the upper part; effect keying lower down
    const float fs = 7.8f;
    const auto nf = skin::sans (fs).withExtraKerningFactor (0.10f);
    const auto lines = nameLines (def.name, nf, area.getWidth());
    auto text = area.withTrimmedTop (face.getHeight() * 0.12f);
    g.setFont (nf);
    g.setColour (ink);
    for (auto& l : lines)
        g.drawFittedText (l.toUpperCase(), text.removeFromTop (fs + 1.8f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
    if (*def.foot != 0)
    {
        g.setFont (skin::sans (7.4f).withExtraKerningFactor (0.06f));
        g.drawFittedText (def.foot, text.removeFromTop (fs + 1.8f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
    }
    if (*def.sub != 0)
    {
        auto sub = area.withTop (face.getY() + face.getHeight() * 0.40f).withHeight (face.getHeight() * 0.26f);
        g.setFont (skin::sans (6.6f).withExtraKerningFactor (0.08f));
        g.setColour (ink.withAlpha (0.9f));
        g.drawFittedText (juce::String (def.sub).toUpperCase(), sub.toNearestInt(), juce::Justification::centred, 3, 0.7f);
    }
}

// ===================================================================================== Piston

void Piston::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (2.0f);
    b.removeFromBottom (2.0f);
    const bool down = isMouseButtonDown() || latched;

    // the same flat, glossy plastic as the stop tabs (lookFor, TabButton::paintTablet)
    juce::Colour c = sc::ivory.interpolatedWith (juce::Colour (0xffe3d1a6), 0.15f), ink = sc::inkGreat;
    float gloss = 0.45f;
    if (style == Bordo) { c = sc::bordo; ink = sc::inkLight; gloss = 0.85f; }
    if (style == Black) { c = sc::black; ink = sc::inkLight; gloss = 1.0f; }
    if (latched) ink = juce::Colour (0xfff2b45a); // lit legend

    // bezel the button sits in
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (b.expanded (1.6f).translated (0.0f, 1.0f), 5.5f);

    // pressed, the button goes into the bezel: it drops a little and casts almost no shadow
    const auto face = down ? b.translated (0.0f, 1.5f) : b;
    const float r = 3.5f;
    juce::Path shape;
    shape.addRoundedRectangle (face, r);
    if (! down)
    {
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillPath (shape, juce::AffineTransform::translation (0.0f, 3.0f));
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillPath (shape, juce::AffineTransform::translation (0.0f, 1.5f));
    }
    else
    {
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillPath (shape, juce::AffineTransform::translation (0.0f, 0.8f));
    }

    // flat, even plastic, a touch darker towards the lower edge
    juce::ColourGradient body (c.brighter (0.04f), 0, face.getY(), c.darker (0.10f), 0, face.getBottom(), false);
    body.addColour (0.80, c.darker (0.02f));
    g.setGradientFill (body);
    g.fillPath (shape);

    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (shape);
        if (down)
        {
            g.setColour (juce::Colours::black.withAlpha (0.14f));
            g.fillRect (face);
        }

        // soft reflection of the light above, as on the tabs
        const float bandH = face.getHeight() * 0.62f;
        const float bandY = face.getY() + face.getHeight() * (down ? 0.36f : 0.30f) - bandH * 0.5f;
        juce::ColourGradient band (juce::Colours::transparentWhite, 0, bandY, juce::Colours::transparentWhite, 0, bandY + bandH, false);
        band.addColour (0.5, juce::Colours::white.withAlpha (gloss * (down ? 0.06f : 0.11f)));
        g.setGradientFill (band);
        g.fillRect (face.withY (bandY).withHeight (bandH));

        // the lower edge: a thin glint, then the edge of the plastic turning away
        const float ly = face.getBottom() - 2.5f;
        const float edge = 0.12f + 0.30f * gloss;
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentWhite, 0, ly - 2.5f,
                                                 juce::Colours::white.withAlpha (edge * (down ? 0.3f : 1.0f)), 0, ly, false));
        g.fillRect (face.getX(), ly - 2.5f, face.getWidth(), 2.5f);
        g.setColour (c.darker (0.5f).withAlpha (0.85f));
        g.fillRect (face.getX(), ly + 0.5f, face.getWidth(), face.getBottom() - ly);

        // fine top edge catching the light
        g.setColour (juce::Colours::white.withAlpha (edge * (down ? 0.4f : 1.0f)));
        g.drawLine (face.getX() + r, face.getY() + 0.6f, face.getRight() - r, face.getY() + 0.6f, 0.8f);
    }

    g.setColour (c.darker (0.8f).withAlpha (0.55f));
    g.strokePath (shape, juce::PathStrokeType (0.6f));
    if (isMouseOver() && ! down)
    {
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillPath (shape);
    }

    g.setColour (ink);
    g.setFont (skin::sans (text.length() > 2 ? 9.5f : 12.5f).withExtraKerningFactor (text.length() > 2 ? 0.08f : 0.0f));
    g.drawFittedText (text, face.withTrimmedBottom (2.0f).toNearestInt(), juce::Justification::centred, 1);
}

// ===================================================================================== Editor

LowreyAudioProcessorEditor::LowreyAudioProcessorEditor (LowreyAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    setOpaque (true);
    addAndMakeVisible (surface);
    buildTabs();

    prevButton.onPress   = [this] { stepPreset (-1); };
    nextButton.onPress   = [this] { stepPreset (1); };
    browseButton.onPress = [this] { showPresetMenu (true); };
    saveButton.onPress   = [this] { saveCurrentPreset(); };
    loadButton.onPress   = [this] { loadPresetFromFile(); };
    prevButton.setTooltip ("Previous preset (left arrow key).");
    nextButton.setTooltip ("Next preset (right arrow key).");
    browseButton.setTooltip ("Preset list: factory and user presets, Init, Save As, Delete, presets folder. Clicking the display opens it too.");
    saveButton.setTooltip ("Save the tabs into the current user preset (.fxp). A factory preset asks for a new file name.");
    loadButton.setTooltip ("Load a preset file (.fxp) from any folder.");
    for (auto* b : { &prevButton, &nextButton, &browseButton, &saveButton, &loadButton }) surface.addAndMakeVisible (*b);

    glideButton.onPress   = [this] { setPlain (kParamGlide, 1.0f); };
    glideButton.onRelease = [this] { setPlain (kParamGlide, 0.0f); };
    glideButton.onMenu    = [this] { showParamMenu (kParamGlide); };
    glideButton.setTooltip ("Glide switch (toe switch): hold to bend the pitch. Also MIDI CC 64. Right-click: MIDI Learn.");
    surface.addAndMakeVisible (glideButton);

    cleanButton.onPress = [this] { setPlain (kParamClean, getPlain (kParamClean) > 0.5f ? 0.0f : 1.0f); };
    cleanButton.onMenu  = [this] { showParamMenu (kParamClean); };
    cleanButton.setTooltip ("Clean: switches off the saturation of the power amp, so full volume stays undistorted. Right-click: MIDI Learn.");
    surface.addAndMakeVisible (cleanButton);

    sizeButton.onPress = [this] { showSizeMenu(); };
    sizeButton.setTooltip ("Console size. You can also drag the lower right corner, or use Ctrl/Cmd + and -.");
    surface.addAndMakeVisible (sizeButton);

    auto setupSlider = [this] (ParamSlider& s, const char* id, const juce::String& tip)
    {
        s.onMenu = [this, id] { showParamMenu (id); };
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setTooltip (tip);
        surface.addAndMakeVisible (s);
        if (auto* prm = proc.apvts.getParameter (id))
            s.setDoubleClickReturnValue (true, (double) prm->convertFrom0to1 (prm->getDefaultValue()));
    };
    setupSlider (expressionSlider, kParamExpression, "Expression (swell shoe). Also MIDI CC 11. Double-click: back to full. Right-click: MIDI Learn.");
    setupSlider (masterKnob, kParamMaster, "Master volume. Double-click: back to the default. Right-click: MIDI Learn.");
    expressionAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, kParamExpression, expressionSlider);
    masterAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, kParamMaster, masterKnob);

    tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 900);

    layout();

    // the console scales as a whole; its proportions stay fixed
    const float startScale = proc.getUiScale() > 0.0f ? proc.getUiScale() : defaultScale();
    setResizable (true, true);
    setResizeLimits (juce::roundToInt ((float) baseW * kMinScale), juce::roundToInt ((float) baseH * kMinScale),
                     juce::roundToInt ((float) baseW * kMaxScale), juce::roundToInt ((float) baseH * kMaxScale));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseW / (double) baseH);
    setScale (startScale);

    setWantsKeyboardFocus (true);
    textures->addChangeListener (this);
    timerCallback();
    startTimerHz (20);
}

LowreyAudioProcessorEditor::~LowreyAudioProcessorEditor()
{
    stopTimer();
    textures->removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void LowreyAudioProcessorEditor::setScale (float s)
{
    s = juce::jlimit (kMinScale, kMaxScale, s);
    setSize (juce::roundToInt ((float) baseW * s), juce::roundToInt ((float) baseH * s));
}

float LowreyAudioProcessorEditor::defaultScale() const
{
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto a = d->userArea;
        float s = juce::jmin ((float) a.getWidth() * 0.8f / (float) baseW, (float) a.getHeight() * 0.8f / (float) baseH);
        s = std::floor (s * 4.0f) / 4.0f;
        return juce::jlimit (0.75f, 2.0f, s);
    }
    return 1.0f;
}

void LowreyAudioProcessorEditor::resized()
{
    if (baseW <= 0) return;
    const float s = (float) getWidth() / (float) baseW;
    surface.setTransform (juce::AffineTransform::scale (s));
    proc.setUiScale (s);
}

void LowreyAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff120d08)); // only seen if a host forces another aspect ratio
}

void LowreyAudioProcessorEditor::prepareTexturesNow()
{
    textures->generateNow (baseW, baseH);
    background = {};
    surface.repaint();
}

void LowreyAudioProcessorEditor::showSizeMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel (&lnf);
    const float cur = getScale();
    const float sizes[] = { 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f };
    for (int i = 0; i < (int) std::size (sizes); ++i)
        m.addItem (i + 1, juce::String (juce::roundToInt (sizes[i] * 100.0f)) + "%", true, std::abs (cur - sizes[i]) < 0.02f);
    m.addSeparator();
    m.addItem (100, "Fit to screen");
    juce::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&sizeButton),
                     [safe, sizes] (int r)
                     {
                         if (safe == nullptr || r == 0) return;
                         if (r == 100) safe->setScale (safe->defaultScale());
                         else if (r >= 1 && r <= (int) std::size (sizes)) safe->setScale (sizes[r - 1]);
                     });
}

// Right-click on a tab, a rocker or a control: MIDI Learn for that parameter, its learned
// controls, and below them the DAW's own menu for the parameter (automation lanes and so on,
// where the host offers one through VST3).
void LowreyAudioProcessorEditor::showParamMenu (const juce::String& paramID)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (paramID));
    const int idx = proc.paramIndex (paramID);
    if (prm == nullptr || idx < 0) return;

    SafeMenuItems items { this, 0x40000 }; // IDs far from the ones a host uses

    juce::PopupMenu m;
    m.setLookAndFeel (&lnf);
    m.addSectionHeader (prm->getName (64));

    const bool learning = proc.getMidiLearnParam() == idx;
    items.add (m, learning ? "Cancel MIDI Learn" : "MIDI Learn: move a control or press a key", true, learning,
         [this, idx, learning] { if (learning) proc.cancelMidiLearn(); else proc.startMidiLearn (idx); timerCallback(); });

    const bool stepped = prm->isBoolean() || prm->isDiscrete();
    for (int key : proc.getMidiKeys (idx))
    {
        juce::PopupMenu sub;
        sub.setLookAndFeel (&lnf);
        const bool toggle = proc.isMidiToggle (key);
        items.add (sub, stepped ? "Switch: on from 64 up, or while the key is held" : "Follow the control", true, ! toggle,
             [this, key] { proc.setMidiToggle (key, false); });
        items.add (sub, stepped ? "Toggle: every press flips it" : "Toggle: every press jumps between min and max", true, toggle,
             [this, key] { proc.setMidiToggle (key, true); });
        sub.addSeparator();
        items.add (sub, "Forget this control", true, false, [this, key] { proc.forgetMidiKey (key); });
        m.addSubMenu ("Learned: " + LowreyAudioProcessor::midiKeyName (key), sub);
    }

    if (! prm->isBoolean())
        items.add (m, "Reset to default", true, false, [this, paramID]
             {
                 if (auto* p = proc.apvts.getParameter (paramID))
                 {
                     p->beginChangeGesture();
                     p->setValueNotifyingHost (p->getDefaultValue());
                     p->endChangeGesture();
                 }
             });

    if (auto* ctx = getHostContext())
        if (auto hostMenu = ctx->getContextMenuForParameter (prm))
        {
            const auto hm = hostMenu->getEquivalentPopupMenu();
            if (hm.getNumItems() > 0)
            {
                m.addSeparator();
                m.addSectionHeader ("DAW");
                for (juce::PopupMenu::MenuItemIterator it (hm); it.next();)
                    m.addItem (it.getItem());
            }
        }

    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

// Right-click on the panel or the wood: everything MIDI that is not tied to one tab.
void LowreyAudioProcessorEditor::showGlobalMenu()
{
    SafeMenuItems items { this, 1 };

    juce::PopupMenu m;
    m.setLookAndFeel (&lnf);
    m.addSectionHeader ("MIDI");

    const int layout = juce::roundToInt (getPlain (kParamMidiLayout));
    juce::PopupMenu layoutMenu;
    layoutMenu.setLookAndFeel (&lnf);
    items.add (layoutMenu, "Ch 1 Swell / Ch 2 Great / Ch 3 Pedal", true, layout == 0, [this] { setPlain (kParamMidiLayout, 0.0f); });
    items.add (layoutMenu, "One channel, split at C4 (pedal below C2)", true, layout == 1, [this] { setPlain (kParamMidiLayout, 1.0f); });
    m.addSubMenu ("Keyboard layout", layoutMenu);

    if (proc.getMidiLearnParam() >= 0)
        items.add (m, "Cancel MIDI Learn", true, true, [this] { proc.cancelMidiLearn(); timerCallback(); });

    const auto keys = proc.getMidiKeys();
    juce::PopupMenu maps;
    maps.setLookAndFeel (&lnf);
    maps.addSectionHeader ("Click one to forget it");
    for (int key : keys)
        if (auto* prm = proc.paramAt (proc.getMidiMapParam (key)))
            items.add (maps, LowreyAudioProcessor::midiKeyName (key) + "  >  " + prm->getName (48)
                           + (proc.isMidiToggle (key) ? "  (toggle)" : ""),
                 true, false, [this, key] { proc.forgetMidiKey (key); });
    m.addSubMenu ("Learned controls (" + juce::String ((int) keys.size()) + ")", maps, ! keys.empty());
    items.add (m, "Forget all learned controls", ! keys.empty(), false, [this] { proc.clearMidiMap(); showLcdMessage ("MIDI - all learned controls forgotten", 3000); });

    m.addSeparator();
    m.addSectionHeader ("Right-click a tab or a control to learn a MIDI CC or note for it");

    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
}

int LowreyAudioProcessorEditor::getControlParameterIndex (juce::Component& c)
{
    for (auto* comp = &c; comp != nullptr && comp != this; comp = comp->getParentComponent())
    {
        if (auto* t = dynamic_cast<TabButton*> (comp)) return proc.paramIndex (t->paramID);
        if (comp == &expressionSlider) return proc.paramIndex (kParamExpression);
        if (comp == &masterKnob)       return proc.paramIndex (kParamMaster);
        if (comp == &glideButton)      return proc.paramIndex (kParamGlide);
        if (comp == &cleanButton)      return proc.paramIndex (kParamClean);
    }
    return -1;
}

void LowreyAudioProcessorEditor::showLcdMessage (const juce::String& text, int forMs)
{
    lcdMessage = text;
    lcdMessageUntil = forMs > 0 ? juce::Time::getMillisecondCounter() + (juce::uint32) forMs : 0;
}

bool LowreyAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    auto c = key.getTextCharacter();
    if (c == 0) c = (juce::juce_wchar) key.getKeyCode();
    if (key.getModifiers().isCommandDown())
    {
        if (c == '+' || c == '=') { setScale (getScale() + 0.25f); return true; }
        if (c == '-')             { setScale (getScale() - 0.25f); return true; }
        return false;
    }
    if (key == juce::KeyPress::leftKey)  { stepPreset (-1); return true; }
    if (key == juce::KeyPress::rightKey) { stepPreset (1);  return true; }
    return false;
}

void LowreyAudioProcessorEditor::stepPreset (int delta)
{
    proc.stepPreset (delta);
    showLcdMessage ({});
    timerCallback();
}

// ------------------------------------------------------------------------------- presets

void LowreyAudioProcessorEditor::presetDone (bool ok, const juce::String& what, const juce::String& error)
{
    showLcdMessage (ok ? what : "NOT DONE: " + error, ok ? 2500 : 5000);
    timerCallback();
}

void LowreyAudioProcessorEditor::showPresetMenu (bool fromButton)
{
    proc.refreshPresetList(); // files may have been added or removed outside the plugin
    const auto& list = proc.getPresetList();
    const int cur = proc.getPresetIndex();
    juce::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
    auto load = [safe] (int i)
    {
        return [safe, i]
        {
            if (safe == nullptr) return;
            const auto& l = safe->proc.getPresetList();
            if (! juce::isPositiveAndBelow (i, (int) l.size())) return;
            juce::String error;
            const bool ok = l[(size_t) i].factory >= 0 ? safe->proc.loadPreset (i) : safe->proc.loadPresetFile (l[(size_t) i].file, error);
            safe->presetDone (ok, {}, error);
        };
    };

    juce::PopupMenu m;
    m.setLookAndFeel (&lnf);
    m.addItem ("Init", true, false, [safe] { if (safe != nullptr) { safe->proc.initPreset(); safe->presetDone (true, {}, {}); } });
    m.addSectionHeader ("FACTORY");
    // factory presets from a book go in a submenu per book, in list order; the submenu holding
    // the current preset is ticked
    struct Book { juce::String name; juce::PopupMenu menu; bool current = false; };
    std::vector<Book> books;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& e = list[(size_t) i];
        if (e.factory < 0) continue;
        if (e.folder.isEmpty()) { m.addItem (e.name, true, i == cur, load (i)); continue; }
        if (books.empty() || books.back().name != e.folder) books.push_back ({ e.folder, {}, false });
        books.back().menu.addItem (e.name, true, i == cur, load (i));
        books.back().current = books.back().current || i == cur;
    }
    for (auto& b : books) m.addSubMenu (b.name, b.menu, true, nullptr, b.current);
    std::map<juce::String, juce::PopupMenu> folders;
    bool anyUser = false;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& e = list[(size_t) i];
        if (e.factory >= 0) continue;
        if (! anyUser) { m.addSectionHeader ("USER"); anyUser = true; }
        if (e.folder.isEmpty()) m.addItem (e.name, true, i == cur, load (i));
        else folders[e.folder].addItem (e.name, true, i == cur, load (i));
    }
    for (auto& [name, sub] : folders) m.addSubMenu (name, sub);
    if (! anyUser) { m.addSectionHeader ("USER"); m.addItem ("(none yet: SAVE makes one)", false, false, nullptr); }

    m.addSeparator();
    const bool isUser = proc.getPresetFile().existsAsFile();
    m.addItem (isUser ? "Save \"" + proc.getPresetName() + "\"" : juce::String ("Save..."), true, false, [safe] { if (safe != nullptr) safe->saveCurrentPreset(); });
    m.addItem ("Save As...", true, false, [safe] { if (safe != nullptr) safe->savePresetAs(); });
    m.addItem ("Load from File...", true, false, [safe] { if (safe != nullptr) safe->loadPresetFromFile(); });
    m.addItem (isUser ? "Delete \"" + proc.getPresetName() + "\"..." : juce::String ("Delete"), isUser, false, [safe] { if (safe != nullptr) safe->deleteCurrentPreset(); });
    m.addSeparator();
    m.addItem ("Open Presets Folder", true, false, [safe]
    {
        if (safe == nullptr) return;
        const auto folder = safe->proc.getUserPresetFolder();
        folder.createDirectory();
        folder.startAsProcess();
    });

    auto options = juce::PopupMenu::Options();
    if (fromButton) options = options.withTargetComponent (&browseButton);
    else            options = options.withTargetScreenArea (surface.localAreaToGlobal (lcdArea));
    m.showMenuAsync (options);
}

void LowreyAudioProcessorEditor::saveCurrentPreset()
{
    const auto f = proc.getPresetFile();
    if (! f.existsAsFile()) { savePresetAs(); return; }
    juce::String error;
    const bool ok = proc.savePresetFile (f, error);
    presetDone (ok, "SAVED " + f.getFileNameWithoutExtension(), error);
}

void LowreyAudioProcessorEditor::savePresetAs()
{
    const auto folder = proc.getUserPresetFolder();
    folder.createDirectory();
    const auto start = proc.getPresetFile().existsAsFile() ? proc.getPresetFile()
                                                            : folder.getChildFile (juce::File::createLegalFileName (proc.getPresetName()) + ".fxp");
    chooser = std::make_unique<juce::FileChooser> ("Save preset", start, "*.fxp");
    juce::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (safe == nullptr || f == juce::File()) return;
                              juce::String error;
                              const bool ok = safe->proc.savePresetFile (f, error);
                              safe->presetDone (ok, "SAVED " + f.getFileNameWithoutExtension(), error);
                          });
}

void LowreyAudioProcessorEditor::loadPresetFromFile()
{
    const auto folder = proc.getUserPresetFolder();
    chooser = std::make_unique<juce::FileChooser> ("Load preset", folder.isDirectory() ? folder : juce::File(), "*.fxp");
    juce::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (safe == nullptr || f == juce::File()) return;
                              juce::String error;
                              const bool ok = safe->proc.loadPresetFile (f, error);
                              safe->presetDone (ok, {}, error);
                          });
}

void LowreyAudioProcessorEditor::deleteCurrentPreset()
{
    const auto f = proc.getPresetFile();
    if (! f.existsAsFile()) return;
    juce::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("Delete preset")
                                      .withMessage ("Move \"" + f.getFileName() + "\" to the bin?")
                                      .withButton ("Delete")
                                      .withButton ("Cancel")
                                      .withAssociatedComponent (this),
                                  [safe, f] (int result)
                                  {
                                      if (safe == nullptr || result != 1) return;
                                      const bool ok = safe->proc.deleteUserPreset (f);
                                      safe->presetDone (ok, "DELETED " + f.getFileNameWithoutExtension(), "cannot delete " + f.getFileName());
                                  });
}

void LowreyAudioProcessorEditor::setPlain (const juce::String& id, float plain)
{
    if (auto* p = proc.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
        p->endChangeGesture();
    }
}

float LowreyAudioProcessorEditor::getPlain (const juce::String& id) const
{
    if (auto* v = proc.apvts.getRawParameterValue (id)) return v->load();
    return 0.0f;
}

void LowreyAudioProcessorEditor::buildTabs()
{
    auto add = [this] (const TabDef& d, bool rocker, bool fx, bool gr) -> TabButton*
    {
        auto t = std::make_unique<TabButton> (d, rocker, fx, gr);
        const juce::String id (d.id);
        auto* raw = t.get();
        const int pedalLevel = pedalLevelOfTab (d.id);
        t->paramID = pedalLevel >= 0 ? juce::String (kParamPedLevel) : id;
        t->onMenu = [this, raw] { showParamMenu (raw->paramID); };

        if (isAccompTab (d.id))
        {
            // three states: Off -> Soft -> Med. -> Off
            t->getState = [this, id] { return (int) std::lround (getPlain (id)); };
            t->onPress  = [this, id] { setPlain (id, (float) (((int) std::lround (getPlain (id)) + 1) % 3)); };
            t->setTooltip ("Accomp 8': click cycles Off, Soft, Med.");
        }
        else if (pedalLevel >= 0)
        {
            const int idx = pedalLevel;
            t->getState = [this, idx] { return (int) std::lround (getPlain (kParamPedLevel)) == idx ? 1 : 0; };
            t->onPress  = [this, idx] { setPlain (kParamPedLevel, (float) idx); };
        }
        else
        {
            t->getState = [this, id] { return getPlain (id) > 0.5f ? 1 : 0; };
            t->setOn    = [this, id] (bool on)
            {
                if ((getPlain (id) > 0.5f) == on) return;
                setPlain (id, on ? 1.0f : 0.0f);
            };
            // press flips the tab; dragging on sets every tab you cross to the same position
            t->onPress = [this, id, rocker]
            {
                const bool on = getPlain (id) <= 0.5f;
                setPlain (id, on ? 1.0f : 0.0f);
                sweep = on ? 1 : 0;
                sweepRockers = rocker;
            };
            t->onDrag = [this] (const juce::MouseEvent& e)
            {
                if (sweep < 0) return;
                const auto pos = e.getEventRelativeTo (&surface).position.toInt();
                if (auto* other = dynamic_cast<TabButton*> (surface.getComponentAt (pos)))
                    if (other->setOn && other->isRocker() == sweepRockers)
                        other->setOn (sweep == 1);
            };
            t->onRelease = [this] { sweep = -1; };

            if (id.startsWith ("sw_solo") || id.startsWith ("gr_solo"))
                t->setTooltip ("Solo: no tone of its own. Raises the other tabs of its group by 8 dB.");
            else if (id == "sw_tonecolor")
                t->setTooltip ("Tone Color 2 2/3': sounds only while Quint 5 1/3' is on.");
            else if (*d.sub != 0)
                t->setTooltip (juce::String ("Switches on: ") + d.sub);
        }
        surface.addAndMakeVisible (*t);
        tabs.push_back (std::move (t));
        return raw;
    };

    auto group = [&] (const char* label, const TabDef* defs, int from, int to, bool rocker, bool fx, bool gr)
    {
        Group g; g.label = juce::CharPointer_UTF8 (label);
        for (int i = from; i < to; ++i) g.tabs.push_back (add (defs[i], rocker, fx, gr));
        return g;
    };

    swell.silk = "SWELL";
    swell.groups = { group ("16'", kSwellTabs, 0, 4, false, false, false), group ("8'", kSwellTabs, 4, 11, false, false, false),
                     group ("4'", kSwellTabs, 11, 14, false, false, false), group ("2'", kSwellTabs, 14, 16, false, false, false),
                     group ("MUTATIONS", kSwellTabs, 16, kNumSwellTabs, false, false, false) };
    effects.silk = "SPECIAL EFFECTS";
    effects.groups = { group ("SUSTAIN / ATTACK", kEffectTabs, 0, kNumEffectSwitches, false, true, false),
                       group ("EFFECT VOICES", kEffectTabs, kNumEffectSwitches, kNumEffectTabs, false, true, false) };
    great.silk = "GREAT";
    great.groups = { group ("8'", kGreatTabs, 0, 11, false, false, true), group ("4'", kGreatTabs, 11, kNumGreatTabs, false, false, true) };
    vibGlide.silk = "VIBRATO - GLIDE";
    vibGlide.groups = { group ("VIBRATO", kRockerTabs, 0, 3, true, false, false), group ("GLIDE", kRockerTabs, 3, kFirstControlRocker, true, false, false) };
    controls.silk = "CONTROLS";
    controls.groups = { group ("AUTO ORCH. (AOC)", kRockerTabs, kFirstControlRocker, 7, true, false, false),
                        group ("SWELL TO GREAT - SWELL TREM - CANCEL", kRockerTabs, 7, 11, true, false, false),
                        group ("VOLUME - TONE", kRockerTabs, 11, kFirstPedalRocker, true, false, false),
                        group ("PEDAL", kRockerTabs, kFirstPedalRocker, kNumRockerTabs, true, false, false) };
}

int LowreyAudioProcessorEditor::groupWidth (const Group& g) const
{
    if (g.tabs.empty()) return 0;
    const int w = g.tabs.front()->getWidth() > 0 ? g.tabs.front()->getWidth() : dims::stopW;
    return (int) g.tabs.size() * w + ((int) g.tabs.size() - 1) * dims::railGap + 2 * dims::railPadX;
}

void LowreyAudioProcessorEditor::layout()
{
    using namespace dims;

    // give every tab its size first, so that groupWidth() can use it
    for (auto* s : { &swell, &effects, &great })
        for (auto& g : s->groups) for (auto* t : g.tabs) t->setSize (stopW, stopH);
    for (auto* s : { &vibGlide, &controls })
        for (auto& g : s->groups) for (auto* t : g.tabs) t->setSize (rockW, rockH);

    auto sectionWidth = [this] (const Section& s, int gap)
    {
        int w = 0;
        for (auto& g : s.groups) w += groupWidth (g);
        return w + gap * ((int) s.groups.size() - 1);
    };

    const int presetMin = 5 * 34 + 4 * 6 + 20 + 230;
    const int inner = juce::jmax (sectionWidth (swell, groupGap),
                                  sectionWidth (effects, groupGap) + colGap + presetMin,
                                  sectionWidth (great, groupGap) + colGap + sectionWidth (vibGlide, groupGap),
                                  sectionWidth (controls, groupGap));

    const int rowH = silkH + silkGap + footH + 3 + railPadTop + stopH + railPadBottom;
    const int lowerRowH = silkH + silkGap + footH + 3 + railPadTop + rockH + railPadBottom;
    const int panelW = inner + 2 * panelPadX;
    const int upperH = panelPadTop + 3 * rowH + 2 * rowGap + panelPadBottom;
    const int lowerH = panelPadTop + lowerRowH + panelPadBottom;

    baseW = panelW + 2 * frameX;
    baseH = frameTop + brandH + upperH + panelGap + lowerH + frameBottom;
    surface.setBounds (0, 0, baseW, baseH);

    brandArea  = { frameX, frameTop, panelW, brandH };
    panelUpper = { frameX, frameTop + brandH, panelW, upperH };
    panelLower = { frameX, panelUpper.getBottom() + panelGap, panelW, lowerH };

    // place a section: silk label on top, then footage labels and rails
    auto place = [&] (Section& s, juce::Rectangle<int> area, bool alignRight, bool spread)
    {
        s.area = area;
        int x = area.getX();
        const int total = sectionWidth (s, groupGap);
        int gap = groupGap;
        if (spread && s.groups.size() > 1) gap = (area.getWidth() - (total - groupGap * ((int) s.groups.size() - 1))) / ((int) s.groups.size() - 1);
        else if (alignRight) x = area.getRight() - total;

        const int railY = area.getY() + silkH + silkGap + footH + 3;
        for (auto& g : s.groups)
        {
            const int gw = groupWidth (g);
            const int th = g.tabs.front()->getHeight();
            g.rail = { x, railY, gw, railPadTop + th + railPadBottom };
            int tx = x + railPadX;
            for (auto* t : g.tabs) { t->setTopLeftPosition (tx, railY + railPadTop); tx += t->getWidth() + railGap; }
            x += gw + gap;
        }
    };

    const int left = panelUpper.getX() + panelPadX;
    int y = panelUpper.getY() + panelPadTop;
    place (swell, { left, y, inner, rowH }, false, false);
    y += rowH + rowGap;

    const int fxW = sectionWidth (effects, groupGap);
    place (effects, { left, y, fxW, rowH }, false, false);
    presetArea = { left + fxW + colGap, y, inner - fxW - colGap, rowH };
    y += rowH + rowGap;

    const int grW = sectionWidth (great, groupGap);
    place (great, { left, y, grW, rowH }, false, false);
    place (vibGlide, { left + grW + colGap, y, inner - grW - colGap, rowH }, true, false);

    place (controls, { left, panelLower.getY() + panelPadTop, inner, lowerRowH }, false, true);

    // preset box: arrows and BROWSE above SAVE and LOAD, the display to the right
    presetBox = presetArea.withTrimmedTop (silkH + silkGap + 4);
    auto box = presetBox.reduced (10);
    auto grid = box.removeFromLeft (5 * 34 + 4 * 6);
    grid = grid.withSizeKeepingCentre (grid.getWidth(), 2 * 32 + 4);
    auto row1 = grid.removeFromTop (32);
    grid.removeFromTop (4);
    auto row2 = grid;
    prevButton.setBounds (row1.removeFromLeft (40));
    row1.removeFromLeft (6);
    nextButton.setBounds (row1.removeFromLeft (40));
    row1.removeFromLeft (6);
    browseButton.setBounds (row1);
    saveButton.setBounds (row2.removeFromLeft ((row2.getWidth() - 6) / 2));
    row2.removeFromLeft (6);
    loadButton.setBounds (row2);
    box.removeFromLeft (12);
    lcdArea = box;

    // brand bar: size, glide switch, expression, master
    auto bar = brandArea.reduced (2, 4);
    bar.removeFromLeft (240);
    auto right = bar.removeFromRight (676);
    masterKnob.setBounds (right.removeFromRight (120).withSizeKeepingCentre (120, 24));
    masterLabel = right.removeFromRight (62);
    right.removeFromRight (16);
    cleanButton.setBounds (right.removeFromRight (64).withSizeKeepingCentre (64, 30));
    right.removeFromRight (12);
    expressionSlider.setBounds (right.removeFromRight (170).withSizeKeepingCentre (170, 24));
    expressionLabel = right.removeFromRight (90);
    right.removeFromRight (16);
    glideButton.setBounds (right.removeFromRight (78).withSizeKeepingCentre (78, 30));
    right.removeFromRight (12);
    sizeButton.setBounds (right.removeFromRight (50).withSizeKeepingCentre (50, 24));
}

juce::String LowreyAudioProcessorEditor::lcdLine (int which) const
{
    juce::StringArray on;
    auto isOn = [this] (const char* id) { return getPlain (id) > 0.5f; };

    if (which == 0) for (auto& t : kSwellTabs) { if (isOn (t.id)) on.add (tabName (t)); }
    if (which == 1) for (auto& t : kEffectTabs) { if (isOn (t.id)) on.add (*t.up != 0 ? tabName (t) + " " + t.dn : tabName (t)); }
    if (which == 2)
        for (auto& t : kGreatTabs)
        {
            if (isAccompTab (t.id))
            {
                const int a = (int) std::lround (getPlain (t.id));
                if (a > 0) on.add (tabName (t) + " " + (a == 1 ? t.up : t.dn));
            }
            else if (isOn (t.id)) on.add (tabName (t));
        }
    if (which == 3)
    {
        auto shortName = [] (const juce::String& n)
        {
            if (n.startsWith ("Swell to Great")) return juce::String ("S>G");
            if (n.startsWith ("Swell Trem")) return juce::String ("Sw Trem");
            if (n.startsWith ("Swell Cancel")) return juce::String ("Sw Cancel");
            if (n.startsWith ("Trem. Vibrato")) return juce::String ("Trem");
            if (n.startsWith ("Auto Orch.")) return juce::String ("AOC");
            return n;
        };
        for (auto& t : kRockerTabs)
        {
            if (pedalLevelOfTab (t.id) >= 0) continue;
            if (isOn (t.id)) on.add (*t.up != 0 ? shortName (t.name) + " " + t.dn : shortName (t.name));
        }
        static const char* lv[] = { "Ped Soft", "Ped Med.", "Ped Full" };
        on.add (lv[juce::jlimit (0, 2, (int) std::lround (getPlain (kParamPedLevel)))]);
    }
    return on.isEmpty() ? juce::String ("-") : on.joinIntoString (" . ");
}

juce::StringArray LowreyAudioProcessorEditor::lcdText() const
{
    juce::StringArray lines;
    // line 0: the preset (or a message), lines 1-4: the tabs that are on, entry 5: where the
    // preset sits in the list, drawn at the right of line 0
    juce::String head = lcdMessage, where;
    if (head.isEmpty())
    {
        head = proc.getPresetName() + (proc.isPresetModified() ? " *" : "");
        const int i = proc.getPresetIndex();
        const auto& list = proc.getPresetList();
        if (i >= 0) where = (list[(size_t) i].factory >= 0 ? "FACTORY " : "USER ") + juce::String (i + 1) + "/" + juce::String ((int) list.size());
        else if (proc.getPresetFile() != juce::File()) where = "FILE";
    }
    lines.add (head);
    for (int i = 0; i < 4; ++i) lines.add (lcdLine (i));
    lines.add (where);
    return lines;
}

void LowreyAudioProcessorEditor::timerCallback()
{
    // MIDI learn feedback on the display
    const int learned = proc.takeLearnedKey();
    const int learning = proc.getMidiLearnParam();
    if (learned >= 0)
    {
        juce::String name;
        if (auto* prm = proc.paramAt (proc.getMidiMapParam (learned))) name = prm->getName (40);
        showLcdMessage ("LEARNED " + LowreyAudioProcessor::midiKeyName (learned) + " > " + name, 4000);
        showingLearn = false;
    }
    else if (learning >= 0)
    {
        if (auto* prm = proc.paramAt (learning)) lcdMessage = "MIDI LEARN " + prm->getName (40) + ": move a control";
        lcdMessageUntil = 0;
        showingLearn = true;
    }
    else if (showingLearn) { showLcdMessage ({}); showingLearn = false; } // cancelled
    if (lcdMessageUntil != 0 && juce::Time::getMillisecondCounter() > lcdMessageUntil) showLcdMessage ({});

    cleanButton.setLatched (getPlain (kParamClean) > 0.5f);

    for (auto& t : tabs)
    {
        const int s = t->getState ? t->getState() : 0;
        if (s != t->lastState) { t->lastState = s; t->repaint(); }
    }
    auto text = lcdText();
    if (text != lastLcd) { lastLcd = std::move (text); surface.repaint (lcdArea.expanded (3)); }
}

void LowreyAudioProcessorEditor::paintSurface (juce::Graphics& g)
{
    const bool hasWood = textures->get (baseW, baseH).isValid(); // starts the render the first time
    const float px = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (! background.isValid() || std::abs (px - backgroundScale) > 1.0e-3f || hasWood != backgroundHasWood)
    {
        background = juce::Image (juce::Image::RGB, juce::jmax (1, juce::roundToInt ((float) baseW * px)),
                                  juce::jmax (1, juce::roundToInt ((float) baseH * px)), false); // native: stays on the GPU
        juce::Graphics bg (background);
        bg.addTransform (juce::AffineTransform::scale ((float) background.getWidth() / (float) baseW, (float) background.getHeight() / (float) baseH));
        paintBackground (bg);
        backgroundScale = px;
        backgroundHasWood = hasWood;
    }
    g.drawImageTransformed (background, juce::AffineTransform::scale ((float) baseW / (float) background.getWidth(), (float) baseH / (float) background.getHeight()));
    paintDisplay (g);
}

void LowreyAudioProcessorEditor::paintBackground (juce::Graphics& g)
{
    const auto all = surface.getLocalBounds().toFloat();

    // cabinet wood
    const auto img = textures->get (baseW, baseH);
    if (img.isValid())
    {
        g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
        g.drawImage (img, all, juce::RectanglePlacement::stretchToFit);
    }
    else skin::drawWoodFallback (g, all);
    skin::drawLacquer (g, all);

    // name and controls on the top rail
    const auto brand = brandArea.toFloat();
    skin::drawEngraved (g, "SSO-25", brand.withTrimmedLeft (6.0f).withWidth (150.0f),
                        skin::sans (20.0f).withExtraKerningFactor (0.42f), juce::Justification::centredLeft);
    skin::drawEngraved (g, "derickgtwk", brand.withTrimmedLeft (139.0f).withWidth (130.0f).translated (0.0f, 2.0f),
                        skin::sans (10.0f, false).withExtraKerningFactor (0.35f), juce::Justification::centredLeft);
    skin::drawEngraved (g, "EXPRESSION", expressionLabel.toFloat(), skin::sans (9.5f).withExtraKerningFactor (0.15f), juce::Justification::centredRight);
    skin::drawEngraved (g, "MASTER", masterLabel.toFloat(), skin::sans (9.5f).withExtraKerningFactor (0.15f), juce::Justification::centredRight);

    const auto metal = textures->getMetal();
    skin::drawPanel (g, panelUpper.toFloat(), metal, all);
    skin::drawPanel (g, panelLower.toFloat(), metal, all);

    for (auto* s : { &swell, &effects, &great, &vibGlide, &controls })
    {
        skin::drawSilk (g, s->silk, s->area.toFloat().withHeight ((float) dims::silkH));
        for (auto& grp : s->groups)
        {
            g.setColour (sc::silk.withAlpha (0.9f));
            g.setFont (skin::sans (8.6f, false).withExtraKerningFactor (0.18f));
            g.drawText (grp.label, grp.rail.getX() + 3, grp.rail.getY() - dims::footH - 3, grp.rail.getWidth() + 200, dims::footH,
                        juce::Justification::bottomLeft);
            skin::drawSlot (g, grp.rail.toFloat());
        }
    }

    // preset box
    skin::drawSilk (g, "PRESETS", presetArea.toFloat().withHeight ((float) dims::silkH));
    const auto box = presetBox.toFloat();
    g.setColour (juce::Colour (0xff080707));
    g.fillRoundedRectangle (box, 4.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black, 0, box.getY(), juce::Colours::transparentBlack, 0, box.getY() + 8.0f, false));
    g.fillRoundedRectangle (box, 4.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (box.reduced (0.5f), 4.0f, 1.0f);
}

void LowreyAudioProcessorEditor::paintDisplay (juce::Graphics& g)
{
    const auto r = lcdArea.toFloat();
    g.setColour (juce::Colour (0xff020202));
    g.fillRoundedRectangle (r.expanded (2.5f), 4.5f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1c1106), 0, r.getY(), sc::lcdBg, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.0f);

    auto text = r.reduced (10.0f, 7.0f);
    const float lineH = text.getHeight() / 5.0f;
    g.setFont (skin::mono (11.5f));
    static const char* labels[] = { "SWL", "EFX", "GRT", "CTL" };
    for (int i = 0; i < lastLcd.size() && i < 5; ++i)
    {
        auto row = text.removeFromTop (lineH);
        if (i == 0)
        {
            if (lastLcd.size() > 5 && lastLcd[5].isNotEmpty())
            {
                g.setColour (sc::lcdDim);
                g.setFont (skin::mono (9.5f));
                const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), lastLcd[5]) + 4.0f;
                g.drawText (lastLcd[5], row.removeFromRight (w), juce::Justification::centredRight, false);
                row.removeFromRight (8.0f);
                g.setFont (skin::mono (11.5f));
            }
            g.setColour (sc::lcd.withAlpha (0.22f));
            g.drawText (lastLcd[0], row.translated (0.0f, 0.6f).expanded (0.6f, 0.0f), juce::Justification::centredLeft, true);
            g.setColour (sc::lcd);
            g.drawText (lastLcd[0], row, juce::Justification::centredLeft, true);
            continue;
        }
        g.setColour (sc::lcdDim);
        g.drawText (labels[i - 1], row.removeFromLeft (34.0f), juce::Justification::centredLeft, false);
        g.setColour (sc::lcd.withAlpha (0.22f)); // phosphor glow
        g.drawText (lastLcd[i], row.translated (0.0f, 0.6f).expanded (0.6f, 0.0f), juce::Justification::centredLeft, true);
        g.setColour (sc::lcd);
        g.drawText (lastLcd[i], row, juce::Justification::centredLeft, true);
    }

    // glass
    juce::ColourGradient glass (juce::Colours::white.withAlpha (0.07f), r.getX(), r.getY(), juce::Colours::transparentWhite,
                                r.getX() + r.getWidth() * 0.35f, r.getY() + r.getHeight() * 0.7f, false);
    g.setGradientFill (glass);
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}
