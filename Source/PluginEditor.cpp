#include "PluginEditor.h"
#include "DiagLog.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#if YUP_EMSCRIPTEN
#include <emscripten.h>
#endif

using namespace lowrey;
namespace sc = skin::colours;
using R = yup::Rectangle<float>;

namespace dims
{
// Same console as the JUCE version: tabs and rails keep their size, everything is in base units.
constexpr float stopW = 46, stopH = 108, rockW = 46, rockH = 86;
constexpr float railGap = 3, railPadX = 4, railPadTop = 3, railPadBottom = 7;
constexpr float groupGap = 8, rowGap = 6, silkH = 12, silkGap = 2, footH = 11, colGap = 12;
constexpr float panelPadX = 14, panelPadTop = 8, panelPadBottom = 10;
constexpr float frameX = 14, frameTop = 5, woodH = 36, frameBottom = 12, panelGap = 8;
constexpr float stripH = 40; // the hardware strip at the top of the upper metal panel
constexpr float plateH = 220; // the Symphonizer plate under it (strings row 68, brass row 84, the D575 Choir's row 68)
constexpr float kStringRowH = 68;
constexpr float kSynthRowH = 104;   // the synthesizer's fader strip at the plate's foot (owner, 2026-12-22)
constexpr float keySlipH = 16; // the name printed on the Great's title rule, between the manuals
constexpr float tabMoveSeconds = 0.085f; // how long a tab takes to tip over
} // namespace dims

namespace
{
struct Look { yup::Color base, ink; float gloss; };

Look lookFor (const TabDef& d, bool effect, bool great, bool rocker, float age)
{
    switch (d.colour)
    {
        case TabColour::Ivory:
        {
            // new and clean: nearly white, as on the photos of the console (owner, 2026-12-17)
            const auto base = sc::ivoryNew;
            const auto ink = effect ? sc::inkEffect : ((great || rocker) ? sc::inkGreat : sc::inkSwell);
            return { base, ink, 0.45f };
        }
        case TabColour::Bordo: return { sc::bordo, sc::inkLight, 0.85f };
        case TabColour::Black: return { sc::black, sc::inkLight, 1.0f };
        case TabColour::Slate: return { sc::slate, sc::inkLight, 0.85f };
        case TabColour::Green: return { sc::green, yup::Color (0xfff0e2b0), 0.85f };   // pale gold lettering, as on the photo
    }
    return { sc::ivory, sc::inkGreat, 0.45f };
}

// a tablet seen in perspective: the end that swings away is narrower (insets per side)
yup::Path tabletPath (R f, float r, float insetTop, float insetBottom, float rBottom = -1.0f, float taperFrom = 0.0f)
{
    const float rb = rBottom < 0.0f ? r : rBottom;
    const float yT = f.getY() + f.getHeight() * taperFrom;   // the sides stay straight down to here
    const float x0t = f.getX() + insetTop, x1t = f.getRight() - insetTop;
    const float x0b = f.getX() + insetBottom, x1b = f.getRight() - insetBottom;
    const float y0 = f.getY(), y1 = f.getBottom();
    yup::Path p;
    p.moveTo (x0t + r, y0);
    p.lineTo (x1t - r, y0);
    p.quadTo (x1t, y0 + r, x1t, y0);
    if (taperFrom > 0.0f) { p.lineTo (x1t, yT); p.quadTo (x1b, y1 - rb, x1t, yT + (y1 - rb - yT) * 0.6f); }   // straight at the top, curving in lower down
    else p.lineTo (x1b, y1 - rb);
    p.quadTo (x1b - rb, y1, x1b, y1);
    p.lineTo (x0b + rb, y1);
    p.quadTo (x0b, y1 - rb, x0b, y1);
    if (taperFrom > 0.0f) p.quadTo (x0t, yT, x0t, yT + (y1 - rb - yT) * 0.6f);
    p.lineTo (x0t, y0 + r);
    p.quadTo (x0t + r, y0, x0t, y0);
    p.close();
    return p;
}

// the band of a soft reflection: transparent, then c at the middle, then transparent
yup::ColorGradient band (yup::Color c, float y0, float y1)
{
    return yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (c.withAlpha (0.0f), 0.0f, y0, 0.0f),
        yup::ColorGradient::ColorStop (c, 0.0f, 0.5f * (y0 + y1), 0.5f),
        yup::ColorGradient::ColorStop (c.withAlpha (0.0f), 0.0f, y1, 1.0f) });
}

// a faint reflection of the room slanting across a tablet, soft on every side: a band whose
// gradient runs across the slant, so nothing in it has a hard edge
void slantedSheen (yup::Graphics& g, R face, float alpha)
{
    const float fw = face.getWidth(), fh = face.getHeight();
    const float s = fh * 0.16f;                       // how much it rises from left to right
    const float len = std::sqrt (fw * fw + s * s);
    const float nx = s / len, ny = fw / len;          // across the slant
    const float cx = face.getCenterX(), cy = face.getY() + fh * 0.47f - s * 0.5f;
    const float half = fh * 0.13f;
    auto pt = [&] (float k) { return yup::Point<float> (cx + nx * half * k, cy + ny * half * k); };
    const auto p0 = pt (-1.0f), p1 = pt (1.0f), pc = pt (-0.3f);
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.0f), p0.getX(), p0.getY(), 0.0f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (alpha), pc.getX(), pc.getY(), 0.35f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.0f), p1.getX(), p1.getY(), 1.0f) }));
    g.fillRect (face);
}

// Footages as the console prints them: 5⅓' and 2⅔' with one fraction glyph each (the definitions
// and the parameter names keep plain "5 1/3'"); narrower, so they stay legible on a small window
yup::String printedFeet (const yup::String& s)
{
    return s.replace (" 1/3", yup::String::fromUTF8 ("\xe2\x85\x93"))
            .replace (" 2/3", yup::String::fromUTF8 ("\xe2\x85\x94"));
}

// Lettering sizes of the tabs (2026-12-18, owner: legible on a small window). The faces have room:
// bigger letters, a little less tracking, the state words of the rockers less faded.
constexpr float kTabName = 9.2f, kTabFoot = 8.8f, kTabSub = 7.8f, kRockName = 8.6f, kRockWord = 8.2f;
constexpr float kWordOff = 0.6f;   // ink of a rocker's word that is not engaged

yup::StringArray nameLines (const yup::String& name, const yup::Font& f, float spacing, float width)
{
    yup::StringArray lines;
    const auto plain = name.removeCharacters ("-");
    if (name.contains ("-") && skin::textWidth (plain, f, spacing) > width)
    {
        lines.add (name.upToFirstOccurrenceOf ("-", true, false));
        lines.add (name.fromFirstOccurrenceOf ("-", false, false));
    }
    else if (! name.contains ("-") && skin::textWidth (name, f, spacing) > width && name.contains (" "))
    {
        lines.add (name.upToLastOccurrenceOf (" ", false, false));
        lines.add (name.fromLastOccurrenceOf (" ", false, false));
    }
    else lines.add (plain);
    return lines;
}

constexpr float kSqueezeBeforeWrap = 1.0f / 0.85f; // a line is squeezed down to 85% at most before it wraps
                                                     // (was 70%, as JUCE does: too narrow on a small window)

// A name without its hyphenation marks ("Clari-net"), keeping the hyphens between footages
// ("Swell Cancel 8'-4'-2'", which used to print as 8'4'2')
yup::String unhyphenated (const yup::String& name)
{
    yup::String out;
    for (int i = 0; i < name.length(); ++i)
        if (name[i] != '-' || i == 0 || ! yup::CharacterFunctions::isLetter (name[i - 1]))
            out << yup::String::charToString (name[i]);
    return out;
}

bool isMenuClick (const yup::MouseEvent& e)
{
    return e.isRightButtonDown() || (e.isLeftButtonDown() && e.getModifiers().isControlDown() && yup::SystemStats::getOperatingSystemType() == yup::SystemStats::MacOSX);
}

yup::uint32 nowMs() { return yup::Time::getMillisecondCounter(); }
} // namespace

// ===================================================================================== TabButton

TabButton::TabButton (const TabDef& d, bool isRocker, bool isEffect, bool isGreat)
    : def (d), rocker (isRocker), effect (isEffect), great (isGreat)
{
    setTitle (tabName (d));
    setPaintMargin (3.0f, 3.0f, 3.0f, 6.0f); // room for the soft shadows
    // every tab is new and clean, none yellowed with age (owner, 2026-12-17)
    age = 0.0f;
}

void TabButton::mouseDown (const yup::MouseEvent& e)
{
    if (isDisabled && isDisabled()) { menuClick = true; return; }   // (menuClick: the release does nothing either)
    menuClick = isMenuClick (e);
    lastPressY = getHeight() > 0.0f ? yup::jlimit (0.0f, 1.0f, e.getPosition().getY() / getHeight()) : 0.5f;
    lastPressPixelY = e.getPosition().getY();
    touchPending = false;
    if (menuClick) { if (onMenu) onMenu(); }
    else if (e.isTouch())
    {
        // a finger waits: see touchGestures
        touchPending = true;
        touchGesturesAtPress = touchGestures;
        touchPressAt = e.getPosition();
    }
    else if (onPress) onPress();
}

bool TabButton::commitTouchPress()
{
    if (! touchPending) return true;
    touchPending = false;
    if (touchGestures != touchGesturesAtPress) { menuClick = true; return false; } // a pinch or a hold took the finger
    if (onPress) onPress();
    return true;
}

void TabButton::mouseDrag (const yup::MouseEvent& e)
{
    if (menuClick) return;
    // a finger that slides on is a sweep (or the Accomp 8' drag): the press comes first, as with the mouse
    if (touchPending && (e.getPosition().distanceTo (touchPressAt) < 6.0f || ! commitTouchPress())) return;
    if (onDrag) onDrag (e);
}

void TabButton::mouseUp (const yup::MouseEvent&)
{
    if (! menuClick && commitTouchPress() && ! menuClick && onRelease) onRelease();
    menuClick = false;
    touchPending = false;
}

// Resting positions. Stop tablets: -1 level (off); 2 on: tipped down, the lower end swings in
// while the top stays put; 0 upper end in, 1 lower end in (two-word tabs, which rock about the
// middle). Rockers: 0 upper end in, 1 lower end in. Accomp 8' tips down from its top hinge like
// the other stop tabs, in two steps: 3 half way (Soft), 4 all the way (Med.).
int TabButton::modeForState (int state) const
{
    if (rocker && threeWay) return yup::jlimit (0, 2, state);
    if (rocker) return state > 0 ? 1 : 0;
    const bool two = *def.up != 0;
    if (isLevelTab (def.id)) return state == 0 ? -1 : (state == 1 ? 3 : 4);
    if (two) return state > 0 ? 1 : 0;
    return state > 0 ? 2 : -1;
}

TabButton::Pose TabButton::poseFor (int mode) const
{
    const float w = getWidth(), h = getHeight();
    Pose p;
    switch (mode)
    {
        // on: the tablet pivots about its middle (owner's Lincolnwood photo, 2026-12-21): seen from
        // the player it stays in place, its upper end coming out (wider, as far as the gap to the
        // next tab allows) while the lower end goes in (narrower, shorter, in shade)
        case 2:  p.insetTop = -1.0f; p.insetBottom = w * 0.06f; p.liftBottom = h * 0.12f; p.shadeBottom = 0.85f; p.shadeBottomFrom = 0.32f;
                 p.bandCentre = 0.10f; p.bandH = 0.24f; p.bandAlpha = 0.20f; p.bandAdd = 0.05f; p.glint = 0.3f; p.topEdge = 1.3f;
                 p.shadowLift = 0.0f; break;
        case 1:  p.insetBottom = w * 0.10f; p.liftBottom = h * 0.09f; p.shadeBottom = 0.70f; p.shadeBottomFrom = 0.50f;
                 p.bandCentre = 0.14f; p.glint = 0.3f; p.shadowLift = 0.0f; p.label = 2; break;
        case 0:  p.insetTop = w * 0.10f; p.dropTop = h * 0.09f; p.shadeTop = 0.70f; p.shadeTopTo = 0.50f;
                 p.bandCentre = 0.66f; p.topEdge = 0.4f; p.label = 1; break;
        case 3:  p = lerp (poseFor (-1), poseFor (2), 0.5f); p.label = 1; break; // Accomp Soft: half way down
        case 4:  p = poseFor (2); p.label = 2; break;                           // Accomp Med.: all the way down
        default: break;
    }
    return p;
}

TabButton::Pose TabButton::lerp (const Pose& a, const Pose& b, float t)
{
    auto L = [t] (float x, float y) { return x + (y - x) * t; };
    Pose p;
    p.insetTop = L (a.insetTop, b.insetTop);           p.insetBottom = L (a.insetBottom, b.insetBottom);
    p.dropTop = L (a.dropTop, b.dropTop);              p.liftBottom = L (a.liftBottom, b.liftBottom);
    p.shadeTop = L (a.shadeTop, b.shadeTop);           p.shadeTopTo = a.shadeTop > 0 ? a.shadeTopTo : b.shadeTopTo;
    p.shadeBottom = L (a.shadeBottom, b.shadeBottom);  p.shadeBottomFrom = a.shadeBottom > 0 ? a.shadeBottomFrom : b.shadeBottomFrom;
    p.bandCentre = L (a.bandCentre, b.bandCentre);     p.bandH = L (a.bandH, b.bandH);
    p.bandAlpha = L (a.bandAlpha, b.bandAlpha);        p.bandAdd = L (a.bandAdd, b.bandAdd);
    p.glint = L (a.glint, b.glint);                    p.topEdge = L (a.topEdge, b.topEdge);
    p.shadowLift = L (a.shadowLift, b.shadowLift);
    p.label = t < 0.5f ? a.label : b.label;
    return p;
}

void TabButton::jumpToState()
{
    shownMode = fromMode = modeForState (getState ? getState() : 0);
    progress = 1.0f;
    repaint();
}

bool TabButton::animate (float dt)
{
    if (isDisabled && isDisabled() != lastDisabled) repaint();
    if (alt() != lastAlt) { lastAlt = alt(); repaint(); }
    const int target = modeForState (getState ? getState() : 0);
    if (shownMode == -99) { jumpToState(); return false; }
    if (target != shownMode)
    {
        // start from where the tablet is drawn now (it may still be moving)
        fromMode = progress >= 0.5f ? shownMode : fromMode;
        shownMode = target;
        progress = fromMode == shownMode ? 1.0f : 0.0f;
    }
    if (progress >= 1.0f) return false;
    progress = yup::jmin (1.0f, progress + dt / dims::tabMoveSeconds);
    repaint();
    return progress < 1.0f;
}

void TabButton::paint (yup::Graphics& g)
{
    // disabled (as DRIVE on LINE): the whole tab faded into the panel
    lastDisabled = isDisabled && isDisabled();
    auto fade = g.saveState();
    if (lastDisabled) g.setOpacity (0.35f);
    if (shownMode == -99) shownMode = fromMode = modeForState (getState ? getState() : 0);
    // ease in and out: the tablet starts and stops softly
    const float t = progress * progress * (3.0f - 2.0f * progress);
    if (rocker)
    {
        float pos = fromMode + ((float) shownMode - (float) fromMode) * t;
        if (threeWay) pos *= 0.5f;   // modes 0, 1, 2 -> upper in, level, lower in
        paintRocker (g, pos);
        return;
    }
    const auto pose = lerp (poseFor (fromMode), poseFor (shownMode), t);
    paintTablet (g, pose, shownMode == -1 && t > 0.5f);
}

// The tablet's shadow on the metal, painted by the editor's layer behind the tabs (it can reach
// further than the tab's own bounds) at the tab's place, following the tablet's shape as it moves.
void TabButton::paintShadow (yup::Graphics& g)
{
    if (rocker || ! isVisible()) return;
    if (shownMode == -99) shownMode = fromMode = modeForState (getState ? getState() : 0);
    const float t = progress * progress * (3.0f - 2.0f * progress);
    const auto p = lerp (poseFor (fromMode), poseFor (shownMode), t);
    const float w = getWidth(), h = getHeight();
    const R full (1.0f, 1.0f, w - 2.0f, h - 4.5f);
    const R face = skin::edges (full.getX(), full.getY() + p.dropTop, full.getRight(), full.getBottom() - p.liftBottom);
    auto shape = tabletPath (face, w * 0.05f, p.insetTop, p.insetBottom, w * 0.36f);
    shape.transform (yup::AffineTransform::translation (getX(), getY()));
    const float u = 1.0f;   // owner, 2026-12-21: the same soft, spread shadow whether the tablet is on or off
    auto fade = g.saveState();
    if (isDisabled && isDisabled()) g.setOpacity (0.35f);
    // the cast shadow: soft and long when raised, tight and dark when tipped in
    skin::softShadow (g, shape, 0.6f + 0.8f * u, 2.2f + 3.8f * u, 0.7f + 5.8f * u, 0.90f - 0.25f * u);
    // where the tablet meets the rail and its edges come close to the metal
    skin::softShadow (g, shape, 0.2f, 0.5f + 0.7f * u, 0.5f + 0.6f * u, 0.55f + 0.10f * (1.0f - u));
}

bool TabButton::takeShadowChange()
{
    const float key = (float) shownMode * 1000.0f + (float) fromMode * 10.0f + progress + (isDisabled && isDisabled() ? 0.5f : 0.0f);
    if (key == lastShadowKey) return false;
    lastShadowKey = key;
    return true;
}

void TabButton::paintTablet (yup::Graphics& g, const Pose& p, bool)
{
    const auto look = lookFor (def, effect, great, rocker, age);
    const float w = getWidth(), h = getHeight();
    // after the owner's Lincolnwood photos (2026-12-21): the upper end goes in under the black rail
    // (small corners, in its shadow), the lower end is round-cornered and shows its thick end face
    // as the tablet slopes down and out towards the player
    const float r = w * 0.05f, rb = w * 0.36f;
    const auto c = look.base;
    // pale plastic in shadow stays warm (cream), never grey
    const auto shade = c.getLuminance() > 0.6f ? skin::mix (skin::darker (c, 0.30f), yup::Color (0xffc9bca4), 0.35f) : skin::darker (c, 1.2f);
    const R full (1.0f, 1.0f, w - 2.0f, h - 4.5f);
    const R face = skin::edges (full.getX(), full.getY() + p.dropTop, full.getRight(), full.getBottom() - p.liftBottom);
    const auto shape = tabletPath (face, r, p.insetTop, p.insetBottom, rb);

    // its shadow on the metal is drawn by the editor's shadow layer behind the tabs (paintShadow)

    // flat, even plastic (the tablet is straight), a touch darker towards the lower end
    {
        yup::ColorGradient body (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (skin::brighter (c, 0.04f), 0.0f, face.getY(), 0.0f),
            yup::ColorGradient::ColorStop (skin::darker (c, 0.02f), 0.0f, face.getY() + face.getHeight() * 0.8f, 0.8f),
            yup::ColorGradient::ColorStop (skin::darker (c, 0.10f), 0.0f, face.getBottom(), 1.0f) });
        g.setFillColorGradient (body);
        g.fillPath (shape);
    }

    {
        auto saved = g.saveState();
        g.setClipPath (shape);

        // the end that has swung in falls into the shadow inside the console
        if (p.shadeBottom > 0.001f)
        {
            const float from = face.getY() + face.getHeight() * p.shadeBottomFrom;
            g.setFillColorGradient (skin::vgrad (shade.withAlpha (0.0f), from, shade.withAlpha (p.shadeBottom), face.getBottom()));
            g.fillRect (skin::edges (face.getX(), from, face.getRight(), face.getBottom()));
            // and its very tip darker still (owner, 2026-12-22)
            const float tipFrom = face.getY() + face.getHeight() * 0.62f;
            g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.0f), tipFrom,
                                                 yup::Colors::black.withAlpha (0.30f * p.shadeBottom), face.getBottom()));
            g.fillRect (skin::edges (face.getX(), tipFrom, face.getRight(), face.getBottom()));
        }
        if (p.shadeTop > 0.001f)
        {
            const float to = face.getY() + face.getHeight() * p.shadeTopTo;
            g.setFillColorGradient (skin::vgrad (shade.withAlpha (p.shadeTop), face.getY(), shade.withAlpha (0.0f), to));
            g.fillRect (skin::edges (face.getX(), face.getY(), face.getRight(), to));
        }

        // soft reflection of the light above: brighter and higher as the tablet tips down
        const float bandH = face.getHeight() * p.bandH;
        const float bandY = face.getY() + face.getHeight() * p.bandCentre - bandH * 0.5f;
        g.setFillColorGradient (band (yup::Colors::white.withAlpha (yup::jlimit (0.0f, 1.0f, look.gloss * p.bandAlpha + p.bandAdd)), bandY, bandY + bandH));
        g.fillRect ({ face.getX(), bandY, face.getWidth(), bandH });

        // polished plastic: the long rounded edges catch the light (the left more), a soft glow on
        // the rounded top end and a faint slanted reflection of the room
        {
            const float x0 = face.getX(), x1 = face.getRight(), fw = face.getWidth(), fh = face.getHeight();
            const float ew = yup::jmax (2.0f, fw * 0.06f);
            const float a = 0.07f + 0.20f * look.gloss;
            g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (a), x0, 0.0f, yup::Colors::white.withAlpha (0.0f), x0 + ew, 0.0f));
            g.fillRect ({ x0, face.getY(), ew, fh });
            g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (0.0f), x1 - ew, 0.0f, yup::Colors::white.withAlpha (a * 0.55f), x1, 0.0f));
            g.fillRect ({ x1 - ew, face.getY(), ew, fh });
            const float capH = yup::jmax (4.0f, fh * 0.08f);
            g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha ((0.08f + 0.18f * look.gloss) * p.topEdge), face.getY(),
                                                 yup::Colors::white.withAlpha (0.0f), face.getY() + capH));
            g.fillRect ({ x0, face.getY(), fw, capH });
            slantedSheen (g, face, 0.015f + 0.045f * look.gloss);
        }

        // the upper end under the black rail: deep shade fading down the tablet. Once the tablet is
        // on, its upper end has come out of the rail into the light (owner, 2026-12-21): the shade
        // goes and the upper end catches the light instead.
        {
            const float out = yup::jlimit (0.0f, 1.0f, -p.insetTop);   // 0 off, 1 on (insetTop -1)
            const float sh = face.getHeight() * 0.14f;
            if (out < 0.999f)
            {
                g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.55f * (1.0f - out)), face.getY(), yup::Colors::black.withAlpha (0.0f), face.getY() + sh));
                g.fillRect ({ face.getX(), face.getY(), face.getWidth(), sh });
            }
            if (out > 0.001f)
            {
                g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha ((0.10f + 0.20f * look.gloss) * out), face.getY(), yup::Colors::white.withAlpha (0.0f), face.getY() + sh * 0.8f));
                g.fillRect ({ face.getX(), face.getY(), face.getWidth(), sh * 0.8f });
            }
        }

        // the lower end: plain, the tablet is straight to its rounded tip (owner, 2026-12-21)

        // fine top edge: the hinge end catches the light
        g.setStrokeColor (yup::Colors::white.withAlpha (yup::jlimit (0.0f, 1.0f, (0.12f + 0.30f * look.gloss) * p.topEdge)));
        g.setStrokeWidth (0.8f);
        g.strokeLine (face.getX() + p.insetTop + r, face.getY() + 0.6f, face.getRight() - p.insetTop - r, face.getY() + 0.6f);
    }

    // a fine outline: dark round the pale plastic, a faint light rim round the dark tabs
    g.setStrokeColor (c.getLuminance() > 0.45f ? skin::darker (c, 0.8f).withAlpha (0.6f) : yup::Colors::white.withAlpha (0.14f));
    g.setStrokeWidth (0.6f);
    g.strokePath (shape);
    if (hover)
    {
        g.setFillColor (yup::Colors::white.withAlpha (0.05f));
        g.fillPath (shape);
    }

    // the lettering follows the tablet: squeezed towards the end that swung away
    auto saved = g.saveState();
    const float sy = face.getHeight() / full.getHeight();
    const float sx = (face.getWidth() - 1.6f * p.insetTop) / face.getWidth();
    const float anchorY = p.dropTop > p.liftBottom ? face.getBottom() : face.getY();
    g.addTransform (yup::AffineTransform::scaling (sx, sy, face.getCenterX(), anchorY));
    paintLabel (g, full, (int) p.label);
}

// A rocker tab: it pivots about its middle and always has one end pressed in. pos 0: upper end
// in, 1: lower end in, and in between while it rocks. The pressed end swings into the console:
// narrower, shorter, in shadow. The other end stands out and shows the edge of the plastic.
void TabButton::paintRocker (yup::Graphics& g, float pos)
{
    const auto look = lookFor (def, effect, great, rocker, age);
    const float w = getWidth(), h = getHeight();
    const float r = w * 0.11f;
    const auto c = look.base;
    // how far each end is in: a two-way rocker always has one of them in; a three-way one rests
    // level in its middle position (both ends out by the same amount)
    const float ua = threeWay ? yup::jmax (0.0f, 1.0f - 2.0f * pos) : 1.0f - pos;
    const float la = threeWay ? yup::jmax (0.0f, 2.0f * pos - 1.0f) : pos;
    const float u = 0.5f + 0.5f * (ua - la); // where the tablet leans: 1 upper end in, 0 lower end in
    const R full (1.0f, 1.5f, w - 2.0f, h - 5.0f);

    const float inset = w * 0.055f, sink = h * 0.035f, edge = yup::jmax (2.5f, h * 0.035f);
    const R face = skin::edges (full.getX(), full.getY() + sink * ua, full.getRight(), full.getBottom() - sink * la);
    const auto shape = tabletPath (face, r, inset * ua, inset * la);

    // the end that stands out casts its shadow down onto the rail
    skin::softShadow (g, shape, 0.0f, 2.0f + 1.2f * u, 2.6f, 0.40f + 0.15f * u);
    skin::softShadow (g, shape, 0.0f, 1.0f + 0.6f * u, 0.8f, 0.70f);

    // The two halves are two flat planes of moulded plastic meeting at the pivot. The half that
    // stands out faces the light above; the pressed one turns away from it, darkest at its end,
    // where it goes into the console. Clean, new plastic: even colour, no blotches.
    // the shade a pale plastic falls into stays warm (cream in shadow, not grey); dark ones go deep
    const bool pale = c.getLuminance() > 0.6f;
    const auto deep = pale ? skin::mix (skin::darker (c, 0.26f), yup::Color (0xffc9bca4), 0.35f) : skin::mix (skin::darker (c, 1.6f), yup::Colors::black, 0.25f);
    const auto lit = skin::brighter (c, 0.05f);
    {
        const float y0 = face.getY(), y1 = face.getBottom(), hh = face.getHeight();
        yup::ColorGradient body (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (skin::mix (lit, deep, 0.48f * ua), 0.0f, y0, 0.0f),
            yup::ColorGradient::ColorStop (skin::mix (lit, deep, 0.15f * ua), 0.0f, y0 + hh * 0.47f, 0.47f),
            yup::ColorGradient::ColorStop (skin::mix (c, deep, 0.15f * la + 0.03f), 0.0f, y0 + hh * 0.53f, 0.53f),
            yup::ColorGradient::ColorStop (skin::mix (skin::darker (c, 0.04f), deep, 0.48f * la), 0.0f, y1, 1.0f) });
        g.setFillColorGradient (body);
        g.fillPath (shape);
    }

    {
        auto saved = g.saveState();
        g.setClipPath (shape);
        const float mid = face.getCenterY();
        const float x0 = face.getX(), x1 = face.getRight(), fw = face.getWidth(), fh = face.getHeight();

        const float y0 = face.getY(), y1 = face.getBottom();
        const float gl = look.gloss;

        // the reflection of the room on the half that stands out: a broad soft glow
        const float bandH = fh * 0.34f;
        const float bandC = y0 + fh * (0.22f + 0.54f * u);
        g.setFillColorGradient (band (yup::Colors::white.withAlpha (gl * 0.09f + 0.02f), bandC - bandH * 0.5f, bandC + bandH * 0.5f));
        g.fillRect ({ x0, bandC - bandH * 0.5f, fw, bandH });

        // polished plastic mirrors the room: a faint slanted reflection across the face, soft on
        // every side (no hard glassy edge, owner 2026-12-17)
        slantedSheen (g, face, 0.02f + 0.05f * gl);

        // marbled plastic (the green Wow Wow tab on the owner's photo)
        if (def.colour == lowrey::TabColour::Green)
        {
            uint32_t hs = 0x9e3779b9u;
            for (const char* q = def.id; *q != 0; ++q) hs = (hs ^ (uint32_t) *q) * 16777619u;
            hs &= 0xffffu;
            // pearlescent marble (a texture made once per tab, 3 pixels per unit, seeded by its id),
            // then the lean's shading laid back over it
            if (marble.getWidth() == 0)
                marble = skin::makeMarble ((int) std::ceil (w * 3.0f), (int) std::ceil (h * 3.0f), 3.0f, hs);
            {
                auto st = g.saveState();
                g.setOpacity (g.getOpacity() * 0.92f);
                g.drawImage (marble, R (0.0f, 0.0f, w, h));
            }
            g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
                yup::ColorGradient::ColorStop (yup::Colors::black.withAlpha (0.28f * ua), 0.0f, y0, 0.0f),
                yup::ColorGradient::ColorStop (yup::Colors::black.withAlpha (0.0f), 0.0f, face.getCenterY(), 0.5f),
                yup::ColorGradient::ColorStop (yup::Colors::black.withAlpha (0.28f * la), 0.0f, y1, 1.0f) }));
            g.fillRect ({ x0, y0, fw, fh });
            g.setFillColorGradient (band (yup::Colors::white.withAlpha (gl * 0.09f + 0.02f), bandC - bandH * 0.5f, bandC + bandH * 0.5f));
            g.fillRect ({ x0, bandC - bandH * 0.5f, fw, bandH });
            slantedSheen (g, face, 0.02f + 0.05f * gl);
        }

        // the pivot: the two planes meet at a very slight angle, only a faint line of light
        // where the half that stands out begins
        {
            const float lean = std::abs (ua - la);
            g.setFillColor (yup::Colors::white.withAlpha ((0.03f + 0.07f * gl) * lean));
            g.fillRect ({ x0, ua >= la ? mid : mid - 1.2f, fw, 1.2f });
        }

        // the rounded long edges of the moulding catch the light on both sides, the left more
        {
            const float ew = yup::jmax (2.0f, fw * 0.06f);
            const float a = 0.08f + 0.22f * gl;
            g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (a), x0, 0.0f, yup::Colors::white.withAlpha (0.0f), x0 + ew, 0.0f));
            g.fillRect ({ x0, y0, ew, fh });
            g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (0.0f), x1 - ew, 0.0f, yup::Colors::white.withAlpha (a * 0.55f), x1, 0.0f));
            g.fillRect ({ x1 - ew, y0, ew, fh });
        }

        // the rounded top end, a curved strip facing the ceiling: on the photos of the console it
        // is the brightest part of every rocker. A soft glow that melts into the face, no hard
        // line. Bigger and brighter when the upper end stands out.
        {
            const float out = 0.5f + 0.5f * la;
            const float capH = yup::jmax (4.0f, fh * 0.11f) * (0.6f + 0.4f * la);
            g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha ((0.10f + 0.20f * gl) * out), y0,
                                                 yup::Colors::white.withAlpha (0.0f), y0 + capH));
            g.fillRect ({ x0, y0, fw, capH });
        }

        // the rounded lower end turns down and away from the light: a thin glint where it turns,
        // then the shaded curve. Bigger when the lower end stands out.
        {
            const float out = 0.45f + 0.55f * ua;
            // thin (owner, 2026-12-21: it was twice this)
            const float capB = yup::jmax (1.3f, fh * 0.03f) * (0.55f + 0.45f * ua);
            const float ly = y1 - capB;
            g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.0f), ly - 3.0f, yup::Colors::white.withAlpha ((0.06f + 0.16f * gl) * out), ly));
            g.fillRect ({ x0, ly - 3.0f, fw, 3.0f });
            const auto a = pale ? skin::darker (c, 0.18f) : skin::darker (c, 0.45f);
            const auto b = pale ? skin::darker (c, 0.40f) : skin::darker (c, 0.95f);
            g.setFillColorGradient (skin::vgrad (a.withAlpha (0.9f * out), ly + 0.3f, b.withAlpha (0.95f * out), y1));
            g.fillRect (skin::edges (x0, ly + 0.3f, x1, y1));
        }
    }

    // a crisp outline: the plastic is new, its edges sharp
    // (owner, 2026-12-21: a light outline; a faint light rim on the dark ones)
    g.setStrokeColor (pale ? skin::mix (skin::darker (c, 1.0f), yup::Colors::black, 0.3f).withAlpha (0.85f)
                           : (c.getLuminance() > 0.45f ? skin::darker (c, 0.9f).withAlpha (0.8f) : yup::Colors::white.withAlpha (0.20f)));
    g.setStrokeWidth (0.9f);
    g.strokePath (shape);
    if (hover)
    {
        g.setFillColor (yup::Colors::white.withAlpha (0.05f));
        g.fillPath (shape);
    }

    auto saved = g.saveState();
    const float sy = face.getHeight() / full.getHeight();
    const float sx = (face.getWidth() - 1.2f * inset) / face.getWidth();
    g.addTransform (yup::AffineTransform::scaling (sx, sy, face.getCenterX(), face.getY() + (face.getBottom() - face.getY()) * u));
    paintLabel (g, full, threeWay ? (pos < 0.25f ? 1 : (pos > 0.75f ? 3 : 2)) : (u >= 0.5f ? 1 : 2));
}

// Printed lettering. For tabs that rock, state 1 = upper word engaged, 2 = lower word engaged.
void TabButton::paintLabel (yup::Graphics& g, R face, int state)
{
    const auto look = lookFor (def, effect, great, rocker, age);
    const auto ink = look.ink;
    const bool two = *def.up != 0;
    const auto area = face.reduced (2.5f, 0.0f);
    const auto C = yup::Justification::center;

    if (threeWay)
    {
        // three positions: the three words, top / middle / bottom, the engaged one in full ink
        // (state 1, 2, 3); no name, the group's engraving says LESLIE
        const float fsWord = kRockWord;
        const auto wf = skin::sans (fsWord);
        const float hW = fsWord + 3.0f;
        const R top (area.getX(), area.getY() + face.getHeight() * 0.06f, area.getWidth(), hW);
        const R middle (area.getX(), face.getCenterY() - hW * 0.5f, area.getWidth(), hW);
        const R bottom (area.getX(), area.getBottom() - face.getHeight() * 0.07f - hW, area.getWidth(), hW);
        const char* words[3] = { def.up, def.dn, kLeslieLineLabel };
        if (const auto* w = alt() && altWords != nullptr ? altWords : threeWords) for (int i = 0; i < 3; ++i) words[i] = w[i];
        const R where[3] = { top, middle, bottom };
        for (int i = 0; i < 3; ++i)
        {
            g.setFillColor (ink.withAlpha (state == i + 1 ? 1.0f : kWordOff));
            skin::text (g, yup::String (words[i]).toUpperCase(), wf, where[i], C, 0.06f);
        }
        if (threeName != nullptr)
        {
            // the name, as printed on the Lincolnwood's tab (MAIN / SWELL / LESLIE), between the top and middle words
            const float fs = kTabName - 0.4f;
            const R nameR (area.getX(), (top.getBottom() + middle.getY()) * 0.5f - (fs + 1.4f) * 0.5f, area.getWidth(), fs + 1.4f);
            g.setFillColor (ink);
            skin::text (g, yup::String (unhyphenated (threeName)).toUpperCase(), skin::sans (fs), nameR, C, 0.05f, 0.7f);
        }
        return;
    }

    if (two && ! rocker)
    {
        // small word at the top, name, small word near the lower end
        const float fsWord = kRockWord, fs = kTabName - 0.4f;
        const auto wf = skin::sans (fsWord);
        const R top (area.getX(), area.getY() + face.getHeight() * 0.07f, area.getWidth(), fsWord + 3.0f);
        const R bottom (area.getX(), area.getBottom() - face.getHeight() * 0.12f - (fsWord + 3.0f), area.getWidth(), fsWord + 3.0f);
        g.setFillColor (ink.withAlpha (state == 1 ? 1.0f : kWordOff));
        skin::text (g, yup::String (def.up).toUpperCase(), wf, top, C, 0.08f);
        g.setFillColor (ink.withAlpha (state == 2 ? 1.0f : kWordOff));
        skin::text (g, yup::String (def.dn).toUpperCase(), wf, bottom, C, 0.08f);

        const auto nf = skin::sans (fs);
        yup::StringArray lines;
        lines.addTokens (unhyphenated (def.name), " ", "");
        if (*def.foot != 0) lines.add (printedFeet (def.foot));
        float y = area.getY() + face.getHeight() * 0.20f;
        g.setFillColor (ink);
        for (auto& l : lines)
        {
            skin::text (g, l.toUpperCase(), nf, { area.getX(), y, area.getWidth(), fs + 1.4f }, C, 0.05f);
            y += fs + 1.4f;
        }
        return;
    }

    if (two)
    {
        const float fsWord = kRockWord;
        const auto wf = skin::sans (fsWord);
        const R top (area.getX(), area.getY() + face.getHeight() * 0.06f, area.getWidth(), fsWord + 3.0f);
        const R bottom (area.getX(), area.getBottom() - face.getHeight() * 0.07f - (fsWord + 3.0f), area.getWidth(), fsWord + 3.0f);
        g.setFillColor (ink.withAlpha (state == 1 ? 1.0f : kWordOff));
        skin::text (g, yup::String (def.up).toUpperCase(), wf, top, C, 0.06f);
        g.setFillColor (ink.withAlpha (state == 2 ? 1.0f : kWordOff));
        skin::text (g, yup::String (def.dn).toUpperCase(), wf, bottom, C, 0.06f);

        // the name between them, on as many lines as it has words that do not fit together
        const float fs = kRockName;
        const auto nf = skin::sans (fs);
        yup::StringArray lines;
        const auto name = printedFeet (unhyphenated (def.name).toUpperCase());
        // like JUCE's drawFittedText: a name a little too wide stays on one line, squeezed
        if (skin::textWidth (name, nf, 0.04f) <= area.getWidth() * kSqueezeBeforeWrap) lines.add (name);
        else if (! name.contains (" ") && unhyphenated (def.name) != yup::String (def.name))
        {
            // one long word with a hyphenation mark ("Brill-iance"): split there, as the console does
            const auto marked = yup::String (def.name).toUpperCase();
            lines.add (marked.upToFirstOccurrenceOf ("-", true, false));
            lines.add (marked.fromFirstOccurrenceOf ("-", false, false));
        }
        else
        {
            // word wrap: as many words on a line as fit
            yup::StringArray words;
            words.addTokens (name, " ", "");
            for (auto& wd : words)
            {
                if (! lines.isEmpty() && skin::textWidth (lines[lines.size() - 1] + " " + wd, nf, 0.04f) <= area.getWidth())
                    lines.set (lines.size() - 1, lines[lines.size() - 1] + " " + wd);
                else lines.add (wd);
            }
        }
        if (*def.foot != 0) lines.add (printedFeet (def.foot));
        const float lineH = fs + 1.2f;
        float y = 0.5f * (top.getBottom() + bottom.getY()) - lineH * (float) lines.size() * 0.5f;
        g.setFillColor (ink);
        for (auto& l : lines)
        {
            skin::text (g, l, nf, { area.getX(), y, area.getWidth(), lineH }, C, 0.04f);
            y += lineH;
        }
        return;
    }

    if (rocker)
    {
        // plain rocker (Swell Cancel, pedal tabs): name in the upper part
        const float fs = kRockName;
        const auto nf = skin::sans (fs);
        yup::StringArray lines;
        lines.addTokens (printedFeet (unhyphenated (def.name).toUpperCase()), " ", "");
        // join short words back together when they fit on one line
        yup::StringArray joined;
        for (auto& l : lines)
        {
            if (! joined.isEmpty() && skin::textWidth (joined[joined.size() - 1] + " " + l, nf, 0.04f) <= area.getWidth())
                joined.set (joined.size() - 1, joined[joined.size() - 1] + " " + l);
            else joined.add (l);
        }
        const float lineH = fs + 1.2f;
        const float midY = area.getY() + face.getHeight() * (0.10f + 0.29f);
        float y = midY - lineH * (float) joined.size() * 0.5f;
        g.setFillColor (ink);
        for (auto& l : joined)
        {
            skin::text (g, l, nf, { area.getX(), y, area.getWidth(), lineH }, C, 0.04f);
            y += lineH;
        }
        return;
    }

    // stop tablet: small, widely spaced capitals in the upper part; effect keying lower down
    const float fs = kTabName, lineH = fs + 1.2f;
    const auto nf = skin::sans (fs);
    const auto lines = nameLines (def.name, nf, 0.05f, area.getWidth());
    float y = area.getY() + face.getHeight() * 0.12f;
    // as on the console's tabs, the footage line sits at the same height on every tab of a row:
    // a name on fewer lines starts lower (owner, 2026-12-17)
    if (*def.foot != 0) y += lineH * (float) yup::jmax (0, 2 - lines.size());
    g.setFillColor (ink);
    for (auto& l : lines)
    {
        skin::text (g, l.toUpperCase(), nf, { area.getX(), y, area.getWidth(), lineH }, C, 0.05f);
        y += lineH;
    }
    if (*def.foot != 0)
        skin::text (g, printedFeet (def.foot), skin::sans (kTabFoot), { area.getX(), y, area.getWidth(), lineH }, C, 0.03f, 0.6f);
    if (*def.sub != 0)
    {
        // the keying printed on an effect tab, on up to three lines
        const auto sf = skin::sans (kTabSub);
        yup::StringArray words, subLines;
        const auto sub = yup::String (def.sub).toUpperCase();
        words.addTokens (sub, " ", "");
        if (skin::textWidth (sub, sf, 0.04f) <= area.getWidth() * kSqueezeBeforeWrap) words = { sub };
        for (auto& wd : words)
        {
            if (! subLines.isEmpty() && skin::textWidth (subLines[subLines.size() - 1] + " " + wd, sf, 0.04f) <= area.getWidth())
                subLines.set (subLines.size() - 1, subLines[subLines.size() - 1] + " " + wd);
            else subLines.add (wd);
        }
        const float subH = kTabSub + 1.0f;
        float sy = area.getY() + face.getHeight() * 0.56f - subH * (float) subLines.size() * 0.5f;
        g.setFillColor (ink);
        for (auto& l : subLines)
        {
            skin::text (g, l, sf, { area.getX(), sy, area.getWidth(), subH }, C, 0.04f);
            sy += subH;
        }
    }
}

// ===================================================================================== Piston

void Piston::mouseDown (const yup::MouseEvent& e)
{
    menuClick = isMenuClick (e);
    if (menuClick) { if (onMenu) onMenu(); return; } // a right-click never presses a button
    additive = e.getModifiers().isShiftDown() || e.getModifiers().isCommandDown();
    down = true;
    if (onPress) onPress();
    repaint();
}

void Piston::mouseUp (const yup::MouseEvent&)
{
    if (! menuClick && onRelease) onRelease();
    menuClick = false;
    down = false;
    repaint();
}

// A small round preset button as on 70s/80s home organs (owner's photo, 2026-12-17): an ivory
// plastic cylinder standing out of a black round hole, seen a little from above, so its side
// shows below the flat face; the arrow is printed dark on the face. Pressing pushes it in.
void Piston::paintRound (yup::Graphics& g)
{
    const auto bounds = getLocalBounds();
    const float d = yup::jmin (bounds.getWidth(), bounds.getHeight()) - 11.0f;
    const float rad = d * 0.5f;
    const auto c = bounds.getCenter().translated (0.0f, -1.0f);
    auto ellipse = [] (float cx, float cy, float rx, float ry) { return R (cx - rx, cy - ry, rx * 2.0f, ry * 2.0f); };
    const bool pressed = down;
    const float squash = 0.92f;                      // the round face seen slightly from above
    const float stand = pressed ? 1.2f : 3.6f;       // how much of the cylinder's side shows

    // the black hole in the panel, a little wider than the cap, with its far rim catching light
    const float holeY = c.getY() + stand;
    g.setFillColor (yup::Color (0xff050505));
    g.fillEllipse (ellipse (c.getX(), holeY, rad + 2.8f, (rad + 2.8f) * squash));
    g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.0f), holeY, yup::Colors::white.withAlpha (0.10f), holeY + (rad + 3.0f) * squash));
    {
        yup::Path lip;
        lip.addEllipse (ellipse (c.getX(), holeY, rad + 3.4f, (rad + 3.4f) * squash));
        lip.addEllipse (ellipse (c.getX(), holeY, rad + 2.6f, (rad + 2.6f) * squash));
        lip.setUsingNonZeroWinding (false);
        g.fillPath (lip);
    }

    const auto ivory = sc::ivoryNew;
    const float faceY = c.getY() + (pressed ? 2.0f : 0.0f);
    const float faceRy = rad * squash;

    // shadow the cap throws into the hole
    {
        yup::Path sh;
        sh.addEllipse (ellipse (c.getX(), holeY, rad, faceRy));
        skin::softShadow (g, sh, 0.0f, 1.0f, 1.6f, 0.8f);
    }

    // the cylinder's side: from the face down to the hole, rounded at the bottom
    {
        g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (skin::darker (ivory, 0.30f), c.getX() - rad, 0.0f, 0.0f),
            yup::ColorGradient::ColorStop (skin::darker (ivory, 0.06f), c.getX() - rad * 0.35f, 0.0f, 0.32f),
            yup::ColorGradient::ColorStop (ivory, c.getX() + rad * 0.05f, 0.0f, 0.52f),
            yup::ColorGradient::ColorStop (skin::darker (ivory, 0.38f), c.getX() + rad, 0.0f, 1.0f) }));
        g.fillEllipse (ellipse (c.getX(), faceY + stand, rad, faceRy));
        g.fillRect (R (c.getX() - rad, faceY, rad * 2.0f, stand));
    }

    // the flat face: plain ivory, slightly brighter toward the light, darker at its far edge
    const auto face = ellipse (c.getX(), faceY, rad, faceRy);
    yup::Path shape;
    shape.addEllipse (face);
    g.setFillColorGradient (skin::vgrad (skin::brighter (ivory, 0.03f), face.getY(), skin::darker (ivory, 0.08f), face.getBottom()));
    g.fillPath (shape);
    {
        auto saved = g.saveState();
        g.setClipPath (shape);
        // the face is very slightly dished: a soft shade along its upper rim
        g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.10f), face.getY(), yup::Colors::black.withAlpha (0.0f), face.getY() + faceRy * 0.6f));
        g.fillRect (face);
        if (pressed)
        {
            g.setFillColor (yup::Colors::black.withAlpha (0.08f));
            g.fillRect (face);
        }
        // soft sheen of the room on the plastic
        g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (0.35f), face.getX() + rad * 0.65f, face.getY() + faceRy * 0.65f,
                                                    yup::Colors::white.withAlpha (0.0f), face.getX() + rad * 1.55f, face.getY() + faceRy * 0.65f,
                                                    yup::ColorGradient::Radial));
        g.fillRect (face);
    }
    // the face's edge where it turns into the side
    g.setStrokeColor (skin::darker (ivory, 0.35f).withAlpha (0.55f));
    g.setStrokeWidth (0.5f);
    g.strokePath (shape);
    if (hover && ! pressed)
    {
        g.setFillColor (yup::Colors::white.withAlpha (0.08f));
        g.fillPath (shape);
    }

    // the printed arrow, dark grey like the numbers on the photo's buttons
    const yup::yup_wchar right = 0x25b6;
    const bool isRight = text.containsChar (right);
    const float t = rad * 0.40f, cx = c.getX() + (isRight ? 0.5f : -0.5f), cy = faceY;
    yup::Path a;
    if (isRight) { a.moveTo (cx - t * 0.6f, cy - t * 0.75f); a.lineTo (cx + t * 0.75f, cy); a.lineTo (cx - t * 0.6f, cy + t * 0.75f); }
    else         { a.moveTo (cx + t * 0.6f, cy - t * 0.75f); a.lineTo (cx - t * 0.75f, cy); a.lineTo (cx + t * 0.6f, cy + t * 0.75f); }
    a.close();
    g.setFillColor (yup::Color (0xff3a3835));
    g.fillPath (a);
}

// The glide switch as a chrome toe stud set in the wood (on the organ it is a switch the foot
// presses): a polished, slightly domed stud in a dark collar, lower and dimmer while held.
// A square lit push button of the Brass Symphonizer (after the GAK25H panel photo): a thick bright
// metal bezel with a chamfer, a translucent coloured cap that keeps its colour unlit and, lit, glows
// from a lamp behind it (brighter centre, light spilling round the bezel).
void Piston::paintLamp (yup::Graphics& g)
{
    // a square lit push button of the GAK's brass plate: a bright chamfered metal bezel round a
    // translucent coloured cap with a lamp behind it (the glow spilling onto the plate is painted by
    // the plate, which sits behind this button)
    lastLatched = isLatched && isLatched();
    const bool lit = lastLatched || (down && ! isLatched);
    const auto bez = getLocalBounds().reduced (1.5f);
    auto tint = [this] (float toWhite, float toBlack)
    {
        return skin::mix (skin::mix (lampColor, yup::Colors::white, toWhite), yup::Colors::black, toBlack);
    };

    // seat and bezel: a satin metal collar with a chamfer, bright on top, darker below
    g.setFillColor (yup::Color (0xff050505));
    g.fillRoundedRect (bez.enlarged (1.0f), 2.2f);
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Color (0xfffbfaf7), 0.0f, bez.getY(), 0.0f),
        yup::ColorGradient::ColorStop (yup::Color (0xffc4c1bb), 0.0f, bez.getY() + bez.getHeight() * 0.35f, 0.35f),
        yup::ColorGradient::ColorStop (yup::Color (0xffe1dfda), 0.0f, bez.getY() + bez.getHeight() * 0.55f, 0.55f),
        yup::ColorGradient::ColorStop (yup::Color (0xff6c6964), 0.0f, bez.getBottom(), 1.0f) }));
    g.fillRoundedRect (bez, 1.8f);
    g.setStrokeColor (yup::Colors::white.withAlpha (0.7f));
    g.setStrokeWidth (0.6f);
    g.strokeLine (bez.getX() + 1.5f, bez.getY() + 0.4f, bez.getRight() - 1.5f, bez.getY() + 0.4f);
    if (lit)   // the bezel catches the lamp's colour
    {
        g.setFillColor (lampColor.withAlpha (0.22f));
        g.fillRoundedRect (bez, 1.8f);
    }
    const auto well = bez.reduced (1.9f);   // a thin metal rim (owner, 2026-12-21)
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff4a4844), well.getY() - 0.8f, yup::Color (0xfff1efea), well.getBottom() + 0.8f));
    g.fillRoundedRect (well.enlarged (0.8f), 1.2f);   // the inner chamfer, shadowed at the top
    g.setFillColor (lit ? tint (0.1f, 0.15f) : yup::Color (0xff080807));   // the gap round the cap: lamp light leaks out of it
    g.fillRect (well);
    if (lit)
    {
        // the light spilling over the rim from the gap round the cap
        g.setStrokeColor (tint (0.35f, 0.0f).withAlpha (0.55f));
        g.setStrokeWidth (1.2f);
        g.strokeRoundedRect (well.enlarged (0.7f), 1.2f);
    }

    // the cap: square, a hair smaller than its well, sinks a little when pressed; translucent
    // moulded plastic with a slightly domed face, a bulb behind it
    const auto cap = (down ? skin::moved (well, 0.0f, 0.6f) : well).reduced (0.6f);
    const auto c = cap.getCenter();
    const float rad = cap.getWidth() * 0.75f;
    if (lit)
    {
        // lit through: the whole cap glows in its colour, deeper towards the corners, and the bulb
        // shows as a hot, nearly white patch a little below the middle that blooms out
        g.setFillColor (tint (0.30f, 0.0f));
        g.fillRect (cap);
        g.setFillColorGradient (yup::ColorGradient (tint (0.92f, 0.0f), c.getX(), c.getY() + 1.5f,
                                                    tint (0.40f, 0.0f).withAlpha (0.0f), c.getX() + rad * 1.0f, c.getY() + 1.5f,
                                                    yup::ColorGradient::Radial));
        g.fillRect (cap);
        g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (0.85f), c.getX(), c.getY() + 1.5f,
                                                    yup::Colors::white.withAlpha (0.0f), c.getX() + rad * 0.42f, c.getY() + 1.5f,
                                                    yup::ColorGradient::Radial));
        g.fillRect (cap);
        // the corners, where the plastic is thickest and furthest from the bulb, stay saturated
        g.setStrokeColor (tint (0.0f, 0.10f).withAlpha (0.55f));
        g.setStrokeWidth (1.4f);
        g.strokeRect (cap.reduced (0.7f));
    }
    else
    {
        // dark: deep coloured glass, a dim glow of its colour where the room's light gets in
        g.setFillColor (tint (0.0f, 0.72f));
        g.fillRect (cap);
        g.setFillColorGradient (skin::vgrad (tint (0.04f, 0.38f), cap.getY(), tint (0.0f, 0.72f).withAlpha (0.0f), cap.getY() + cap.getHeight() * 0.7f));
        g.fillRect (cap);
        g.setStrokeColor (yup::Colors::black.withAlpha (0.4f));
        g.setStrokeWidth (1.2f);
        g.strokeRect (cap.reduced (0.6f));
    }
    // the moulding: fine upright ribs that break up the light (seen on the GAK's lit buttons)
    for (float xx = cap.getX() + 1.2f; xx < cap.getRight() - 1.0f; xx += 1.6f)
    {
        g.setFillColor (yup::Colors::white.withAlpha (lit ? 0.07f : 0.04f));
        g.fillRect (R (xx, cap.getY() + 1.0f, 0.5f, cap.getHeight() - 2.0f));
        g.setFillColor (yup::Colors::black.withAlpha (lit ? 0.05f : 0.08f));
        g.fillRect (R (xx + 0.7f, cap.getY() + 1.0f, 0.4f, cap.getHeight() - 2.0f));
    }
    // the domed face: the room's window mirrored up and to the left, a shine along the top edge,
    // a dark lower rim where the face turns away
    {
        const float hx = cap.getX() + cap.getWidth() * 0.34f, hy = cap.getY() + cap.getHeight() * 0.26f;
        g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (lit ? 0.30f : 0.12f), hx, hy,
                                                    yup::Colors::white.withAlpha (0.0f), hx + cap.getWidth() * 0.42f, hy,
                                                    yup::ColorGradient::Radial));
        g.fillRect (R (cap.getX() + 1.0f, cap.getY() + 0.8f, cap.getWidth() - 2.0f, cap.getHeight() * 0.6f));
    }
    g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (lit ? 0.32f : 0.24f), cap.getY(),
                                         yup::Colors::white.withAlpha (0.0f), cap.getY() + cap.getHeight() * 0.4f));
    g.fillRect (R (cap.getX() + 1.0f, cap.getY() + 0.8f, cap.getWidth() - 2.0f, cap.getHeight() * 0.4f));
    g.setFillColor (yup::Colors::white.withAlpha (lit ? 0.75f : 0.5f));
    g.fillRect (R (cap.getX() + 1.5f, cap.getY() + 0.6f, cap.getWidth() - 3.0f, 0.7f));
    g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.0f), cap.getBottom() - cap.getHeight() * 0.25f,
                                         yup::Colors::black.withAlpha (lit ? 0.22f : 0.4f), cap.getBottom()));
    g.fillRect (R (cap.getX(), cap.getBottom() - cap.getHeight() * 0.25f, cap.getWidth(), cap.getHeight() * 0.25f));
}

void Piston::paintStud (yup::Graphics& g)
{
    const auto b = getLocalBounds();
    const float rad = yup::jmin (b.getWidth(), b.getHeight()) * 0.5f - 3.0f;
    const bool pressed = down;
    const auto c = b.getCenter();
    auto circle = [] (yup::Point<float> p, float r) { return R (p.getX() - r, p.getY() - r, 2.0f * r, 2.0f * r); };

    // the collar in the wood
    yup::Path col;
    col.addEllipse (circle (c, rad + 2.2f));
    skin::softShadow (g, col, 0.0f, 1.0f, 1.4f, 0.5f);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff0b0a09), c.getY() - rad, yup::Color (0xff2a2622), c.getY() + rad));
    g.fillPath (col);

    // the stud
    const auto sc0 = pressed ? c.translated (0.0f, 0.8f) : c;
    const float r = pressed ? rad - 0.6f : rad;
    yup::Path st;
    st.addEllipse (circle (sc0, r));
    if (! pressed) skin::softShadow (g, st, 0.0f, 1.2f, 1.2f, 0.7f);
    // a polished chrome dome mirrors the room: bright above, a dark horizon band, the warm
    // wood around it reflected low down
    const float dim = pressed ? 0.72f : 1.0f;
    auto shade = [dim] (yup::uint32 argb) { return skin::mix (yup::Color (argb), yup::Colors::black, 1.0f - dim); };
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (shade (0xffffffff), 0.0f, sc0.getY() - r, 0.0f),
        yup::ColorGradient::ColorStop (shade (0xffcfcdc8), 0.0f, sc0.getY() - r * 0.25f, 0.38f),
        yup::ColorGradient::ColorStop (shade (0xff2c2a27), 0.0f, sc0.getY() + r * 0.08f, 0.54f),
        yup::ColorGradient::ColorStop (shade (0xff7a5a3c), 0.0f, sc0.getY() + r * 0.55f, 0.78f),
        yup::ColorGradient::ColorStop (shade (0xffd9c7ad), 0.0f, sc0.getY() + r, 1.0f) }));
    g.fillPath (st);
    {
        auto saved = g.saveState();
        g.setClipPath (st);
        // a soft highlight where the dome faces the light
        g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (pressed ? 0.35f : 0.9f), sc0.getX() - r * 0.32f, sc0.getY() - r * 0.42f,
                                                    yup::Colors::white.withAlpha (0.0f), sc0.getX() + r * 0.05f, sc0.getY() - r * 0.42f,
                                                    yup::ColorGradient::Radial));
        g.fillRect (circle (sc0, r));
    }
    g.setStrokeColor (yup::Color (0xff3d3b37));
    g.setStrokeWidth (0.6f);
    g.strokePath (st);
    if (hover && ! pressed)
    {
        g.setFillColor (yup::Colors::white.withAlpha (0.08f));
        g.fillPath (st);
    }
}

void Piston::paint (yup::Graphics& g)
{
    if (round) { paintRound (g); return; }
    if (stud) { paintStud (g); return; }
    if (lamp) { paintLamp (g); return; }
    auto b = getLocalBounds().reduced (2.0f);
    b = b.withHeight (b.getHeight() - 2.0f);
    lastLatched = isLatched && isLatched();
    const bool pressed = down || lastLatched;

    yup::Color c = skin::mix (sc::ivory, sc::ivoryAged, 0.15f), ink = sc::inkGreat;
    float gloss = 0.45f;
    if (style == Bordo) { c = sc::bordo; ink = sc::inkLight; gloss = 0.85f; }
    if (style == Black) { c = sc::black; ink = sc::inkLight; gloss = 1.0f; }

    // bezel the button sits in
    g.setFillColor (yup::Colors::black);
    g.fillRoundedRect (skin::moved (b.enlarged (1.6f), 0.0f, 1.0f), 5.5f);

    const auto face = pressed ? skin::moved (b, 0.0f, 1.5f) : b;
    const float r = 3.5f;
    yup::Path shape;
    shape.addRoundedRectangle (face, r);
    if (! pressed)
    {
        skin::softShadow (g, shape, 0.0f, 3.0f, 3.5f, 0.35f);
        skin::softShadow (g, shape, 0.0f, 1.5f, 0.8f, 0.6f);
    }
    else skin::softShadow (g, shape, 0.0f, 0.8f, 0.8f, 0.5f);

    {
        yup::ColorGradient body (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (skin::brighter (c, 0.04f), 0.0f, face.getY(), 0.0f),
            yup::ColorGradient::ColorStop (skin::darker (c, 0.02f), 0.0f, face.getY() + face.getHeight() * 0.8f, 0.8f),
            yup::ColorGradient::ColorStop (skin::darker (c, 0.10f), 0.0f, face.getBottom(), 1.0f) });
        g.setFillColorGradient (body);
        g.fillPath (shape);
    }

    {
        auto saved = g.saveState();
        g.setClipPath (shape);
        if (pressed)
        {
            g.setFillColor (yup::Colors::black.withAlpha (0.14f));
            g.fillRect (face);
        }
        const float bandH = face.getHeight() * 0.62f;
        const float bandY = face.getY() + face.getHeight() * (pressed ? 0.36f : 0.30f) - bandH * 0.5f;
        g.setFillColorGradient (band (yup::Colors::white.withAlpha (gloss * (pressed ? 0.06f : 0.11f)), bandY, bandY + bandH));
        g.fillRect ({ face.getX(), bandY, face.getWidth(), bandH });

        const float ly = face.getBottom() - 2.5f;
        const float edge = 0.12f + 0.30f * gloss;
        g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.0f), ly - 2.5f, yup::Colors::white.withAlpha (edge * (pressed ? 0.3f : 1.0f)), ly));
        g.fillRect ({ face.getX(), ly - 2.5f, face.getWidth(), 2.5f });
        g.setFillColor (skin::darker (c, 0.5f).withAlpha (0.85f));
        g.fillRect (skin::edges (face.getX(), ly + 0.5f, face.getRight(), face.getBottom()));

        g.setStrokeColor (yup::Colors::white.withAlpha (edge * (pressed ? 0.4f : 1.0f)));
        g.setStrokeWidth (0.8f);
        g.strokeLine (face.getX() + r, face.getY() + 0.6f, face.getRight() - r, face.getY() + 0.6f);
    }

    g.setStrokeColor (skin::darker (c, 0.8f).withAlpha (0.55f));
    g.setStrokeWidth (0.6f);
    g.strokePath (shape);
    if (hover && ! pressed)
    {
        g.setFillColor (yup::Colors::white.withAlpha (0.05f));
        g.fillPath (shape);
    }

    // The arrows are drawn as triangles: the embedded Liberation fonts have no glyphs for them.
    const yup::yup_wchar left = 0x25c0, right = 0x25b6, down = 0x25bc;
    yup::String words = text;
    yup::yup_wchar arrow = 0;
    for (auto ch : { left, right, down })
        if (words.containsChar (ch)) { arrow = ch; words = words.removeCharacters (yup::String::charToString (ch)).trim(); }

    auto area = face.withHeight (face.getHeight() - 2.0f);
    const auto font = skin::sans (words.isEmpty() ? 11.0f : 9.5f);
    const float tri = 7.0f, gap = words.isEmpty() ? 0.0f : 6.0f;
    const float wordsW = skin::textWidth (words, font, 0.08f);
    const float total = wordsW + (arrow != 0 ? gap + tri : 0.0f);
    const float x0 = area.getCenterX() - total * 0.5f;

    if (lastLatched) ink = sc::lcd;   // a latched button lights its lettering
    g.setFillColor (ink);
    if (words.isNotEmpty())
        skin::text (g, words, font, area.withX (x0).withWidth (wordsW + 1.0f), yup::Justification::centerLeft, 0.08f);
    if (arrow != 0)
    {
        const float ax = x0 + wordsW + gap, cy = area.getCenterY();
        yup::Path p;
        if (arrow == down)       { p.moveTo (ax, cy - 2.5f); p.lineTo (ax + tri, cy - 2.5f); p.lineTo (ax + tri * 0.5f, cy + 3.0f); }
        else if (arrow == right) { p.moveTo (ax + 1.0f, cy - 4.0f); p.lineTo (ax + tri, cy); p.lineTo (ax + 1.0f, cy + 4.0f); }
        else                     { p.moveTo (ax + tri - 1.0f, cy - 4.0f); p.lineTo (ax, cy); p.lineTo (ax + tri - 1.0f, cy + 4.0f); }
        p.close();
        g.fillPath (p);
    }
}

// ===================================================================================== Fader

namespace
{
constexpr float kLeverTitleH = 9, kLeverSlotY = 21, kLeverLineY = 29.5f, kLeverCapHalf = 12;
yup::Font leverEndFont (float scale = 1.0f) { return skin::sans (7.2f * scale, false); }
} // namespace

yup::Range<float> Fader::leverTravel() const
{
    const auto f = leverEndFont (textScale);
    const float wl = endLabel ? skin::textWidth (endLabel (false), f, 0.12f) : 0.0f;
    const float wh = endLabel ? skin::textWidth (endLabel (true), f, 0.12f) : 0.0f;
    const float x0 = wl + 6.0f + kLeverCapHalf, x1 = getWidth() - wh - 6.0f - kLeverCapHalf;
    return { x0, yup::jmax (x0 + 1.0f, x1) };
}

float Fader::valueAt (float x) const
{
    if (kind == Lever)
    {
        const auto t = leverTravel();
        return yup::jlimit (0.0f, 1.0f, (x - t.getStart()) / t.getLength());
    }
    const float m = kind == Shoe ? 16.0f : 6.0f;   // the shoe's travel stops short of the track's screws
    return yup::jlimit (0.0f, 1.0f, (x - m) / yup::jmax (1.0f, getWidth() - 2.0f * m));
}

void Fader::mouseDown (const yup::MouseEvent& e)
{
    if (isMenuClick (e)) { if (onMenu) onMenu(); return; }
    if (isDisabled && isDisabled()) return;
    dragging = true;
    if (onGesture) onGesture (true);
    dragStartValue = getValue ? getValue() : 0.0f;
    dragStartX = e.getPosition().getX();
    dragStartY = e.getPosition().getY();
    // a knob turns with the drag (it never jumps to where it was clicked)
    if (kind == Mini) { if (setValue) setValue (valueAtY (e.getPosition().getY())); }
    else if (kind != Knob && setValue) setValue (valueAt (e.getPosition().getX()));
    repaint();
}

void Fader::mouseDrag (const yup::MouseEvent& e)
{
    if (! dragging) return;
    if (kind == Knob)
    {
        // up or right turns it up; 160 units of travel for the whole turn
        const float d = (dragStartY - e.getPosition().getY()) + (e.getPosition().getX() - dragStartX);
        if (setValue) setValue (yup::jlimit (0.0f, 1.0f, dragStartValue + d / 160.0f));
    }
    else if (kind == Mini) { if (setValue) setValue (valueAtY (e.getPosition().getY())); }
    else if (setValue) setValue (valueAt (e.getPosition().getX()));
    repaint();
}

void Fader::mouseUp (const yup::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    if (onGesture) onGesture (false);
}

bool Fader::mouseWheel (const yup::MouseEvent&, const yup::MouseWheelData& wheel)
{
    if (getValue == nullptr || setValue == nullptr) return false;
    if (isDisabled && isDisabled()) return false;
    const float d = wheel.getDeltaY() != 0.0f ? wheel.getDeltaY() : wheel.getDeltaX();
    if (const int n = steps ? steps() : 0; n > 0)
    {
        // a stepped value (the repeat's note values): a 5 % nudge would round back to the same step
        if (d == 0.0f) return true;
        const int step = yup::jlimit (0, n, (int) std::lround (getValue() * (float) n) + (d > 0.0f ? 1 : -1));
        setValue ((float) step / (float) n);
    }
    else setValue (yup::jlimit (0.0f, 1.0f, getValue() + d * 0.05f));
    repaint();
    return true;
}

// a fader cut into the wood: dark groove, brass fill, ticks, ivory cap
// A volume knob set in the wood, as on the organ's amplifier panel: a scale engraved round it,
// a polished chrome skirt with its pointer, and a black fluted cap.
void Fader::paintKnob (yup::Graphics& g)
{
    const auto b = getLocalBounds();
    lastDrawn = getValue ? getValue() : 0.0f;
    lastDisabled = isDisabled && isDisabled();
    auto fade = g.saveState();
    if (lastDisabled) g.setOpacity (0.35f);
    const auto c = b.getCenter();
    const float rOut = yup::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const float skirt = rOut - 4.0f, cap = skirt * 0.70f;
    const float pi = yup::MathConstants<float>::pi;
    auto at = [c] (float angle, float r) { return yup::Point<float> (c.getX() + std::sin (angle) * r, c.getY() - std::cos (angle) * r); };
    auto circle = [c] (float r) { return R (c.getX() - r, c.getY() - r, 2.0f * r, 2.0f * r); };

    // the scale engraved in the wood: 11 ticks over 270 degrees
    g.setStrokeColor (sc::engrave.withAlpha (0.8f));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = -0.75f * pi + 1.5f * pi * (float) i / 10.0f;
        g.setStrokeWidth (i % 5 == 0 ? 1.2f : 0.8f);
        g.strokeLine (at (a, skirt + 1.2f), at (a, rOut - (i % 5 == 0 ? 0.0f : 1.0f)));
    }

    // a trimpot: a turned steel body with a knurled rim and a screwdriver slot that points.
    // Turned metal shines in a "bow tie": bright across one axis, dark across the other.
    yup::Path sk;
    sk.addEllipse (circle (skirt));
    skin::softShadow (g, sk, 0.6f, 1.6f, 2.0f, 0.65f);
    const float lightAt = -0.25f * pi;                 // light from the upper left
    auto turned = [&g, &at, c, lightAt, pi] (float r, float lo, float hi)
    {
        constexpr int n = 72;
        for (int i = 0; i < n; ++i)
        {
            const float a0 = 2.0f * pi * (float) i / n, a1 = 2.0f * pi * (float) (i + 1) / n;
            const float k = 0.5f + 0.5f * std::cos (2.0f * ((a0 + a1) * 0.5f - lightAt));
            const float v = lo + (hi - lo) * std::pow (k, 2.2f);
            yup::Path w;
            w.moveTo (c);
            w.lineTo (at (a0, r));
            w.lineTo (at (a1 + 0.01f, r));
            w.close();
            g.setFillColor (yup::Color::fromRGB ((yup::uint8) (v * 245.0f), (yup::uint8) (v * 243.0f), (yup::uint8) (v * 238.0f)));
            g.fillPath (w);
        }
    };
    // knurled rim
    turned (skirt, 0.30f, 0.92f);
    g.setStrokeWidth (0.7f);
    for (int i = 0; i < 40; ++i)
    {
        const float ka = 2.0f * pi * (float) i / 40.0f;
        g.setStrokeColor (yup::Colors::black.withAlpha (0.45f));
        g.strokeLine (at (ka, cap + 0.6f), at (ka, skirt - 0.3f));
        g.setStrokeColor (yup::Colors::white.withAlpha (0.22f));
        g.strokeLine (at (ka + 0.04f, cap + 0.6f), at (ka + 0.04f, skirt - 0.3f));
    }
    g.setStrokeColor (yup::Color (0xff2e2d2a));
    g.setStrokeWidth (0.6f);
    g.strokeEllipse (circle (skirt));

    // the top: finely turned face, a step down from the rim
    g.setStrokeColor (yup::Colors::black.withAlpha (0.6f));
    g.setStrokeWidth (0.9f);
    g.strokeEllipse (circle (cap + 0.4f));
    turned (cap, 0.42f, 1.0f);
    {
        // the turning rings
        g.setStrokeWidth (0.35f);
        for (float rr = cap * 0.25f; rr < cap; rr += 1.1f)
        {
            g.setStrokeColor (yup::Colors::black.withAlpha (0.07f));
            g.strokeEllipse (circle (rr));
        }
        // a soft specular where the light hits the face
        yup::Path cp;
        cp.addEllipse (circle (cap));
        auto saved = g.saveState();
        g.setClipPath (cp);
        const auto hl = at (lightAt, cap * 0.45f);
        g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (0.55f), hl.getX(), hl.getY(),
                                                    yup::Colors::white.withAlpha (0.0f), hl.getX() + cap * 0.6f, hl.getY(),
                                                    yup::ColorGradient::Radial));
        g.fillRect (circle (cap));
    }
    g.setStrokeColor (yup::Colors::white.withAlpha (0.45f));
    g.setStrokeWidth (0.5f);
    g.strokeEllipse (circle (cap - 0.3f));

    // the screwdriver slot, which is the pointer: a dark cut with a lit far edge
    const float a = -0.75f * pi + 1.5f * pi * lastDrawn;
    const float nx = std::cos (a), ny = std::sin (a);   // across the slot
    const auto p0 = at (a, cap * 0.92f), p1 = at (a + pi, cap * 0.92f);
    g.setStrokeColor (yup::Color (0xff111111));
    g.setStrokeWidth (1.9f);
    g.strokeLine (p0, p1);
    g.setStrokeColor (yup::Colors::white.withAlpha (0.55f));
    g.setStrokeWidth (0.5f);
    g.strokeLine (p0.translated (nx * 1.1f, ny * 1.1f), p1.translated (nx * 1.1f, ny * 1.1f));
    // a dot on the rim marks which end of the slot points
    const auto dot = at (a, (cap + skirt) * 0.5f);
    g.setFillColor (yup::Color (0xff141414));
    g.fillEllipse ({ dot.getX() - 1.0f, dot.getY() - 1.0f, 2.0f, 2.0f });
}

// The expression shoe on the rail: a chrome track screwed into the wood, its slot, a scale
// engraved on the plate, and the black rubber tread of a swell shoe sliding in it.
void Fader::paintShoe (yup::Graphics& g)
{
    const auto b = getLocalBounds();
    lastDrawn = getValue ? getValue() : 0.0f;
    lastDisabled = false;
    const float cy = b.getCenterY();
    const R plate (b.getX() + 1.0f, cy - 7.0f, b.getWidth() - 2.0f, 14.0f);

    yup::Path pl;
    pl.addRoundedRectangle (plate, 3.0f);
    skin::softShadow (g, pl, 0.0f, 1.2f, 1.6f, 0.55f);
    // polished chrome mirrors the room: bright ceiling, a dark band, the lit wood below
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Color (0xffffffff), 0.0f, plate.getY(), 0.0f),
        yup::ColorGradient::ColorStop (yup::Color (0xffd9d7d2), 0.0f, plate.getY() + plate.getHeight() * 0.22f, 0.22f),
        yup::ColorGradient::ColorStop (yup::Color (0xff4b4844), 0.0f, plate.getY() + plate.getHeight() * 0.50f, 0.50f),
        yup::ColorGradient::ColorStop (yup::Color (0xff8a7058), 0.0f, plate.getY() + plate.getHeight() * 0.72f, 0.72f),
        yup::ColorGradient::ColorStop (yup::Color (0xffe8e2d8), 0.0f, plate.getBottom(), 1.0f) }));
    g.fillPath (pl);
    {
        // a bright streak where a window is mirrored, soft at both ends
        auto saved = g.saveState();
        g.setClipPath (pl);
        g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.0f), plate.getX() + plate.getWidth() * 0.15f, 0.0f, 0.0f),
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.55f), plate.getX() + plate.getWidth() * 0.30f, 0.0f, 0.5f),
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.0f), plate.getX() + plate.getWidth() * 0.45f, 0.0f, 1.0f) }));
        g.fillRect ({ plate.getX(), plate.getY(), plate.getWidth(), plate.getHeight() * 0.45f });
    }
    g.setStrokeColor (yup::Color (0xff55524c));
    g.setStrokeWidth (0.6f);
    g.strokePath (pl);

    // screws at both ends
    for (float sx : { plate.getX() + 6.0f, plate.getRight() - 6.0f })
    {
        const R hd (sx - 2.6f, cy - 2.6f, 5.2f, 5.2f);
        g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (yup::Color (0xffffffff), 0.0f, hd.getY(), 0.0f),
            yup::ColorGradient::ColorStop (yup::Color (0xff55524d), 0.0f, hd.getCenterY(), 0.5f),
            yup::ColorGradient::ColorStop (yup::Color (0xffd8d4cc), 0.0f, hd.getBottom(), 1.0f) }));
        g.fillEllipse (hd);
        g.setStrokeColor (yup::Color (0xff45423d));
        g.setStrokeWidth (0.7f);
        g.strokeLine (sx - 1.8f, cy + 1.0f, sx + 1.8f, cy - 1.0f);
    }

    // the slot and the scale engraved below it
    const float m = 16.0f, x0 = b.getX() + m, x1 = b.getRight() - m;
    const R slot (x0 - 2.0f, cy - 1.6f, x1 - x0 + 4.0f, 3.2f);
    g.setFillColor (yup::Color (0xff141312));
    g.fillRoundedRect (slot, 1.6f);
    g.setStrokeColor (yup::Color (0xff5a5751));
    g.setStrokeWidth (0.6f);
    for (int i = 0; i <= 10; ++i)
    {
        const float tx = x0 + (x1 - x0) * (float) i / 10.0f;
        g.strokeLine (tx, cy + 3.0f, tx, cy + (i % 5 == 0 ? 6.0f : 4.6f));
    }

    // the shoe: black ribbed rubber
    const float pos = x0 + (x1 - x0) * lastDrawn;
    const R shoe (pos - 8.0f, cy - 10.5f, 16.0f, 21.0f);
    yup::Path sh;
    sh.addRoundedRectangle (shoe, 3.0f);
    skin::softShadow (g, sh, 0.8f, 2.0f, 2.2f, 0.65f);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff3b3a38), shoe.getY(), yup::Color (0xff121212), shoe.getBottom()));
    g.fillPath (sh);
    {
        auto saved = g.saveState();
        g.setClipPath (sh);
        for (float ry = shoe.getY() + 3.0f; ry < shoe.getBottom() - 2.0f; ry += 2.6f)
        {
            g.setFillColor (yup::Colors::black.withAlpha (0.55f));
            g.fillRect ({ shoe.getX() + 2.5f, ry, shoe.getWidth() - 5.0f, 1.0f });
            g.setFillColor (yup::Colors::white.withAlpha (0.07f));
            g.fillRect ({ shoe.getX() + 2.5f, ry + 1.0f, shoe.getWidth() - 5.0f, 0.6f });
        }
        g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.12f), shoe.getY(), yup::Colors::white.withAlpha (0.0f), shoe.getY() + 6.0f));
        g.fillRect (shoe);
    }
    g.setStrokeColor (yup::Colors::black);
    g.setStrokeWidth (0.6f);
    g.strokePath (sh);
}

void Fader::paint (yup::Graphics& g)
{
    if (kind == Knob) { paintKnob (g); return; }
    if (kind == Shoe) { paintShoe (g); return; }
    if (kind == Lever) { paintLever (g); return; }
    if (kind == Mini) { paintMini (g); return; }
    const auto b = getLocalBounds();
    const float cy = b.getCenterY();
    const float x0 = 6.0f, x1 = b.getWidth() - 6.0f;
    lastDrawn = getValue ? getValue() : 0.0f;
    lastDisabled = isDisabled && isDisabled();
    const float pos = x0 + (x1 - x0) * lastDrawn;
    // disabled (DRIVE while the Leslie rocker is on LINE): the whole fader faded into the wood
    auto fade = g.saveState();
    if (lastDisabled) g.setOpacity (0.35f);
    const R groove (b.getX(), cy - 3.0f, b.getWidth(), 6.0f);

    g.setFillColor (yup::Colors::white.withAlpha (0.25f));
    g.fillRoundedRect (skin::moved (groove, 0.0f, 1.0f), 3.0f);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff1a0f06), groove.getY(), yup::Color (0xff3a2412), groove.getBottom()));
    g.fillRoundedRect (groove, 3.0f);

    const auto inner = groove.reduced (1.0f);
    const R fill (inner.getX(), inner.getY(), yup::jmax (0.0f, pos - inner.getX()), inner.getHeight());
    g.setFillColorGradient (skin::vgrad (yup::Color (0xffd8a24a), fill.getY(), yup::Color (0xff8a5a1c), fill.getBottom()));
    g.fillRoundedRect (fill, 2.0f);

    g.setStrokeColor (sc::engrave.withAlpha (0.55f));
    g.setStrokeWidth (1.0f);
    for (int i = 0; i <= 10; ++i)
    {
        const float tx = std::floor (b.getX() + b.getWidth() * (float) i / 10.0f) + 0.5f;
        g.strokeLine (tx, cy + 5.0f, tx, cy + (i % 5 == 0 ? 9.0f : 7.0f));
    }
    const R cap (pos - 6.0f, cy - 9.0f, 12.0f, 18.0f);
    yup::Path capPath;
    capPath.addRoundedRectangle (cap, 2.5f);
    skin::softShadow (g, capPath, 0.8f, 1.8f, 2.0f, 0.55f);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xfffbf6ea), cap.getY(), yup::Color (0xffc9bea6), cap.getBottom()));
    g.fillPath (capPath);
    g.setStrokeColor (yup::Color (0xff8c8270));
    g.setStrokeWidth (0.7f);
    g.strokeRoundedRect (cap.reduced (0.4f), 2.5f);
    g.setStrokeColor (yup::Color (0xff6f6656));
    g.setStrokeWidth (1.0f);
    for (int i = -1; i <= 1; ++i)
    {
        const float lx = std::floor (cap.getCenterX() + (float) i * 2.5f) + 0.5f;
        g.strokeLine (lx, cap.getY() + 5.0f, lx, cap.getBottom() - 5.0f);
    }
}

// The synthesizer's faders (owner's Lowrey photo, 2026-12-22): a short slot cut in the brushed metal, a
// scale beside it, a black cap with a white index line; the name printed under it. Its travel: from
// kMiniTop to the height less kMiniFoot.
static constexpr float kMiniTop = 6.0f, kMiniFoot = 17.0f;

float Fader::valueAtY (float y) const
{
    const float y0 = kMiniTop, y1 = (float) getHeight() - kMiniFoot;
    return yup::jlimit (0.0f, 1.0f, (y1 - y) / yup::jmax (1.0f, y1 - y0));
}

void Fader::paintMini (yup::Graphics& g)
{
    const auto b = getLocalBounds().to<float>();
    lastDrawn = getValue ? getValue() : 0.0f;
    lastTitle = title ? title() : yup::String();
    const float cx = std::floor (b.getCenterX()) + 0.5f;
    const float y0 = kMiniTop, y1 = b.getHeight() - kMiniFoot;
    const yup::Color ink (0xff1c1b19);
    // the scale: eleven ticks at the left, the ends longer
    g.setFillColor (ink.withAlpha (0.8f));
    for (int i = 0; i <= 10; ++i)
    {
        const float ty = std::floor (y1 - (y1 - y0) * (float) i / 10.0f) + 0.5f;
        const float len = i % 5 == 0 ? 5.0f : 3.0f;
        g.fillRect (R (cx - 6.5f - len, ty - 0.4f, len, 0.8f));
    }
    // the slot
    const R slot (cx - 1.8f, y0 - 3.0f, 3.6f, y1 - y0 + 6.0f);
    g.setFillColor (yup::Colors::white.withAlpha (0.55f));
    g.fillRoundedRect (skin::moved (slot, 0.0f, 0.8f), 1.8f);
    g.setFillColor (yup::Color (0xff0d0c0b));
    g.fillRoundedRect (slot, 1.8f);
    // the cap
    const float py = y1 - (y1 - y0) * lastDrawn;
    const R cap (cx - 7.0f, py - 5.5f, 14.0f, 11.0f);
    yup::Path capPath;
    capPath.addRoundedRectangle (cap, 1.6f);
    skin::softShadow (g, capPath, 0.6f, 1.8f, 1.6f, 0.6f);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff3a3936), cap.getY(), yup::Color (0xff0c0c0b), cap.getBottom()));
    g.fillPath (capPath);
    g.setFillColor (yup::Colors::white.withAlpha (0.22f));
    g.fillRect (R (cap.getX() + 1.0f, cap.getY() + 0.8f, cap.getWidth() - 2.0f, 1.0f));
    g.setFillColor (yup::Color (0xffeeeae0));
    g.fillRect (R (cap.getX() + 2.0f, py - 0.6f, cap.getWidth() - 4.0f, 1.2f));
    // the name
    g.setFillColor (ink);
    skin::text (g, lastTitle, skin::sans (6.8f * textScale), R (b.getX() - 6.0f, b.getBottom() - 11.0f, b.getWidth() + 12.0f, 10.0f),
                yup::Justification::center, 0.06f, 1.0f);
}

// A slide lever as on the Lowrey Symphonizer panel (owner's photo, 2026-12-17): a slot cut in the
// black metal, a black plastic T-handle standing in it (a flat top catching the light over a
// front face that narrows into the slot), the name printed above and a printed scale line
// below with the ends of the travel written at its two ends.
void Fader::paintLever (yup::Graphics& g)
{
    const auto b = getLocalBounds();
    lastDrawn = getValue ? getValue() : 0.0f;
    lastDisabled = isDisabled && isDisabled();
    lastTitle = title ? title() : yup::String();
    auto fade = g.saveState();
    if (lastDisabled) g.setOpacity (0.35f);
    const auto travel = leverTravel();
    const float lineX0 = travel.getStart() - kLeverCapHalf, lineX1 = travel.getEnd() + kLeverCapHalf;

    // the printing: name above, scale line with its end words below
    const yup::Color ink = darkInk ? yup::Color (0xff1c1b19) : sc::silk;
    g.setFillColor (ink);
    {
        // a narrow lever closes up its name's letters rather than cut it
        auto tf = skin::sans (8.4f * textScale);
        float sp = 0.3f;
        while (sp > 0.06f && skin::textWidth (lastTitle, tf, sp) > b.getWidth() - 4.0f) sp -= 0.02f;
        for (float fs = 8.4f * textScale; fs > 7.0f && skin::textWidth (lastTitle, tf, sp) > b.getWidth() - 4.0f; ) tf = skin::sans (fs -= 0.2f);
        skin::text (g, lastTitle, tf, { 0.0f, 0.0f, b.getWidth(), kLeverTitleH }, yup::Justification::centerTop, sp, 1.0f);
    }
    if (endLabel)
    {
        const auto f = leverEndFont (textScale);
        const R ends (0.0f, kLeverLineY - 4.5f, b.getWidth(), 9.0f);
        skin::text (g, endLabel (false), f, ends, yup::Justification::centerLeft, 0.12f, 1.0f);
        skin::text (g, endLabel (true), f, ends, yup::Justification::centerRight, 0.12f, 1.0f);
    }
    // the scale line: printed ink on the aluminium; on the black band a bright silver strip, as on the GAK
    if (darkInk)
    {
        g.setStrokeColor (ink.withAlpha (0.85f));
        g.setStrokeWidth (1.0f);
        g.strokeLine (lineX0, kLeverLineY + 0.5f, lineX1, kLeverLineY + 0.5f);
    }
    else
    {
        const R line (lineX0, kLeverLineY - 0.2f, lineX1 - lineX0, 1.5f);
        g.setFillColorGradient (skin::vgrad (yup::Color (0xfff4f3ef), line.getY(), yup::Color (0xff8f8d88), line.getBottom()));
        g.fillRect (line);
    }

    // the slot: a dark groove, shaded under its upper lip, its lower lip catching the light
    const R slot (lineX0, kLeverSlotY - 2.0f, lineX1 - lineX0, 4.0f);
    g.setFillColor (yup::Colors::black);
    g.fillRoundedRect (slot, 1.5f);
    g.setFillColorGradient (skin::vgrad (yup::Colors::black, slot.getY(), yup::Color (0xff26262a), slot.getBottom()));
    g.fillRoundedRect (slot.reduced (0.6f, 0.5f), 1.2f);
    g.setStrokeColor (yup::Colors::white.withAlpha (0.18f));
    g.setStrokeWidth (0.8f);
    g.strokeLine (slot.getX() + 1.5f, slot.getBottom() + 0.4f, slot.getRight() - 1.5f, slot.getBottom() + 0.4f);

    // the handle: a black plastic duck-bill cap, seen as the panel is seen, straight on (owner, 2026-12-22, Freeman
    // photo + a cap diagram). The cap points at the player, so what shows is its plan: the broad foot
    // round the outside, the hollow sides rising from it, and the narrow crest across the slot with a
    // light insert down it. Light from the upper left: the left side lit, the right one shading as it
    // steepens towards the crest.
    const float cx = travel.getStart() + travel.getLength() * lastDrawn;
    const float hw = 7.0f, crest = 1.6f, rim = 1.4f;
    // centred on the slot (owner, 2026-12-22)
    const float hh = std::min (kLeverSlotY - kLeverTitleH - 0.5f, (float) b.getHeight() - 1.0f - kLeverSlotY);
    const R foot (cx - hw, kLeverSlotY - hh, 2.0f * hw, 2.0f * hh);

    yup::Path outline;
    outline.addRoundedRectangle (foot, 2.0f);
    skin::softShadow (g, outline, 2.0f, 2.6f, 2.6f, 0.8f);

    // the foot's flat top round the outside
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff4a4a4c), foot.getY(), yup::Color (0xff1a1a1b), foot.getBottom()));
    g.fillRoundedRect (foot, 2.0f);
    const R body = foot.reduced (rim, rim);
    // the left side: facing the light, brightening as it rises to the crest
    const R left (body.getX(), body.getY(), cx - crest - body.getX(), body.getHeight());
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Color (0xff2a2a2c), left.getX(), 0.0f, 0.0f),
        yup::ColorGradient::ColorStop (yup::Color (0xff5c5c60), left.getRight(), 0.0f, 1.0f) }));
    g.fillRect (left);
    // the right side: lit where it is nearly flat at the foot, in shade where it steepens
    const R right (cx + crest, body.getY(), body.getRight() - cx - crest, body.getHeight());
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Color (0xff0b0b0c), right.getX(), 0.0f, 0.0f),
        yup::ColorGradient::ColorStop (yup::Color (0xff2e2e30), right.getRight(), 0.0f, 1.0f) }));
    g.fillRect (right);
    // top and bottom ends of the sides a touch darker (they turn away), the crest standing proud
    g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.0f), body.getCenterY(), yup::Colors::black.withAlpha (0.28f), body.getBottom()));
    g.fillRect (body);
    g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.25f), body.getY(), yup::Colors::white.withAlpha (0.0f), body.getY() + 4.0f));
    g.fillRect (body);
    // the crest with its light insert
    const R cr (cx - crest, foot.getY() + 0.5f, 2.0f * crest, foot.getHeight() - 1.0f);
    g.setFillColor (yup::Color (0xff3a3a3c));
    g.fillRect (cr);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xffe4e4e2), cr.getY(), yup::Color (0xffa9a9a7), cr.getBottom()));
    g.fillRect (cr.reduced (0.6f, 0.4f));
    g.setFillColor (yup::Colors::black.withAlpha (0.5f));
    g.fillRect (R (cr.getRight(), cr.getY(), 0.6f, cr.getHeight()));
    g.setStrokeColor (yup::Colors::black.withAlpha (0.9f));
    g.setStrokeWidth (0.6f);
    g.strokePath (outline);
    // a faint light edge along the top and left of the foot, so the black cap reads on the black band
    g.setStrokeColor (yup::Colors::white.withAlpha (0.28f));
    g.setStrokeWidth (0.6f);
    g.strokeLine (foot.getX() + 2.0f, foot.getY() + 0.6f, foot.getRight() - 2.0f, foot.getY() + 0.6f);
    g.strokeLine (foot.getX() + 0.6f, foot.getY() + 2.0f, foot.getX() + 0.6f, foot.getBottom() - 2.0f);
}

// ===================================================================================== Editor

void LowreyAudioProcessorEditor::Menu::item (const yup::String& text, bool enabled, bool ticked, std::function<void()> fn)
{
    const int id = (*nextId)++;
    menu->addItem (text, id, enabled, ticked);
    if (fn) (*actions)[id] = std::move (fn);
}

void LowreyAudioProcessorEditor::Menu::note (const yup::String& text)
{
    menu->addItem (yup::String::fromUTF8 (skin::kMenuNote) + text, (*nextId)++, false, false);
}

void LowreyAudioProcessorEditor::Menu::header (const yup::String& text)
{
    // a new section below the last one (not after a separator already there)
    if (menu->begin() != menu->end() && ! (*std::prev (menu->end()))->isSeparator()) menu->addSeparator();
    menu->addItem (yup::String::fromUTF8 (skin::kMenuHeading) + text, (*nextId)++, false, false);
}

LowreyAudioProcessorEditor::Menu LowreyAudioProcessorEditor::Menu::sub()
{
    Menu m;
    m.menu = yup::PopupMenu::create();
    m.actions = actions;
    m.nextId = nextId;
    return m;
}

LowreyAudioProcessorEditor::Menu LowreyAudioProcessorEditor::newMenu (yup::Component* target, yup::Point<float> at)
{
    menuActions.clear();
    nextMenuId = 1;
    yup::PopupMenu::Options options;
    options.withParentComponent (this);
    if (target != nullptr)
        options.withRelativePosition (target, yup::PopupMenu::Placement::below());
    else
        options.withPosition (at);
    Menu m;
    m.menu = yup::PopupMenu::create (options);
    m.actions = &menuActions;
    m.nextId = &nextMenuId;
    return m;
}

void LowreyAudioProcessorEditor::showMenu (Menu& m)
{
    yup::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
    m.menu->show ([safe] (int id)
    {
        if (safe == nullptr) return;
        if (id <= 0) { safe->menuClosedAt = yup::Time::getMillisecondCounterHiRes(); return; }
        const auto it = safe->menuActions.find (id);
        if (it == safe->menuActions.end()) return;
        auto fn = it->second; // a menu action may open another menu, which clears the map
        fn();
    });
}

bool LowreyAudioProcessorEditor::isMenuShowing()
{
    for (int i = 0; i < getNumChildComponents(); ++i)
        if (auto* pm = dynamic_cast<yup::PopupMenu*> (getChildComponent (i)); pm != nullptr && pm->isBeingShown())
            return true;
    return false;
}

bool LowreyAudioProcessorEditor::isInMenu (yup::Component& root, yup::Point<float> position)
{
    for (auto* c = root.findComponentAt (position); c != nullptr; c = c->getParentComponent())
        if (auto* pm = dynamic_cast<yup::PopupMenu*> (c); pm != nullptr && pm->isBeingShown())
            return true;
    return false;
}

bool LowreyAudioProcessorEditor::MenuClickGuard::mouseEventFiltered (InputEventType type, yup::Component& root, const yup::MouseEvent& e)
{
    using T = InputEventType;
    if (type == T::mouseDown) owner.ownPressAt = yup::Time::getMillisecondCounterHiRes();
    if (&root != owner.getTopLevelComponent()) return false; // another window, or another instance's
    if (type == T::mouseDown)
    {
        swallowing = false; // a release we never saw (outside the window) must not eat this press
        if (owner.isMenuShowing())
        {
            if (owner.isInMenu (root, e.getPosition())) return false;
            yup::PopupMenu::dismissAllPopups();
            owner.menuClosedAt = -1.0e9;
            swallowing = true;
            return true;
        }
        // YUP's own listener sees the press first and has already closed the menu: same press
        if (yup::Time::getMillisecondCounterHiRes() - owner.menuClosedAt < 150.0)
        {
            owner.menuClosedAt = -1.0e9;
            swallowing = true;
            return true;
        }
        return false;
    }
    if (type == T::mouseUp && swallowing) { swallowing = false; return true; }
    if (type == T::mouseMove) swallowing = false; // moving with no button down: the press is over
    return type == T::mouseDrag && swallowing;
}

void LowreyAudioProcessorEditor::dismissMenuOnForeignPress (double nowMs)
{
    // The button state is the whole desktop's; our own presses come through the event queue,
    // stamped when we handle them. A press of ours on this click is handled after the buttons
    // were last seen up: if none came by the release, or a moment after the button went down,
    // the press was somewhere else (the host, another app, a title bar) and closes the menu.
    const bool down = yup::Desktop::getInstance()->isMouseButtonDown();
    if (down && pressSeenAt < 0.0 && isMenuShowing())
    {
        pressSeenAt = nowMs;
        upBeforePress = buttonsUpAt;
    }
    if (! down) buttonsUpAt = nowMs;
    if (pressSeenAt < 0.0 || (down && nowMs - pressSeenAt < 120.0)) return;

    const bool foreign = ownPressAt < upBeforePress;
    pressSeenAt = -1.0;
    if (foreign && isMenuShowing())
        yup::PopupMenu::dismissAllPopups();
}

bool LowreyAudioProcessorEditor::mouseWheel (const yup::MouseEvent& e, const yup::MouseWheelData& wheel)
{
    // Until the first click the wheel reaches the fader under the mouse straight away; after it, YUP
    // hands every wheel event to the focused component (this editor, which takes the computer
    // keyboard), and the faders never saw the wheel again. Here it goes to the fader under the mouse.
    for (auto* c = findComponentAt (e.getPosition()); c != nullptr && c != this; c = c->getParentComponent())
    {
        // on the KEYBOARD SPLIT page the wheel moves the split point
        if (c == &display && splitPage)
        {
            const float d = std::abs (wheel.getDeltaY()) >= std::abs (wheel.getDeltaX()) ? wheel.getDeltaY() : -wheel.getDeltaX();
            if (d != 0.0f) { splitPageStep (2, d > 0.0f ? 1 : -1); timerCallback(); }
            return true;
        }
        if (auto* f = dynamic_cast<Fader*> (c))
            return f->mouseWheel (e.withPosition (f->getLocalPoint (this, e.getPosition())).withSourceComponent (f), wheel);
    }
    return false;
}

bool LowreyAudioProcessorEditor::MenuClickGuard::mouseWheelFiltered (yup::Component& root, const yup::MouseEvent& e, const yup::MouseWheelData&)
{
    // the wheel over a menu scrolls it; elsewhere it must not move a fader hidden by the menu
    return &root == owner.getTopLevelComponent() && owner.isMenuShowing() && ! owner.isInMenu (root, e.getPosition());
}

LowreyAudioProcessorEditor::LowreyAudioProcessorEditor (LowreyAudioProcessor& p)
    : proc (p)
{
    lowrey::diagLog ("plugin window: opening");
    skin::useOwnFontsWhereThemeHasNone();
    skin::useOrganLook();
    yup::Desktop::getInstance()->addInputFilter (&menuGuard);
    setOpaque (true);
    setWantsKeyboardFocus (true);
    addAndMakeVisible (surface);
    surface.addAndMakeVisible (background);
    setWantedGestures (yup::GestureType::pinch | yup::GestureType::pan | yup::GestureType::longPress | yup::GestureType::tap);
    buildTabs();
    surface.addAndMakeVisible (display);
    surface.addAndMakeVisible (vuUpper);
    surface.addAndMakeVisible (vuLower);

    auto hoverFor = [this] (yup::Component& c, const yup::String& text)
    {
        return [this, &c, text] (bool in) { hoverChanged (&c, text, in); };
    };

    prevButton.round = nextButton.round = true;
    prevButton.onPress   = [this] { stepPreset (-1); };
    nextButton.onPress   = [this] { stepPreset (1); };
    browseButton.onPress = [this] { showPresetMenu (true); };
    saveButton.onPress   = [this] { saveCurrentPreset(); };
    loadButton.onPress   = [this] { loadPresetFromFile(); };
    vuUpper.onHover = hoverFor (vuUpper, "Upper manual (Swell) level: what you hear of it after its volume tab, the expression pedal and the master. The red LEDs: the tube amplifier is pushed hard.");
    vuLower.onHover = hoverFor (vuLower, "Lower manual (Great) level: what you hear of it after its volume tab, the expression pedal and the master. The red LEDs: the tube amplifier is pushed hard.");
    prevButton.onHover   = hoverFor (prevButton, "Previous preset (left arrow key).");
    nextButton.onHover   = hoverFor (nextButton, "Next preset (right arrow key).");
    browseButton.onHover = hoverFor (browseButton, "Preset list: factory and user presets, Init, Save As, Delete, presets folder. Clicking the display opens it too.");
    saveButton.onHover   = hoverFor (saveButton, "Save the tabs as a preset (.fxp): a window always asks you where and under what name.");
    loadButton.onHover   = hoverFor (loadButton, "Load a preset file (.fxp) from any folder.");
    for (auto* b : { &prevButton, &nextButton, &browseButton, &saveButton, &loadButton }) surface.addAndMakeVisible (*b);

    glideButton.onPress   = [this] { proc.setPlain (kParamGlide, 1.0f); };
    glideButton.onRelease = [this] { proc.setPlain (kParamGlide, 0.0f); };
    glideButton.onMenu    = [this] { showParamMenu (kParamGlide, glideButton); };
    glideButton.onHover   = hoverFor (glideButton, "Glide switch (toe switch): hold to bend the pitch. Also MIDI CC 64. Right-click: MIDI Learn.");
    surface.addAndMakeVisible (glideButton);

    harpButton.onPress   = [this] { proc.setPlain (kParamHarp, 1.0f); };
    harpButton.onRelease = [this] { proc.setPlain (kParamHarp, 0.0f); };
    harpButton.onMenu    = [this] { showParamMenu (kParamHarp, harpButton); };
    harpButton.onHover   = hoverFor (harpButton, "Golden Harp (footswitch): hold to sweep the chord held on the Great up the Swell, once per press. Speed: the Golden Harp rocker. Right-click: MIDI Learn.");
    surface.addAndMakeVisible (harpButton);

    splitButton.isLatched = [this] { return splitPage; };
    splitButton.onPress   = [this] { splitPage = ! splitPage; splitButton.repaint(); timerCallback(); };
    splitButton.onHover   = hoverFor (splitButton, "Keyboard split: opens a page on the display to switch the one-channel "
                                                   "split on or off and choose where the Swell starts. Press again to go back.");
    surface.addAndMakeVisible (splitButton);
    // the Symphonizer section on/off (owner, 2026-12-22): off, its plate leaves the panel and the window
    // gets shorter; on, it comes back
    symphButton.isLatched = [this] { return symphShown(); };
    symphButton.onPress   = [this] { proc.setPlain (kParamSymphOn, symphShown() ? 0.0f : 1.0f); symphButton.repaint(); timerCallback(); };
    symphButton.onMenu    = [this] { showParamMenu (kParamSymphOn, symphButton); };
    symphButton.onHover   = hoverFor (symphButton, "Symphonizers on/off: off, the Brass and String Symphonizer plate leaves the panel "
                                                   "(the window gets shorter) and none of it plays. The Golden Harp and chorus speed "
                                                   "levers live on that plate too. Right-click: MIDI Learn.");
    surface.addAndMakeVisible (symphButton);
    // the Magic Genie section on/off (owner, 2026-12-22): its plate joins the panel under the Symphonizers'
    genieButton.isLatched = [this] { return genieShown(); };
    genieButton.onPress   = [this] { proc.setPlain (kParamGenieOn, genieShown() ? 0.0f : 1.0f); genieButton.repaint(); timerCallback(); };
    genieButton.onMenu    = [this] { showParamMenu (kParamGenieOn, genieButton); };
    genieButton.onHover   = hoverFor (genieButton, "Magic Genie on/off (after the Lowrey D575): automatic accompaniment and bass from the "
                                                   "lower keyboard, in 18 rhythms (no drums). Off, its plate leaves the panel and none of it plays. Right-click: MIDI Learn.");
    surface.addAndMakeVisible (genieButton);
    {
        auto genieRepaint = [this] { for (auto& o : rhythmLamps) o.repaint(); for (auto& o : genieLamps) o.repaint(); genieGlow.repaint(); timerCallback(); };
        const yup::Color ivory (0xfff1efe6), amber (0xfff2c418), red (0xffb0202c), blue (0xff2f63b8), green (0xff22a35a);
        for (int i = 0; i < 18; ++i)
        {
            auto& b = rhythmLamps[i];
            b.lamp = true;
            b.lampColor = amber;
            surface.addChildComponent (b);
            b.isLatched = [this, i] { return (int) std::lround (proc.getPlain (kParamGenieRhythm)) == i; };
            b.onPress   = [this, i, genieRepaint] { proc.setPlain (kParamGenieRhythm, (float) i); genieRepaint(); };
            b.onMenu    = [this, &b] { showParamMenu (kParamGenieRhythm, b); };
            b.onHover   = hoverFor (b, yup::String ("Genie rhythm: ") + genie::kPatterns[i].name
                                       + ". The accompaniment and the bass play its pattern from the D575's rhythm charts (no drums). Right-click: MIDI Learn.");
        }
        static const char* ids[7] = { kParamGenieStart, kParamGenieSync, kParamGenieMcs, kParamGeniePiano, kParamGenieGuitar, kParamGenieBanjo, kParamGenieBass };
        static const char* tips[7] = {
            "Start: the rhythm plays (with Follow DAW on, only while the DAW plays). Right-click: MIDI Learn.",
            "Follow DAW: the rhythm takes the DAW's tempo and beats, and runs while the DAW plays. Off (or in the Standalone): its own Tempo. Right-click: MIDI Learn.",
            "Music Chord System (D575): a chord from one lower key. One key = major; with the minor third = minor; with the key two below = seventh; "
            "with the diminished fifth = diminished; with the third and raised fifth = augmented. F1 = Minor, F#1 = No Chord. Right-click: MIDI Learn.",
            "Genie Piano: the lower keyboard's piano plays the chord in the rhythm. Two or three voices on take turns. Right-click: MIDI Learn.",
            "Genie Guitar: the lower keyboard's guitar plays the chord in the rhythm. Right-click: MIDI Learn.",
            "Genie Banjo: the lower keyboard's banjo plays the chord in the rhythm. Right-click: MIDI Learn.",
            "Genie Bass: the bass plays root and fifth in the rhythm (without the Music Chord System, the lowest and highest lower keys). A pedal played takes over. Right-click: MIDI Learn." };
        const yup::Color colours[7] = { green, ivory, red, ivory, amber, amber, blue };
        for (int i = 0; i < 7; ++i)
        {
            auto& b = genieLamps[i];
            b.lamp = true;
            b.lampColor = colours[i];
            surface.addChildComponent (b);
            const char* id = ids[i];
            b.isLatched = [this, id] { return proc.getPlain (id) >= 0.5f; };
            b.onPress   = [this, id, genieRepaint] { proc.setPlain (id, proc.getPlain (id) >= 0.5f ? 0.0f : 1.0f); genieRepaint(); };
            b.onMenu    = [this, id, &b] { showParamMenu (id, b); };
            b.onHover   = hoverFor (b, tips[i]);
        }
        genieGlow.fn = [this] (yup::Graphics& g)
        {
            const auto off = genieGlow.getBounds().getTopLeft();
            auto glow = [&] (Piston& b)
            {
                if (! b.isVisible() || ! b.isLatched || ! b.isLatched()) return;
                const auto bb = b.getBounds().translated (-off.getX(), -off.getY());
                const auto c = bb.getCenter();
                g.setFillColorGradient (yup::ColorGradient (skin::mix (b.lampColor, yup::Colors::white, 0.25f).withAlpha (1.0f), c.getX(), c.getY(),
                                                            b.lampColor.withAlpha (0.0f), c.getX() + bb.getWidth() * 1.2f, c.getY(),
                                                            yup::ColorGradient::Radial));
                g.fillRect (bb.enlarged (bb.getWidth() * 0.6f, 3.0f));
            };
            for (auto& b : rhythmLamps) glow (b);
            for (auto& b : genieLamps) glow (b);
        };
        surface.addChildComponent (genieGlow);
    }

    // Brass Symphonizer plate (GAK25H panel): Cancel Upper, the four presets, Cancel Preset. A preset
    // pressed alone replaces the lit ones (the latching cancel trigger, Q134/Q135); presets pressed
    // together stay lit together (Tuba = Flugel + Cornet, Saxophone = Flugel + Krumet, Trumpet =
    // Cornet + Post): here Shift-click (or Cmd-click) adds one to the lit ones.
    {
        static const yup::Color colours[6] = { yup::Color (0xfff3ee8a), yup::Color (0xff2f63b8), yup::Color (0xffb0202c),
                                               yup::Color (0xff22a35a), yup::Color (0xfff2c418), yup::Color (0xfff1efe6) };
        // the light of the lit buttons spilling onto the black round them
        brassGlow.fn = [this] (yup::Graphics& g)
        {
            const auto off = brassGlow.getBounds().getTopLeft();
            for (auto& b : brassLamps)
                if (b.isLatched && b.isLatched())
                {
                    const auto bb = b.getBounds().translated (-off.getX(), -off.getY());
                    const auto c = bb.getCenter();
                    g.setFillColorGradient (yup::ColorGradient (skin::mix (b.lampColor, yup::Colors::white, 0.25f).withAlpha (1.0f), c.getX(), c.getY(),
                                                                b.lampColor.withAlpha (0.0f), c.getX() + bb.getWidth() * 1.2f, c.getY(),
                                                                yup::ColorGradient::Radial));
                    g.fillRect (bb.enlarged (bb.getWidth() * 0.6f, 3.0f));
                }
        };
        surface.addAndMakeVisible (brassGlow);
        // the stop tabs' shadows on the metal, behind every tab (they follow each tablet as it moves)
        tabShadows.fn = [this] (yup::Graphics& g) { for (auto& t : tabs) t->paintShadow (g); };
        surface.addAndMakeVisible (tabShadows);
        tabShadows.toBack();
        background.toBack();   // the console's cached painting stays at the very back
        strGlow.fn = [this] (yup::Graphics& g)
        {
            const auto off = strGlow.getBounds().getTopLeft();
            for (auto& b : strLamps)
                if (b.isLatched && b.isLatched())
                {
                    const auto bb = b.getBounds().translated (-off.getX(), -off.getY());
                    const auto c = bb.getCenter();
                    g.setFillColorGradient (yup::ColorGradient (skin::mix (b.lampColor, yup::Colors::white, 0.25f).withAlpha (1.0f), c.getX(), c.getY(),
                                                                b.lampColor.withAlpha (0.0f), c.getX() + bb.getWidth() * 1.2f, c.getY(),
                                                                yup::ColorGradient::Radial));
                    g.fillRect (bb.enlarged (bb.getWidth() * 0.6f, 3.0f));
                }
        };
        surface.addAndMakeVisible (strGlow);
        for (int i = 0; i < 6; ++i)
        {
            auto& b = brassLamps[i];
            b.lamp = true;
            b.lampColor = colours[i];
            surface.addAndMakeVisible (b);
        }
        auto lampsRepaint = [this] { for (auto& o : brassLamps) o.repaint(); brassGlow.repaint(); timerCallback(); };
        brassLamps[0].isLatched = [this] { return proc.getPlain (kParamBrassCancel) >= 0.5f; };
        brassLamps[0].onPress   = [this, lampsRepaint] { proc.setPlain (kParamBrassCancel, proc.getPlain (kParamBrassCancel) >= 0.5f ? 0.0f : 1.0f); lampsRepaint(); };
        brassLamps[0].onMenu    = [this] { showParamMenu (kParamBrassCancel, brassLamps[0]); };
        brassLamps[0].onHover   = hoverFor (brassLamps[0], "Cancel Upper: while a brass preset is lit, the Swell's own voices are silenced and only the brass plays. Right-click: MIDI Learn.");
        for (int v = 0; v < 4; ++v)
        {
            auto& b = brassLamps[v + 1];
            const char* id = kParamBrassVoiceIds[v];
            b.isLatched = [this, id] { return proc.getPlain (id) >= 0.5f; };
            b.onPress   = [this, v, lampsRepaint]
            {
                const bool add = brassLamps[v + 1].additive;
                for (int o = 0; o < 4; ++o)
                {
                    if (o == v) proc.setPlain (kParamBrassVoiceIds[o], add && proc.getPlain (kParamBrassVoiceIds[o]) >= 0.5f ? 0.0f : 1.0f);
                    else if (! add) proc.setPlain (kParamBrassVoiceIds[o], 0.0f);
                }
                lampsRepaint();
            };
            b.onMenu    = [this, id, &b] { showParamMenu (id, b); };
            b.onHover   = hoverFor (b, yup::String ("Brass Symphonizer: ") + kBrassVoiceNames[v + 1] + " on the Swell keys. "
                                       "Shift-click another preset to light both (Tuba = Flugel + Cornet, Saxophone = Flugel + Krumet, "
                                       "Trumpet = Cornet + Post). Right-click: MIDI Learn.");
        }
        brassLamps[5].onPress = [this, lampsRepaint] { for (auto* id : kParamBrassVoiceIds) proc.setPlain (id, 0.0f); lampsRepaint(); };
        brassLamps[5].onHover = hoverFor (brassLamps[5], "Cancel Preset: puts out every brass preset.");
    }
    // String Symphonizer row (the Lowrey "Brass and String Symphonizer" panel, owner's photo): each
    // button latches on its own; Cancel Preset puts out the three strings. With the H25-4 model the same
    // six buttons are Cancel Lower and its five Symphonic Strings (Cello 16', Viola 8', Violina 4' upper,
    // Viola 8', Violina 4' lower).
    {
        static const char* ids[6] = { kParamStringCancel, kParamStringLow, kParamStringHigh, kParamStringChorus, kParamStringTouchVib, nullptr };
        static const char* h25Ids[6] = { kParamStringCancel, kParamH25StringIds[0], kParamH25StringIds[1], kParamH25StringIds[2],
                                         kParamH25StringIds[3], kParamH25StringIds[4] };
        static const char* tips[6] = {
            "Cancel: while a string voice is lit, the organ's own voices on the strings' manual are silenced and only the strings play. Right-click: MIDI Learn.",
            "Low (Freeman String Symphonizer): the strings at 8', on every key of the chosen manual. Right-click: MIDI Learn.",
            "High (Freeman String Symphonizer): the strings an octave up (4'), on the keys up to C5 as on the Freeman. Right-click: MIDI Learn.",
            "Ensemble: the Freeman's three channels together (a straight one and two animated ones), for the sound of a string section. Right-click: MIDI Learn.",
            "Touch Vibrato: each new key stops the animation for a moment, and it comes back in from 0.3 to 0.8 s later, as a player's vibrato. Right-click: MIDI Learn.",
            "Cancel Preset: puts out Low and High." };
        static const char* h25Tips[6] = {
            "Cancel Lower: while a lower string is lit, the Great's own voices are silenced and only the strings play. Right-click: MIDI Learn.",
            "Symphonic Strings (H25-4): Cello 16' on the Swell (upper) keys, through the Ensemble. Right-click: MIDI Learn.",
            "Symphonic Strings (H25-4): Viola 8' on the Swell (upper) keys, through the Ensemble. Right-click: MIDI Learn.",
            "Symphonic Strings (H25-4): Violina 4' on the Swell (upper) keys, through the Ensemble. Right-click: MIDI Learn.",
            "Symphonic Strings (H25-4): Viola 8' on the Great (lower) keys, through the Ensemble. Right-click: MIDI Learn.",
            "Symphonic Strings (H25-4): Violina 4' on the Great (lower) keys, through the Ensemble. Right-click: MIDI Learn." };
        auto strRepaint = [this] { for (auto& o : strLamps) o.repaint(); strGlow.repaint(); timerCallback(); };
        for (int i = 0; i < 6; ++i)
        {
            auto& b = strLamps[i];
            b.lamp = true;
            b.lampColor = stringLampColour (false, i);
            surface.addAndMakeVisible (b);
            auto idOf = [this, i] { return symStrings() ? h25Ids[i] : ids[i]; };
            b.isLatched = [this, idOf] { const char* id = idOf(); return id != nullptr && proc.getPlain (id) >= 0.5f; };
            b.onPress   = [this, idOf, strRepaint]
            {
                if (const char* id = idOf()) proc.setPlain (id, proc.getPlain (id) >= 0.5f ? 0.0f : 1.0f);
                else for (auto* v : { kParamStringLow, kParamStringHigh }) proc.setPlain (v, 0.0f);   // Cancel Preset
                strRepaint();
            };
            b.onMenu    = [this, idOf, &b] { if (const char* id = idOf()) showParamMenu (id, b); };
            b.onHover   = [this, i, &b] (bool on) { hoverChanged (&b, symStrings() ? h25Tips[i] : tips[i], on); };
        }
    }
    // the plate's H25-4 face: Cancel Upper, the 16 Orchestral presets (one at a time: pressing the lit one
    // puts it out), the octave coupler 8' / 16' (both lit = 8'+16', one always lit) and Orchestral to Lower
    {
        orchGlow.fn = [this] (yup::Graphics& g)
        {
            const auto off = orchGlow.getBounds().getTopLeft();
            for (auto& b : orchLamps)
                if (b.isVisible() && b.isLatched && b.isLatched())
                {
                    const auto bb = b.getBounds().translated (-off.getX(), -off.getY());
                    const auto c = bb.getCenter();
                    g.setFillColorGradient (yup::ColorGradient (skin::mix (b.lampColor, yup::Colors::white, 0.25f).withAlpha (1.0f), c.getX(), c.getY(),
                                                                b.lampColor.withAlpha (0.0f), c.getX() + bb.getWidth() * 1.2f, c.getY(),
                                                                yup::ColorGradient::Radial));
                    g.fillRect (bb.enlarged (bb.getWidth() * 0.6f, 3.0f));
                }
        };
        surface.addChildComponent (orchGlow);
        auto orchRepaint = [this] { for (auto& o : orchLamps) o.repaint(); orchGlow.repaint(); timerCallback(); };
        const yup::Color ivory (0xfff1efe6), amber (0xfff2c418), red (0xffb0202c), blue (0xff2f63b8), green (0xff22a35a);
        for (int i = 0; i < 20; ++i)
        {
            auto& b = orchLamps[i];
            b.lamp = true;
            b.lampColor = i == 0 || i == 19 ? ivory
                        : i >= 17 ? green
                        : i <= 4 ? ivory
                        : (i <= 6 || i >= 15) ? amber
                        : i <= 11 ? red : blue;
            surface.addChildComponent (b);
        }
        orchLamps[0].isLatched = [this] { return proc.getPlain (kParamBrassCancel) >= 0.5f; };
        orchLamps[0].onPress   = [this, orchRepaint] { proc.setPlain (kParamBrassCancel, proc.getPlain (kParamBrassCancel) >= 0.5f ? 0.0f : 1.0f); orchRepaint(); };
        orchLamps[0].onMenu    = [this] { showParamMenu (kParamBrassCancel, orchLamps[0]); };
        orchLamps[0].onHover   = hoverFor (orchLamps[0], "Cancel Upper: while an Orchestral preset is lit, the Swell's own voices are silenced and only the Orchestral Symphonizer plays. Right-click: MIDI Learn.");
        for (int p = 1; p <= 16; ++p)
        {
            auto& b = orchLamps[p];
            b.isLatched = [this, p] { return (int) std::lround (proc.getPlain (kParamOrchPreset)) == p; };
            b.onPress   = [this, p, orchRepaint]
            {
                const bool lit = (int) std::lround (proc.getPlain (kParamOrchPreset)) == p;
                proc.setPlain (kParamOrchPreset, lit ? 0.0f : (float) p);
                orchRepaint();
            };
            b.onMenu    = [this, &b] { showParamMenu (kParamOrchPreset, b); };
            b.onHover   = hoverFor (b, yup::String ("Orchestral Symphonizer (H25-4): ") + kOrchPresetNames[p]
                                       + ". One preset at a time; press it again to put it out. Right-click: MIDI Learn.");
        }
        // the octave coupler: 0 8', 1 16', 2 8'+16'
        auto octave = [this] { return (int) std::lround (proc.getPlain (kParamOrchOctave)); };
        orchLamps[17].isLatched = [octave] { return octave() != 1; };
        orchLamps[18].isLatched = [octave] { return octave() != 0; };
        orchLamps[17].onPress = [this, octave, orchRepaint]
        {
            const int o = octave();   // 8' toggles, unless it is the only one lit
            proc.setPlain (kParamOrchOctave, o == 2 ? 1.0f : o == 1 ? 2.0f : 0.0f);
            orchRepaint();
        };
        orchLamps[18].onPress = [this, octave, orchRepaint]
        {
            const int o = octave();
            proc.setPlain (kParamOrchOctave, o == 2 ? 0.0f : o == 0 ? 2.0f : 1.0f);
            orchRepaint();
        };
        for (int i : { 17, 18 })
        {
            orchLamps[i].onMenu  = [this, i] { showParamMenu (kParamOrchOctave, orchLamps[i]); };
            orchLamps[i].onHover = hoverFor (orchLamps[i], "Orchestral octave coupler (H25-4): 8', 16', or both lit for 8' + 16'. Right-click: MIDI Learn.");
        }
        orchLamps[19].isLatched = [this] { return proc.getPlain (kParamOrchToLower) >= 0.5f; };
        orchLamps[19].onPress   = [this, orchRepaint] { proc.setPlain (kParamOrchToLower, proc.getPlain (kParamOrchToLower) >= 0.5f ? 0.0f : 1.0f); orchRepaint(); };
        orchLamps[19].onMenu    = [this] { showParamMenu (kParamOrchToLower, orchLamps[19]); };
        orchLamps[19].onHover   = hoverFor (orchLamps[19], "Orchestral to Lower (H25-4): the Orchestral Symphonizer plays on the Great (lower) keys. Right-click: MIDI Learn.");

        // the Orchestral model (the GAK25H's Brass Symphonizer gave its place to the synthesizer, 2026-12-22;
        // its old value 0 plays as the H25-4)
        modelSwitch.count = 2;
        modelSwitch.names[0] = "H25-4";
        modelSwitch.names[1] = "D575";
        modelSwitch.get = [this] { return d575Model() ? 1 : 0; };
        modelSwitch.set = [this] (int m) { proc.setPlain (kParamSymphModel, m == 1 ? 2.0f : 1.0f); timerCallback(); };
        modelSwitch.onMenu = [this] { showParamMenu (kParamSymphModel, modelSwitch); };
        modelSwitch.onHover = hoverFor (modelSwitch, "Orchestral Symphonizer model: the Lowrey H25-4's (16 presets, octave switch) or the Lowrey "
                                                     "D575's (19 presets, Repeat, Orch. Chorus, Double Bass). Right-click: MIDI Learn.");
        surface.addAndMakeVisible (modelSwitch);

        // the strings' own model (owner, 2026-12-22): the Freeman, or the H25-4's and D575's Symphonic Strings
        stringsSwitch.count = 2;
        stringsSwitch.names[0] = "FREEMAN";
        stringsSwitch.names[1] = "SYMPHONIC";
        stringsSwitch.get = [this] { return symStrings() ? 1 : 0; };
        stringsSwitch.set = [this] (int m) { proc.setPlain (kParamStringsModel, (float) m); timerCallback(); };
        stringsSwitch.onMenu = [this] { showParamMenu (kParamStringsModel, stringsSwitch); };
        stringsSwitch.onHover = hoverFor (stringsSwitch, "Strings model: the Freeman String Symphonizer (one keyboard, Low/High, its own ensemble "
                                                         "and reverb) or the Symphonic Strings of the Lowrey H25-4 and D575 (Cello, Viola, Violina "
                                                         "through the Ensemble), whatever the Symphonizer model. Right-click: MIDI Learn.");
        surface.addAndMakeVisible (stringsSwitch);

        // the Symphonizer synthesizer's strip (owner, 2026-12-22): its faders, then its four small switches
        for (int i = 0; i < kNumSynthFaders; ++i)
        {
            auto& f = synthFaders[i];
            const auto& d = kSynthFaders[i];
            f.kind = Fader::Mini;
            f.title = [&d] { return yup::String (d.label); };
            auto* prm = proc.param (d.id);
            const char* id = d.id;
            f.getValue = [prm] { return prm != nullptr ? prm->getNormalizedValue() : 0.0f; };
            f.setValue = [prm] (float v) { if (prm != nullptr) prm->setValueNotifyingHost (prm->convertToDenormalizedValue (v)); };
            f.onGesture = [prm] (bool begin) { if (prm == nullptr) return; if (begin) prm->beginChangeGesture(); else prm->endChangeGesture(); };
            f.onReset = [this, id, &f] { if (auto* q = proc.param (id)) proc.setPlain (id, q->getDefaultValue()); f.repaint(); };
            f.onMenu = [this, id, &f] { showParamMenu (id, f); };
            f.onHover = hoverFor (f, yup::String (d.hint) + " Double-click: back to the default. Right-click: MIDI Learn.");
            surface.addAndMakeVisible (f);
        }
        auto synthSwitch = [this, hoverFor] (ModelSwitch& w, const char* id, std::initializer_list<const char*> names, const char* tip)
        {
            w.vertical = true;
            w.count = (int) names.size();
            int i = 0;
            for (auto* n : names) w.names[i++] = n;
            w.get = [this, id, n = w.count] { return yup::jlimit (0, n - 1, (int) std::lround (proc.getPlain (id))); };
            w.set = [this, id] (int m) { proc.setPlain (id, (float) m); timerCallback(); };
            w.onMenu = [this, id, &w] { showParamMenu (id, w); };
            w.onHover = hoverFor (w, tip);
            surface.addAndMakeVisible (w);
        };
        synthSwitch (synthWaveSw, kParamSynthWave, { "SQUARE", "SAW", "PULSE" },
                     "Wave: square (the GAK's divider tones), sawtooth (the H25/D575 stairstep), or a pulse whose width the WIDTH and PWM faders move. Right-click: MIDI Learn.");
        synthSwitch (synthFilterSw, kParamSynthFilter, { "LOW", "BAND", "HIGH" },
                     "Filter: low pass, band pass or high pass. Right-click: MIDI Learn.");
        synthSwitch (synthModeSw, kParamSynthMode, { "POLY", "SOLO" },
                     "Poly: up to eight keys at once. Solo: only the highest key, as the D575 Solo Symphonizer. Right-click: MIDI Learn.");
        synthSwitch (synthManualSw, kParamSynthManual, { "LOWER", "UPPER" },
                     "The manual the synthesizer plays. Right-click: MIDI Learn.");
    }


    sizeButton.onPress = [this] { showSizeMenu(); };
    sizeButton.onHover = hoverFor (sizeButton, "Console size. You can also drag the lower right corner, or use Ctrl/Cmd + and -.");
    surface.addAndMakeVisible (sizeButton);

    auto setupFader = [this, hoverFor] (Fader& f, const char* id, const yup::String& tip)
    {
        auto* prm = proc.param (id);
        f.getValue = [prm] { return prm != nullptr ? prm->getNormalizedValue() : 0.0f; };
        f.setValue = [prm] (float v) { if (prm != nullptr) prm->setValueNotifyingHost (prm->convertToDenormalizedValue (v)); };
        f.onGesture = [prm] (bool begin) { if (prm == nullptr) return; if (begin) prm->beginChangeGesture(); else prm->endChangeGesture(); };
        f.onReset = [this, id, &f] { if (auto* q = proc.param (id)) proc.setPlain (id, q->getDefaultValue()); f.repaint(); };
        f.onMenu = [this, id, &f] { showParamMenu (id, f); };
        f.onHover = hoverFor (f, tip);
        surface.addAndMakeVisible (f);
    };
    // the hardware is on the metal strip above the Swell stops: T-handle slide levers, each with
    // its name printed above and the ends of its travel below (owner, 2026-12-17)
    auto lever = [] (Fader& f, const char* name, const char* lo, const char* hi)
    {
        f.kind = Fader::Lever;
        f.title = [name] { return yup::String (name); };
        f.endLabel = [lo, hi] (bool high) { return yup::String (high ? hi : lo); };
    };
    lever (expressionFader, "EXPRESSION", "SOFT", "FULL");
    lever (driveFader, "DRIVE", "0 dB", "+24 dB");
    lever (masterFader, "MASTER", "LOW", "HIGH");
    setupFader (expressionFader, kParamExpression, "Expression (swell shoe). Also MIDI CC 11. Double-click: back to full. Right-click: MIDI Learn.");
    setupFader (masterFader, kParamMaster, "Master volume. Double-click: back to the default. Right-click: MIDI Learn.");
    // the Brass Symphonizer plate's levers (GAK25H panel)
    lever (harpSpeedFader, "GOLDEN HARP SPEED", "SLOW", "FAST");
    lever (tremSpeedFader, "TREMOLO SPEED", "SLOW", "FAST");
    lever (tremDepthFader, "TREMOLO INTENSITY", "OFF", "FULL");
    lever (brassVolumeFader, "ORCH. VOLUME", "LOW", "HIGH");
    setupFader (harpSpeedFader, kParamHarpSpeed, "Golden Harp speed: how fast the HARP footswitch sweeps the chord held on the Great up the Swell. Right-click: MIDI Learn.");
    setupFader (tremSpeedFader, kParamBrassSpeed, "Brass tremolo speed. Right-click: MIDI Learn.");
    setupFader (tremDepthFader, kParamBrassDepth, "Brass tremolo intensity (Off: none). Right-click: MIDI Learn.");
    setupFader (brassVolumeFader, kParamBrassVolume, "Orchestral Symphonizer volume. Right-click: MIDI Learn.");
    lever (chorusSpeedFader, "CHORUS SPEED", "SLOW", "FAST");
    lever (wowAttackFader, "WOW ATTACK", "MIN", "MAX");
    lever (wowDecayFader, "WOW DECAY", "MIN", "MAX");
    setupFader (wowAttackFader, kParamWowAttack, "Wow Wow attack: how slowly the filter opens after the first key. Right-click: MIDI Learn.");
    setupFader (wowDecayFader, kParamWowDecay, "Wow Wow decay: how slowly it closes again. Right-click: MIDI Learn.");
    // the String Symphonizer row's levers (the Freeman's own controls)
    lever (strBassFader, "BASS", "MIN", "MAX");
    lever (strTrebleFader, "TREBLE", "MIN", "MAX");
    lever (strSustainFader, "SUSTAIN LENGTH", "SHORT", "LONG");
    lever (strVolumeFader, "STRING VOLUME", "LOW", "HIGH");
    lever (strAnimFader, "ANIMATION", "MIN", "MAX");
    lever (strReverbFader, "REVERBERATION", "MIN", "MAX");
    lever (strBalanceFader, "BALANCE", "LOWER", "UPPER");
    // the Freeman's Keyboard Balance sets the keyboard's low half against its high half; the H25-4's
    // balance lever the lower strings against the upper ones
    strSustainFader.title = [this] { return yup::String (symStrings() ? "SUSTAIN LENGTH" : "SUSTAINER"); };   // the Freeman's name
    strBalanceFader.title = [this] { return yup::String (symStrings() ? "BALANCE" : "KEYBOARD BALANCE"); };
    strBalanceFader.endLabel = [this] (bool high) { return yup::String (symStrings() ? (high ? "UPPER" : "LOWER") : (high ? "TREBLE" : "BASS")); };
    setupFader (strBassFader, kParamStringBass, "Strings bass (middle: flat). Double-click: back to flat. Right-click: MIDI Learn.");
    setupFader (strTrebleFader, kParamStringTreble, "Strings treble (middle: flat). Double-click: back to flat. Right-click: MIDI Learn.");
    setupFader (strSustainFader, kParamStringSustain, "Strings sustain: how long a string note keeps sounding after its key is released. Right-click: MIDI Learn.");
    setupFader (strVolumeFader, kParamStringVolume, "String Symphonizer volume. Right-click: MIDI Learn.");
    setupFader (strAnimFader, kParamStringAnim, "Animation: how deep the strings' pitch moves (the Freeman's animation oscillators); with Chorus off it is a vibrato. Right-click: MIDI Learn.");
    setupFader (strBalanceFader, kParamStringBalance, "Balance: with the GAK25H set, the Freeman's Keyboard Balance, the keyboard's low half (up to B3) against its high half; with the H25-4 set, the lower strings against the upper ones (middle: both full). Double-click: back to the middle. Right-click: MIDI Learn.");
    setupFader (strReverbFader, kParamStringReverb, "Reverberation: the Freeman's own spring reverb on the strings. Right-click: MIDI Learn.");
    keyboardSwitch.names[0] = "LOWER";
    keyboardSwitch.names[1] = "UPPER";
    keyboardSwitch.get = [this] { return proc.getPlain (kParamStringManual) >= 0.5f ? 1 : 0; };
    keyboardSwitch.set = [this] (int m) { proc.setPlain (kParamStringManual, (float) m); keyboardSwitch.repaint(); for (auto& o : strLamps) o.repaint(); };
    keyboardSwitch.onMenu = [this] { showParamMenu (kParamStringManual, keyboardSwitch); };
    keyboardSwitch.onHover = hoverFor (keyboardSwitch, "Strings keyboard: the String Symphonizer plays the lower (Great) or the upper (Swell) manual. Right-click: MIDI Learn.");
    surface.addAndMakeVisible (keyboardSwitch);
    // the D575 Choir's row: Upper Choir, Lower Choir, Solo Voice (each on its own), the volume, the vowel
    {
        lever (choirVolumeFader, "CHOIR VOLUME", "LOW", "HIGH");
        setupFader (choirVolumeFader, kParamChoirVolume, "Choir volume (Lowrey D575 Cotillion). Right-click: MIDI Learn.");
        lever (d575SustainFader, "ORCH. SUSTAIN", "SHORT", "LONG");
        lever (d575VibratoFader, "ORCH. VIBRATO", "OFF", "FULL");
        lever (soloTuningFader, "SOLO TUNING", "-50", "+50");
        lever (soloTremSpeedFader, "TREMOLO SPEED", "SLOW", "FAST");
        lever (soloTremDepthFader, "TREMOLO DEPTH", "OFF", "FULL");
        lever (soloVolumeFader, "SOLO VOLUME", "LOW", "HIGH");
        setupFader (d575SustainFader, kParamD575Sustain, "Orchestral sustain (D575): how long the plucked and struck presets ring. Right-click: MIDI Learn.");
        setupFader (d575VibratoFader, kParamD575Vibrato, "Orchestral vibrato (D575): the delayed vibrato of the Orchestral presets. Right-click: MIDI Learn.");
        setupFader (soloTuningFader, kParamD575SoloTuning, "Solo Tuning (D575): the Solo Symphonizer's own oscillator, up to half a semitone either way. Double-click: in tune. Right-click: MIDI Learn.");
        setupFader (soloTremSpeedFader, kParamD575SoloTremSpeed, "Solo tremolo speed (D575). Right-click: MIDI Learn.");
        setupFader (soloTremDepthFader, kParamD575SoloTremDepth, "Solo tremolo depth (D575): it starts a moment after the key. Right-click: MIDI Learn.");
        setupFader (soloVolumeFader, kParamD575SoloVolume, "Solo Symphonizer volume (D575). Right-click: MIDI Learn.");
        lever (genieTempoFader, "TEMPO", "40", "240");
        lever (genieVolumeFader, "GENIE VOLUME", "LOW", "HIGH");
        lever (genieBassVolumeFader, "BASS VOLUME", "LOW", "HIGH");
        setupFader (genieTempoFader, kParamGenieTempo, "Genie tempo, 40 to 240 beats a minute: used when Follow DAW is off, or the DAW gives none. Right-click: MIDI Learn.");
        setupFader (genieVolumeFader, kParamGenieVolume, "Genie accompaniment volume (the D575's GENIE slider). Right-click: MIDI Learn.");
        setupFader (genieBassVolumeFader, kParamGenieBassVolume, "Genie Bass volume. Right-click: MIDI Learn.");
        static const char* tips[3] = {
            "Upper Choir (Lowrey D575 Cotillion): the Swell (upper) keys sing through the choir's vowel filters, a new vowel (AE, AA, OH, UU, EE, AH) on each new key. Sustain Length sets its release. Right-click: MIDI Learn.",
            "Lower Choir (Lowrey D575 Cotillion): the Great (lower) keys sing through the same vowel filters, a new vowel on each new key. Right-click: MIDI Learn.",
            "Solo Voice (Lowrey D575 Cotillion): one voice, the highest Swell key, through the vowel filters, a new vowel on each new key. Right-click: MIDI Learn." };
        static const yup::Color colours[3] = { yup::Color (0xfff1efe6), yup::Color (0xfff2c418), yup::Color (0xff9a1c2c) };
        auto choirRepaint = [this] { for (auto& o : choirLamps) o.repaint(); choirGlow.repaint(); timerCallback(); };
        for (int i = 0; i < 3; ++i)
        {
            auto& b = choirLamps[i];
            b.lamp = true;
            b.lampColor = colours[i];
            surface.addAndMakeVisible (b);
            b.isLatched = [this, i] { return proc.getPlain (kParamChoirIds[i]) >= 0.5f; };
            b.onPress   = [this, i, choirRepaint] { proc.setPlain (kParamChoirIds[i], proc.getPlain (kParamChoirIds[i]) >= 0.5f ? 0.0f : 1.0f); choirRepaint(); };
            b.onMenu    = [this, i, &b] { showParamMenu (kParamChoirIds[i], b); };
            b.onHover   = hoverFor (b, tips[i]);
        }
        choirGlow.fn = [this] (yup::Graphics& g)
        {
            const auto off = choirGlow.getBounds().getTopLeft();
            for (auto& b : choirLamps)
                if (b.isVisible() && b.isLatched && b.isLatched())
                {
                    const auto bb = b.getBounds().translated (-off.getX(), -off.getY());
                    const auto c = bb.getCenter();
                    g.setFillColorGradient (yup::ColorGradient (skin::mix (b.lampColor, yup::Colors::white, 0.25f).withAlpha (1.0f), c.getX(), c.getY(),
                                                                b.lampColor.withAlpha (0.0f), c.getX() + bb.getWidth() * 1.2f, c.getY(),
                                                                yup::ColorGradient::Radial));
                    g.fillRect (bb.enlarged (bb.getWidth() * 0.6f, 3.0f));
                }
        };
        surface.addAndMakeVisible (choirGlow);
        // the vowel of the moment: six names on the black field, the sounding one lit
        choirVowels.fn = [this] (yup::Graphics& g)
        {
            const int v = proc.getChoirVowel();
            choirVowelShown = v;
            const bool on = proc.getPlain (kParamChoirIds[0]) >= 0.5f || proc.getPlain (kParamChoirIds[1]) >= 0.5f
                         || proc.getPlain (kParamChoirIds[2]) >= 0.5f;
            const auto b = choirVowels.getLocalBounds().to<float>();
            skin::text (g, "VOWEL", skin::sans (8.0f), b.withHeight (10.0f), yup::Justification::center, 0.3f, 0.85f);
            const float w = b.getWidth() / 6.0f, y = b.getY() + 14.0f, h = b.getHeight() - 16.0f;
            for (int i = 0; i < 6; ++i)
            {
                const R c (b.getX() + w * (float) i + 1.0f, y, w - 2.0f, h);
                const bool lit = on && i == v;
                g.setFillColor (lit ? yup::Color (0xff3a2a08) : yup::Color (0xff201f1d));
                g.fillRoundedRect (c, 2.0f);
                g.setFillColor (lit ? yup::Color (0xffffc24a) : yup::Color (0xff6f6a60));
                skin::text (g, lowrey::ChoirD575::kVowelNames[i], skin::sans (8.4f), c, yup::Justification::center, 0.1f, 1.0f);
            }
        };
        surface.addAndMakeVisible (choirVowels);
    }
    // the plate's D575 face (owner, 2026-12-22): Cancel Upper, the 19 Orchestral presets (one at a time),
    // Repeat and Orch. Chorus; the Solo Symphonizer's row: its 9 presets (one at a time), Double Bass,
    // and the levers
    {
        auto glowFor = [] (Painter& glow, Piston* lamps, int n)
        {
            glow.fn = [&glow, lamps, n] (yup::Graphics& g)
            {
                const auto off = glow.getBounds().getTopLeft();
                for (int i = 0; i < n; ++i)
                {
                    auto& b = lamps[i];
                    if (! b.isVisible() || ! b.isLatched || ! b.isLatched()) continue;
                    const auto bb = b.getBounds().translated (-off.getX(), -off.getY());
                    const auto c = bb.getCenter();
                    g.setFillColorGradient (yup::ColorGradient (skin::mix (b.lampColor, yup::Colors::white, 0.25f).withAlpha (1.0f), c.getX(), c.getY(),
                                                                b.lampColor.withAlpha (0.0f), c.getX() + bb.getWidth() * 1.2f, c.getY(),
                                                                yup::ColorGradient::Radial));
                    g.fillRect (bb.enlarged (bb.getWidth() * 0.6f, 3.0f));
                }
            };
        };
        glowFor (d575Glow, d575Lamps, 22);
        glowFor (soloGlow, soloLamps, 10);
        surface.addChildComponent (d575Glow);
        surface.addChildComponent (soloGlow);
        const yup::Color ivory (0xfff1efe6), amber (0xfff2c418), red (0xffb0202c), blue (0xff2f63b8), green (0xff22a35a);
        auto d575Repaint = [this] { for (auto& o : d575Lamps) o.repaint(); d575Glow.repaint(); timerCallback(); };
        auto soloRepaint = [this] { for (auto& o : soloLamps) o.repaint(); soloGlow.repaint(); timerCallback(); };
        for (int i = 0; i < 22; ++i)
        {
            auto& b = d575Lamps[i];
            b.lamp = true;
            b.lampColor = i == 0 ? ivory : i >= 20 ? green : i <= 6 ? ivory : i <= 11 ? amber : i <= 14 ? red : i <= 17 ? blue : amber;
            surface.addChildComponent (b);
        }
        d575Lamps[0].isLatched = [this] { return proc.getPlain (kParamBrassCancel) >= 0.5f; };
        d575Lamps[0].onPress   = [this, d575Repaint] { proc.setPlain (kParamBrassCancel, proc.getPlain (kParamBrassCancel) >= 0.5f ? 0.0f : 1.0f); d575Repaint(); };
        d575Lamps[0].onMenu    = [this] { showParamMenu (kParamBrassCancel, d575Lamps[0]); };
        d575Lamps[0].onHover   = hoverFor (d575Lamps[0], "Cancel Upper: while an Orchestral preset is lit, the Swell's own voices are silenced. Right-click: MIDI Learn.");
        for (int p = 1; p <= 19; ++p)
        {
            auto& b = d575Lamps[p];
            b.isLatched = [this, p] { return (int) std::lround (proc.getPlain (kParamD575Orch)) == p; };
            b.onPress   = [this, p, d575Repaint]
            {
                const bool lit = (int) std::lround (proc.getPlain (kParamD575Orch)) == p;
                proc.setPlain (kParamD575Orch, lit ? 0.0f : (float) p);
                d575Repaint();
            };
            b.onMenu    = [this, &b] { showParamMenu (kParamD575Orch, b); };
            b.onHover   = hoverFor (b, yup::String ("Orchestral Symphonizer (D575): ") + kD575OrchNames[p]
                                       + ". One preset at a time; press it again to put it out. Right-click: MIDI Learn.");
        }
        auto toggle = [this] (Piston& b, const char* id, std::function<void()> again, const yup::String& tip, auto& hoverForRef)
        {
            b.isLatched = [this, id] { return proc.getPlain (id) >= 0.5f; };
            b.onPress   = [this, id, again] { proc.setPlain (id, proc.getPlain (id) >= 0.5f ? 0.0f : 1.0f); again(); };
            b.onMenu    = [this, id, &b] { showParamMenu (id, b); };
            b.onHover   = hoverForRef (b, tip);
        };
        toggle (d575Lamps[20], kParamD575Repeat, d575Repaint, "Repeat (D575): the plucked and struck presets repeat with the organ's Repeat Speed; Xylophone, Mandolin and Vibes alternate. Right-click: MIDI Learn.", hoverFor);
        toggle (d575Lamps[21], kParamD575OrchChorus, d575Repaint, "Orch. Chorus (D575): the Orchestral Symphonizer also through the Ensemble's chorus speakers. Right-click: MIDI Learn.", hoverFor);
        for (int i = 0; i < 10; ++i)
        {
            auto& b = soloLamps[i];
            b.lamp = true;
            b.lampColor = i <= 2 ? ivory : i <= 3 ? blue : i == 4 ? blue : i == 5 ? amber : i == 6 ? blue : i <= 8 ? red : green;
            surface.addChildComponent (b);
        }
        static const int soloOrder[9] = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
        for (int k = 0; k < 9; ++k)
        {
            const int p = soloOrder[k];
            auto& b = soloLamps[k];
            b.isLatched = [this, p] { return (int) std::lround (proc.getPlain (kParamD575Solo)) == p; };
            b.onPress   = [this, p, soloRepaint]
            {
                const bool lit = (int) std::lround (proc.getPlain (kParamD575Solo)) == p;
                proc.setPlain (kParamD575Solo, lit ? 0.0f : (float) p);
                soloRepaint();
            };
            b.onMenu    = [this, &b] { showParamMenu (kParamD575Solo, b); };
            b.onHover   = hoverFor (b, yup::String ("Solo Symphonizer (D575): ") + kD575SoloNames[p]
                                       + ". One voice, the highest Swell key. One preset at a time; press it again to put it out. Right-click: MIDI Learn.");
        }
        toggle (soloLamps[9], kParamD575DoubleBass, soloRepaint, "Double Bass (D575): a plucked string bass on the pedals, through the Ensemble. String Volume sets its level. Right-click: MIDI Learn.", hoverFor);
    }
    setupFader (chorusSpeedFader, kParamChorusSpeed, "Multi-Channel Chorus speed (the Chorus rocker by AOC switches it on). Middle: the GAK's own. Double-click: back to it. Right-click: MIDI Learn.");
    setupFader (driveFader, kParamDrive, "Drive: the tube amplification, before the Leslie (off while the Leslie rocker is on LINE). From the amp as it is (0 dB) to hard distortion (+24 dB). Double-click: the amp as it is. Right-click: MIDI Learn.");
    // There is no CLEAN any more (owner, 2026-12-09): on Internal and External the signal goes from
    // the power amp into a speaker, so the tubes are always there; LINE is the clean signal. The
    // "clean" parameter stays registered (old projects and automation open), but does nothing.
    driveFader.onReset = [this]
    {
        if (driveFader.isDisabled()) return;
        proc.setPlain (kParamDrive, 0.0f); driveFader.repaint();
    };
    // a line output has no Drive (owner, 2026-12-09): with the Leslie rocker on LINE the fader rests
    driveFader.isDisabled = [this] { return (int) std::lround (proc.getPlain (kParamLeslieExt)) == kLeslieLine; };

    // Marimba Repeat speed: strikes per second, or with SYNC on a note value at the DAW's tempo.
    // The one lever moves whichever of the two parameters is in use.
    {
        auto synced = [this] { return proc.getPlain (kParamRepeatSync) >= 0.5f; };
        auto active = [this, synced] { return proc.param (synced() ? kParamRepeatNote : kParamRepeatSpeed); };
        repeatFader.kind = Fader::Lever;
        repeatFader.title = [this, synced]
        {
            if (! synced()) return yup::String ("REPEAT SPEED");
            const int n = yup::jlimit (0, kNumRepeatNotes - 1, (int) std::lround (proc.getPlain (kParamRepeatNote)));
            return "REPEAT  " + yup::String (kRepeatNoteNames[n]);
        };
        repeatFader.endLabel = [synced] (bool high)
        {
            if (synced()) return yup::String (high ? kRepeatNoteNames[kNumRepeatNotes - 1] : kRepeatNoteNames[0]);
            return yup::String (high ? "FAST" : "SLOW");
        };
        repeatFader.getValue = [this, synced]
        {
            if (synced()) return proc.getPlain (kParamRepeatNote) / (float) (kNumRepeatNotes - 1);
            auto* p = proc.param (kParamRepeatSpeed);
            return p != nullptr ? p->getNormalizedValue() : 0.0f;
        };
        repeatFader.setValue = [synced, active] (float v)
        {
            auto* p = active();
            if (p == nullptr) return;
            if (synced()) p->setValueNotifyingHost ((float) std::lround (v * (float) (kNumRepeatNotes - 1)));
            else p->setValueNotifyingHost (p->convertToDenormalizedValue (v));
        };
        repeatFader.steps = [synced] { return synced() ? kNumRepeatNotes - 1 : 0; };
        repeatFader.onGesture = [active] (bool begin)
        {
            if (auto* p = active()) { if (begin) p->beginChangeGesture(); else p->endChangeGesture(); }
        };
        repeatFader.onReset = [this, synced]
        {
            const char* id = synced() ? kParamRepeatNote : kParamRepeatSpeed;
            if (auto* q = proc.param (id)) proc.setPlain (id, q->getDefaultValue());
            repeatFader.repaint();
        };
        repeatFader.onMenu = [this, synced] { showParamMenu (synced() ? kParamRepeatNote : kParamRepeatSpeed, repeatFader); };
        repeatFader.onHover = hoverFor (repeatFader, "Marimba Repeat speed: how fast the two groups of notes strike (4.3 to 10.6 strikes a second, as the GAK25H's trimmer). With SYNC on, a note value at the DAW's tempo instead. Double-click: the default. Right-click: MIDI Learn.");
        surface.addAndMakeVisible (repeatFader);

        syncButton.isLatched = synced;
        syncButton.onPress = [this, synced] { proc.setPlain (kParamRepeatSync, synced() ? 0.0f : 1.0f); syncButton.repaint(); repeatFader.repaint(); };
        syncButton.onMenu = [this] { showParamMenu (kParamRepeatSync, syncButton); };
        syncButton.onHover = hoverFor (syncButton, "Tempo sync for the Marimba Repeat: on, the strikes follow the DAW's tempo and bar (the Standalone runs at 120 BPM). Right-click: MIDI Learn.");
        surface.addAndMakeVisible (syncButton);
    }

    bubble.setVisible (false);
    addChildComponent (bubble);

    layout();
    for (auto& t : tabs) t->jumpToState();
    skin::Textures::get().acquire (baseW, texH);
    if (std::getenv ("SSO25_TEST_SCALE") != nullptr) testScaleTicks = 60;
    testScreenPos = std::getenv ("SSO25_TEST_SCREENPOS") != nullptr;
    timerCallback();
    startTimerHz (60);
}

LowreyAudioProcessorEditor::~LowreyAudioProcessorEditor()
{
    lowrey::diagLog ("plugin window: closing");
    yup::Desktop::getInstance()->removeInputFilter (&menuGuard);
    releaseKeyboardNotes();
    stopTimer();
    skin::Textures::get().release();   // the last window to close stops the texture thread
}

yup::Size<int> LowreyAudioProcessorEditor::getPreferredSize() const
{
    return { yup::jmax (1, baseW), yup::jmax (1, baseH) };
}

yup::Size<int> LowreyAudioProcessorEditor::getInitialSize() const
{
    const float s = proc.getUiScale() > 0.0f ? proc.getUiScale() : defaultScale();
    return { yup::roundToInt ((float) baseW * s), yup::roundToInt ((float) baseH * s) };
}

float LowreyAudioProcessorEditor::defaultScale() const
{
    if (auto screen = yup::Desktop::getInstance()->getPrimaryScreen())
    {
        const auto a = screen->workArea;
        float s = yup::jmin ((float) a.getWidth() * 0.8f / (float) baseW, (float) a.getHeight() * 0.8f / (float) baseH);
        s = std::floor (s * 4.0f) / 4.0f;
        return yup::jlimit (0.75f, 2.0f, s);
    }
    return 1.0f;
}

void LowreyAudioProcessorEditor::setScale (float s)
{
    s = yup::jlimit (kMinScale, kMaxScale, s);
    setSize (yup::Size<float> ((float) baseW * s, (float) baseH * s));
}

void LowreyAudioProcessorEditor::resized()
{
    if (baseW <= 0) return;
    if (heldScale > 0.0f && getSize() != heldSize) heldScale = 0.0f;   // the page was resized: fit it again
    // the console scales as a whole; if a host forces another aspect ratio it is centred
    surface.setBounds (0.0f, 0.0f, (float) baseW, (float) baseH);
    tabShadows.setBounds (0.0f, 0.0f, (float) baseW, (float) baseH);
    applyView();
    proc.setUiScale (fitScale());
    // the help bubble waits until the size stops changing, or it flashed on and off while dragging
    bubble.setVisible (false);
    hoverSince = nowMs();
}

float LowreyAudioProcessorEditor::fitScale() const
{
    const float fit = baseW > 0 ? yup::jmin (getWidth() / (float) baseW, getHeight() / (float) baseH) : 1.0f;
    // a held scale (browser, a section switched): the same size as before, smaller only if it no longer fits
    return heldScale > 0.0f && getSize() == heldSize ? yup::jmin (heldScale, fit) : fit;
}

// Places the console: whole and centred at zoom 1; zoomed in, it covers the window and stays
// where it was moved to, never showing beyond its edges.
void LowreyAudioProcessorEditor::applyView()
{
    if (baseW <= 0) return;
    viewZoom = yup::jlimit (1.0f, kMaxTouchZoom, viewZoom);
    viewScale = fitScale() * viewZoom;
    auto place = [] (float origin, float window, float content)
    {
        return content <= window ? (window - content) * 0.5f : yup::jlimit (window - content, 0.0f, origin);
    };
    const bool held = heldScale > 0.0f && getSize() == heldSize;
    const float top = yup::jlimit (0.0f, yup::jmax (0.0f, getHeight() - (float) baseH * viewScale), heldTop);
    viewOrigin = { place (viewOrigin.getX(), getWidth(), (float) baseW * viewScale),
                   held && viewZoom <= 1.0f && (float) baseH * viewScale <= getHeight() ? top   // its top stays: nothing above moves
                                                                                        : place (viewOrigin.getY(), getHeight(), (float) baseH * viewScale) };
    surface.setTransform (yup::AffineTransform::scaling (viewScale).translated (viewOrigin.getX(), viewOrigin.getY()));
}

void LowreyAudioProcessorEditor::zoomAround (yup::Point<float> at, float factor)
{
    if (baseW <= 0 || ! std::isfinite (factor) || factor <= 0.0f) return;
    const auto consolePoint = (at - viewOrigin) / viewScale;   // stays under the fingers
    viewZoom = yup::jlimit (1.0f, kMaxTouchZoom, viewZoom * factor);
    viewOrigin = at - consolePoint * (fitScale() * viewZoom);
    applyView();
    bubble.setVisible (false);
}

void LowreyAudioProcessorEditor::moveView (yup::Point<float> delta)
{
    if (viewZoom <= 1.0f) return;
    viewOrigin += delta;
    applyView();
    bubble.setVisible (false);
}

void LowreyAudioProcessorEditor::gesturePinch (const yup::GestureEvent& e)
{
    if (e.isTrackpad()) return;   // a trackpad pinch (Mac) leaves the window as it was
    if (e.getPhase() == yup::GestureEvent::Phase::began) ++TabButton::touchGestures;
    if (e.getPhase() == yup::GestureEvent::Phase::began || e.getPhase() == yup::GestureEvent::Phase::changed)
        zoomAround (e.getPosition(), e.getScaleDelta());
}

void LowreyAudioProcessorEditor::gesturePan (const yup::GestureEvent& e)
{
    if (e.getPhase() == yup::GestureEvent::Phase::began) ++TabButton::touchGestures;
    if (e.getPhase() == yup::GestureEvent::Phase::began || e.getPhase() == yup::GestureEvent::Phase::changed)
        moveView (e.getTranslationDelta());
}

// A double tap on the wood or metal zooms in there, or back out to the whole console. (YUP's double
// click wants the second release within 200 ms of the first, too quick for a finger.)
void LowreyAudioProcessorEditor::gestureTap (const yup::GestureEvent& e)
{
    if (e.getTapCount() != 2 || e.getTouchCount() != 1 || findComponentAt (e.getPosition()) != &background) return;
    zoomAround (e.getPosition(), viewZoom > 1.05f ? 1.0f / viewZoom : 2.5f);
}

// A finger held still: the menu a right-click opens there (a tab's MIDI Learn, the wood's main menu)
void LowreyAudioProcessorEditor::gestureLongPress (const yup::GestureEvent& e)
{
    if (e.getPhase() != yup::GestureEvent::Phase::began || isMenuShowing()) return;
    for (auto* c = findComponentAt (e.getPosition()); c != nullptr && c != this; c = c->getParentComponent())
    {
        if (auto* t = dynamic_cast<TabButton*> (c))
        {
            ++TabButton::touchGestures;   // the finger's release must not flip the tab too
            if (t->onMenu) t->onMenu();
            return;
        }
        if (c == &background)
        {
            showGlobalMenu (e.getPosition());
            return;
        }
        if (dynamic_cast<Fader*> (c) != nullptr || dynamic_cast<Piston*> (c) != nullptr || c == &display)
            return;   // a finger resting on a fader is still moving it
    }
}

void LowreyAudioProcessorEditor::paint (yup::Graphics& g)
{
    g.setFillColor (yup::Color (0xff120d08)); // only seen if a host forces another aspect ratio
    g.fillAll();
}

yup::AudioParameter::Ptr LowreyAudioProcessorEditor::getParameterAt (yup::Point<float> position) const
{
    const auto p = (position - viewOrigin) / viewScale;
    auto ptr = [this] (const yup::String& id) -> yup::AudioParameter::Ptr
    {
        const int i = proc.paramIndex (id);
        return i >= 0 ? proc.getParameters()[(size_t) i] : nullptr;
    };
    for (auto& t : tabs) if (t->getBounds().contains (p)) return ptr (t->activeId());
    if (expressionFader.getBounds().contains (p)) return ptr (kParamExpression);
    if (masterFader.getBounds().contains (p)) return ptr (kParamMaster);
    if (driveFader.getBounds().contains (p)) return ptr (kParamDrive);
    if (repeatFader.getBounds().contains (p)) return ptr (proc.getPlain (kParamRepeatSync) >= 0.5f ? kParamRepeatNote : kParamRepeatSpeed);
    if (syncButton.getBounds().contains (p)) return ptr (kParamRepeatSync);
    if (glideButton.getBounds().contains (p)) return ptr (kParamGlide);
    if (harpButton.getBounds().contains (p)) return ptr (kParamHarp);
    if (symphButton.getBounds().contains (p)) return ptr (kParamSymphOn);
    if (genieButton.getBounds().contains (p)) return ptr (kParamGenieOn);
    if (genieShown())
    {
        static const char* gIds[7] = { kParamGenieStart, kParamGenieSync, kParamGenieMcs, kParamGeniePiano, kParamGenieGuitar, kParamGenieBanjo, kParamGenieBass };
        for (auto& b : rhythmLamps) if (b.getBounds().contains (p)) return ptr (kParamGenieRhythm);
        for (int i = 0; i < 7; ++i) if (genieLamps[i].getBounds().contains (p)) return ptr (gIds[i]);
        if (genieTempoFader.getBounds().contains (p)) return ptr (kParamGenieTempo);
        if (genieVolumeFader.getBounds().contains (p)) return ptr (kParamGenieVolume);
        if (genieBassVolumeFader.getBounds().contains (p)) return ptr (kParamGenieBassVolume);
    }
    if (modelSwitch.getBounds().contains (p)) return ptr (kParamSymphModel);
    for (int i = 0; i < kNumSynthFaders; ++i) if (synthFaders[i].isVisible() && synthFaders[i].getBounds().contains (p)) return ptr (kSynthFaders[i].id);
    if (synthWaveSw.isVisible() && synthWaveSw.getBounds().contains (p)) return ptr (kParamSynthWave);
    if (synthFilterSw.isVisible() && synthFilterSw.getBounds().contains (p)) return ptr (kParamSynthFilter);
    if (synthModeSw.isVisible() && synthModeSw.getBounds().contains (p)) return ptr (kParamSynthMode);
    if (synthManualSw.isVisible() && synthManualSw.getBounds().contains (p)) return ptr (kParamSynthManual);
    if (stringsSwitch.getBounds().contains (p)) return ptr (kParamStringsModel);
    if (symStrings())
    {
        static const char* h25Ids[6] = { kParamStringCancel, kParamH25StringIds[0], kParamH25StringIds[1], kParamH25StringIds[2],
                                         kParamH25StringIds[3], kParamH25StringIds[4] };
        for (int i = 0; i < 6; ++i) if (strLamps[i].getBounds().contains (p)) return ptr (h25Ids[i]);
    }
    for (int i = 0; i < 3; ++i) if (choirLamps[i].isVisible() && choirLamps[i].getBounds().contains (p)) return ptr (kParamChoirIds[i]);
    if (choirVolumeFader.isVisible() && choirVolumeFader.getBounds().contains (p)) return ptr (kParamChoirVolume);
    if (d575Model())
    {
        for (int i = 0; i < 22; ++i)
            if (d575Lamps[i].getBounds().contains (p))
                return ptr (i == 0 ? kParamBrassCancel : i <= 19 ? kParamD575Orch : i == 20 ? kParamD575Repeat : kParamD575OrchChorus);
        if (soloLamps[9].getBounds().contains (p)) return ptr (kParamD575DoubleBass);
        const std::pair<const Fader*, const char*> fs[6] { { &d575SustainFader, kParamD575Sustain }, { &d575VibratoFader, kParamD575Vibrato },
                                                     { &soloTuningFader, kParamD575SoloTuning }, { &soloTremSpeedFader, kParamD575SoloTremSpeed },
                                                     { &soloTremDepthFader, kParamD575SoloTremDepth }, { &soloVolumeFader, kParamD575SoloVolume } };
        for (auto& f : fs) if (f.first->isVisible() && f.first->getBounds().contains (p)) return ptr (f.second);
    }
    if (h25Model())
    {
        for (int i = 0; i < 20; ++i)
            if (! d575Model() && orchLamps[i].getBounds().contains (p))
            if (orchLamps[i].getBounds().contains (p))
                return ptr (i == 0 ? kParamBrassCancel : i <= 16 ? kParamOrchPreset : i <= 18 ? kParamOrchOctave : kParamOrchToLower);
        if (brassVolumeFader.getBounds().contains (p)) return ptr (kParamBrassVolume);
    }
    if (harpSpeedFader.getBounds().contains (p)) return ptr (kParamHarpSpeed);
    if (brassVolumeFader.getBounds().contains (p)) return ptr (kParamBrassVolume);
    if (chorusSpeedFader.getBounds().contains (p)) return ptr (kParamChorusSpeed);
    {
        static const char* ids[5] = { kParamStringCancel, kParamStringLow, kParamStringHigh, kParamStringChorus, kParamStringTouchVib };
        if (! symStrings()) for (int i = 0; i < 5; ++i) if (strLamps[i].getBounds().contains (p)) return ptr (ids[i]);
    }
    if (strBassFader.isVisible() && strBassFader.getBounds().contains (p)) return ptr (kParamStringBass);
    if (strTrebleFader.isVisible() && strTrebleFader.getBounds().contains (p)) return ptr (kParamStringTreble);
    if (strSustainFader.getBounds().contains (p)) return ptr (kParamStringSustain);
    if (strVolumeFader.getBounds().contains (p)) return ptr (kParamStringVolume);
    if (strAnimFader.isVisible() && strAnimFader.getBounds().contains (p)) return ptr (kParamStringAnim);
    if (strBalanceFader.getBounds().contains (p)) return ptr (kParamStringBalance);
    if (strReverbFader.isVisible() && strReverbFader.getBounds().contains (p)) return ptr (kParamStringReverb);
    if (keyboardSwitch.isVisible() && keyboardSwitch.getBounds().contains (p)) return ptr (kParamStringManual);
    return nullptr;
}

// ------------------------------------------------------------------------------- menus

void LowreyAudioProcessorEditor::showSizeMenu()
{
    auto m = newMenu (&sizeButton);
    const float cur = getScale();
    // sizes bigger than the screen would leave part of the console outside it
    float fits = kMaxScale;
    if (auto screen = yup::Desktop::getInstance()->getPrimaryScreen())
        fits = yup::jmin ((float) screen->workArea.getWidth() / (float) baseW, (float) screen->workArea.getHeight() / (float) baseH);
    for (float s : { 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f })
        m.item (yup::String (yup::roundToInt (s * 100.0f)) + "%", s <= fits + 0.01f || s <= 1.0f, std::abs (cur - s) < 0.02f, [this, s] { setScale (s); });
    m.separator();
    m.item ("Fit to screen", true, false, [this] { setScale (defaultScale()); });
    showMenu (m);
}

// Right-click on a tab, a rocker or a control: MIDI Learn for that parameter, its learned
// controls, and the DAW's own menu for the parameter where the host offers one.
void LowreyAudioProcessorEditor::showParamMenu (const yup::String& paramID, yup::Component& from)
{
    auto* prm = proc.param (paramID);
    const int idx = proc.paramIndex (paramID);
    if (prm == nullptr || idx < 0) return;

    auto m = newMenu (&from);
    m.header (prm->getName());

    const bool learning = proc.getMidiLearnParam() == idx;
    m.item (learning ? "Cancel MIDI Learn" : "MIDI Learn: move a control or press a key", true, learning,
            [this, idx, learning] { if (learning) proc.cancelMidiLearn(); else proc.startMidiLearn (idx); timerCallback(); });

    const bool stepped = prm->isStepped();
    for (int key : proc.getMidiKeys (idx))
    {
        auto sub = m.sub();
        const bool toggle = proc.isMidiToggle (key);
        sub.item (stepped ? "Switch: on from 64 up, or while the key is held" : "Follow the control", true, ! toggle,
                  [this, key] { proc.setMidiToggle (key, false); });
        sub.item (stepped ? "Toggle: every press flips it" : "Toggle: every press jumps between min and max", true, toggle,
                  [this, key] { proc.setMidiToggle (key, true); });
        sub.separator();
        sub.item ("Forget this control", true, false, [this, key] { proc.forgetMidiKey (key); });
        m.addSub ("Learned: " + LowreyAudioProcessor::midiKeyName (key), sub);
    }

    if (prm->getNumSteps() > 1 || ! stepped)
        m.item ("Reset to default", true, false, [this, paramID] { if (auto* p = proc.param (paramID)) proc.setPlain (paramID, p->getDefaultValue()); });

    if (auto* host = getHostContext())
    {
        m.separator();
        const auto ptr = proc.getParameters()[(size_t) idx];
        const auto at = from.getScreenPosition() - getScreenPosition();
        yup::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
        m.item ("DAW menu for this parameter...", true, false, [safe, host, ptr, at]
        {
            if (safe != nullptr) host->showParameterContextMenu (ptr, at);
        });
    }
    showMenu (m);
}

// Right-click on the panel or the wood: everything MIDI that is not tied to one tab.
void LowreyAudioProcessorEditor::showGlobalMenu (yup::Point<float> at)
{
    auto m = newMenu (nullptr, at);
    m.header ("MIDI");

    const int layoutChoice = yup::roundToInt (proc.getPlain (kParamMidiLayout));
    auto layoutMenu = m.sub();
    layoutMenu.note ("Saved in presets (one without it leaves it as it is)");
    layoutMenu.item ("Ch 1 Swell / Ch 2 Great / Ch 3 Pedal", true, layoutChoice == 0, [this] { proc.setPlain (kParamMidiLayout, 0.0f); });
    layoutMenu.item ("One channel, split at " + LowreyAudioProcessor::midiNoteName (proc.splitNote()) + " (pedal below C2)", true, layoutChoice == 1, [this] { proc.setPlain (kParamMidiLayout, 1.0f); });
    m.addSub ("Keyboard layout", layoutMenu);

    if (proc.getMidiLearnParam() >= 0)
        m.item ("Cancel MIDI Learn", true, true, [this] { proc.cancelMidiLearn(); timerCallback(); });

    const auto keys = proc.getMidiKeys();
    auto maps = m.sub();
    maps.note ("Click one to forget it");
    for (int key : keys)
        if (auto* prm = proc.paramAt (proc.getMidiMapParam (key)))
            maps.item (LowreyAudioProcessor::midiKeyName (key) + "  >  " + prm->getName() + (proc.isMidiToggle (key) ? "  (toggle)" : ""),
                       true, false, [this, key] { proc.forgetMidiKey (key); });
    m.addSub ("Learned controls (" + yup::String ((int) keys.size()) + ")", maps, ! keys.empty());
    m.item ("Forget all learned controls", ! keys.empty(), false, [this] { proc.clearMidiMap(); showLcdMessage ("MIDI - all learned controls forgotten", 3000); });

    m.separator();
    m.note ("Right-click a tab or a control to learn a MIDI CC or note for it");

    // Oversampling of the tube stages (owner, 2026-12-08: a choice, only in this menu). The CPU
    // figures are the tube stages alone, measured on one core at 48 kHz (2026-12-08); the whole
    // plugin takes about 6.5% more. Higher host rates use proportionally less.
    m.separator();
    m.header ("Sound");
    const int os = proc.getAmpOversampling();
    auto osMenu = m.sub();
    osMenu.note ("Less aliasing in Drive, more CPU");
    osMenu.note ("Your setting: every project on this computer, not in presets");
    struct Choice { int f; const char* label; };
    for (auto c : { Choice { 1, "Off (default, ~0.2% CPU, rough highs)" }, Choice { 2, "2x (~0.7% CPU)" }, Choice { 4, "4x (~1.3% CPU)" },
                    Choice { 8, "8x (~2.2% CPU)" }, Choice { 16, "16x (~4.5% CPU)" } })
        osMenu.item (c.label, true, os == c.f, [this, f = c.f] { proc.setAmpOversampling (f); });
    // a line output has no amplifier (owner, 2026-12-09), so with the Leslie rocker on LINE the tubes,
    // their oversampling and the Leslie's speaker do nothing: their entries are greyed
    const bool onLine = (int) std::lround (proc.getPlain (kParamLeslieExt)) == kLeslieLine;
    const yup::String offLine = onLine ? "  (off on LINE)" : "";
    m.addSub ("Amp oversampling: " + (os == 1 ? yup::String ("Off") : yup::String (os) + "x") + offLine, osMenu, ! onLine);

    // the tubes (owner, 2026-12-08): Drive keeps its travel, the tube decides how it sounds; the
    // level is matched, and the pre-amp tubes all saturate at the 12AX7's point, so only the
    // character changes
    using lowrey::tube::TubeAmp;
    struct TubeNote { const char* name; const char* note; };
    static constexpr TubeNote preNotes[] = {
        { "12AX7", "the organ's, default" }, { "12AT7", "harder attack" }, { "6SN7", "round, little 2nd" },
        { "300B", "warm, the most 2nd harmonic" } };
    static constexpr TubeNote powNotes[] = {
        { "7591", "the organ's, default" }, { "6L6GC", "about 1 dB more headroom" },
        { "KT88", "big: about 3.5 dB more headroom" } };
    const int pre = proc.getPreampTube(), pow = proc.getPowerTube();
    auto preMenu = m.sub();
    preMenu.note ("Saved in presets");
    for (int i = 0; i < TubeAmp::numPreampTubes(); ++i)
    {
        yup::String label (TubeAmp::preampTubeName (i));
        for (auto& n : preNotes) if (label == n.name) label = label + "  (" + n.note + ")";
        preMenu.item (label, true, pre == i, [this, i] { proc.setPreampTube (i); });
    }
    m.addSub (yup::String ("Pre-amp tube: ") + TubeAmp::preampTubeName (pre) + offLine, preMenu, ! onLine);
    auto powMenu = m.sub();
    powMenu.note ("Saved in presets");
    for (int i = 0; i < TubeAmp::numPowerTubes(); ++i)
    {
        yup::String label (TubeAmp::powerTubeName (i));
        for (auto& n : powNotes) if (label == n.name) label = label + "  (" + n.note + ")";
        powMenu.item (label, true, pow == i, [this, i] { proc.setPowerTube (i); });
    }
    m.addSub (yup::String ("Power tubes: ") + TubeAmp::powerTubeName (pow) + offLine, powMenu, ! onLine);

    // the keying of the upper manual (owner, 2026-12-22): the Festival's neons or the GAK25H's diodes
    {
        const int kc = proc.getKeying();
        auto keyMenu = m.sub();
        keyMenu.note ("Upper manual. Saved in presets");
        keyMenu.item ("Lincolnwood  (neon keying: crisp, the organ's own)", true, kc == 0, [this] { proc.setKeying (0); });
        keyMenu.item ("GAK25H  (diode keying: soft release, every note fades on its own)", true, kc == 1, [this] { proc.setKeying (1); });
        m.addSub (yup::String ("Envelope: ") + LowreyAudioProcessor::keyingName (kc), keyMenu);
    }

    // the speaker response of Leslie Internal (owner, 2026-12-11): the Festival curves from before
    // PR #76, named "Jensen legacy", or Lucy (PR #76/#78); since 2026-12-12 Jensen ideal is the default
    using lowrey::leslie::Speakers;
    const int spk = proc.getLeslieSpeaker();
    auto spkMenu = m.sub();
    spkMenu.note ("Leslie Internal only. Saved in presets");
    spkMenu.item ("Jensen legacy  (the speaker before 0.8.4)", true, spk == Speakers::Festival, [this] { proc.setLeslieSpeaker (Speakers::Festival); });
    // more 8" drivers (owner, 2026-12-12): only the cone changes, the drum stays
    spkMenu.note ("Other 8\" speakers (only the cone changes; \"ideal\" = a type, not a product):");
    for (int v = Speakers::JensenIdeal; v < Speakers::kNumVoicings; ++v)
    {
        const auto* d = Speakers::driver (v);
        const bool isDefault = v == LowreyAudioProcessor::kDefaultSpeaker;
        spkMenu.item (yup::String (d->name) + "  (" + d->note + (isDefault ? "; default)" : ")"), true, spk == v, [this, v] { proc.setLeslieSpeaker (v); });
    }
    spkMenu.item ("Lucy  (bright, thin: the Lucy in the Sky record)", true, spk == Speakers::Lucy, [this] { proc.setLeslieSpeaker (Speakers::Lucy); });
    // the speaker is the built-in Leslie's: External sends the amplifier's output on, with no speaker
    const bool internal = (int) std::lround (proc.getPlain (kParamLeslieExt)) == kLeslieInternal;
    m.addSub (yup::String ("Leslie speaker: ") + LowreyAudioProcessor::speakerName (spk) + (onLine ? offLine : internal ? yup::String() : yup::String ("  (Internal only)")), spkMenu, ! onLine);
    showMenu (m);
}

void LowreyAudioProcessorEditor::Background::mouseDown (const yup::MouseEvent& e)
{
    lastTouch = owner.getLocalPoint (this, e.getPosition());
    if (isMenuClick (e)) owner.showGlobalMenu (owner.toEditor (e.getPosition()));
}

void LowreyAudioProcessorEditor::Background::mouseDrag (const yup::MouseEvent& e)
{
    if (! e.isTouch()) return;
    // the console moves under the finger, so the finger's place is taken in the editor's coordinates
    const auto at = owner.getLocalPoint (this, e.getPosition());
    owner.moveView (at - lastTouch);
    lastTouch = at;
}


void LowreyAudioProcessorEditor::Display::mouseDown (const yup::MouseEvent& e)
{
    if (isMenuClick (e)) owner.showGlobalMenu (owner.toEditor (e.getPosition() + getPosition()));
    else if (owner.splitPage) owner.splitPageClick (e.getPosition());
    else owner.showPresetMenu (false);
}

bool LowreyAudioProcessorEditor::Display::mouseWheel (const yup::MouseEvent& e, const yup::MouseWheelData& wheel)
{
    // before the editor has the keyboard focus the wheel comes here, not to the editor
    return owner.mouseWheel (e.withPosition (owner.getLocalPoint (this, e.getPosition())), wheel);
}

// KEYBOARD SPLIT page: the rows as paintDisplay draws them (0 the title bar, 1 SPL, 2 AT). The title
// bar goes back; SPL switches the split; AT: the left half one semitone down, the right half up.
void LowreyAudioProcessorEditor::splitPageClick (yup::Point<float> at)
{
    const int row = lcdPageRow (at);
    if (row <= 0) { splitPage = false; splitButton.repaint(); }
    else if (row == 1) splitPageStep (1, 1);
    else if (row == 2) splitPageStep (2, at.getX() < (lcdArea.getWidth() + 5.0f) * 0.5f ? -1 : 1);
    timerCallback();
}

int LowreyAudioProcessorEditor::lcdPageRow (yup::Point<float> at) const
{
    const auto text = R (0.5f, 0.5f, lcdArea.getWidth() + 5.0f, lcdArea.getHeight() + 5.0f).reduced (9.0f, 7.5f).reduced (6.0f, 3.0f);
    return (int) std::floor ((at.getY() - text.getY()) / (text.getHeight() / 5.0f));
}

void LowreyAudioProcessorEditor::splitPageStep (int row, int delta)
{
    if (row == 1) proc.setPlain (kParamMidiLayout, proc.getPlain (kParamMidiLayout) >= 0.5f ? 0.0f : 1.0f);
    if (row == 2)
    {
        const int i = yup::roundToInt (proc.getPlain (kParamSplitNote)) + delta;
        proc.setPlain (kParamSplitNote, (float) yup::jlimit (0, kSplitLastMidi - kSplitFirstMidi, i));
    }
}

void LowreyAudioProcessorEditor::showLcdMessage (const yup::String& text, int forMs)
{
    lcdMessage = text;
    lcdMessageUntil = forMs > 0 ? nowMs() + (yup::uint32) forMs : 0;
}

bool LowreyAudioProcessorEditor::keyDown (const yup::KeyPress& key, const yup::Point<float>&)
{
    const auto c = key.getTextCharacter();
    if (key.getModifiers().isCommandDown())
    {
        if (c == '+' || c == '=') { setScale (getScale() + 0.25f); return true; }
        if (c == '-')             { setScale (getScale() - 0.25f); return true; }
        return false;
    }
    if (key.getKey() == yup::KeyPress::leftKey)  { stepPreset (-1); return true; }
    if (key.getKey() == yup::KeyPress::rightKey) { stepPreset (1);  return true; }

    // In the standalone app, the computer keyboard plays the Swell from C4 (A W S E D F T G Y H U J K)
    if (yup::AudioProcessor::getWrapperType() == yup::AudioPluginWrapperType::standalone)
    {
        static const char* row = "awsedftgyhujk";
        const char lower = (char) std::tolower ((int) c);
        if (const char* at = lower != 0 ? std::strchr (row, lower) : nullptr)
        {
            const int k = key.getKey();
            if (heldNotes.count (k) == 0)
            {
                const int note = 24 + (int) (at - row); // engine key index: C4 is 24 keys above C2
                heldNotes[k] = note;
                proc.queueUiNote (Engine::kUpper, note, true);
            }
            return true;
        }
    }
    return false;
}

bool LowreyAudioProcessorEditor::keyUp (const yup::KeyPress& key, const yup::Point<float>&)
{
    const auto it = heldNotes.find (key.getKey());
    if (it == heldNotes.end()) return false;
    proc.queueUiNote (Engine::kUpper, it->second, false);
    heldNotes.erase (it);
    return true;
}

// Notes still held on the computer keyboard (standalone) are released when the window loses the
// keyboard or closes: their key-up would never arrive and they would sound until the app quits.
void LowreyAudioProcessorEditor::releaseKeyboardNotes()
{
    for (auto& [code, note] : heldNotes) proc.queueUiNote (Engine::kUpper, note, false);
    heldNotes.clear();
}

void LowreyAudioProcessorEditor::stepPreset (int delta)
{
    proc.refreshPresetList(); // files may have been added or removed outside the plugin
    yup::String error;
    const bool ok = proc.stepPreset (delta, error);
    showLcdMessage (error.isEmpty() ? yup::String() : "SKIPPED " + error, 4000);
    if (! ok && error.isNotEmpty()) showLcdMessage ("NOT DONE: " + error, 5000);
    timerCallback();
}

// ------------------------------------------------------------------------------- presets

void LowreyAudioProcessorEditor::presetDone (bool ok, const yup::String& what, const yup::String& error)
{
    showLcdMessage (ok ? what : "NOT DONE: " + error, ok ? 2500 : 5000);
    timerCallback();
}

void LowreyAudioProcessorEditor::showPresetMenu (bool fromButton)
{
    proc.refreshPresetList(); // files may have been added or removed outside the plugin
    const auto& list = proc.getPresetList();
    const int cur = proc.getPresetIndex();
    auto load = [this] (int i)
    {
        return [this, i]
        {
            const auto& l = proc.getPresetList();
            if (! yup::isPositiveAndBelow (i, (int) l.size())) return;
            yup::String error;
            const bool ok = l[(size_t) i].factory >= 0 ? proc.loadPreset (i) : proc.loadPresetFile (l[(size_t) i].file, error);
            presetDone (ok, {}, error);
        };
    };

    auto m = fromButton ? newMenu (&browseButton) : newMenu (&display);
    m.item ("Init", true, false, [this] { proc.initPreset(); presetDone (true, {}, {}); });
    m.header ("FACTORY");
    // factory presets from a book go in a submenu per book; the one holding the current preset is ticked
    struct Book { yup::String name; Menu menu; bool current = false; };
    std::vector<Book> books;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& e = list[(size_t) i];
        if (e.factory < 0) continue;
        if (e.folder.isEmpty()) { m.item (e.name, true, i == cur, load (i)); continue; }
        // one submenu per folder, also when a later preset of a folder comes after other folders
        // (Moon In June, last of all, is in Rock Classics): it made a second "Rock Classics" before
        auto b = std::find_if (books.begin(), books.end(), [&e] (const Book& x) { return x.name == e.folder; });
        if (b == books.end()) { books.push_back ({ e.folder, m.sub(), false }); b = books.end() - 1; }
        b->menu.item (e.name, true, i == cur, load (i));
        b->current = b->current || i == cur;
    }
    for (auto& b : books) m.addSub (b.current ? yup::String::fromUTF8 ("\xe2\x9c\x93 ") + b.name : b.name, b.menu);

    // user folders in the list's order (by name, case ignored), the order the arrows take too
    std::vector<std::pair<yup::String, Menu>> folders;
    bool anyUser = false;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& e = list[(size_t) i];
        if (e.factory >= 0) continue;
        if (! anyUser) { m.header ("USER"); anyUser = true; }
        if (e.folder.isEmpty()) m.item (e.name, true, i == cur, load (i));
        else
        {
            if (folders.empty() || folders.back().first != e.folder) folders.emplace_back (e.folder, m.sub());
            folders.back().second.item (e.name, true, i == cur, load (i));
        }
    }
    for (auto& [name, sub] : folders) m.addSub (name, sub);
    if (! anyUser) { m.header ("USER"); m.note ("(none yet: SAVE makes one)"); }

    m.separator();
    const bool isUser = proc.getPresetFile().existsAsFile();
    m.item ("Save As...", true, false, [this] { savePresetAs(); });
    m.item ("Load from File...", true, false, [this] { loadPresetFromFile(); });
    m.item (isUser ? "Delete \"" + proc.getPresetName() + "\"..." : yup::String ("Delete"), isUser, false, [this] { deleteCurrentPreset(); });
    m.separator();
    m.item ("Open Presets Folder", true, false, [this]
    {
        // the folder is made only here, when asked for, or when a preset is saved into it
        const auto folder = proc.getUserPresetFolder();
        if (! folder.isDirectory() && ! folder.createDirectory()) { presetDone (false, {}, "cannot make " + folder.getFullPathName()); return; }
        folder.startAsProcess();
    });
    showMenu (m);
}

// Saving never picks a place by itself (a Cubase user on macOS found a preset written into Cubase's
// Auto Saves folder): SAVE always opens the system's save window, in front of the plugin, starting
// in the user preset folder (or where the current user preset is) with the preset's name typed in.
// Only the place the user confirms there is written, and the full path is shown afterwards.
void LowreyAudioProcessorEditor::saveCurrentPreset()
{
    savePresetAs();
}

#if YUP_EMSCRIPTEN
// In the browser a saved file stays inside the page: it is handed to the browser as a download.
static void downloadInBrowser (const yup::File& file)
{
    yup::MemoryBlock data;
    if (! file.loadFileAsData (data))
        return;
    EM_ASM ({
        var link = document.createElement ('a');
        link.href = URL.createObjectURL (new Blob ([HEAPU8.slice ($0, $0 + $1)], { type: 'application/octet-stream' }));
        link.download = UTF8ToString ($2);
        document.body.appendChild (link);
        link.click();
        setTimeout (function() { URL.revokeObjectURL (link.href); link.remove(); }, 1000);
    }, data.getData(), (int) data.getSize(), file.getFileName().toRawUTF8());
}
#endif

void LowreyAudioProcessorEditor::savePresetAs()
{
    const auto folder = proc.getUserPresetFolder();
    const auto current = proc.getPresetFile();
    // the user preset folder is made so that the window can open in it (presets saved elsewhere
    // are not in the preset menu); if the user cancels and it is still empty, it goes away again
    auto madeTop = folder; // the outermost folder that this call makes, to take away again on cancel
    while (madeTop.getParentDirectory() != madeTop && ! madeTop.getParentDirectory().exists()) madeTop = madeTop.getParentDirectory();
    const bool madeFolder = ! current.existsAsFile() && ! folder.isDirectory() && folder.createDirectory();
    const auto name = yup::File::createLegalFileName (proc.getPresetName()).trim();
    const auto start = current.existsAsFile() ? current
                     : folder.isDirectory()   ? folder.getChildFile ((name.isEmpty() ? yup::String ("Preset") : name) + ".fxp")
                                              : yup::File::getSpecialLocation (yup::File::userDocumentsDirectory);
    chooser = yup::FileChooser::create ("Save preset", start, "*.fxp");
    yup::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
    chooser->browseForFileToSave ([safe, folder, madeTop, madeFolder] (bool success, const yup::Array<yup::File>& results)
    {
        if (! success || results.isEmpty() || results.getFirst() == yup::File())
        {
            if (madeFolder)
                for (auto f = folder; f.isDirectory() && f.getNumberOfChildFiles (yup::File::findFilesAndDirectories) == 0; f = f.getParentDirectory())
                {
                    f.deleteFile();
                    if (f == madeTop) break;
                }
            return;
        }
        if (safe == nullptr) return;
        const auto f = LowreyAudioProcessor::presetFileFor (results.getFirst());
        yup::String error;
        const bool ok = safe->proc.savePresetFile (f, error);
        safe->presetDone (ok, "SAVED " + f.getFileNameWithoutExtension(), error);
#if YUP_EMSCRIPTEN
        if (ok)
        {
            downloadInBrowser (f);
            safe->showNotice ("Downloaded " + f.getFileName() + "\n(LOAD opens it again)", 8000);
            return;
        }
#endif
        if (ok) safe->showNotice ("Saved to:\n" + f.getFullPathName()
                                  + (f.isAChildOf (safe->proc.getUserPresetFolder()) ? yup::String()
                                     : yup::String ("\n(outside the presets folder, so it is not in the preset list: LOAD opens it)")), 8000);
    }, true);
}

void LowreyAudioProcessorEditor::loadPresetFromFile()
{
    // where the current user preset is (also a folder it was loaded from before), else the presets folder
    const auto folder = proc.getUserPresetFolder();
    const auto current = proc.getPresetFile().getParentDirectory();
    const auto start = proc.getPresetFile().existsAsFile() ? current
                     : folder.isDirectory() ? folder
                                            : yup::File::getSpecialLocation (yup::File::userDocumentsDirectory);
    chooser = yup::FileChooser::create ("Load preset", start, "*.fxp");
    yup::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
    chooser->browseForFileToOpen ([safe] (bool success, const yup::Array<yup::File>& results)
    {
        if (safe == nullptr || ! success || results.isEmpty()) return;
        yup::String error;
        const bool ok = safe->proc.loadPresetFile (results.getFirst(), error);
        safe->presetDone (ok, {}, error);
    });
}

void LowreyAudioProcessorEditor::deleteCurrentPreset()
{
    const auto f = proc.getPresetFile();
    if (! f.existsAsFile()) return;
    yup::Component::SafePointer<LowreyAudioProcessorEditor> safe (this);
    yup::NativeMessageBox::create (yup::NativeMessageBox::Options()
                                       .withTitle ("Delete preset")
                                       .withMessage ("Move \"" + f.getFileName() + "\" to the bin?")
                                       .withIcon (yup::DialogWindow::IconType::question)
                                       .withButtons (yup::DialogWindow::ButtonSet::okCancel))
        ->show ([safe, f] (int button)
    {
        if (safe == nullptr || button != yup::DialogWindow::okButtonId) return;
        const bool ok = safe->proc.deleteUserPreset (f);
        safe->presetDone (ok, "DELETED " + f.getFileNameWithoutExtension(), "cannot delete " + f.getFileName());
    });
}

// ------------------------------------------------------------------------------- tabs

void LowreyAudioProcessorEditor::buildTabs()
{
    auto add = [this] (const TabDef& d, bool rocker, bool fx, bool gr) -> TabButton*
    {
        auto t = std::make_unique<TabButton> (d, rocker, fx, gr);
        const yup::String id (d.id);
        auto* raw = t.get();
        const int pedalLevel = pedalLevelOfTab (d.id);
        t->paramID = pedalLevel >= 0 ? yup::String (kParamPedLevel) : id;
        t->onMenu = [this, raw] { showParamMenu (raw->paramID, *raw); };

        if (isLevelTab (d.id))
        {
            t->getState = [this, id] { return (int) std::lround (proc.getPlain (id)); };
            // Two levels of descent (owner, 2026-12-09): half way down Soft, all the way down Med.,
            // up Off. A click steps one level down and from Med. back up to Off; dragging the
            // tablet down or up moves it level by level and it settles on the nearest one.
            auto from = std::make_shared<int> (-1);
            t->onPress  = [this, id, from]
            {
                *from = yup::jlimit (0, 2, (int) std::lround (proc.getPlain (id)));
                proc.setPlain (id, (float) ((*from + 1) % 3));
            };
            t->onDrag = [this, id, raw, from] (const yup::MouseEvent& e)
            {
                if (*from < 0) return;
                if (! e.isTouch() && ! yup::Desktop::getInstance()->isMouseButtonDown()) { *from = -1; return; }
                const float dy = e.getPosition().getY() - raw->pressPixelY();
                const float threshold = 5.0f, step = yup::jmax (8.0f, raw->getHeight() * 0.22f);
                if (std::abs (dy) < threshold) return;    // still a click
                const int levels = 1 + (int) ((std::abs (dy) - threshold) / step);
                const int to = yup::jlimit (0, 2, *from + (dy > 0.0f ? levels : -levels));
                if ((int) std::lround (proc.getPlain (id)) != to) proc.setPlain (id, (float) to);
            };
            t->onRelease = [from] { *from = -1; };
            t->hint = "Accomp 8': two levels down. Half way Soft, all the way Med., up Off. "
                      "Click to go one level down (from Med. back to Off) or drag the tab down or up.";
        }
        else if (pedalLevel >= 0)
        {
            const int idx = pedalLevel;
            t->getState = [this, idx] { return (int) std::lround (proc.getPlain (kParamPedLevel)) == idx ? 1 : 0; };
            t->onPress  = [this, idx] { proc.setPlain (kParamPedLevel, (float) idx); };
        }
        else
        {
            t->getState = [this, id] { return proc.getPlain (id) > 0.5f ? 1 : 0; };
            t->setOn    = [this, id] (bool on)
            {
                if ((proc.getPlain (id) > 0.5f) == on) return;
                proc.setPlain (id, on ? 1.0f : 0.0f);
            };
            // press flips the tab; dragging on sets every tab you cross to the same position
            t->onPress = [this, id, rocker]
            {
                const bool on = proc.getPlain (id) <= 0.5f;
                proc.setPlain (id, on ? 1.0f : 0.0f);
                sweep = on ? 1 : 0;
                sweepRockers = rocker;
            };
            t->onDrag = [this, raw] (const yup::MouseEvent& e)
            {
                if (sweep < 0) return;
                // a press whose release went to another window (the DAW) ends the sweep: moving the mouse later sets nothing
                // (a finger is no mouse button: its release always comes back here)
                if (! e.isTouch() && ! yup::Desktop::getInstance()->isMouseButtonDown()) { sweep = -1; return; }
                // The drag comes in the pressed tab's own coordinates. YUP's withRelativePositionTo()
                // reads a position as window coordinates, so it used to land near the console's top
                // left corner and switch Solo 16' (that tab) on or off. Tabs sit untransformed in
                // the surface, so their position is the whole conversion.
                const auto pos = raw->getPosition() + e.getPosition();
                for (auto& other : tabs)
                    if (other->getBounds().contains (pos))
                    {
                        if (other->setOn && other->isRocker() == sweepRockers) other->setOn (sweep == 1);
                        break;
                    }
            };
            t->onRelease = [this] { sweep = -1; };
            if (id == kParamLeslieExt)
            {
                // three positions (owner, 2026-12-09): the press picks one by where it lands, and a
                // sweep across the rockers leaves this one alone
                raw->threeWay = true;
                t->getState = [this, id] { return yup::jlimit (0, 2, (int) std::lround (proc.getPlain (id))); };
                t->setOn = nullptr;
                t->onPress = [this, id, raw]
                {
                    const float y = raw->pressY();
                    proc.setPlain (id, (float) (y < 1.0f / 3.0f ? kLeslieInternal : (y < 2.0f / 3.0f ? kLeslieExternal : kLeslieLine)));
                    sweep = -1;
                };
                t->hint = "Leslie: click the top, middle or bottom of the rocker. Internal: the organ's own rotating speaker. "
                          "External: no built-in speaker, for a Leslie of your own. Line: each manual on its own output in the DAW "
                          "(main output: Swell, second output: Great, third output: the pedal; if the DAW leaves the third one off, "
                          "the pedal plays on the other two), dry: no Leslie and no Drive.";
            }

            else if (id == kParamLeslieTrem)
            {
                // three positions (owner, 2026-12-11): SLOW top, STOP middle, FAST bottom. The values
                // are 0 Slow, 1 Fast, 2 Stop (Stop came last, for old projects), so the rocker's
                // positions map onto them.
                raw->threeWay = true;
                raw->threeWords = kLeslieTremWords;
                t->getState = [this, id]
                {
                    const int v = yup::jlimit (0, 2, (int) std::lround (proc.getPlain (id)));
                    return v == kLeslieSlow ? 0 : (v == kLeslieStop ? 1 : 2);
                };
                t->setOn = nullptr;
                t->onPress = [this, id, raw]
                {
                    const float y = raw->pressY();
                    proc.setPlain (id, (float) (y < 1.0f / 3.0f ? kLeslieSlow : (y < 2.0f / 3.0f ? kLeslieStop : kLeslieFast)));
                    sweep = -1;
                };
                t->hint = "Leslie speed: click the top, middle or bottom of the rocker. Slow: the slow motor (chorus). "
                          "Stop: both motors off, the rotor coasts to a halt facing the grille. Fast: the fast motor (tremolo).";
            }

            if (id.startsWith ("sw_solo") || id.startsWith ("gr_solo"))
                t->hint = "Solo: no tone of its own. Raises the other tabs of its group by 8 dB.";
            else if (id == "sw_tonecolor")
                t->hint = "Tone Color 5 1/3'-2 2/3': the Quint's pitch through the 2 2/3' filters. Sounds only while Quint 5 1/3' is on.";
            else if (id == kParamNazard)
                t->hint = "Nazard 2 2/3' (as on the Lowrey GAK25H, not on the Festival): the true 2 2/3', an octave and a fifth "
                          "above 8'. Sounds on its own; the top keys fold back through the doubler coils like the 2'.";
            else if (id == kParamKinura)
                t->hint = "Kinura 8' (as on the Lowrey GAK25H, not on the Festival): the 8' and 2' collectors through one "
                          "fixed coil peaking near 4.1 kHz, into the string preamp. A thin, buzzy theatre reed.";
            else if (id == kParamGlideWhole)
                t->hint = "Glide depth: Half, the stock Lowrey glide (a half step down), or Whole, the mod Garth Hudson "
                          "of The Band had on his Lowreys (a whole tone down).";
            else if (id == kParamWowHigh)
                t->hint = "Wow Wow range (Lowrey GAK25H): Low sweeps up to about 2.6 kHz, High higher and brighter.";
            else if (id == kParamChorus)
                t->hint = "Multi-Channel Chorus (as on the Lowrey GAK25H, not on the Festival): two lamp-driven phasers on the "
                          "manuals, swinging at random against each other, as from the GAK's two speakers. Stronger with the "
                          "Leslie on Fast.";
            else if (id == kParamMarimbaRepeat)
                t->hint = "Marimba Repeat (as on the Lowrey GAK25H, not on the Festival): the Swell's notes repeat like mallets, "
                          "F F# G and B C C# on the beat, G# A A# and D D# E off it. Speed: the REPEAT fader, or the DAW's tempo "
                          "(right-click the fader). Hold a chord with Flute 8' + 4'.";
            else if (*d.sub != 0)
                t->hint = yup::String ("Switches on: ") + d.sub;
        }
        if (t->hint.isNotEmpty())
            t->onHover = [this, raw] (bool in) { hoverChanged (raw, raw->hint, in); };
        surface.addAndMakeVisible (*t);
        tabs.push_back (std::move (t));
        return raw;
    };

    // a three-position rocker made of two old tabs (see ComboRocker in TabDefs.h)
    auto addCombo = [this] (const ComboRocker& c) -> TabButton*
    {
        auto t = std::make_unique<TabButton> (c.def, true, false, false);
        auto* raw = t.get();
        const yup::String onId (c.onId), levelId (c.levelId != nullptr ? c.levelId : "");
        t->paramID = onId;
        t->onMenu = [this, raw] { showParamMenu (raw->activeId(), *raw); };
        raw->threeWay = true;
        raw->threeWords = c.words;
        if (c.showName) raw->threeName = c.def.name;
        if (levelId.isEmpty())
            t->getState = [this, raw] { return yup::jlimit (0, 2, (int) std::lround (proc.getPlain (raw->activeId()))); };
        else
            t->getState = [this, onId, levelId]
            {
                if (proc.getPlain (onId) <= 0.5f) return 0;
                return proc.getPlain (levelId) > 0.5f ? 2 : 1;
            };
        t->onPress = [this, onId, levelId, raw]
        {
            const float y = raw->pressY();
            const int pos = y < 1.0f / 3.0f ? 0 : (y < 2.0f / 3.0f ? 1 : 2);
            if (levelId.isEmpty()) proc.setPlain (raw->activeId(), (float) pos);
            else
            {
                if (pos > 0) proc.setPlain (levelId, pos == 2 ? 1.0f : 0.0f);
                proc.setPlain (onId, pos > 0 ? 1.0f : 0.0f);
            }
            sweep = -1;
        };
        t->hint = c.hint;
        t->onHover = [this, raw] (bool in) { hoverChanged (raw, raw->hint, in); };
        surface.addAndMakeVisible (*t);
        tabs.push_back (std::move (t));
        return raw;
    };
    auto comboGroup = [&] (const char* label, std::initializer_list<TabButton*> list)
    {
        Group g; g.label = yup::String::fromUTF8 (label);
        for (auto* t : list) g.tabs.push_back (t);
        return g;
    };

    auto group = [&] (const char* label, const TabDef* defs, int from, int to, bool rocker, bool fx, bool gr)
    {
        Group g; g.label = yup::String::fromUTF8 (label);
        for (int i = from; i < to; ++i) g.tabs.push_back (add (defs[i], rocker, fx, gr));
        return g;
    };

    swell.silk = "SWELL";
    swell.groups = { group ("16'", kSwellTabs, 0, 4, false, false, false), group ("8'", kSwellTabs, 4, 11, false, false, false),
                     group ("4'", kSwellTabs, 11, 14, false, false, false), group ("2'", kSwellTabs, 14, 16, false, false, false),
                     group ("MUTATIONS", kSwellTabs, 16, kNumSwellTabs, false, false, false) };
    // Kinura 8' (an addition, 2026-12-19) after Oboe, at the end of the 8' group
    swell.groups[1].tabs.push_back (add (kKinuraTab, false, false, false));
    // Nazard 2 2/3' (an addition, 2026-12-18) next to Tone Color
    swell.groups.back().tabs.push_back (add (kNazardTab, false, false, false));
    effects.silk = "SPECIAL EFFECTS";
    effects.groups = { group ("SUSTAIN / ATTACK", kEffectTabs, 0, kNumEffectSwitches, false, true, false),
                       group ("EFFECT VOICES", kEffectTabs, kNumEffectSwitches, kNumEffectTabs, false, true, false) };
    // Marimba Repeat (an addition, 2026-12-17) at the end of the effect voices
    effects.groups.back().tabs.push_back (add (kMarimbaRepeatTab, false, true, false));
    great.silk = "GREAT";
    great.groups = { group ("8'", kGreatTabs, 0, 11, false, false, true), group ("4'", kGreatTabs, 11, kNumGreatTabs, false, false, true) };
    vibGlide.silk = "VIBRATO - GLIDE";
    // three-position rockers (owner, 2026-12-19): Vibrato Off/Light/Heavy, AOC Off/Soft/Full,
    // Swell to Great Off/Soft/Full, Pedal Sust. Off/Med./Long, Pedal volume Soft/Med./Full
    vibGlide.groups = { comboGroup ("VIBRATO", { add (kRockerTabs[0], true, false, false), addCombo (kComboVibrato) }),
                        comboGroup ("GLIDE", { add (kRockerTabs[3], true, false, false), add (kRockerTabs[4], true, false, false),
                                               add (kGlideDepthTab, true, false, false) }),
                        comboGroup ("AOC - CHORUS - ENSEMBLE", { addCombo (kComboAoc), add (kChorusTab, true, false, false), addCombo (kComboEnsemble) }) };
    controls.silk = "CONTROLS";
    // the two amplifiers (stereo, 2026-12-20): Lincolnwood Main/Leslie Swell and Great, GAK Tibia and
    // Reed/String (Both = Add Main to Leslie)
    controls.groups = { group ("LESLIE", kLeslieTabs, 0, kNumLeslieTabs, true, false, false),
                        comboGroup ("STEREO", { addCombo (kComboStereoSwell), addCombo (kComboStereoGreat),
                                                                addCombo (kComboStereoTibia), addCombo (kComboStereoReed) }),
                        comboGroup ("SWELL TO GREAT - TREM - CANCEL", { addCombo (kComboS2g), add (kRockerTabs[9], true, false, false),
                                                                         add (kRockerTabs[10], true, false, false) }),
                        group ("VOLUME - TONE", kRockerTabs, 11, kFirstPedalRocker, true, false, false),
                        group ("PEDAL", kRockerTabs, kFirstPedalRocker, kFirstPedalRocker + 2, true, false, false),
                        comboGroup ("PEDAL SUST. - VOL.", { addCombo (kComboPedSust), addCombo (kComboPedLevel) }) };

    // A line output has no amplifier and no Leslie (owner, 2026-12-09), so with the Leslie rocker on
    // LINE the two amplifiers' controls do nothing: they are drawn faded, like the DRIVE fader
    // (owner, 2026-12-20), and say so in their help.
    for (auto& t : tabs)
    {
        const yup::String id = t->paramID;
        if (id == kParamStereoSwell || id == kParamStereoGreat || id == kParamStereoTibia || id == kParamStereoReed)
        {
            t->isDisabled = [this] { return (int) std::lround (proc.getPlain (kParamLeslieExt)) == kLeslieLine; };
            // outside the built-in Leslie the same rocker pans, with a setting of its own
            t->altParamID = id == kParamStereoSwell ? kParamPanSwell : id == kParamStereoGreat ? kParamPanGreat
                          : id == kParamStereoTibia ? kParamPanTibia : kParamPanReed;
            t->altWords = kPanWords;
            t->useAlt = [this] { return (int) std::lround (proc.getPlain (kParamLeslieExt)) != kLeslieInternal; };
            t->hint += " On External it pans instead: Left, Centre or Right, with a setting of its own. Does nothing on LINE (no amplifiers there).";
        }
    }
}

float LowreyAudioProcessorEditor::groupWidth (const Group& g) const
{
    if (g.tabs.empty()) return 0;
    const float w = g.tabs.front()->getWidth() > 0 ? g.tabs.front()->getWidth() : dims::stopW;
    return (float) g.tabs.size() * w + ((float) g.tabs.size() - 1) * dims::railGap + 2 * dims::railPadX;
}

// The room a group takes in its row: its rail, or its engraving if that is longer (with the stereo
// rockers the controls row has no slack left, and a long label ran into the next group's)
float LowreyAudioProcessorEditor::groupAdvance (const Group& g) const
{
    const float labelW = skin::textWidth (g.label, skin::sans (9.2f, false), 0.14f) + 8.0f;
    return std::max (groupWidth (g), labelW);
}

void LowreyAudioProcessorEditor::layout()
{
    using namespace dims;

    for (auto* s : { &swell, &effects, &great })
        for (auto& g : s->groups) for (auto* t : g.tabs) t->setSize (yup::Size<float> (stopW, stopH));
    for (auto* s : { &vibGlide, &controls })
        for (auto& g : s->groups) for (auto* t : g.tabs) t->setSize (yup::Size<float> (rockW, rockH));

    auto sectionWidth = [this] (const Section& s, float gap)
    {
        float w = 0;
        for (auto& g : s.groups) w += groupAdvance (g);
        return w + gap * ((float) s.groups.size() - 1);
    };

    const float presetMin = 5 * 34 + 4 * 6 + 20 + 230;
    const float inner = yup::jmax (yup::jmax (sectionWidth (swell, groupGap), sectionWidth (effects, groupGap) + colGap + presetMin),
                                   yup::jmax (sectionWidth (great, groupGap) + colGap + sectionWidth (vibGlide, groupGap), sectionWidth (controls, groupGap)));

    const float rowH = silkH + silkGap + footH + 3 + railPadTop + stopH + railPadBottom;
    const float lowerRowH = silkH + silkGap + footH + 3 + railPadTop + rockH + railPadBottom;
    const float panelW = inner + 2 * panelPadX;
    // the Symphonizer plate leaves the panel when the section is off (owner, 2026-12-22)
    const bool plateShown = symphShown();
    // the D575 face adds the Solo Symphonizer's row: the plate, and the window, grow by it
    const float pH = plateShown ? plateH + kSynthRowH + (d575Model() ? kStringRowH : 0.0f) : 0.0f;
    // the Magic Genie plate under it, while its section is on (title line and two rows)
    const bool genieOn = genieShown();
    const float gH = genieOn ? 20.0f + 2.0f * dims::kStringRowH + 4.0f : 0.0f;
    const float upperH = stripH + pH + gH + panelPadTop + 3 * rowH + 2 * rowGap + panelPadBottom;
    const float lowerH = panelPadTop + lowerRowH + panelPadBottom;

    baseW = (int) (panelW + 2 * frameX);
    baseH = (int) (frameTop + woodH + upperH + panelGap + lowerH + frameBottom);
    // the wood and metal are rendered once for the tallest console (both plates, the D575 row), and only
    // their top part shows: turning a section on or off then needs no new textures (a new pair each time
    // grew the memory by ~28 MB in a DAW automating those switches)
    texH = baseH + (int) std::ceil ((plateH + kSynthRowH + kStringRowH - pH) + (20.0f + 2.0f * dims::kStringRowH + 4.0f - gH));
    surface.setBounds (0.0f, 0.0f, (float) baseW, (float) baseH);
    tabShadows.setBounds (0.0f, 0.0f, (float) baseW, (float) baseH);
    // the background keeps the tallest console's size too, so YUP keeps one cached texture for it, not one
    // per height (the part below the window is never seen)
    background.setBounds (0.0f, 0.0f, (float) baseW, (float) texH);

    woodArea   = { frameX, frameTop, panelW, woodH };
    panelUpper = { frameX, frameTop + woodH, panelW, upperH };
    brandArea  = { frameX + panelPadX, panelUpper.getY(), inner, stripH };
    panelLower = { frameX, panelUpper.getBottom() + panelGap, panelW, lowerH };

    auto place = [&] (Section& s, R area, bool alignRight, bool spread)
    {
        s.area = area;
        float x = area.getX();
        const float total = sectionWidth (s, groupGap);
        float gap = groupGap;
        if (spread && s.groups.size() > 1) gap = std::floor ((area.getWidth() - (total - groupGap * ((float) s.groups.size() - 1))) / ((float) s.groups.size() - 1));
        else if (alignRight) x = area.getRight() - total;

        const float railY = area.getY() + silkH + silkGap + footH + 3;
        for (auto& g : s.groups)
        {
            const float gw = groupWidth (g);
            const float th = g.tabs.front()->getHeight();
            g.rail = { x, railY, gw, railPadTop + th + railPadBottom };
            float tx = x + railPadX;
            // stop tabs sit higher, their black rail just under the group's name (owner, 2026-12-21)
            const bool stops = &s != &vibGlide && &s != &controls;
            const float ty = railY + railPadTop - (stops ? 4.0f : 0.0f);
            for (auto* t : g.tabs) { t->setTopLeft ({ tx, ty }); tx += t->getWidth() + railGap; }
            x += groupAdvance (g) + gap;
        }
    };

    const float left = panelUpper.getX() + panelPadX;
    brassPlate = { left, brandArea.getBottom(), inner, pH };
    shownPlate = plateShown ? 1 : 0;
    {
        // the GAK panel (owner's photos): an aluminium frame with the plate's name top left; Golden Harp
        // Speed, Tremolo Speed and Tremolo Intensity on one black field with white lettering, the six lit
        // buttons on the bare aluminium with black lettering, the volume on a black field of its own, the
        // chorus speed (an addition) on another at the right end
        // seven levers of one width (three left of the buttons, four right: with the Wow Wow's two)
        const float gap = 12.0f, ly = brassPlate.getY() + kStringRowH + 24.5f;
        const float lampsW = 6.0f * 34.0f + 5.0f * 12.0f;
        const float leverW = (brassPlate.getWidth() - 40.0f - 2.0f * gap - 18.0f - lampsW - 18.0f - 12.0f - 3.0f * 10.0f) / 7.0f;
        float x = brassPlate.getX() + 20.0f;
        // the plate's lettering larger than the top strip's (owner, 2026-12-21: easier to read)
        for (auto* f : { &harpSpeedFader, &tremSpeedFader, &tremDepthFader, &brassVolumeFader, &wowAttackFader, &wowDecayFader, &chorusSpeedFader,
                         &strBassFader, &strTrebleFader, &strSustainFader, &strVolumeFader, &strAnimFader, &strBalanceFader, &strReverbFader })
            f->textScale = 1.15f;
        for (auto* f : { &harpSpeedFader, &tremSpeedFader, &tremDepthFader })
        {
            const float w = leverW;
            f->setBounds ({ x, ly, w, 34.0f });
            x += w + gap;
        }
        const float wy = ly - 3.5f, wh = ly + 35.0f - wy;
        brassWindows[0] = R (brassPlate.getX() + 9.0f, wy, x - gap + 10.0f - brassPlate.getX() - 9.0f, wh);
        x = brassWindows[0].getRight() + 18.0f;
        const float lampW = 34.0f, lampH = 34.0f, lampGap = 12.0f, lampY = wy + 2.2f;
        const float lampsX = x;
        for (auto& b : brassLamps) { b.setBounds ({ x, lampY, lampW, lampH }); x += lampW + lampGap; }
        // (owner's photos) one black band across the whole plate holds the levers and the buttons; the
        // aluminium above it carries the name and the brackets, below it the buttons' names
        brassWindows[1] = brassWindows[2] = {};
        brassGlow.setBounds (R (lampsX - 14.0f, wy, x - lampGap + 14.0f - (lampsX - 14.0f), wh));
        x += 18.0f - lampGap;
        {
            // Brass Volume, Wow Attack, Wow Decay, Chorus Speed
            const float bx = x + 12.0f, bEnd = brassPlate.getRight() - 20.0f;
            const float bw = (bEnd - bx - 3.0f * 10.0f) / 4.0f;
            float fx = bx;
            for (auto* f : { &brassVolumeFader, &wowAttackFader, &wowDecayFader, &chorusSpeedFader })
            {
                f->setBounds ({ fx, ly, bw, 34.0f });
                fx += bw + 10.0f;
            }
        }
        // one black field from end to end behind the levers
        brassWindows[0] = brassWindows[0].withWidth (brassPlate.getRight() - 9.0f - brassWindows[0].getX());

        // the strings' row above, on the same columns: Bass, Treble, Sustain Length; the buttons; String
        // Volume, Animation, Keyboard Balance
        const float sly = ly - kStringRowH;
        strBassFader.setBounds (harpSpeedFader.getBounds().withY (sly));
        strTrebleFader.setBounds (tremSpeedFader.getBounds().withY (sly));
        strSustainFader.setBounds (tremDepthFader.getBounds().withY (sly));
        for (int i = 0; i < 6; ++i) strLamps[i].setBounds (brassLamps[i].getBounds().translated (0.0f, -kStringRowH));
        stringBand = brassWindows[0].translated (0.0f, -kStringRowH);
        strGlow.setBounds (brassGlow.getBounds().translated (0.0f, -kStringRowH));
        const float rx = brassVolumeFader.getX(), rEnd = brassPlate.getRight() - 20.0f;
        const float rw = (rEnd - rx - 3.0f * 10.0f) / 4.0f;   // Volume, Animation, Reverberation, Keyboard Balance
        strVolumeFader.setBounds ({ rx, sly, rw, 34.0f });
        strAnimFader.setBounds ({ rx + rw + 10.0f, sly, rw, 34.0f });
        strReverbFader.setBounds ({ rx + 2.0f * (rw + 10.0f), sly, rw, 34.0f });
        strBalanceFader.setBounds ({ rEnd - rw, sly, rw, 34.0f });
        // the strings' keyboard switch on the title line, over the levers on the right
        keyboardSwitch.setBounds ({ rEnd - 112.0f, brassPlate.getY() + 4.0f, 112.0f, 13.0f });
        // the strings' model switch before it (and before its STRINGS ON name)
        stringsSwitch.setBounds ({ rEnd - 112.0f - 78.0f - 176.0f, brassPlate.getY() + 4.0f, 176.0f, 13.0f });

        // the D575 Choir's row below: the volume, the vowel, the three buttons
        const float cly = ly + kStringRowH;
        choirBand = brassWindows[0].translated (0.0f, kStringRowH);
        choirVolumeFader.textScale = 1.15f;
        choirVolumeFader.setBounds (harpSpeedFader.getBounds().withY (cly));
        choirVowels.setBounds (R (tremSpeedFader.getX(), cly + 1.0f, tremDepthFader.getRight() - tremSpeedFader.getX(), 32.0f));
        for (int i = 0; i < 3; ++i) choirLamps[i].setBounds (brassLamps[i].getBounds().translated (0.0f, kStringRowH));
        choirGlow.setBounds (R (choirLamps[0].getX() - 14.0f, choirBand.getY(), choirLamps[2].getRight() - choirLamps[0].getX() + 28.0f, choirBand.getHeight()));

        // the synthesizer's strip at the plate's foot (under the D575's row when it is there): seven groups
        // of faders, three columns of small switches
        {
            const float top = brassPlate.getY() + plateH + (d575Model() ? kStringRowH : 0.0f) - 2.0f;
            synthBand = R (brassPlate.getX() + 9.0f, top + 4.0f, brassPlate.getWidth() - 18.0f, kSynthRowH - 10.0f);
            const float pad = 14.0f, G = 16.0f, sw = 52.0f;
            static constexpr int groupFaders[7] = { 5, 4, 4, 4, 2, 2, 2 };
            static constexpr bool groupSwitch[7] = { true, true, false, false, false, false, true };
            const float fw = std::floor ((synthBand.getWidth() - 2.0f * pad - 3.0f * sw - 6.0f * G - 96.0f) / (float) kNumSynthFaders);
            const float fy = synthBand.getY() + 14.0f, fh = synthBand.getBottom() - 2.0f - fy;
            float x = synthBand.getX() + pad;
            int fi = 0;
            for (int gi = 0; gi < 7; ++gi)
            {
                synthGroupX[gi] = x;
                for (int k = 0; k < groupFaders[gi]; ++k, ++fi)
                {
                    synthFaders[fi].setBounds ({ x, fy, fw, fh });
                    x += fw;
                }
                if (groupSwitch[gi])
                {
                    const float travelMid = fy + kMiniTop + (fh - kMiniTop - kMiniFoot) * 0.5f;
                    if (gi == 0) synthWaveSw.setBounds ({ x + 6.0f, travelMid - 18.0f, sw - 6.0f, 36.0f });
                    else if (gi == 1) synthFilterSw.setBounds ({ x + 6.0f, travelMid - 18.0f, sw - 6.0f, 36.0f });
                    else
                    {
                        synthModeSw.setBounds ({ x + 6.0f, travelMid - 27.0f, sw - 6.0f, 24.0f });
                        synthManualSw.setBounds ({ x + 6.0f, travelMid + 3.0f, sw - 6.0f, 24.0f });
                    }
                    x += sw;
                }
                x += G;
            }
            synthGroupX[7] = x - G;
        }

        // the model switch on the title line, after the plate's name
        modelSwitch.setBounds ({ stringBand.getX() + 272.0f, brassPlate.getY() + 4.0f, 170.0f, 13.0f });
        soloBand = {};
        applyPlateFace();
        if (! plateShown) hidePlate();
    }
    geniePlate = { left, brassPlate.getBottom(), inner, gH };
    shownGenie = genieOn ? 1 : 0;
    {
        for (auto* f : { &genieTempoFader, &genieVolumeFader, &genieBassVolumeFader }) f->textScale = 1.15f;
        const float lw = harpSpeedFader.getWidth() > 0.0f ? harpSpeedFader.getWidth() : 110.0f;
        const float x0 = geniePlate.getX() + 9.0f, x1 = geniePlate.getRight() - 9.0f;
        const float r1 = geniePlate.getY() + 22.0f, bandH = 41.5f;
        genieBand[0] = R (x0, r1, x1 - x0, bandH);
        genieBand[1] = genieBand[0].translated (0.0f, dims::kStringRowH);
        // row 1: the 18 rhythms across the plate
        const float lampW = 30.0f, l0 = x0 + 22.0f, l1 = x1 - 22.0f;
        const float step = (l1 - l0 - lampW) / 17.0f;
        for (int i = 0; i < 18; ++i) rhythmLamps[i].setBounds ({ l0 + step * (float) i, r1 + 5.5f, lampW, lampW });
        // row 2: Tempo; Start, Follow DAW; Music Chord System; Piano, Guitar, Banjo; Genie Bass; the volumes
        const float r2 = genieBand[1].getY(), ly = r2 + 3.5f;
        genieTempoFader.setBounds ({ x0 + 11.0f, ly, lw, 34.0f });
        genieBassVolumeFader.setBounds ({ x1 - 11.0f - lw, ly, lw, 34.0f });
        genieVolumeFader.setBounds ({ genieBassVolumeFader.getX() - 12.0f - lw, ly, lw, 34.0f });
        const float a0 = genieTempoFader.getRight() + 34.0f, a1 = genieVolumeFader.getX() - 34.0f;
        const float gw = 34.0f;
        // groups: [Start, Follow] gap [MCS] gap [Piano, Guitar, Banjo] gap [Bass]
        const float units = 7.0f * gw, gaps = 3.0f * 2.5f + 3.0f;   // three wide gaps, three narrow
        const float g = std::max (6.0f, (a1 - a0 - units) / gaps);
        float x = a0;
        for (int i = 0; i < 7; ++i)
        {
            genieLamps[i].setBounds ({ x, r2 + 4.0f, gw, gw });
            x += gw + ((i == 1 || i == 2 || i == 5) ? 2.5f * g : g);
        }
        genieGlow.setBounds (geniePlate);
        for (auto& b : rhythmLamps) b.setVisible (genieOn);
        for (auto& b : genieLamps) b.setVisible (genieOn);
        for (auto* c : std::initializer_list<yup::Component*> { &genieTempoFader, &genieVolumeFader, &genieBassVolumeFader, &genieGlow }) c->setVisible (genieOn);
    }
    float y = geniePlate.getBottom() + panelPadTop;
    place (swell, { left, y, inner, rowH }, false, false);
    y += rowH + rowGap;

    const float fxW = sectionWidth (effects, groupGap);
    place (effects, { left, y, fxW, rowH }, false, false);
    presetArea = { left + fxW + colGap, y, inner - fxW - colGap, rowH };
    y += rowH + rowGap;

    const float grW = sectionWidth (great, groupGap);
    place (great, { left, y, grW, rowH }, false, false);
    // the maker's name parts the upper manual's rows from the lower's: printed on the Great's
    // title rule, centred in the stretch of rule right of the GREAT title (owner: no extra room)
    {
        const float titleRight = left + grW * 0.5f + (skin::textWidth ("GREAT", skin::sans (9.0f, false), 0.45f) + 4.0f) * 0.5f + 8.0f;
        const float w = skin::keySlipWidth (keySlipH, "derickgtwk");
        const float cx = (titleRight + left + grW) * 0.5f;
        keySlipArea = { cx - w * 0.5f, y + silkH * 0.5f - keySlipH * 0.5f, w, keySlipH };
    }
    place (vibGlide, { left + grW + colGap, y, inner - grW - colGap, rowH }, true, false);

    place (controls, { left, panelLower.getY() + panelPadTop, inner, lowerRowH }, false, true);

    // preset box: arrows and BROWSE above SAVE and LOAD, the display to the right
    presetBox = skin::edges (presetArea.getX(), presetArea.getY() + silkH + silkGap + 4, presetArea.getRight(), presetArea.getBottom());
    auto box = presetBox.reduced (10.0f);
    auto grid = box.removeFromLeft (5 * 34 + 4 * 6);
    const auto column = grid;
    grid = grid.withSizeKeepingCenter (grid.getWidth(), 2 * 32 + 4);
    // the two VU meters in the room above and below the buttons: upper manual on top, lower below
    {
        const float gap = 5.0f;
        const float h = yup::jmin (16.0f, grid.getY() - column.getY() - gap);
        vuUpper.setBounds ({ column.getX(), grid.getY() - gap - h, column.getWidth(), h });
        vuLower.setBounds ({ column.getX(), grid.getBottom() + gap, column.getWidth(), h });
    }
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
    display.setBounds (lcdArea.enlarged (3.0f));

    // the hardware strip: SIZE and GLIDE on the left; right-aligned the four
    // slide levers (EXPRESSION, DRIVE, MASTER, REPEAT SPEED) and the repeat's SYNC button
    {
        auto bar = brandArea.withTrimmedTop (4.0f).withTrimmedBottom (2.0f);
        const float leverW = 142.0f, leverGap = 10.0f, btnY = bar.getY() + 10.0f, btnH = 20.0f;
        auto right = bar;
        const R syncCol = right.removeFromRight (48.0f);
        syncLabel = syncCol.withHeight (9.0f);
        syncButton.setBounds ({ syncCol.getX(), btnY, syncCol.getWidth(), btnH });
        right.removeFromRight (8.0f);
        for (auto* f : { &repeatFader, &masterFader, &driveFader, &expressionFader })
        {
            f->setBounds (right.removeFromRight (leverW).withHeight (34.0f));
            right.removeFromRight (leverGap);
        }
        right.removeFromRight (6.0f);
        sizeButton.setBounds ({ bar.getX(), btnY, 48.0f, btnH });
        glideButton.setBounds ({ bar.getX() + 48.0f + 8.0f, btnY, 56.0f, btnH });
        harpButton.setBounds ({ bar.getX() + 48.0f + 8.0f + 56.0f + 8.0f, btnY, 52.0f, btnH });
        splitButton.setBounds ({ harpButton.getRight() + 8.0f, btnY, 54.0f, btnH });
        symphButton.setBounds ({ splitButton.getRight() + 8.0f, btnY, 62.0f, btnH });
        genieButton.setBounds ({ symphButton.getRight() + 8.0f, btnY, 62.0f, btnH });
    }
}

// ------------------------------------------------------------------------------- display

// Bright smooth aluminium (the Symphonizer plate): a cool polished base lit from above, broad soft
// reflections across it and a shine along its upper part.
static void paintBrushedMetal (yup::Graphics& g, R r, uint32_t seed)
{
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Color (0xfff3f2ee), 0.0f, r.getY(), 0.0f),
        yup::ColorGradient::ColorStop (yup::Color (0xffd2cfc9), 0.0f, r.getY() + r.getHeight() * 0.38f, 0.38f),
        yup::ColorGradient::ColorStop (yup::Color (0xffe4e2dd), 0.0f, r.getY() + r.getHeight() * 0.62f, 0.62f),
        yup::ColorGradient::ColorStop (yup::Color (0xffaaa7a0), 0.0f, r.getBottom(), 1.0f) }));
    g.fillRect (r);
    // the reflections: soft bright bands across the grain, as a brushed sheet shows under a lamp
    const float x0 = r.getX(), w = r.getWidth();
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.00f), x0, 0.0f, 0.0f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.38f), x0 + w * 0.16f, 0.0f, 0.16f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.00f), x0 + w * 0.33f, 0.0f, 0.33f),
        yup::ColorGradient::ColorStop (yup::Colors::black.withAlpha (0.06f), x0 + w * 0.46f, 0.0f, 0.46f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.45f), x0 + w * 0.64f, 0.0f, 0.64f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.00f), x0 + w * 0.80f, 0.0f, 0.80f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.20f), x0 + w, 0.0f, 1.0f) }));
    g.fillRect (r);
    // polished smooth (owner, 2026-12-21: the plate's metal is smooth, with a shine): a bright
    // highlight running along the upper part, crisp at its top, fading down
    (void) seed;
    const float hy = r.getY() + r.getHeight() * 0.12f, hh = r.getHeight() * 0.22f;
    g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.55f), hy, yup::Colors::white.withAlpha (0.0f), hy + hh));
    g.fillRect (R (r.getX(), hy, r.getWidth(), hh));
    g.setFillColor (yup::Colors::white.withAlpha (0.35f));
    g.fillRect (R (r.getX(), hy - 0.6f, r.getWidth(), 0.6f));
}

int LowreyAudioProcessorEditor::symphModel() const { return yup::jlimit (0, 2, (int) std::lround (proc.getPlain (kParamSymphModel))); }
bool LowreyAudioProcessorEditor::h25Model() const { return true; }   // an Orchestral face (H25-4 or D575): the GAK25H brass face is gone (2026-12-22)
bool LowreyAudioProcessorEditor::d575Model() const { return symphModel() == 2; }
bool LowreyAudioProcessorEditor::symStrings() const { return proc.getPlain (kParamStringsModel) >= 0.5f; }
bool LowreyAudioProcessorEditor::genieShown() const { return proc.getPlain (kParamGenieOn) >= 0.5f; }
bool LowreyAudioProcessorEditor::symphShown() const { return proc.getPlain (kParamSymphOn) >= 0.5f; }

// the section off: every control of the plate leaves the panel (applyPlateFace has shown its face)
void LowreyAudioProcessorEditor::hidePlate()
{
    for (auto& b : brassLamps) b.setVisible (false);
    for (auto& b : strLamps) b.setVisible (false);
    for (auto& b : orchLamps) b.setVisible (false);
    for (auto* c : std::initializer_list<yup::Component*> { &brassGlow, &strGlow, &orchGlow, &modelSwitch, &harpSpeedFader, &tremSpeedFader,
                                                            &tremDepthFader, &brassVolumeFader, &wowAttackFader, &wowDecayFader, &chorusSpeedFader,
                                                            &strSustainFader, &strVolumeFader, &strBalanceFader, &strBassFader, &strTrebleFader,
                                                            &strAnimFader, &strReverbFader, &keyboardSwitch, &stringsSwitch, &choirVolumeFader, &choirGlow, &choirVowels })
        c->setVisible (false);
    for (auto& b : choirLamps) b.setVisible (false);
    for (auto& b : d575Lamps) b.setVisible (false);
    for (auto& b : soloLamps) b.setVisible (false);
    for (auto* c : std::initializer_list<yup::Component*> { &d575Glow, &soloGlow, &d575SustainFader, &d575VibratoFader, &soloTuningFader,
                                                            &soloTremSpeedFader, &soloTremDepthFader, &soloVolumeFader })
        c->setVisible (false);
    for (auto& f : synthFaders) f.setVisible (false);
    for (auto* c : { &synthWaveSw, &synthFilterSw, &synthModeSw, &synthManualSw }) c->setVisible (false);
}

// The plate's two faces (owner, 2026-12-22): the GAK25H's (as before) or the H25-4's, whose twenty lamps
// take the place of the GAK's tremolo levers, its six buttons and the Wow Attack lever (the Brass Volume
// moves to the Wow Decay's place); the strings' row loses the Freeman's Bass, Treble and Animation.
// The strings' buttons: on the GAK25H face the Freeman's own yellow-orange lamps
// (owner's photo of a Freeman String Symphonizer); on the H25-4 face one colour per voice.
yup::Color LowreyAudioProcessorEditor::stringLampColour (bool h25, int i)
{
    static const yup::Color h25Colours[6] = { yup::Color (0xfff1efe6), yup::Color (0xff9a1c2c), yup::Color (0xff2f63b8),
                                              yup::Color (0xfff2c418), yup::Color (0xff1fa08a), yup::Color (0xfff1efe6) };
    return h25 ? h25Colours[i] : yup::Color (0xfff2a531);
}

void LowreyAudioProcessorEditor::applyPlateFace()
{
    const bool h = h25Model(), d = d575Model(), ss = symStrings();
    plateFace = symphModel();
    stringFace = ss ? 1 : 0;
    for (auto& b : d575Lamps) b.setVisible (d);
    // the D575's own row keeps its Orchestral Sustain and Vibrato and the Double Bass (its Solo Symphonizer
    // gave its place to the synthesizer, 2026-12-22)
    for (int i = 0; i < 10; ++i) soloLamps[i].setVisible (d && i == 9);
    for (auto* c : std::initializer_list<yup::Component*> { &d575Glow, &soloGlow, &d575SustainFader, &d575VibratoFader })
        c->setVisible (d);
    for (auto* c : std::initializer_list<yup::Component*> { &soloTuningFader, &soloTremSpeedFader, &soloTremDepthFader, &soloVolumeFader })
        c->setVisible (false);
    for (auto& f : synthFaders) f.setVisible (true);
    for (auto* c : { &synthWaveSw, &synthFilterSw, &synthModeSw, &synthManualSw }) c->setVisible (true);
    for (int i = 0; i < 6; ++i) strLamps[i].lampColor = stringLampColour (ss, i);
    for (auto& b : brassLamps) b.setVisible (! h);
    for (auto& b : strLamps) b.setVisible (true);
    for (auto& b : choirLamps) b.setVisible (true);
    for (auto* c : std::initializer_list<yup::Component*> { &choirVolumeFader, &choirGlow, &choirVowels }) c->setVisible (true);
    for (auto* c : std::initializer_list<yup::Component*> { &strGlow, &modelSwitch, &stringsSwitch, &harpSpeedFader, &brassVolumeFader, &chorusSpeedFader,
                                                            &strSustainFader, &strVolumeFader, &strBalanceFader })
        c->setVisible (true);
    brassGlow.setVisible (! h);
    for (auto* f : std::initializer_list<yup::Component*> { &tremSpeedFader, &tremDepthFader, &wowAttackFader, &wowDecayFader })
        f->setVisible (! h);
    // the Freeman's own controls, with its face
    for (auto* f : std::initializer_list<yup::Component*> { &strBassFader, &strTrebleFader, &strAnimFader, &strReverbFader, &keyboardSwitch })
        f->setVisible (! ss);
    for (auto& b : orchLamps) b.setVisible (h && ! d);
    orchGlow.setVisible (h && ! d);
    if (! h) return;
    const float x0 = tremSpeedFader.getX() - 4.0f, x1 = wowAttackFader.getRight();
    brassVolumeFader.setBounds (wowDecayFader.getBounds());
    if (d)
    {
        // the Orchestral row: Cancel Upper, 19 presets, Repeat and Orch. Chorus
        const float lw = 28.0f, ly = brassLamps[0].getY() + 3.0f;
        const float g = std::max (2.0f, (x1 - x0 - 22.0f * lw) / (19.0f + 2.0f * 2.5f)), G = 2.5f * g;
        float x = x0;
        for (int i = 0; i < 22; ++i)
        {
            d575Lamps[i].setBounds ({ x, ly, lw, lw });
            x += lw + (i == 0 || i == 19 ? G : g);
        }
        d575Glow.setBounds (R (x0 - 14.0f, brassWindows[0].getY(), x1 - x0 + 28.0f, brassWindows[0].getHeight()));
        // the Solo row below the Choir's: Orch. Sustain, Orch. Vibrato, Solo Tuning; the 9 Solo presets and
        // Double Bass; Tremolo Speed, Tremolo Depth, Solo Volume
        const float dy = 2.0f * dims::kStringRowH;
        soloBand = brassWindows[0].translated (0.0f, dy);
        d575SustainFader.setBounds (harpSpeedFader.getBounds().translated (0.0f, dy));
        d575VibratoFader.setBounds (tremSpeedFader.getBounds().translated (0.0f, dy));
        soloTuningFader.setBounds (tremDepthFader.getBounds().translated (0.0f, dy));
        const float bw = wowDecayFader.getX() - wowAttackFader.getX();
        soloTremSpeedFader.setBounds (wowAttackFader.getBounds().translated (0.0f, dy));
        soloTremDepthFader.setBounds (wowDecayFader.getBounds().translated (0.0f, dy));
        soloVolumeFader.setBounds (chorusSpeedFader.getBounds().translated (0.0f, dy));
        // the Double Bass between the levers
        const float sw = 32.0f, smid = (tremDepthFader.getRight() + wowAttackFader.getX()) * 0.5f;
        soloLamps[9].setBounds ({ smid - sw * 0.5f, brassLamps[0].getY() + dy + 1.0f, sw, sw });
        (void) bw;
        soloGlow.setBounds (R (smid - sw * 0.5f - 14.0f, soloBand.getY(), sw + 28.0f, soloBand.getHeight()));
        for (auto* f : { &d575SustainFader, &d575VibratoFader, &soloTuningFader, &soloTremSpeedFader, &soloTremDepthFader, &soloVolumeFader })
            f->textScale = 1.15f;
        return;
    }
    const auto ref = brassLamps[0].getBounds();
    const float lw = 30.0f, ly = ref.getY() + 2.0f;
    // gaps: 15 between the presets, 1 between 8' and 16', three wider ones between the groups
    const float g = std::max (2.0f, (x1 - x0 - 20.0f * lw) / (16.0f + 3.0f * 2.5f)), G = 2.5f * g;
    float x = x0;
    for (int i = 0; i < 20; ++i)
    {
        orchLamps[i].setBounds ({ x, ly, lw, lw });
        x += lw + (i == 0 || i == 16 || i == 18 ? G : g);
    }
    orchGlow.setBounds (R (x0 - 14.0f, brassWindows[0].getY(), x1 - x0 + 28.0f, brassWindows[0].getHeight()));
}

void ModelSwitch::paint (yup::Graphics& g)
{
    const int m = get ? get() : 0;
    lastDrawn = m;
    const auto b = getLocalBounds().to<float>();
    const yup::Color ink (0xff1c1b19);
    const auto f = skin::sans (7.4f);
    const float sh = 9.0f;
    auto drawSlot = [&] (R slot, int positions)
    {
        g.setFillColor (yup::Color (0xff141312));
        g.fillRoundedRect (slot, 2.0f);
        g.setFillColor (yup::Colors::white.withAlpha (0.25f));
        g.fillRect (R (slot.getX() + 1.0f, slot.getBottom() - 0.8f, slot.getWidth() - 2.0f, 0.8f));
        const float kw = (slot.getWidth() - 2.0f) / (float) positions;
        const R knob (slot.getX() + 1.0f + kw * (float) m, slot.getY() + 1.0f, kw, slot.getHeight() - 2.0f);
        g.setFillColorGradient (skin::vgrad (yup::Color (0xfff4f3ef), knob.getY(), yup::Color (0xff8d8b86), knob.getBottom()));
        g.fillRoundedRect (knob, 1.5f);
        g.setFillColor (yup::Colors::black.withAlpha (0.35f));
        g.fillRect (R (knob.getCenterX() - 0.4f, knob.getY() + 1.5f, 0.8f, knob.getHeight() - 3.0f));
    };
    g.setFillColor (ink);
    if (vertical)
    {
        // an upright slide at the left, its names stacked at its right, the chosen one in full ink
        const float rowH = b.getHeight() / (float) count;
        const R slot (b.getX(), b.getY() + 1.0f, 9.0f, b.getHeight() - 2.0f);
        g.setFillColor (yup::Color (0xff141312));
        g.fillRoundedRect (slot, 2.0f);
        g.setFillColor (yup::Colors::white.withAlpha (0.35f));
        g.fillRect (R (slot.getRight() - 0.8f, slot.getY() + 1.0f, 0.8f, slot.getHeight() - 2.0f));
        const float kh = (slot.getHeight() - 2.0f) / (float) count;
        const R knob (slot.getX() + 1.0f, slot.getY() + 1.0f + kh * (float) m, slot.getWidth() - 2.0f, kh);
        g.setFillColorGradient (skin::vgrad (yup::Color (0xfff4f3ef), knob.getY(), yup::Color (0xff8d8b86), knob.getBottom()));
        g.fillRoundedRect (knob, 1.5f);
        g.setFillColor (yup::Colors::black.withAlpha (0.35f));
        g.fillRect (R (knob.getX() + 1.5f, knob.getCenterY() - 0.4f, knob.getWidth() - 3.0f, 0.8f));
        g.setFillColor (ink);
        for (int i = 0; i < count; ++i)
            skin::text (g, names[i], f, R (slot.getRight() + 4.0f, b.getY() + rowH * (float) i, b.getWidth() - 13.0f, rowH),
                        yup::Justification::centerLeft, 0.1f, m == i ? 1.0f : 0.35f);
        return;
    }
    if (count == 3)
    {
        // a three-position slide, the names after it, the chosen one printed bold
        const float sw = 33.0f;
        const R slot (b.getX(), b.getCenterY() - sh * 0.5f, sw, sh);
        float x = slot.getRight() + 6.0f;
        for (int i = 0; i < 3; ++i)
        {
            const float w = skin::textWidth (names[i], f, 0.1f) + 8.0f;
            skin::text (g, names[i], f, R (x, b.getY(), w, b.getHeight()), yup::Justification::centerLeft, 0.1f, m == i ? 1.0f : 0.35f);
            nameX[i] = x; nameX[i + 1] = x + w;
            x += w + 4.0f;
        }
        drawSlot (slot, 3);
        return;
    }
    const float sw = 26.0f;
    const float lw = (b.getWidth() - sw - 8.0f) * 0.5f;
    const R slot (b.getX() + lw + 4.0f, b.getCenterY() - sh * 0.5f, sw, sh);
    skin::text (g, names[0], f, R (b.getX(), b.getY(), lw, b.getHeight()), yup::Justification::centerRight, 0.1f, m == 0 ? 1.0f : 0.35f);
    skin::text (g, names[1], f, R (slot.getRight() + 4.0f, b.getY(), lw, b.getHeight()), yup::Justification::centerLeft, 0.1f, m == 1 ? 1.0f : 0.35f);
    drawSlot (slot, 2);
}

void ModelSwitch::mouseDown (const yup::MouseEvent& e)
{
    if (isMenuClick (e)) { if (onMenu) onMenu(); return; }
    if (! set) return;
    const float x = e.getPosition().getX(), w = (float) getWidth();
    const int now = get ? get() : 0;
    int to = now;
    if (vertical)
        to = yup::jlimit (0, count - 1, (int) (e.getPosition().getY() / yup::jmax (1.0f, (float) getHeight() / (float) count)));
    else if (count == 3)
    {
        // a click on a name picks it, a click on the slide steps to the next position
        if (x < 33.0f) to = (now + 1) % 3;
        else for (int i = 0; i < 3; ++i) if (x >= nameX[i] && x < nameX[i + 1] + 4.0f) to = i;
    }
    else
        // a click on a name picks it, a click on the switch flips it
        to = x < w * 0.38f ? 0 : x > w * 0.62f ? 1 : 1 - now;
    if (to != now) set (to);
}

// The Brass Symphonizer plate, after the GAK25H panel photo (owner: "a black line on something
// silver"): brushed aluminium edged with a fine black line, everything printed on it in black, the
// levers' slots running in thin black bands, the lit buttons with their names and combination brackets.
// The Magic Genie plate: the same brushed aluminium, two black fields, the rhythms' names under their
// lamps, the accompaniment's bracket
void LowreyAudioProcessorEditor::paintGeniePlate (yup::Graphics& g)
{
    const auto plate = geniePlate.reduced (0.0f, 2.0f);
    paintBrushedMetal (g, plate, 11u);
    g.setFillColor (yup::Colors::white.withAlpha (0.55f));
    g.fillRect (plate.withHeight (1.0f));
    g.setFillColor (yup::Colors::black.withAlpha (0.45f));
    g.fillRect (R (plate.getX(), plate.getBottom() - 1.0f, plate.getWidth(), 1.0f));
    const yup::Color ink (0xff1c1b19);
    {
        const auto line = plate.reduced (3.5f, 3.5f);
        g.setFillColor (yup::Color (0xff1b1a18));
        g.fillRect (line.withHeight (0.9f));
        g.fillRect (R (line.getX(), line.getBottom() - 0.9f, line.getWidth(), 0.9f));
        g.fillRect (line.withWidth (0.9f));
        g.fillRect (R (line.getRight() - 0.9f, line.getY(), 0.9f, line.getHeight()));
    }
    for (const auto& w : genieBand)
    {
        g.setFillColor (yup::Color (0xff141312));
        g.fillRect (w);
        g.setFillColor (yup::Colors::white.withAlpha (0.06f));
        g.fillRect (w.withHeight (w.getHeight() * 0.4f));
        g.setFillColor (yup::Colors::black.withAlpha (0.5f));
        g.fillRect (R (w.getX(), w.getBottom(), w.getWidth(), 0.8f));
    }
    {
        auto saved = g.saveState();
        const R t (genieBand[0].getX() + 4.0f, plate.getY() + 4.0f, 300.0f, 11.0f);
        g.addTransform (yup::AffineTransform::shearing (-0.2f, 0.0f).translated (0.2f * t.getCenterY(), 0.0f));
        g.setFillColor (ink);
        skin::text (g, "Magic Genie", skin::serif (11.5f), t, yup::Justification::centerLeft, 0.02f, 1.0f);
    }
    g.setFillColor (ink);
    skin::text (g, "AFTER THE LOWREY D575 COTILLION  -  NO DRUMS: THE RHYTHMS PLAY THE ACCOMPANIMENT AND THE BASS", skin::sans (6.8f),
                R (plate.getX() + 200.0f, plate.getY() + 4.0f, plate.getWidth() - 220.0f, 11.0f), yup::Justification::centerRight, 0.1f, 0.8f);
    static const char* rn[18][2] = { { "BALLAD", "" }, { "TANGO", "" }, { "ROCK", "" }, { "DIXIE", "" }, { "SAMBA", "" }, { "MARCH", "" },
                                     { "SWING", "" }, { "BOSSA", "NOVA" }, { "SOFT", "ROCK" }, { "COUNTRY", "" }, { "RHUMBA", "" }, { "DISCO", "" },
                                     { "SWING", "WALTZ" }, { "CHA CHA", "" }, { "POLKA", "" }, { "WALTZ", "" }, { "LATIN", "ROCK" }, { "METRO-", "NOME" } };
    for (int i = 0; i < 18; ++i)
    {
        const R l1 (rhythmLamps[i].getBounds().getCenterX() - 26.0f, genieBand[0].getBottom() + 1.2f, 52.0f, 7.2f);
        skin::text (g, rn[i][0], skin::sans (7.0f), l1, yup::Justification::center, 0.1f, 1.0f);
        if (*rn[i][1] != 0) skin::text (g, rn[i][1], skin::sans (7.0f), l1.translated (0.0f, 6.6f), yup::Justification::center, 0.1f, 1.0f);
    }
    static const char* gn[7][2] = { { "START", "" }, { "FOLLOW", "DAW" }, { "MUSIC", "CHORD SYS." }, { "PIANO", "" }, { "GUITAR", "" },
                                    { "BANJO", "" }, { "GENIE", "BASS" } };
    for (int i = 0; i < 7; ++i)
    {
        const R l1 (genieLamps[i].getBounds().getCenterX() - 28.0f, genieBand[1].getBottom() + 1.2f, 56.0f, 7.2f);
        skin::text (g, gn[i][0], skin::sans (7.0f), l1, yup::Justification::center, 0.1f, 1.0f);
        if (*gn[i][1] != 0) skin::text (g, gn[i][1], skin::sans (7.0f), l1.translated (0.0f, 6.6f), yup::Justification::center, 0.1f, 1.0f);
    }
    // ACCOMPANIMENT over Piano, Guitar, Banjo (on the metal between the two fields)
    {
        const float x0 = genieLamps[3].getBounds().getCenterX(), x1 = genieLamps[5].getBounds().getCenterX(), y = genieBand[1].getY() - 3.0f;
        const auto f = skin::sans (7.4f);
        const char* name = "ACCOMPANIMENT";
        const float tw = skin::textWidth (name, f, 0.12f) + 6.0f, mid = (x0 + x1) * 0.5f;
        g.setFillColor (ink);
        g.fillRect (R (x0, y, 0.9f, 3.0f));
        g.fillRect (R (x1 - 0.9f, y, 0.9f, 3.0f));
        g.fillRect (R (x0, y, mid - tw * 0.5f - x0, 0.9f));
        g.fillRect (R (mid + tw * 0.5f, y, x1 - mid - tw * 0.5f, 0.9f));
        skin::text (g, name, f, R (mid - tw * 0.5f, y - 3.6f, tw, 7.0f), yup::Justification::center, 0.12f, 1.0f);
    }
}

void LowreyAudioProcessorEditor::paintBrassPlate (yup::Graphics& g)
{
    const auto plate = brassPlate.reduced (0.0f, 2.0f);
    // the aluminium: bright brushed metal, lit from above
    paintBrushedMetal (g, plate, 1u);
    // a bright top edge, a shadowed bottom one, and the fine black line printed inside the edge
    g.setFillColor (yup::Colors::white.withAlpha (0.55f));
    g.fillRect (plate.withHeight (1.0f));
    g.setFillColor (yup::Colors::black.withAlpha (0.45f));
    g.fillRect (R (plate.getX(), plate.getBottom() - 1.0f, plate.getWidth(), 1.0f));
    {
        const auto line = plate.reduced (3.5f, 3.5f);
        g.setFillColor (yup::Color (0xff1b1a18));
        g.fillRect (line.withHeight (0.9f));
        g.fillRect (R (line.getX(), line.getBottom() - 0.9f, line.getWidth(), 0.9f));
        g.fillRect (line.withWidth (0.9f));
        g.fillRect (R (line.getRight() - 0.9f, line.getY(), 0.9f, line.getHeight()));
    }
    // the black fields behind the levers (strings' row, brass row), with a faint sheen at the top edge
    for (const auto* wp : { &stringBand, &brassWindows[0], &choirBand, &soloBand })
    {
        const auto& w = *wp;
        if (w.isEmpty()) continue;
        g.setFillColor (yup::Color (0xff141312));
        g.fillRect (w);
        g.setFillColor (yup::Colors::white.withAlpha (0.06f));
        g.fillRect (w.withHeight (w.getHeight() * 0.4f));
        g.setFillColor (yup::Colors::black.withAlpha (0.5f));
        g.fillRect (R (w.getX(), w.getBottom(), w.getWidth(), 0.8f));
    }
    for (int i = 1; i < 3; ++i)
    {
        const auto& w = brassWindows[i];
        if (w.isEmpty()) continue;
        paintBrushedMetal (g, w, (uint32_t) (i + 7));
    }

    // the synthesizer's strip (owner's Lowrey photo, 2026-12-22): a satin metal band set into the plate,
    // a black frame line, the groups' names printed over their faders, thin rules between the groups
    if (! synthBand.isEmpty())
    {
        const auto w = synthBand;
        g.setFillColor (yup::Colors::black.withAlpha (0.35f));
        g.fillRect (R (w.getX() - 1.0f, w.getY() - 1.0f, w.getWidth() + 2.0f, w.getHeight() + 2.0f));
        paintBrushedMetal (g, w, 23u);
        g.setFillColor (yup::Colors::black.withAlpha (0.10f));
        g.fillRect (w);
        g.setFillColor (yup::Colors::white.withAlpha (0.5f));
        g.fillRect (R (w.getX(), w.getBottom() - 1.0f, w.getWidth(), 1.0f));
        g.setFillColor (yup::Colors::black.withAlpha (0.4f));
        g.fillRect (w.withHeight (1.0f));
        static const char* gn[7] = { "OSCILLATOR", "FILTER", "FILTER ENVELOPE  (WOW)", "VOLUME ENVELOPE", "TREMOLO", "VIBRATO", "OUTPUT" };
        const yup::Color inkS (0xff1c1b19);
        for (int i = 0; i < 7; ++i)
        {
            const float x0 = synthGroupX[i], x1 = i < 6 ? synthGroupX[i + 1] - 16.0f : synthGroupX[7];
            const auto f = skin::sans (7.2f);
            const float tw = skin::textWidth (gn[i], f, 0.14f) + 8.0f, mid = (x0 + x1) * 0.5f, ty = w.getY() + 7.5f;
            g.setFillColor (inkS);
            skin::text (g, gn[i], f, R (mid - tw * 0.5f, ty - 4.0f, tw, 8.0f), yup::Justification::center, 0.14f, 1.0f);
            g.fillRect (R (x0, ty, std::max (0.0f, mid - tw * 0.5f - x0), 0.8f));
            g.fillRect (R (mid + tw * 0.5f, ty, std::max (0.0f, x1 - mid - tw * 0.5f), 0.8f));
            if (i > 0)
            {
                const float rx = std::floor (synthGroupX[i] - 8.0f) + 0.5f;
                g.setFillColor (inkS.withAlpha (0.45f));
                g.fillRect (R (rx - 0.4f, w.getY() + 4.0f, 0.8f, w.getHeight() - 8.0f));
            }
        }
        // the strip's name at its right end
        g.setFillColor (inkS);
        const R t (synthGroupX[7] + 8.0f, w.getY() + 4.0f, w.getRight() - synthGroupX[7] - 14.0f, w.getHeight() - 8.0f);
        if (t.getWidth() > 30.0f)
        {
            skin::text (g, "SYNTHESIZER", skin::serif (12.0f), t.withHeight (t.getHeight() * 0.55f), yup::Justification::centerBottom, 0.3f, 1.0f);
            skin::text (g, "SYMPHONIZER", skin::sans (6.6f), t.withTrimmedTop (t.getHeight() * 0.6f), yup::Justification::centerTop, 0.2f, 0.8f);
        }
    }

    const yup::Color ink (0xff1c1b19);
    // the plate's name, black italic on the metal above the first window
    {
        auto saved = g.saveState();
        const R t (stringBand.getX() + 4.0f, plate.getY() + 4.0f, 260.0f, 11.0f);
        g.addTransform (yup::AffineTransform::shearing (-0.2f, 0.0f).translated (0.2f * t.getCenterY(), 0.0f));
        g.setFillColor (ink);
        skin::text (g, "Symphonizers and Synthesizer", skin::serif (11.5f), t,
                    yup::Justification::centerLeft, 0.02f, 1.0f);
    }
    // a bracket over buttons a..b with its name in the middle (centres from cx)
    auto bracketOver = [&] (float x0, float x1, float y, const char* name)
    {
        const auto f = skin::sans (7.4f);
        const float tw = skin::textWidth (name, f, 0.12f) + 6.0f, mid = (x0 + x1) * 0.5f;
        g.setFillColor (ink);
        g.fillRect (R (x0, y, 0.9f, 3.0f));
        g.fillRect (R (x1 - 0.9f, y, 0.9f, 3.0f));
        g.fillRect (R (x0, y, mid - tw * 0.5f - x0, 0.9f));
        g.fillRect (R (mid + tw * 0.5f, y, x1 - mid - tw * 0.5f, 0.9f));
        skin::text (g, name, f, R (mid - tw * 0.5f, y - 3.6f, tw, 7.0f), yup::Justification::center, 0.12f, 1.0f);
    };
    // the Choir's row: its buttons' names under the field, its name on the field at the right
    {
        static const char* cn[3][2] = { { "UPPER", "CHOIR" }, { "LOWER", "CHOIR" }, { "SOLO", "VOICE" } };
        g.setFillColor (ink);
        for (int i = 0; i < 3; ++i)
        {
            const R l1 (choirLamps[i].getBounds().getCenterX() - 26.0f, choirBand.getBottom() + 1.2f, 52.0f, 7.2f);
            skin::text (g, cn[i][0], skin::sans (7.0f), l1, yup::Justification::center, 0.1f, 1.0f);
            skin::text (g, cn[i][1], skin::sans (7.0f), l1.translated (0.0f, 6.6f), yup::Justification::center, 0.1f, 1.0f);
        }
        g.setFillColor (yup::Color (0xffe9e4d6));
        const R t (choirLamps[2].getRight() + 30.0f, choirBand.getY(), choirBand.getRight() - choirLamps[2].getRight() - 50.0f, choirBand.getHeight());
        skin::text (g, "CHOIR", skin::serif (15.0f), t.withHeight (t.getHeight() * 0.62f), yup::Justification::centerBottom, 0.35f, 1.0f);
        skin::text (g, "SIX VOWELS, A NEW ONE ON EACH KEY  -  AFTER THE LOWREY D575 COTILLION", skin::sans (7.0f),
                    t.withTrimmedTop (t.getHeight() * 0.66f), yup::Justification::centerTop, 0.15f, 0.8f);
    }
    if (h25Model())
    {
        if (d575Model())
        {
            // the D575 face: ORCHESTRAL SYMPHONIZER over the nineteen presets; the names under them
            auto dc = [this] (int i) { return d575Lamps[i].getBounds().getCenterX(); };
            const float by = brassWindows[0].getY() + 1.5f;
            bracketOver (dc (1), dc (19), by - 4.5f, "ORCHESTRAL SYMPHONIZER");
            static const char* dn[22][2] = { { "CANCEL", "UPPER" }, { "HAWAI.", "GUITAR" }, { "HARPSI-", "CHORD" }, { "PIANO", "" },
                                             { "CLAVE-", "CIN" }, { "BANJO", "" }, { "XYLO./", "BELLS" }, { "GUITAR", "" },
                                             { "MANDO-", "LIN" }, { "HARM.", "2 2/3" }, { "HARM.", "4'" }, { "VIBES/", "MARIMBA" },
                                             { "TROM-", "BONE" }, { "POST", "HORN" }, { "TRUM-", "PET" }, { "CLARI-", "NET" },
                                             { "WOW", "" }, { "BAS-", "SOON" }, { "ACCOR-", "DION" }, { "FRENCH", "ACCORD." },
                                             { "REPEAT", "" }, { "ORCH.", "CHORUS" } };
            g.setFillColor (ink);
            for (int i = 0; i < 22; ++i)
            {
                const R l1 (dc (i) - 20.0f, brassWindows[0].getBottom() + 1.2f, 40.0f, 7.0f);
                skin::text (g, dn[i][0], skin::sans (6.2f), l1, yup::Justification::center, 0.04f, 1.0f);
                if (*dn[i][1] != 0) skin::text (g, dn[i][1], skin::sans (6.2f), l1.translated (0.0f, 6.2f), yup::Justification::center, 0.04f, 1.0f);
            }
            // the D575's own row: the Double Bass's name under its lamp
            {
                const float cx = soloLamps[9].getBounds().getCenterX();
                const R l1 (cx - 24.0f, soloBand.getBottom() + 1.2f, 48.0f, 7.2f);
                g.setFillColor (ink);
                skin::text (g, "DOUBLE", skin::sans (7.0f), l1, yup::Justification::center, 0.1f, 1.0f);
                skin::text (g, "BASS", skin::sans (7.0f), l1.translated (0.0f, 6.6f), yup::Justification::center, 0.1f, 1.0f);
            }
        }
        else
        {
            // the H25-4 face: ORCHESTRAL over the sixteen presets, OCTAVE over 8' and 16'; the names under them
            auto oc = [this] (int i) { return orchLamps[i].getBounds().getCenterX(); };
            const float by = brassWindows[0].getY() + 1.5f;
            bracketOver (oc (1), oc (16), by - 4.5f, "ORCHESTRAL SYMPHONIZER");
            bracketOver (oc (17), oc (18), by - 4.5f, "OCTAVE");
            static const char* on[20][2] = { { "CANCEL", "UPPER" }, { "GRAND", "PIANO" }, { "HONKY", "TONK" }, { "HARPSI-", "CHORD" },
                                             { "CLAVE-", "CIN" }, { "CLASSIC", "GUITAR" }, { "ELECTR.", "GUITAR" }, { "FRENCH", "HORN" },
                                             { "TROM-", "BONE" }, { "POST", "HORN" }, { "TRUM-", "PET" }, { "TRUMPET", "MUTE" },
                                             { "SAXO-", "PHONE" }, { "KRUMET", "HORN" }, { "OBOE", "" }, { "MANDO-", "LIN" },
                                             { "BANJO", "" }, { "8'", "" }, { "16'", "" }, { "TO", "LOWER" } };
            g.setFillColor (ink);
            for (int i = 0; i < 20; ++i)
            {
                const R l1 (oc (i) - 22.0f, brassWindows[0].getBottom() + 1.2f, 44.0f, 7.2f);
                skin::text (g, on[i][0], skin::sans (6.6f), l1, yup::Justification::center, 0.06f, 1.0f);
                if (*on[i][1] != 0) skin::text (g, on[i][1], skin::sans (6.6f), l1.translated (0.0f, 6.4f), yup::Justification::center, 0.06f, 1.0f);
            }
        }
    }
    else
    {
        auto centre = [this] (int i) { return brassLamps[i].getBounds().getCenterX(); };
        // brackets: SAXOPHONE (Flugel..Krumet) above, TUBA (Flugel..Cornet) and TRUMPET (Cornet..Post) below it
        auto bracket = [&] (int a, int b, float y, const char* name)
        {
            const float x0 = centre (a), x1 = centre (b);
            const auto f = skin::sans (7.4f);
            const float tw = skin::textWidth (name, f, 0.12f) + 6.0f, mid = (x0 + x1) * 0.5f;
            g.setFillColor (ink);
            g.fillRect (R (x0, y, 0.9f, 3.0f));
            g.fillRect (R (x1 - 0.9f, y, 0.9f, 3.0f));
            g.fillRect (R (x0, y, mid - tw * 0.5f - x0, 0.9f));
            g.fillRect (R (mid + tw * 0.5f, y, x1 - mid - tw * 0.5f, 0.9f));
            skin::text (g, name, f, R (mid - tw * 0.5f, y - 3.6f, tw, 7.0f), yup::Justification::center, 0.12f, 1.0f);
        };
        const float by = brassWindows[0].getY() + 1.5f;
        bracket (1, 3, by - 11.5f, "SAXOPHONE");
        bracket (1, 2, by - 4.5f, "TUBA");
        bracket (2, 4, by - 4.5f, "TRUMPET");
        static const char* names[6][2] = { { "CANCEL", "UPPER" }, { "FLUGEL", "HORN" }, { "CORNET", "" },
                                           { "KRUMET", "HORN" }, { "POST", "HORN" }, { "CANCEL", "PRESET" } };
        g.setFillColor (ink);
        for (int i = 0; i < 6; ++i)
        {
            const auto bb = brassLamps[i].getBounds();
            const R l1 (bb.getCenterX() - 26.0f, brassWindows[0].getBottom() + 1.2f, 52.0f, 7.2f);
            skin::text (g, names[i][0], skin::sans (7.0f), l1, yup::Justification::center, 0.1f, 1.0f);
            if (*names[i][1] != 0) skin::text (g, names[i][1], skin::sans (7.0f), l1.translated (0.0f, 6.6f), yup::Justification::center, 0.1f, 1.0f);
        }
    }

    if (symStrings())
    {
        // the strings' row: UPPER over Cello, Viola, Violina; LOWER over Viola, Violina
        auto sc = [this] (int i) { return strLamps[i].getBounds().getCenterX(); };
        const float sy = stringBand.getY() + 1.5f;
        bracketOver (sc (1), sc (3), sy - 4.5f, "UPPER");
        bracketOver (sc (4), sc (5), sy - 4.5f, "LOWER");
        static const char* sn[6][2] = { { "CANCEL", "LOWER" }, { "CELLO", "16'" }, { "VIOLA", "8'" },
                                        { "VIOLINA", "4'" }, { "VIOLA", "8'" }, { "VIOLINA", "4'" } };
        g.setFillColor (ink);
        for (int i = 0; i < 6; ++i)
        {
            const R l1 (sc (i) - 26.0f, stringBand.getBottom() + 1.2f, 52.0f, 7.2f);
            skin::text (g, sn[i][0], skin::sans (7.0f), l1, yup::Justification::center, 0.1f, 1.0f);
            skin::text (g, sn[i][1], skin::sans (7.0f), l1.translated (0.0f, 6.6f), yup::Justification::center, 0.1f, 1.0f);
        }
    }
    else   // the strings' row: KEYBOARD over the three strings, which keyboard each plays under it, the names
    {
        auto sc = [this] (int i) { return strLamps[i].getBounds().getCenterX(); };
        const float sy = stringBand.getY() + 1.5f;
        const float x0 = sc (1), x1 = sc (4), y = sy - 11.5f;
        const auto f = skin::sans (7.4f);
        const float tw = skin::textWidth ("STRING EFFECTS", f, 0.12f) + 6.0f, mid = (x0 + x1) * 0.5f;
        g.setFillColor (ink);
        g.fillRect (R (x0, y, 0.9f, 3.0f));
        g.fillRect (R (x1 - 0.9f, y, 0.9f, 3.0f));
        g.fillRect (R (x0, y, mid - tw * 0.5f - x0, 0.9f));
        g.fillRect (R (mid + tw * 0.5f, y, x1 - mid - tw * 0.5f, 0.9f));
        skin::text (g, "STRING EFFECTS", f, R (mid - tw * 0.5f, y - 3.6f, tw, 7.0f), yup::Justification::center, 0.12f, 1.0f);
        // the strings' keyboard switch, its name before it
        {
            const auto kb = keyboardSwitch.getBounds();
            const float kw = skin::textWidth ("STRINGS ON", f, 0.12f) + 8.0f;
            skin::text (g, "STRINGS ON", f, R (kb.getX() - kw, kb.getY(), kw, kb.getHeight()), yup::Justification::centerRight, 0.12f, 1.0f);
        }
        static const char* sn[6][2] = { { "CANCEL", "ORGAN" }, { "LOW", "" }, { "HIGH", "" },
                                        { "ENSEMBLE", "" }, { "TOUCH", "VIBRATO" }, { "CANCEL", "PRESET" } };
        for (int i = 0; i < 6; ++i)
        {
            const R l1 (sc (i) - 26.0f, stringBand.getBottom() + 1.2f, 52.0f, 7.2f);
            skin::text (g, sn[i][0], skin::sans (7.0f), l1, yup::Justification::center, 0.1f, 1.0f);
            if (*sn[i][1] != 0) skin::text (g, sn[i][1], skin::sans (7.0f), l1.translated (0.0f, 6.6f), yup::Justification::center, 0.1f, 1.0f);
        }
    }
}

yup::String LowreyAudioProcessorEditor::lcdLine (int which) const
{
    yup::StringArray on;
    auto isOn = [this] (const char* id) { return proc.getPlain (id) > 0.5f; };

    if (which == 0)
    {
        for (auto& t : kSwellTabs) { if (isOn (t.id)) on.add (tabName (t)); }
        if (isOn (kParamNazard)) on.add (tabName (kNazardTab));
        if (isOn (kParamKinura)) on.add (tabName (kKinuraTab));
    }
    if (which == 1)
    {
        for (auto& t : kEffectTabs) { if (isOn (t.id)) on.add (*t.up != 0 ? tabName (t) + " " + t.dn : tabName (t)); }
        if (isOn (kParamMarimbaRepeat)) on.add (tabName (kMarimbaRepeatTab));
        yup::StringArray brass;
        for (int v = 0; v < 4; ++v) if (isOn (kParamBrassVoiceIds[v])) brass.add (kBrassVoiceNames[v + 1]);
        if (! brass.isEmpty()) on.add ("Brass " + brass.joinIntoString (" + ") + (isOn (kParamBrassCancel) ? " Solo" : ""));
        yup::StringArray str;
        if (isOn (kParamStringLow)) str.add ("Low");
        if (isOn (kParamStringHigh)) str.add ("High");
        if (! str.isEmpty()) on.add ("Strings " + str.joinIntoString (" + ") + (isOn (kParamStringManual) ? " (upper)" : " (lower)")
                                     + (isOn (kParamStringChorus) ? " Ensemble" : ""));
    }
    if (which == 2)
        for (auto& t : kGreatTabs)
        {
            if (isAccompTab (t.id))
            {
                const int a = (int) std::lround (proc.getPlain (t.id));
                if (a > 0) on.add (tabName (t) + " " + (a == 1 ? t.up : t.dn));
            }
            else if (isOn (t.id)) on.add (tabName (t));
        }
    if (which == 3)
    {
        auto shortName = [] (const yup::String& n)
        {
            if (n.startsWith ("Swell to Great")) return yup::String ("S>G");
            if (n.startsWith ("Swell Trem")) return yup::String ("Sw Trem");
            if (n.startsWith ("Swell Cancel")) return yup::String ("Sw Cancel");
            if (n.startsWith ("Trem. Vibrato")) return yup::String ("Trem");
            if (n.startsWith ("Auto Orch.")) return yup::String ("AOC");
            return n;
        };
        for (auto& t : kRockerTabs)
        {
            if (pedalLevelOfTab (t.id) >= 0) continue;
            if (isOn (t.id)) on.add (*t.up != 0 ? shortName (unhyphenated (t.name)) + " " + t.dn : shortName (unhyphenated (t.name)));
        }
        if (isOn (kParamGlideWhole)) on.add ("Glide Whole");
        if (isOn (kParamChorus)) on.add ("Chorus");
        {
            const int ens = (int) std::lround (proc.getPlain (kParamEnsemble));
            if (ens > 0) on.add (ens == 2 ? "Celeste" : "Ensemble");
        }
        {
            // the stereo rockers away from the neutral (Both)
            static const char* who[4] = { "Swell", "Great", "Tibia", "Reeds" };
            const bool pan = (int) std::lround (proc.getPlain (kParamLeslieExt)) != kLeslieInternal;
            const char* ids[4] = { kParamStereoSwell, kParamStereoGreat, kParamStereoTibia, kParamStereoReed };
            const char* panIds[4] = { kParamPanSwell, kParamPanGreat, kParamPanTibia, kParamPanReed };
            for (int i = 0; i < 4; ++i)
            {
                const int v = (int) std::lround (proc.getPlain (pan ? panIds[i] : ids[i]));
                if (v == kStereoMain) on.add (yup::String (who[i]) + (pan ? " Left" : " Main"));
                else if (v == kStereoLeslie) on.add (yup::String (who[i]) + (pan ? " Right" : " Leslie"));
            }
        }
        if (isOn (kParamWowOn)) on.add (yup::String (isOn (kParamWowFull) ? "Wow Full" : "Wow") + (isOn (kParamWowHigh) ? " High" : ""));
        static const char* lv[] = { "Ped Soft", "Ped Med.", "Ped Full" };
        on.add (lv[yup::jlimit (0, 2, (int) std::lround (proc.getPlain (kParamPedLevel)))]);
        const int leslie = (int) std::lround (proc.getPlain (kParamLeslieExt));
        if (leslie == kLeslieInternal)
        {
            const int speed = (int) std::lround (proc.getPlain (kParamLeslieTrem));
            on.add (speed == kLeslieFast ? "Leslie Int. Fast" : (speed == kLeslieStop ? "Leslie Int. Stop" : "Leslie Int. Slow"));
        }
        else if (leslie == kLeslieLine) on.add ("Line Out");
    }
    return on.isEmpty() ? yup::String ("-") : on.joinIntoString (" . ");
}

yup::StringArray LowreyAudioProcessorEditor::lcdText() const
{
    yup::StringArray lines;
    if (splitPage && lcdMessage.isEmpty())
    {
        const bool onOff = proc.getPlain (kParamMidiLayout) >= 0.5f;
        const int at = proc.splitNote();
        const auto name = LowreyAudioProcessor::midiNoteName (at);
        lines.add ("KEYBOARD SPLIT");
        lines.add (onOff ? "< ON  >  one MIDI channel" : "< OFF >  ch 1 Swell, 2 Great, 3 Pedal");
        lines.add ("< " + name + " >  Swell from " + name + " up" + (onOff ? "" : " (when on)"));
        lines.add ("C2 - " + LowreyAudioProcessor::midiNoteName (at - 1));
        lines.add ("below C2");
        lines.add ("SPLIT: BACK");
        return lines;
    }
    yup::String head = lcdMessage, where;
    if (head.isEmpty())
    {
        head = proc.getPresetName() + (proc.isPresetModified() ? " *" : "");
        const int i = proc.getPresetIndex(), pos = proc.getMenuPosition();   // numbered in the order BROWSE shows
        const auto& list = proc.getPresetList();
        if (i >= 0 && pos >= 0) where = (list[(size_t) i].factory >= 0 ? "FACTORY " : "USER ") + yup::String (pos + 1) + "/" + yup::String ((int) list.size());
        else if (proc.getPresetFile() != yup::File()) where = "FILE";
    }
    lines.add (head);
    for (int i = 0; i < 4; ++i) lines.add (lcdLine (i));
    lines.add (where);
    return lines;
}

void LowreyAudioProcessorEditor::showNotice (const yup::String& text, int forMs)
{
    noticeText = text;
    noticeUntil = nowMs() + (yup::uint32) forMs;
    if (hovered == nullptr) placeBubble (display, noticeText);
}

void LowreyAudioProcessorEditor::placeBubble (const yup::Component& anchor, const yup::String& text)
{
    const float s = viewScale;
    const auto o = viewOrigin;
    const auto b = anchor.getBounds();
    const float w = 300.0f, h = 30.0f + 16.0f * std::floor (skin::textWidthOnce (text, skin::sans (13.0f, false)) / 270.0f)
                                      + 16.0f * (float) text.retainCharacters ("\n").length();
    float x = (b.getCenterX() + 18.0f) * s + o.getX(), yy = (b.getBottom() + 4.0f) * s + o.getY();
    if (x + w > getWidth()) x = (b.getCenterX() - 18.0f) * s + o.getX() - w;
    if (yy + h > getHeight()) yy = b.getY() * s + o.getY() - h - 4.0f;
    bubble.textToShow = text;
    bubble.setBounds (yup::jmax (0.0f, x), yup::jmax (0.0f, yy), w, h);
    bubble.setVisible (true);
    bubble.toFront (false);
    bubble.repaint();
}

void LowreyAudioProcessorEditor::hoverChanged (yup::Component* c, const yup::String& text, bool entered)
{
    if (entered) { hovered = c; hoveredText = text; hoverSince = nowMs(); }
    else if (hovered == c) { hovered = nullptr; bubble.setVisible (false); }
}

void LowreyAudioProcessorEditor::Bubble::paint (yup::Graphics& g)
{
    const auto r = getLocalBounds().reduced (1.0f);
    yup::Path p;
    p.addRoundedRectangle (r, 4.0f);
    g.setFillColor (yup::Color (0xfff3ecdc));
    g.fillPath (p);
    g.setStrokeColor (yup::Color (0xff8c8270));
    g.setStrokeWidth (1.0f);
    g.strokePath (p);
    g.setFillColor (sc::inkGreat);
    yup::StyledText st;
    {
        auto m = st.startUpdate();
        m.setMaxSize ({ r.getWidth() - 18.0f, 0.0f });
        m.setWrap (yup::StyledText::wrap);
        m.setVerticalAlign (yup::StyledText::middle);
        m.appendText (textToShow, skin::sans (13.0f, false));
    }
    g.fillFittedText (st, r.reduced (9.0f, 6.0f));
}

void LowreyAudioProcessorEditor::timerCallback()
{
    // the frame clock for the tab animations
    const double now = yup::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = lastFrame > 0.0 ? (float) yup::jlimit (0.0, 0.1, now - lastFrame) : 0.0f;
    lastFrame = now;

    dismissMenuOnForeignPress (now * 1000.0);

    if (testScaleTicks > 0 && --testScaleTicks == 0)
        if (const char* t = std::getenv ("SSO25_TEST_SCALE")) setScale ((float) std::atof (t));

    // tests only: where YUP thinks this window and the mouse are on screen (menus are hit-tested with these)
    if (testScreenPos && ++testScreenTicks % 30 == 0)
    {
        const auto at = getScreenPosition();
        const auto mouse = yup::Desktop::getInstance()->getCurrentMouseLocation();
        std::printf ("SSO25 screenpos window %.0f,%.0f mouse %.0f,%.0f\n", at.getX(), at.getY(), mouse.getX(), mouse.getY());
        std::fflush (stdout);
    }

    // the textures arrive from their thread: redraw the console once with them
    if (! texturesShown && skin::Textures::get().ready())
    {
        texturesShown = true;
        woodImage = skin::Textures::get().wood();     // copies share the pixels, not the GPU texture
        metalImage = skin::Textures::get().metal();
        background.repaint();
    }

    // MIDI learn feedback on the display
    const int learned = proc.takeLearnedKey();
    const int learning = proc.getMidiLearnParam();
    if (learned >= 0)
    {
        yup::String name;
        if (auto* prm = proc.paramAt (proc.getMidiMapParam (learned))) name = prm->getName();
        showLcdMessage ("LEARNED " + LowreyAudioProcessor::midiKeyName (learned) + " > " + name, 4000);
        showingLearn = false;
    }
    else if (learning >= 0)
    {
        if (auto* prm = proc.paramAt (learning)) lcdMessage = "MIDI LEARN " + prm->getName() + ": move a control";
        lcdMessageUntil = 0;
        showingLearn = true;
    }
    else if (showingLearn) { showLcdMessage ({}); showingLearn = false; }
    if (lcdMessageUntil != 0 && nowMs() > lcdMessageUntil) showLcdMessage ({});

    updateVu (vuUpper, proc.takeMeterUpper(), now, dt);
    updateVu (vuLower, proc.takeMeterLower(), now, dt);

    for (auto& t : tabs)
    {
        t->animate (dt);
        if (t->takeShadowChange()) tabShadows.repaint (t->getBounds().enlarged (8.0f, 10.0f));
    }
    // the faders follow their parameters (host automation, MIDI): repainted only when they moved
    for (auto* f : { &expressionFader, &masterFader, &driveFader, &repeatFader, &harpSpeedFader, &tremSpeedFader, &tremDepthFader, &brassVolumeFader, &chorusSpeedFader,
                     &wowAttackFader, &wowDecayFader, &strBassFader, &strTrebleFader, &strSustainFader, &strVolumeFader, &strAnimFader, &strBalanceFader, &strReverbFader,
                     &choirVolumeFader, &genieTempoFader, &genieVolumeFader, &genieBassVolumeFader, &d575SustainFader, &d575VibratoFader, &soloTuningFader, &soloTremSpeedFader, &soloTremDepthFader, &soloVolumeFader })
        if ((f->getValue && std::abs (f->getValue() - f->lastDrawn) > 1.0e-5f) || (f->isDisabled && f->isDisabled() != f->lastDisabled)
            || (f->title && f->title() != f->lastTitle))
            f->repaint();
    for (auto& f : synthFaders)
        if (f.isVisible() && f.getValue && std::abs (f.getValue() - f.lastDrawn) > 1.0e-5f) f.repaint();
    for (auto* w : { &synthWaveSw, &synthFilterSw, &synthModeSw, &synthManualSw })
        if (w->isVisible() && w->get && w->get() != w->lastDrawn) w->repaint();
    if (syncButton.isLatched() != syncButton.lastLatched) syncButton.repaint();
    if (symphButton.isLatched() != symphButton.lastLatched) symphButton.repaint();
    if (genieButton.isLatched() != genieButton.lastLatched) genieButton.repaint();
    for (auto& b : rhythmLamps) if (b.isVisible() && b.isLatched && b.isLatched() != b.lastLatched) { b.repaint(); genieGlow.repaint(); }
    for (auto& b : genieLamps) if (b.isVisible() && b.isLatched && b.isLatched() != b.lastLatched) { b.repaint(); genieGlow.repaint(); }
    if (keyboardSwitch.get && keyboardSwitch.get() != keyboardSwitch.lastDrawn) keyboardSwitch.repaint();
    for (auto& b : brassLamps) if (b.isLatched && b.isLatched() != b.lastLatched) { b.repaint(); brassGlow.repaint(); }
    for (auto& b : strLamps) if (b.isLatched && b.isLatched() != b.lastLatched) { b.repaint(); strGlow.repaint(); }
    for (auto& b : orchLamps) if (b.isVisible() && b.isLatched && b.isLatched() != b.lastLatched) { b.repaint(); orchGlow.repaint(); }
    for (auto& b : d575Lamps) if (b.isVisible() && b.isLatched && b.isLatched() != b.lastLatched) { b.repaint(); d575Glow.repaint(); }
    for (auto& b : soloLamps) if (b.isVisible() && b.isLatched && b.isLatched() != b.lastLatched) { b.repaint(); soloGlow.repaint(); }
    for (auto& b : choirLamps) if (b.isVisible() && b.isLatched && b.isLatched() != b.lastLatched) { b.repaint(); choirGlow.repaint(); choirVowels.repaint(); }
    if (choirVowels.isVisible() && proc.getChoirVowel() != choirVowelShown) choirVowels.repaint();
    // the Symphonizer section on/off: the plate leaves or joins the panel and the window follows
    // (the D575 face is one row taller: going to or from it resizes the window too)
    const bool heightChanged = (symphShown() ? 1 : 0) != shownPlate || ((genieShown() ? 1 : 0) != shownGenie && shownGenie >= 0)
                            || (symphShown() && plateFace >= 0 && (symphModel() == 2) != (plateFace == 2));
    if (heightChanged && shownPlate >= 0)
    {
        const float s = fitScale();
        layout();   // the textures already cover the tallest console (texH): no new ones
#if YUP_EMSCRIPTEN
        if (heldScale <= 0.0f) heldTop = viewOrigin.getY();
        heldScale = s;
        heldSize = getSize();
#else
        setSize (yup::Size<float> ((float) baseW * s, (float) baseH * s));
#endif
        resized();
        background.repaint();
        repaint();
    }
    // the Symphonizer model: the plate changes its face
    if (symphModel() != plateFace && plateFace >= 0)
    {
        layout();
        background.repaint();
        modelSwitch.repaint();
        for (auto& b : strLamps) b.repaint();
        strGlow.repaint();
    }
    if (modelSwitch.get && modelSwitch.get() != modelSwitch.lastDrawn) modelSwitch.repaint();
    // the strings' model: their row changes its face
    if ((symStrings() ? 1 : 0) != stringFace && stringFace >= 0 && symphShown())
    {
        layout();
        background.repaint();
        for (auto& b : strLamps) b.repaint();
        strGlow.repaint();
    }
    if (stringsSwitch.get && stringsSwitch.get() != stringsSwitch.lastDrawn) stringsSwitch.repaint();

    // the help bubble, after the pointer has rested on a control for a moment
    if (hovered != nullptr && (! bubble.isVisible() || bubble.textToShow == noticeText) && nowMs() - hoverSince > 900)
        placeBubble (*hovered, hoveredText);
    // a notice (where a preset was saved) stays a few seconds under the display
    if (noticeUntil != 0)
    {
        if (nowMs() > noticeUntil)
        {
            noticeUntil = 0;
            if (bubble.textToShow == noticeText) bubble.setVisible (false);
            noticeText = {};
        }
        else if (hovered == nullptr && ! bubble.isVisible())
            placeBubble (display, noticeText);
    }

    auto text = lcdText();
    const bool blink = std::fmod (now, 1.06) < 0.53;   // the cursor blinks about once a second
    if (text != lastLcd || blink != cursorOn) { lastLcd = std::move (text); cursorOn = blink; display.repaint(); }
}

void LowreyAudioProcessorEditor::paintBackground (yup::Graphics& g)
{
    const R all (0.0f, 0.0f, (float) baseW, (float) baseH);
    const R tex (0.0f, 0.0f, (float) baseW, (float) std::max (texH, baseH));   // the textures' own size, cropped by the window
    const bool haveTextures = texturesShown && woodImage.isValid() && metalImage.isValid();

    // cabinet wood
    if (haveTextures) g.drawImage (woodImage, tex);
    else skin::drawWoodFallback (g, all);
    skin::drawLacquer (g, all);

    // the wooden top rail keeps the name engraved in it (owner: the wood stays as it was)
    skin::drawEngraved (g, "SSO-25", { woodArea.getX() + 6.0f, woodArea.getY(), 150.0f, woodArea.getHeight() }, skin::sans (20.0f), yup::Justification::centerLeft, 0.42f);
    skin::drawEngraved (g, "derickgtwk", { woodArea.getX() + 139.0f, woodArea.getY() + 2.0f, 130.0f, woodArea.getHeight() }, skin::sans (10.0f, false), yup::Justification::centerLeft, 0.35f);

    const auto* metal = haveTextures ? &metalImage : nullptr;
    skin::drawPanel (g, panelUpper, metal, tex);
    skin::drawPanel (g, panelLower, metal, tex);

    // the hardware strip is bent back from the stop panel, tilted towards the player and the
    // light: a touch brighter, fading toward the fold, and the fold itself a dark crease with
    // a lit edge and the strip's shadow falling on the upright panel below (owner, 2026-12-17)
    {
        const R tilt (panelUpper.getX(), panelUpper.getY(), panelUpper.getWidth(), dims::stripH);
        yup::Path plate;
        plate.addRoundedRectangle (panelUpper, 4.0f);
        auto saved = g.saveState();
        g.setClipPath (plate);
        g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.075f), tilt.getY(), yup::Colors::white.withAlpha (0.025f), tilt.getBottom()));
        g.fillRect (tilt);
        const float fy = std::floor (tilt.getBottom());
        g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.55f), fy + 1.0f, yup::Colors::black.withAlpha (0.0f), fy + 9.0f));
        g.fillRect ({ tilt.getX(), fy + 1.0f, tilt.getWidth(), 8.0f });
        g.setFillColor (yup::Colors::black.withAlpha (0.8f));
        g.fillRect ({ tilt.getX(), fy - 1.0f, tilt.getWidth(), 1.0f });
        yup::ColorGradient edge (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.08f), tilt.getX(), 0.0f, 0.0f),
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.30f), tilt.getX() + tilt.getWidth() * 0.3f, 0.0f, 0.3f),
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.18f), tilt.getX() + tilt.getWidth() * 0.7f, 0.0f, 0.7f),
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.06f), tilt.getRight(), 0.0f, 1.0f) });
        g.setFillColorGradient (edge);
        g.fillRect ({ tilt.getX(), fy, tilt.getWidth(), 1.0f });
    }

    // the hardware strip at the top of the metal: TEMPO over SYNC (the levers print their own
    // names; the SWELL title rule parts the strip from the stops)
    {
        g.setFillColor (sc::silk);
        skin::text (g, "TEMPO", skin::sans (8.4f), syncLabel, yup::Justification::centerTop, 0.3f, 1.0f);
    }
    if (shownPlate == 1) paintBrassPlate (g);
    if (shownGenie == 1) paintGeniePlate (g);
    skin::drawKeySlip (g, keySlipArea, "derickgtwk");

    for (auto* s : { &swell, &effects, &great, &vibGlide, &controls })
    {
        skin::drawSilk (g, s->silk, s->area.withHeight (dims::silkH), s == &great ? keySlipArea : R());
        for (auto& grp : s->groups)
        {
            g.setFillColor (sc::silk.withAlpha (0.9f));
            skin::text (g, grp.label, skin::sans (9.2f, false), { grp.rail.getX() + 3.0f, grp.rail.getY() - dims::footH - 3.0f, grp.rail.getWidth() + 200.0f, dims::footH },
                        yup::Justification::bottomLeft, 0.14f, 1.0f);
            // The dark slot round the tabs (owner, 2026-12-21): none round the stop tabs, which
            // stand straight on the metal and cast their own shadow on it; round the rockers it
            // stays, about half as wide on every side (its outline hugs the tablets closer).
            const bool rockers = s == &vibGlide || s == &controls;
            if (! rockers && ! grp.tabs.empty())
            {
                // the black rail the stop tabs come out from under (Lincolnwood photos): a block across
                // the group at the tablets' upper end, its lower lip catching a little light
                auto tabs = grp.tabs.front()->getBounds();
                for (auto* t : grp.tabs) tabs = tabs.unionWith (t->getBounds());
                const R railBlock (tabs.getX() - 0.5f, tabs.getY() - 0.5f, tabs.getWidth() + 1.0f, 9.0f);   // behind the tablets' upper ends, 1.5 showing above them
                g.setFillColor (yup::Color (0xff070707));
                g.fillRoundedRect (railBlock, 1.0f);
                g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.0f), railBlock.getY(), yup::Colors::white.withAlpha (0.10f), railBlock.getBottom()));
                g.fillRect (railBlock.reduced (1.0f, 0.0f).withTrimmedTop (railBlock.getHeight() - 1.2f));
            }
            if (rockers && ! grp.tabs.empty())
            {
                // the tablets: 1 unit in from their bounds at the sides, 1.5 at the top, 3.5 at the bottom
                auto tablets = grp.tabs.front()->getBounds();
                for (auto* t : grp.tabs) tablets = tablets.unionWith (t->getBounds());
                tablets = skin::edges (tablets.getX() + 1.0f, tablets.getY() + 1.5f, tablets.getRight() - 1.0f, tablets.getBottom() - 3.5f);
                const auto& r = grp.rail;   // as wide again round them as the old slot, halved
                skin::drawSlot (g, skin::edges (tablets.getX() - 0.5f * (tablets.getX() - r.getX()), tablets.getY() - 0.5f * (tablets.getY() - r.getY()),
                                                tablets.getRight() + 0.5f * (r.getRight() - tablets.getRight()), tablets.getBottom() + 0.5f * (r.getBottom() - tablets.getBottom())));
            }
        }
    }

    // preset box
    skin::drawSilk (g, "PRESETS", presetArea.withHeight (dims::silkH));
    const auto box = presetBox;
    // the preset section is a glossy black plastic insert set into a cut-out in the metal
    // (owner: it read as a flat matte patch; the photo shows a polished black strip)
    {
        // the cut-out: a dark gap all round, its far (lower) metal lip catching the light
        const auto cut = box.enlarged (2.2f);
        g.setFillColor (yup::Colors::black);
        g.fillRoundedRect (cut, 5.5f);
        g.setStrokeColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.6f), cut.getY(), yup::Colors::white.withAlpha (0.16f), cut.getBottom()));
        g.setStrokeWidth (1.0f);
        g.strokeRoundedRect (cut.enlarged (0.6f), 6.0f);

        // the insert itself: deep black, a touch lighter at the top where it faces the room
        yup::Path insert;
        insert.addRoundedRectangle (box, 4.0f);
        g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (yup::Color (0xff1c1c1e), 0.0f, box.getY(), 0.0f),
            yup::ColorGradient::ColorStop (yup::Color (0xff0d0d0e), 0.0f, box.getY() + box.getHeight() * 0.45f, 0.45f),
            yup::ColorGradient::ColorStop (yup::Color (0xff060606), 0.0f, box.getBottom(), 1.0f) }));
        g.fillPath (insert);

        auto saved = g.saveState();
        g.setClipPath (insert);
        // polished plastic: a broad soft reflection of the room across the upper part,
        // brighter toward the left where the light comes from, no hard edges
        const float y0 = box.getY() + box.getHeight() * 0.04f, ym = box.getY() + box.getHeight() * 0.20f, y1 = box.getY() + box.getHeight() * 0.48f;
        g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.0f), 0.0f, y0, 0.0f),
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.075f), 0.0f, ym, 0.35f),
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.0f), 0.0f, y1, 1.0f) }));
        g.fillRect ({ box.getX(), y0, box.getWidth(), y1 - y0 });
        g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (0.05f), box.getX() + box.getWidth() * 0.12f, ym,
                                                    yup::Colors::white.withAlpha (0.0f), box.getX() + box.getWidth() * 0.55f, ym,
                                                    yup::ColorGradient::Radial));
        g.fillRect (box);
        // a faint second reflection low down, the floor's light
        const float f0 = box.getBottom() - box.getHeight() * 0.22f, f1 = box.getBottom() - 1.0f;
        g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.0f), f0, yup::Colors::white.withAlpha (0.035f), f1));
        g.fillRect ({ box.getX(), f0, box.getWidth(), f1 - f0 });
    }
    // the insert's rounded front edge: lit along the top, a fine dark line at the bottom
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.10f), box.getX(), 0.0f, 0.0f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.28f), box.getX() + box.getWidth() * 0.25f, 0.0f, 0.25f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.08f), box.getRight(), 0.0f, 1.0f) }));
    g.fillRect ({ box.getX() + 4.0f, box.getY() + 0.6f, box.getWidth() - 8.0f, 0.9f });
    g.setStrokeColor (yup::Colors::white.withAlpha (0.07f));
    g.setStrokeWidth (0.8f);
    g.strokeRoundedRect (box.reduced (0.4f), 4.0f);
}

// ------------------------------------------------------------------------------- VU meters

namespace vu
{
// 20 LEDs, 3 dB apart, from -39 dB to +18 dB of the manual's level at the pre-amp (1.0 = 0 dB): one
// soft flute note lights about five, a full registration reaches the red, where the tube amp
// compresses hard (measured with the engine, 2026-12-17)
constexpr int kLeds = 20;
constexpr float kBottomDb = -39.0f, kStepDb = 3.0f;
constexpr float kFallDbPerSec = 26.0f, kPeakHoldSec = 1.2f, kPeakFallDbPerSec = 18.0f;
inline int ledsFor (float db) { return yup::jlimit (0, kLeds, (int) std::floor ((db - kBottomDb) / kStepDb) + 1); }
inline yup::Color ledColour (int i)
{
    if (i >= 17) return yup::Color (0xffff3a24);   // +9 dB and up: red
    if (i >= 13) return yup::Color (0xffffb21e);   // 0 to +9 dB: amber
    return yup::Color (0xff52f05a);                // green
}
} // namespace vu

void LowreyAudioProcessorEditor::updateVu (VuMeter& m, float peak, double now, float dt)
{
    const float db = peak > 1.0e-6f ? 20.0f * std::log10 (peak) : -120.0f;
    m.levelDb = yup::jmax (db, m.levelDb - vu::kFallDbPerSec * dt);
    if (db >= m.peakDb) { m.peakDb = db; m.peakUntil = now + vu::kPeakHoldSec; }
    else if (now > m.peakUntil) m.peakDb = yup::jmax (m.levelDb, m.peakDb - vu::kPeakFallDbPerSec * dt);
    const int lit = vu::ledsFor (m.levelDb);
    const int peakSeg = m.peakDb > vu::kBottomDb ? vu::ledsFor (m.peakDb) - 1 : -1;
    if (lit != m.lit || peakSeg != m.peakSeg) { m.lit = lit; m.peakSeg = peakSeg; m.repaint(); }
}

// A small display window like the preset display: black bezel, dark glass, the manual's name in
// the display's amber and a row of LEDs that glow when lit and show faintly when dark.
void LowreyAudioProcessorEditor::paintVu (yup::Graphics& g, const VuMeter& m)
{
    const R all (0.0f, 0.0f, m.getWidth(), m.getHeight());
    const auto r = all.reduced (1.5f);
    g.setFillColor (yup::Color (0xff020202));
    g.fillRoundedRect (all, 3.5f);
    skin::drawCrtScreen (g, r, 4.0f);

    auto inner = r.reduced (5.0f, 2.5f);
    g.setFillColor (sc::lcdDim);
    skin::text (g, m.which == 0 ? "UPPER" : "LOWER", skin::mono (8.0f), inner.removeFromLeft (30.0f), yup::Justification::centerLeft, 0.0f, 1.0f);
    inner.removeFromLeft (2.0f);

    const float gap = 1.6f;
    const float w = (inner.getWidth() - gap * (float) (vu::kLeds - 1)) / (float) vu::kLeds;
    const float h = yup::jmin (inner.getHeight(), 7.0f);
    const float y = inner.getCenterY() - h * 0.5f;
    for (int i = 0; i < vu::kLeds; ++i)
    {
        const R led (inner.getX() + (float) i * (w + gap), y, w, h);
        const auto c = vu::ledColour (i);
        const bool on = i < m.lit || i == m.peakSeg;
        if (on)
        {
            for (float e : { 3.0f, 2.0f, 1.1f })                // bloom on the glass
            {
                g.setFillColor (c.withAlpha (0.12f));
                g.fillRoundedRect (led.enlarged (e), 1.0f + e);
            }
            g.setFillColorGradient (skin::vgrad (skin::brighter (c, 0.35f), led.getY(), c, led.getBottom()));
            g.fillRoundedRect (led, 1.0f);
        }
        else
        {
            g.setFillColor (skin::mix (c, yup::Colors::black, 0.82f));
            g.fillRoundedRect (led, 1.0f);
        }
    }

    // the same tube glass as the preset display
    skin::drawCrtGlass (g, r, 4.0f);
}

void LowreyAudioProcessorEditor::paintDisplay (yup::Graphics& g)
{
    // an old computer's screen in its beige case (owner's photo, 2026-12-17): flat glass sunk in
    // the plastic, glowing orange (gas plasma) or green (phosphor), the top line in inverse video (lit bar, dark letters)
    const auto outer = R (0.5f, 0.5f, lcdArea.getWidth() + 5.0f, lcdArea.getHeight() + 5.0f);
    const auto r = outer.reduced (9.0f, 7.5f);
    constexpr float tubeRadius = 3.0f;
    skin::drawBeigeBezel (g, outer, r, 5.0f);
    skin::drawCrtScreen (g, r, tubeRadius);

    auto text = r.reduced (6.0f, 3.0f);
    const float lineH = text.getHeight() / 5.0f;
    const auto font = skin::mono (11.5f);
    static const char* labels[] = { "SWL", "EFX", "GRT", "CTL" };
    const auto L = yup::Justification::centerLeft;

    // phosphor: a soft glow under each lit line, then the line itself
    // (the beam blooms: the glow spreads around each letter, wider than on an LCD)
    auto glowLine = [&g, &font, L] (const yup::String& s, R row)
    {
        // wide, faint halo: the beam bleeds into the phosphor around each letter
        g.setFillColor (sc::lcd.withAlpha (0.075f));
        for (float dx : { -2.6f, -1.3f, 1.3f, 2.6f })
            for (float dy : { -1.6f, 0.0f, 1.6f })
                skin::text (g, s, font, { row.getX() + dx, row.getY() + dy, row.getWidth(), row.getHeight() }, L, 0.0f, 1.0f);
        // tighter bloom, a little smeared to the right as the beam sweeps
        g.setFillColor (sc::lcd.withAlpha (0.16f));
        for (float dx : { -0.8f, 0.8f, 1.6f })
            skin::text (g, s, font, { row.getX() + dx, row.getY(), row.getWidth(), row.getHeight() }, L, 0.0f, 1.0f);
        for (float dy : { -0.7f, 0.7f })
            skin::text (g, s, font, { row.getX(), row.getY() + dy, row.getWidth(), row.getHeight() }, L, 0.0f, 1.0f);
        // the hot core: brighter, almost white-green where the beam is strongest
        g.setFillColor (sc::lcd);
        skin::text (g, s, font, row, L, 0.0f, 1.0f);
        g.setFillColor (skin::mix (sc::lcd, yup::Colors::white, 0.30f).withAlpha (0.40f));
        skin::text (g, s, font, row, L, 0.0f, 1.0f);
    };
    auto clipped = [&font] (const yup::String& s, float width) { return skin::fitText (s, font, width); };

    {
        auto saved = g.saveState();
        g.setClipPath (r.reduced (2.0f, 1.0f));
        for (int i = 0; i < lastLcd.size() && i < 5; ++i)
        {
            auto row = text.removeFromTop (lineH);
            if (i == 0)
            {
                // inverse video, as the title bar of those screens: the whole bar glows,
                // the letters are the dark glass showing through
                const R bar (r.getX() + 3.0f, row.getY() + 0.5f, r.getWidth() - 6.0f, row.getHeight() - 1.5f);
                for (float e : { 4.0f, 2.8f, 1.8f, 0.9f })
                {
                    g.setFillColor (sc::lcd.withAlpha (0.07f));
                    g.fillRoundedRect (bar.enlarged (e), 1.0f + e);
                }
                g.setFillColor (sc::lcd);
                g.fillRoundedRect (bar, 1.0f);
                // hotter in the middle of the bar, where the beam dwells
                g.setFillColorGradient (skin::vgrad (skin::mix (sc::lcd, yup::Colors::white, 0.35f).withAlpha (0.0f), bar.getY(),
                                                     skin::mix (sc::lcd, yup::Colors::white, 0.35f).withAlpha (0.45f), bar.getCenterY()));
                g.fillRect ({ bar.getX() + 1.0f, bar.getY(), bar.getWidth() - 2.0f, bar.getHeight() * 0.5f });
                g.setFillColorGradient (skin::vgrad (skin::mix (sc::lcd, yup::Colors::white, 0.35f).withAlpha (0.45f), bar.getCenterY(),
                                                     skin::mix (sc::lcd, yup::Colors::white, 0.35f).withAlpha (0.0f), bar.getBottom()));
                g.fillRect ({ bar.getX() + 1.0f, bar.getCenterY(), bar.getWidth() - 2.0f, bar.getHeight() * 0.5f });
                const auto ink = sc::lcdBg;
                if (lastLcd.size() > 5 && lastLcd[5].isNotEmpty())
                {
                    const auto small = skin::mono (9.5f);
                    const float w = skin::textWidth (lastLcd[5], small) + 4.0f;
                    g.setFillColor (ink.withAlpha (0.72f));
                    skin::text (g, lastLcd[5], small, row.removeFromRight (w), yup::Justification::centerRight, 0.0f, 1.0f);
                    row.removeFromRight (8.0f);
                }
                const auto head = clipped (lastLcd[0], row.getWidth() - 10.0f);
                g.setFillColor (ink);
                skin::text (g, head, font, row, L, 0.0f, 1.0f);
                // the lit phosphor around them bleeds into the dark letters: soft edges
                g.setFillColor (sc::lcd.withAlpha (0.22f));
                for (float dx : { -0.6f, 0.6f })
                    skin::text (g, head, font, { row.getX() + dx, row.getY(), row.getWidth(), row.getHeight() }, L, 0.0f, 1.0f);
                // the blinking block cursor, dark on the lit bar
                if (cursorOn)
                {
                    const float cx = row.getX() + skin::textWidth (head, font) + 5.0f;
                    g.setFillColor (ink);
                    g.fillRect (R (cx, row.getCenterY() - 5.5f, 7.0f, 11.0f));
                }
                continue;
            }
            g.setFillColor (sc::lcdDim);
            static const char* splitLabels[] = { "SPL", "AT", "GRT", "PED" };
            skin::text (g, (splitPage && lcdMessage.isEmpty() ? splitLabels : labels)[i - 1], font, row.removeFromLeft (34.0f), L, 0.0f, 1.0f);
            glowLine (clipped (lastLcd[i], row.getWidth()), row);
        }
    }

    skin::drawCrtGlass (g, r, tubeRadius);
}
