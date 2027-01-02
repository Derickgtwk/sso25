#include "PluginEditor.h"
#include "DiagLog.h"
#include "HelpTexts.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <string_view>
#include <utility>
#if YUP_EMSCRIPTEN
#include <emscripten.h>
#endif

using namespace lowrey;
namespace sc = skin::colours;
using R = yup::Rectangle<float>;

namespace dims
{
// Same console as the JUCE version: tabs and rails keep their size, everything is in base units.
constexpr float kShoeW = 64;                           // the pedal's shoe
constexpr float kPedalW = 162, kPaddleW = 46, kPaddleNameH = 17;   // the expression pedal with its side switches
constexpr float stopW = 42, stopH = 98, rockW = 42, rockH = 80;
constexpr float railGap = 2, railPadX = 3, railPadTop = 3, railPadBottom = 4;
constexpr float groupGap = 8, rowGap = 4, stopGap = 2, rockGap = 8, silkH = 12, silkGap = 2, footH = 11, colGap = 12;
constexpr float panelPadX = 14, panelPadTop = 5, panelPadBottom = 7;
constexpr float frameX = 14, frameTop = 5, woodH = 36, frameBottom = 12, panelGap = 8;
constexpr float stripH = 40; // the hardware strip at the top of the upper metal panel
constexpr float kGroupFieldW = 50;   // the Leslie's MODE field, about a tab wide (owner, 2026-12-30)
constexpr float kGroupFaderGap = 5;   // the small faders beside a group's rockers (the Wow Wow's)
// the Symphonizer plate under the strip (owner, 2026-12-25: the strings and the Choir built into the synthesizer's
// panel, compact and nothing small): two rows of modules on one grid, every fader with the same large cap
// 2027-01-02, his: the MX-1's look for it, one block of one colour for each instrument, drawn on a sheet of 1190 by 284 that is
// fitted to the panel's width
constexpr float kPlateW = 1190, kPlateSheetH = 284, kSynthH = 280;
constexpr float kPlateText = 1.27f;   // the names of its fields against the panel's
constexpr float keySlipH = 16; // the name printed on the Great's title rule, between the manuals
constexpr float kGlassFrame = 0.53f;   // the MX-1's white frame stands this far down its tabs
constexpr float tabMoveSeconds = 0.085f; // how long a tab takes to tip over
} // namespace dims

namespace
{
// the plate's blocks and their colours: the MX-1's four, and violet for the Choir, which it does not have
enum PlateBlock { kStringsBlock, kChoirBlock, kSoloBlock, kOrchestralBlock, kCustomBlock };
const yup::Color kBlockColours[] = { yup::Color (0xfff2d21f), yup::Color (0xff7d57c2), yup::Color (0xff1fa655), yup::Color (0xffe0262c), yup::Color (0xff2f7fd6) };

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
        case TabColour::Gold: return { yup::Color (0xffe2b022), yup::Color (0xff3a2410), 0.6f };   // dark brown lettering on the yellow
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

// The MX-1's plastics (owner's photos, 2027-01-02): the flutes clear, the reeds red, the strings and the effect voices yellow, what shapes
// the notes green, the presets and percussions blue (here the Solo tabs, the couplers and the Wow Wow), the volumes and the pedals smoke, the AOC purple.
enum class Glass { Clear, Red, Yellow, Green, Blue, Smoke, Purple };
Glass glassOf (const char* id)
{
    const std::string_view t (id);
    auto has = [t] (std::initializer_list<const char*> words) { for (auto* w : words) if (t.find (w) != t.npos) return true; return false; };
    if (has ({ "aoc" })) return Glass::Purple;
    if (has ({ "ped_", "_vol_", "accomp_level", "accomp8" })) return Glass::Smoke;
    if (has ({ "sust", "attack", "glide", "vib_", "repeat" })) return Glass::Green;
    if (has ({ "ens_reed", "pan_reed", "stereo_reed", "chorus" }) || t == "ensemble") return Glass::Red;
    if (has ({ "flute", "piccolo", "quint", "tonecolor", "nazard", "tibia", "melodia", "pan_", "stereo_", "leslie", "brilliance" })) return Glass::Clear;
    if (has ({ "solo", "s2g", "swell_", "wow", "percussion", "chiff", "ensemble_manual" })) return Glass::Blue;
    if (has ({ "fx_", "string", "cello", "viola" })) return Glass::Yellow;
    return Glass::Red;
}
yup::Color glassColour (const char* id)
{
    switch (glassOf (id))
    {
        case Glass::Clear:  return yup::Color (0xff8d8c86);
        case Glass::Red:    return yup::Color (0xff9c1526);
        case Glass::Yellow: return yup::Color (0xffb3a00c);
        case Glass::Green:  return yup::Color (0xff0b8a52);
        case Glass::Blue:   return yup::Color (0xff1d45a6);
        case Glass::Smoke:  return yup::Color (0xff4a4b4f);
        case Glass::Purple: break;
    }
    return yup::Color (0xff5a2a7c);
}
bool glassIsPale (const char* id) { const auto c = glassOf (id); return c == Glass::Clear || c == Glass::Yellow || c == Glass::Smoke; }
yup::Color glassLight (const char* id)   // what its lamp, a warm bulb, looks like through it
{
    switch (glassOf (id))
    {
        case Glass::Clear:  return yup::Color (0xfffff0cf);
        case Glass::Red:    return yup::Color (0xffff4a3c);
        case Glass::Yellow: return yup::Color (0xffffe94a);
        case Glass::Green:  return yup::Color (0xff3df08c);
        case Glass::Blue:   return yup::Color (0xff5b93ff);
        case Glass::Smoke:  return yup::Color (0xffd9c9a6);
        case Glass::Purple: break;
    }
    return yup::Color (0xffc77bff);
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

// Ctrl, or Cmd on the Mac (YUP's isCommandDown() is the Windows key on the other systems)
bool isCtrlOrCmd (const yup::KeyModifiers& m)
{
#if YUP_MAC
    return m.isCommandDown();
#else
    return m.isControlDown();
#endif
}

yup::uint32 nowMs() { return yup::Time::getMillisecondCounter(); }
} // namespace

// ===================================================================================== TabButton

TabButton::TabButton (const TabDef& d, bool isRocker, bool isEffect, bool isGreat)
    : sweepsWithRockers (isRocker), def (d), rocker (isRocker), effect (isEffect), great (isGreat)
{
    setTitle (tabName (d));
    setPaintMargin (3.0f, 3.0f, 3.0f, 6.0f); // room for the soft shadows
    // every tab is new and clean, none yellowed with age (owner, 2026-12-17)
    age = 0.0f;
}

bool TabButton::litIn (int mode) const
{
    if (! threeWay) return rocker || *def.up != 0 ? mode == 1 : mode == 2;
    const int state = rocker ? mode : mode == 0 ? 0 : mode == -1 ? 1 : 2;
    // one that rests in its middle (Stop, Centre, Both) is dark there; the others at the top
    const auto* w = words();
    const yup::String middle (w != nullptr ? w[1] : "");
    return state != (middle == "Stop" || middle == "Centre" || middle == "Both" ? 1 : 0);
}

float TabButton::glowNow() const
{
    const float t = progress * progress * (3.0f - 2.0f * progress);
    return (litIn (fromMode) ? 1.0f - t : 0.0f) + (litIn (shownMode) ? t : 0.0f);
}

yup::Font TabButton::letters (float height) const { return glass ? skin::serifItalic (height * 1.22f) : skin::sans (height); }
yup::String TabButton::printed (const yup::String& s) const { return glass ? s : s.toUpperCase(); }

void TabButton::paintGlass (yup::Graphics& g, const yup::Path& shape, R face, float glow, float topIn, float bottomIn)
{
    const auto c = glassColour (def.id), light = glassLight (def.id);
    const auto black = yup::Colors::black, white = yup::Colors::white;
    const float x0 = face.getX(), y0 = face.getY(), w = face.getWidth(), h = face.getHeight(), y1 = face.getBottom(), cx = face.getCenterX();
    auto stop = [y0, h] (yup::Color k, float at) { return yup::ColorGradient::ColorStop (k, 0.0f, y0 + h * at, at); };
    // behind the plastic is the black console: dark where it is thin, its own colour where light gathers, in the thick lower end
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        stop (skin::mix (c, white, 0.20f), 0.0f), stop (skin::mix (c, black, 0.42f), 0.15f), stop (skin::mix (c, black, 0.66f), 0.50f),
        stop (skin::mix (c, black, 0.56f), 0.58f), stop (skin::mix (c, black, 0.30f), 0.88f), stop (skin::mix (c, white, 0.12f), 1.0f) }));
    g.fillPath (shape);
    {
        auto saved = g.saveState();
        g.setClipPath (shape);
        // the lamp, under the lettering: it fills the plastic and fades towards the ends
        if (glow > 0.001f)
        {
            g.setFillColor (light.withAlpha (0.24f * glow));
            g.fillRect (face);
            const float ly = y0 + h * 0.34f;
            g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Radial, {
                yup::ColorGradient::ColorStop (skin::mix (light, white, 0.45f).withAlpha (0.96f * glow), cx, ly, 0.0f),
                yup::ColorGradient::ColorStop (light.withAlpha (0.74f * glow), cx, ly + h * 0.25f, 0.45f),
                yup::ColorGradient::ColorStop (light.withAlpha (0.0f), cx, ly + h * 0.56f, 1.0f) }));
            g.fillRect (face);
        }
        // the frame printed on the console goes on behind a hanging tab and shows through it
        if (! rocker)
        {
            const float fy = getHeight() * dims::kGlassFrame;
            g.setFillColor (skin::mix (skin::mix (c, light, glow), white, 0.55f).withAlpha (0.75f));
            g.fillRect (R (x0, fy - 0.8f, w, 1.6f));
            g.setFillColor (black.withAlpha (0.28f * (1.0f - 0.7f * glow)));
            g.fillRect (R (x0, fy + 0.8f, w, 1.2f));
        }
        // the ground upper edge, where it hangs in the slot, with the notch of its spring
        const float cap = h * 0.085f;
        g.setFillColorGradient (skin::vgrad (white.withAlpha (0.34f), y0, white.withAlpha (0.10f), y0 + cap));
        g.fillRect (R (x0, y0, w, cap));
        g.setFillColor (black.withAlpha (0.30f));
        g.fillRect (R (x0, y0 + cap, w, 0.8f));
        if (! rocker) g.fillRect (R (cx - 3.0f, y0 + cap * 0.25f, 6.0f, cap * 0.5f));
        // an end that is tipped in lies in the console's shade, less so with the light on
        const float shade = 0.60f * (1.0f - (glassIsPale (def.id) ? 0.80f : 0.55f) * glow);   // (dark letters stand on the pale ones)
        if (topIn > 0.001f)
        {
            g.setFillColorGradient (skin::vgrad (black.withAlpha (shade * topIn), y0, black.withAlpha (0.0f), y0 + h * 0.45f));
            g.fillRect (R (x0, y0, w, h * 0.45f));
        }
        if (bottomIn > 0.001f)
        {
            g.setFillColorGradient (skin::vgrad (black.withAlpha (0.0f), y1 - h * 0.42f, black.withAlpha (shade * bottomIn), y1));
            g.fillRect (R (x0, y1 - h * 0.42f, w, h * 0.42f));
        }
        // polished: a clear-cut reflection of the window on the upper part, and the long edges
        g.setFillColorGradient (skin::vgrad (white.withAlpha (0.20f), y0 + cap, white.withAlpha (0.03f), y0 + h * 0.44f));
        g.fillRect (R (x0 + w * 0.07f, y0 + cap + 1.0f, w * 0.86f, h * 0.44f - cap));
        const float ew = yup::jmax (2.0f, w * 0.07f);
        g.setFillColorGradient (yup::ColorGradient (white.withAlpha (0.42f), x0, 0.0f, white.withAlpha (0.0f), x0 + ew, 0.0f));
        g.fillRect (R (x0, y0, ew, h));
        g.setFillColorGradient (yup::ColorGradient (white.withAlpha (0.0f), x0 + w - ew, 0.0f, white.withAlpha (0.26f), x0 + w, 0.0f));
        g.fillRect (R (x0 + w - ew, y0, ew, h));
    }
    // the edge of clear plastic carries the light round the tab, most at its rounded lower end
    const auto edge = skin::mix (skin::mix (c, white, 0.50f), skin::mix (light, white, 0.40f), glow);
    g.setStrokeWidth (1.3f);
    g.setStrokeColorGradient (skin::vgrad (edge.withAlpha (0.35f + 0.25f * glow), y0 + h * 0.35f, edge.withAlpha (0.85f + 0.15f * glow), y1));
    g.strokePath (shape);
    // and its back edge is seen through it, a little inside
    {
        auto saved = g.saveState();
        g.setClipPath (shape);
        skin::transformInside (g, yup::AffineTransform::scaling (1.0f - 5.0f / w, 1.0f - 3.4f / h, cx, y0));
        g.setStrokeWidth (0.7f);
        g.setStrokeColor (edge.withAlpha (0.26f));
        g.strokePath (shape);
    }
    if (hover) { g.setFillColor (white.withAlpha (0.06f)); g.fillPath (shape); }
}

void TabButton::setFluteNames (int organ)
{
    const auto *now = fluteNameOn (organ, paramID.toRawUTF8());
    if (now == otherName) return;
    otherName = now;
    setTitle (withFluteNames (tabName (def), organ));
    repaint();
}

void TabButton::mouseDown (const yup::MouseEvent& e)
{
    if (isDisabled && isDisabled()) { menuClick = true; return; }   // (menuClick: the release does nothing either)
    menuClick = e.isRightButtonDown();
    lastPressY = getHeight() > 0.0f ? yup::jlimit (0.0f, 1.0f, e.getPosition().getY() / getHeight()) : 0.5f;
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
    // a finger that slides on is a sweep (or the Percussion's drag): the press comes first, as with the mouse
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
// middle). Rockers: 0 upper end in, 1 lower end in.
int TabButton::modeForState (int state) const
{
    if (rocker && threeWay) return yup::jlimit (0, 2, state);
    if (rocker) return state > 0 ? 1 : 0;
    if (threeWay) return state <= 0 ? 0 : (state == 1 ? -1 : 1);   // a stop tab of three positions: level in the middle
    const bool two = *def.up != 0;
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
        // upper end in: it goes in under the black rail, so its top stays at the rail (owner, 2026-12-22:
        // the Sustain / Attack tabs stood off their rail), in shade. A rocker's is narrower too; a stop
        // tab's keeps its width, or the rail sticks out past the tabs (owner, 2026-12-23)
        case 0:  p.insetTop = rocker ? w * 0.10f : 0.0f; p.shadeTop = 0.70f; p.shadeTopTo = 0.50f;
                 p.bandCentre = 0.66f; p.topEdge = 0.4f; p.label = 1; break;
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
    if (alt() != lastAlt || words() != lastWords) { lastAlt = alt(); lastWords = words(); repaint(); }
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
    if (! isVisible()) return;
    if (rocker)
    {
        // no shadow in its well, but on the MX-1 its light comes out of it
        if (shownMode == -99) shownMode = fromMode = modeForState (getState ? getState() : 0);
        if (const float glow = bloomNow(); glow > 0.001f)
        {
            yup::Path body;
            body.addRoundedRectangle (getBounds().to<float>().reduced (2.0f, 3.0f), 6.0f);
            paintBloom (g, body, glow);
        }
        return;
    }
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
    if (const float glow = bloomNow(); glow > 0.001f) paintBloom (g, shape, glow);
}

// The MX-1's lit tabs bloom (owner, 2027-01-02): the lamp's light spreads over the panel round them. Only what is on and makes or changes the
// sound: a volume, the Leslie, a place in the stereo always stand somewhere, and would glow for ever
float TabButton::bloomNow()
{
    if (! glass || (isDisabled && isDisabled())) return 0.0f;
    const yup::String t (def.id);
    for (auto* no : { "_vol_", "level", "leslie", "stereo_", "pan_", "brilliance" }) if (t.contains (no)) return 0.0f;
    return glowNow();
}

void TabButton::paintBloom (yup::Graphics& g, const yup::Path& shape, float glow) const
{
    const auto light = glassLight (def.id);
    auto st = g.saveState();
    const float k = glassOf (def.id) == Glass::Clear ? 0.75f : 1.0f;   // the white ones blind sooner
    for (const auto& [feather, alpha] : { std::pair<float, float> (26.0f, 0.60f), { 13.0f, 0.60f }, { 5.0f, 0.55f } })
    {
        g.setFillColor (light.withAlpha (alpha * k * glow));
        g.setFeather (feather);
        g.fillPath (shape);
    }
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
    const auto lettering = [&]
    {
        // it follows the tablet: squeezed towards the end that swung away
        auto saved = g.saveState();
        const float sy = face.getHeight() / full.getHeight();
        const float sx = (face.getWidth() - 1.6f * p.insetTop) / face.getWidth();
        const float anchorY = p.dropTop > p.liftBottom ? face.getBottom() : face.getY();
        skin::transformInside (g, yup::AffineTransform::scaling (sx, sy, face.getCenterX(), anchorY));
        // three positions: the word of the one it rests in (level has the middle one)
        paintLabel (g, full, threeWay ? (shownMode == -1 ? 2 : (shownMode == 1 ? 3 : 1)) : (int) p.label);
    };
    if (glass)
    {
        paintGlass (g, shape, face, glowNow(), p.shadeTop, p.shadeBottom);
        lettering();
        return;
    }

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

    lettering();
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

    const auto lettering = [&]
    {
        auto saved = g.saveState();
        const float sy = face.getHeight() / full.getHeight();
        const float sx = (face.getWidth() - 1.2f * inset) / face.getWidth();
        skin::transformInside (g, yup::AffineTransform::scaling (sx, sy, face.getCenterX(), face.getY() + (face.getBottom() - face.getY()) * u));
        paintLabel (g, full, threeWay ? (pos < 0.25f ? 1 : (pos > 0.75f ? 3 : 2)) : (u >= 0.5f ? 1 : 2));
    };
    if (glass)
    {
        paintGlass (g, shape, face, glowNow(), ua, la);
        lettering();
        return;
    }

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

    lettering();
}

// Printed lettering. For tabs that rock, state 1 = upper word engaged, 2 = lower word engaged. One rule
// on every tab and rocker with words (owner, 2026-12-23): each word stands where the tab does, at the top
// what holds with it up, at the bottom what holds with it all the way down.
void TabButton::paintLabel (yup::Graphics& g, R face, int state)
{
    const auto look = lookFor (def, effect, great, rocker, age);
    // white on the clear plastic, dark where the lamp shines through the pale ones
    const auto ink = ! glass ? look.ink : glassIsPale (def.id) && glowNow() > 0.5f ? yup::Color (0xff17130c) : yup::Color (0xfffbfbf8);
    const bool two = *def.up != 0 || rocker;
    // a rocker with no words of its own (Swell Cancel, the pedal voices) is Off at the top, On at the bottom
    const char* const upWord = *def.up != 0 ? def.up : "Off";
    const char* const dnWord = *def.up != 0 ? def.dn : "On";
    const auto area = face.reduced (2.5f, 0.0f);
    const auto C = yup::Justification::center;

    if (threeWay)
    {
        // three positions: the three words, top / middle / bottom, the engaged one in full ink
        // (state 1, 2, 3)
        const float fsWord = kRockWord;
        const auto wf = letters (fsWord);
        const float hW = fsWord + 3.0f;
        const R top (area.getX(), area.getY() + face.getHeight() * 0.06f, area.getWidth(), hW);
        const R middle (area.getX(), face.getCenterY() - hW * 0.5f, area.getWidth(), hW);
        const R bottom (area.getX(), area.getBottom() - face.getHeight() * 0.07f - hW, area.getWidth(), hW);
        const auto* words = this->words();
        const R where[3] = { top, middle, bottom };
        for (int i = 0; i < 3; ++i)
        {
            g.setFillColor (ink.withAlpha (state == i + 1 ? 1.0f : kWordOff));
            skin::text (g, printed (yup::String (words[i])), wf, where[i], C, 0.06f);
        }
        if (threeName != nullptr)
        {
            // the name, as printed on the Lincolnwood's tab (MAIN / SWELL / LESLIE), between the top and middle words
            const float fs = kTabName - 0.4f;
            const R nameR (area.getX(), (top.getBottom() + middle.getY()) * 0.5f - (fs + 1.4f) * 0.5f, area.getWidth(), fs + 1.4f);
            g.setFillColor (ink);
            skin::text (g, printed (yup::String (unhyphenated (name()))), letters (fs), nameR, C, 0.05f, 0.7f);
        }
        return;
    }

    if (two && ! rocker)
    {
        // small word at the top, name, small word near the lower end
        const float fsWord = kRockWord, fs = kTabName - 0.4f;
        const auto wf = letters (fsWord);
        const R top (area.getX(), area.getY() + face.getHeight() * 0.07f, area.getWidth(), fsWord + 3.0f);
        const R bottom (area.getX(), area.getBottom() - face.getHeight() * 0.12f - (fsWord + 3.0f), area.getWidth(), fsWord + 3.0f);
        auto word = [&] (const char* text, R at, bool engaged)
        {
            g.setFillColor (ink.withAlpha (engaged ? 1.0f : kWordOff));
            skin::text (g, printed (yup::String (text)), wf, at, C, 0.08f);
        };
        word (def.up, top, state == 1);
        word (def.dn, bottom, state == 2);

        const auto nf = letters (fs);
        yup::StringArray lines;
        lines.addTokens (unhyphenated (name()), " ", "");
        if (*def.foot != 0) lines.add (printedFeet (def.foot));
        float y = area.getY() + face.getHeight() * 0.20f;
        g.setFillColor (ink);
        for (auto& l : lines)
        {
            skin::text (g, printed (l), nf, { area.getX(), y, area.getWidth(), fs + 1.4f }, C, 0.05f);
            y += fs + 1.4f;
        }
        return;
    }

    if (two)
    {
        const float fsWord = kRockWord;
        const auto wf = letters (fsWord);
        const R top (area.getX(), area.getY() + face.getHeight() * 0.06f, area.getWidth(), fsWord + 3.0f);
        const R bottom (area.getX(), area.getBottom() - face.getHeight() * 0.07f - (fsWord + 3.0f), area.getWidth(), fsWord + 3.0f);
        g.setFillColor (ink.withAlpha (state == 1 ? 1.0f : kWordOff));
        skin::text (g, printed (yup::String (upWord)), wf, top, C, 0.06f);
        g.setFillColor (ink.withAlpha (state == 2 ? 1.0f : kWordOff));
        skin::text (g, printed (yup::String (dnWord)), wf, bottom, C, 0.06f);

        // the name between them, on as many lines as it has words that do not fit together
        const float fs = kRockName;
        const auto nf = letters (fs);
        yup::StringArray lines;
        const auto whole = printedFeet (printed (unhyphenated (name())));
        // like JUCE's drawFittedText: a name a little too wide stays on one line, squeezed
        if (skin::textWidth (whole, nf, 0.04f) <= area.getWidth() * kSqueezeBeforeWrap) lines.add (whole);
        else if (! whole.contains (" ") && unhyphenated (name()) != yup::String (name()))
        {
            // one long word with a hyphenation mark ("Brill-iance"): split there, as the console does
            const auto marked = printed (yup::String (name()));
            lines.add (marked.upToFirstOccurrenceOf ("-", true, false));
            lines.add (marked.fromFirstOccurrenceOf ("-", false, false));
        }
        else
        {
            // word wrap: as many words on a line as fit
            yup::StringArray words;
            words.addTokens (whole, " ", "");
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

    // stop tablet: small, widely spaced capitals in the upper part; effect keying lower down
    const float fs = kTabName, lineH = fs + 1.2f;
    const auto nf = letters (fs);
    const auto lines = nameLines (name(), nf, 0.05f, area.getWidth());
    float y = area.getY() + face.getHeight() * 0.12f;
    // as on the console's tabs, the footage line sits at the same height on every tab of a row:
    // a name on fewer lines starts lower (owner, 2026-12-17)
    if (*def.foot != 0) y += lineH * (float) yup::jmax (0, 2 - lines.size());
    g.setFillColor (ink);
    for (auto& l : lines)
    {
        skin::text (g, printed (l), nf, { area.getX(), y, area.getWidth(), lineH }, C, 0.05f);
        y += lineH;
    }
    if (*def.foot != 0)
        skin::text (g, printedFeet (def.foot), letters (kTabFoot), { area.getX(), y, area.getWidth(), lineH }, C, 0.03f, 0.6f);
    if (*def.sub != 0)
    {
        // the keying printed on an effect tab, on up to three lines
        const auto sf = letters (kTabSub);
        yup::StringArray words, subLines;
        const auto sub = printed (yup::String (def.sub));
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
    menuClick = e.isRightButtonDown();
    if (menuClick) { if (onMenu) onMenu(); return; } // a right-click never presses a button
    additive = e.getModifiers().isShiftDown() || isCtrlOrCmd (e.getModifiers());
    down = true;
    if (onPress) onPress();
    repaint();
}

yup::Rectangle<float> LowreyAudioProcessorEditor::VowelBoard::cell (int i) const
{
    const auto b = getLocalBounds().to<float>();   // three to a line, as the keys above them
    const float w = b.getWidth() / 3.0f, h = b.getHeight() / 2.0f;
    return R (b.getX() + w * (float) (i % 3), b.getY() + h * (float) (i / 3), w, h).reduced (1.5f);
}

void LowreyAudioProcessorEditor::VowelBoard::mouseDown (const yup::MouseEvent& e)
{
    if (e.isRightButtonDown()) { if (onMenu) onMenu(); return; }
    for (int i = 0; i < 6; ++i)
        if (cell (i).enlarged (1.0f).contains (e.getPosition()) && onPress) { onPress (i); return; }
}

void Piston::mouseUp (const yup::MouseEvent&)
{
    if (! menuClick && onRelease) onRelease();
    menuClick = false;
    down = false;
    repaint();
}

// A white wall switch lying in the wood, as for a light or a doorbell (owner, 2027-01-01): three keys side by side, the
// one that is on pressed in, its name dark there. Drawn whole behind them, they only take the clicks.
void Piston::paintWallSwitch (yup::Graphics& g, R area, Piston (&halves)[3])
{
    const auto outer = area.withTrimmedBottom (3.0f).withTrimmedTop (0.5f).reduced (0.8f, 0.0f);

    yup::Path plate;
    plate.addRoundedRectangle (outer, 4.5f);
    skin::softShadow (g, plate, 0.0f, 1.6f, 1.8f, 0.55f);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xfffbfaf6), outer.getY(), yup::Color (0xffd9d6cd), outer.getBottom()));
    g.fillPath (plate);
    g.setFillColor (yup::Colors::white.withAlpha (0.9f));
    g.fillRect (skin::edges (outer.getX() + 4.5f, outer.getY(), outer.getRight() - 4.5f, outer.getY() + 0.7f));

    // the gap round the rocker
    const auto well = outer.reduced (3.4f, 3.2f);
    g.setFillColor (yup::Color (0xff6f6b62));
    g.fillRoundedRect (well, 2.2f);

    // the keys: one is in and lies in the plate's shade, the others stand out. The outer two rock on the middle's side
    for (auto& half : halves)
    {
        const int place = (int) (&half - halves);
        const bool left = place == 0, in = half.down || (half.isLatched && half.isLatched());
        half.lastLatched = half.isLatched && half.isLatched();
        auto face = well.reduced (0.8f, 0.8f);
        const float third = face.getWidth() / 3.0f;
        face = R (face.getX() + third * (float) place, face.getY(), third, face.getHeight());
        const float end = left ? face.getX() : face.getRight(), middle = left ? face.getRight() : face.getX();
        if (in)
        {
            g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
                yup::ColorGradient::ColorStop (yup::Color (0xffe9e6de), middle, 0.0f, 0.0f), yup::ColorGradient::ColorStop (yup::Color (0xffd3cfc4), middle + (end - middle) * 0.75f, 0.0f, 0.75f),
                yup::ColorGradient::ColorStop (yup::Color (0xffa9a498), end, 0.0f, 1.0f) }));
            g.fillRect (face);
            g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.26f), face.getY(), yup::Colors::black.withAlpha (0.0f), face.getY() + 5.0f));
            g.fillRect (face.withHeight (5.0f));
        }
        else
        {
            g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
                yup::ColorGradient::ColorStop (yup::Color (0xffeeece5), middle, 0.0f, 0.0f), yup::ColorGradient::ColorStop (yup::Color (0xffffffff), middle + (end - middle) * 0.80f, 0.0f, 0.80f),
                yup::ColorGradient::ColorStop (yup::Color (0xfff3f1ea), end, 0.0f, 1.0f) }));
            g.fillRect (face);
            // its lower side, seen because it stands out, more towards the end
            yup::Path side;
            side.addTriangle ({ middle, face.getBottom() }, { end, face.getBottom() }, { end, face.getBottom() - 2.4f });
            g.setFillColor (yup::Color (0xffbdb8ac));
            g.fillPath (side);
        }
        if (half.hover && ! in) { g.setFillColor (yup::Color (0xffffe9b8).withAlpha (0.25f)); g.fillRect (face); }
        // where the rocker bends
        g.setFillColor (yup::Colors::black.withAlpha (0.16f));
        g.fillRect (R (left ? middle - 0.5f : middle, face.getY(), 0.5f, face.getHeight()));

        g.setFillColor (in ? yup::Color (0xff211f1c) : yup::Color (0xff8b877d));
        skin::text (g, half.text, skin::sans (10.0f), skin::moved (face, left ? 0.6f : -0.6f, in ? 0.5f : -0.3f), yup::Justification::center, 0.05f);
    }
}

void Piston::paintRail (yup::Graphics& g)
{
    lastLatched = isLatched && isLatched();
    lastIdle = isIdle && isIdle();
    const auto b = getLocalBounds();
    const float ends = 4.5f;

    // its part of the insert: black, square where the next key follows
    yup::Path insert;
    const bool first = (rail & First) != 0, last = (rail & Last) != 0;
    insert.addRoundedRectangle (b, first ? ends : 0.0f, last ? ends : 0.0f, first ? ends : 0.0f, last ? ends : 0.0f);
    g.setFillColor (yup::Color (0xff060505));
    g.fillPath (insert);
    // the insert's lower lip catches the light, as the preset field's
    g.setFillColor (yup::Colors::white.withAlpha (0.20f));
    g.fillRect (skin::edges (b.getX() + (first ? ends : 0.0f), b.getBottom() - 0.8f, b.getRight() - (last ? ends : 0.0f), b.getBottom()));

    // the key: satin black, sunk and darker while pressed or switched on
    const bool pressed = down || lastLatched;
    auto face = skin::edges (b.getX() + (first ? 1.8f : 0.6f), b.getY() + 1.8f, b.getRight() - (last ? 1.8f : 0.6f), b.getBottom() - 2.4f);
    yup::Path shape;
    shape.addRoundedRectangle (face, 2.6f);
    g.setFillColorGradient (pressed ? skin::vgrad (yup::Color (0xff131211), face.getY(), yup::Color (0xff201e1c), face.getBottom())
                                    : skin::vgrad (yup::Color (0xff3d3a37), face.getY(), yup::Color (0xff211f1d), face.getBottom()));
    g.fillPath (shape);
    if (! pressed)
    {
        g.setFillColor (yup::Colors::white.withAlpha (0.20f));
        g.fillRect (skin::edges (face.getX() + 2.6f, face.getY(), face.getRight() - 2.6f, face.getY() + 0.7f));
    }
    if (hover && ! down)
    {
        g.setFillColor (yup::Colors::white.withAlpha (0.07f));
        g.fillPath (shape);
    }

    const float dy = pressed ? 0.5f : 0.0f, cy = face.getCenterY() + dy, dim = lastIdle ? 0.40f : 1.0f;
    const auto ink = sc::inkLight.withAlpha (dim);

    // the presets' arrows (the embedded fonts have no glyph for them)
    for (const yup::yup_wchar ch : { (yup::yup_wchar) 0x25c0, (yup::yup_wchar) 0x25b6 })
        if (text.containsChar (ch))
        {
            const float s = ch == 0x25b6 ? 1.0f : -1.0f, cx = face.getCenterX();
            yup::Path a;
            a.addTriangle ({ cx - 3.5f * s, cy - 5.0f }, { cx - 3.5f * s, cy + 5.0f }, { cx + 4.5f * s, cy });
            g.setFillColor (ink);
            g.fillPath (a);
            return;
        }

    const auto font = skin::sans (9.5f);
    const float wordW = skin::textWidth (text, font, 0.06f), lampW = isLatched ? 10.0f : 0.0f, arrowW = opensMenu ? 11.0f : 0.0f;
    float x = face.getCenterX() - 0.5f * (lampW + wordW + arrowW);
    if (isLatched)
    {
        const R lamp (x, cy - 2.7f, 5.4f, 5.4f);
        if (lastLatched)
        {
            g.setFillColor (sc::lcd.withAlpha (0.22f * dim));
            g.fillEllipse (lamp.enlarged (2.2f));
        }
        g.setFillColor (lastLatched ? sc::lcd.withAlpha (dim) : yup::Color (0xff16240f));
        g.fillEllipse (lamp);
        g.setStrokeColor (lastLatched ? yup::Colors::black.withAlpha (0.7f) : yup::Colors::white.withAlpha (0.35f));
        g.setStrokeWidth (0.6f);
        g.strokeEllipse (lamp);
        x += lampW;
    }
    g.setFillColor (ink);
    skin::text (g, text, font, R (x, face.getY() + dy, wordW + 1.0f, face.getHeight()), yup::Justification::centerLeft, 0.06f);
    if (opensMenu)
    {
        x += wordW + 4.0f;
        yup::Path a;
        a.addTriangle ({ x, cy - 1.8f }, { x + 7.0f, cy - 1.8f }, { x + 3.5f, cy + 2.4f });
        g.setFillColor (sc::silk.withAlpha (dim));
        g.fillPath (a);
    }
}

// The glide switch as a chrome toe stud set in the wood (on the organ it is a switch the foot
// presses): a polished, slightly domed stud in a dark collar, lower and dimmer while held.
// A lit key of the Symphonizer plate, after the lit buttons of the Lowrey "Brass and String Symphonizer" (owner's photos of
// the GAK25H): a dark chamfered frame round a cap of coloured translucent plastic that keeps its colour with its lamp
// out, and lit shines evenly, brightest over the bulb. The light on the panel round it is paintKeyGlow's. Wider than
// the organ's square ones, with the name printed on the cap (owner, 2026-12-25) as on its preset buttons 1, 2, 3 and C.
void Piston::paintLamp (yup::Graphics& g)
{
    using Stop = yup::ColorGradient::ColorStop;
    lastLatched = isLatched && isLatched();
    const bool lit = lastLatched || (down && ! isLatched);
    auto tint = [this] (float toWhite, float toBlack)
    {
        return skin::mix (skin::mix (lampColor, yup::Colors::white, toWhite), yup::Colors::black, toBlack);
    };
    // the frame: dark plastic with a chamfer, its upper and left sides catching the room's light
    const auto frame = getLocalBounds().reduced (0.8f);
    g.setFillColor (yup::Color (0xff020202));
    g.fillRoundedRect (frame.enlarged (0.6f), 2.0f);
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        Stop (yup::Color (0xff8b8d8f), 0.0f, frame.getY(), 0.0f), Stop (yup::Color (0xff4a4c4e), 0.0f, frame.getY() + frame.getHeight() * 0.18f, 0.18f),
        Stop (yup::Color (0xff303234), 0.0f, frame.getY() + frame.getHeight() * 0.8f, 0.8f), Stop (yup::Color (0xff5c5e60), 0.0f, frame.getBottom(), 1.0f) }));
    g.fillRoundedRect (frame, 1.6f);
    if (lit) { g.setFillColor (tint (0.15f, 0.0f).withAlpha (0.45f)); g.fillRoundedRect (frame, 1.6f); }   // the lamp's light on the chamfer
    const auto well = frame.reduced (1.9f);
    g.setFillColor (lit ? tint (0.0f, 0.45f) : yup::Color (0xff060606));
    g.fillRect (well);

    const auto cap = (down ? skin::moved (well, 0.0f, 0.5f) : well).reduced (0.6f);
    const auto c = cap.getCenter();
    if (lit)
    {
        g.setFillColorGradient (skin::vgrad (tint (0.30f, 0.0f), cap.getY(), tint (0.14f, 0.0f), cap.getBottom()));
        g.fillRect (cap);
        // the bulb behind the middle: a wide, soft, almost white light
        g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Radial, {
            Stop (tint (0.86f, 0.0f).withAlpha (0.95f), c.getX(), c.getY(), 0.0f), Stop (tint (0.62f, 0.0f).withAlpha (0.65f), c.getX() + cap.getWidth() * 0.30f, c.getY(), 0.5f),
            Stop (tint (0.25f, 0.0f).withAlpha (0.0f), c.getX() + cap.getWidth() * 0.60f, c.getY(), 1.0f) }));
        g.fillRect (cap);
    }
    else
    {
        // the lamp out: the plastic's own colour, in the light of the room
        g.setFillColorGradient (skin::vgrad (tint (0.03f, 0.47f), cap.getY(), tint (0.0f, 0.58f), cap.getBottom()));
        g.fillRect (cap);
    }
    // the moulding's fine upright ribs, seen on the real ones
    for (float x = cap.getX() + 1.2f; x < cap.getRight() - 0.8f; x += 1.8f)
    {
        g.setFillColor (yup::Colors::white.withAlpha (lit ? 0.09f : 0.035f));
        g.fillRect (R (x, cap.getY(), 0.6f, cap.getHeight()));
    }
    // the gloss: the room along the upper edge, and the edge turning away below
    g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (lit ? 0.45f : 0.26f), cap.getY(), yup::Colors::white.withAlpha (0.0f), cap.getY() + cap.getHeight() * 0.38f));
    g.fillRect (cap);
    g.setFillColor (yup::Colors::white.withAlpha (lit ? 0.75f : 0.32f));
    g.fillRect (R (cap.getX() + 0.6f, cap.getY(), cap.getWidth() - 1.2f, 0.6f));
    g.setFillColor (yup::Colors::black.withAlpha (lit ? 0.16f : 0.35f));
    g.fillRect (R (cap.getX(), cap.getBottom() - 0.9f, cap.getWidth(), 0.9f));

    // the name: black on the lit cap, white on a dark one
    const auto lines = yup::StringArray::fromLines (text);
    const float lineH = 9.2f;
    auto row = R (cap.getX() + 0.8f, c.getY() - lineH * 0.5f * (float) lines.size(), cap.getWidth() - 1.6f, lineH);
    for (const auto& line : lines)
    {
        if (! lit)
        {
            g.setFillColor (yup::Colors::black.withAlpha (0.55f));
            skin::text (g, line, skin::sans (8.3f), row.translated (0.0f, 0.6f), yup::Justification::center, 0.02f, 0.8f);
        }
        g.setFillColor (lit ? yup::Color (0xff0c0a08) : yup::Colors::white);
        skin::text (g, line, skin::sans (8.3f), row, yup::Justification::center, 0.02f, 0.8f);
        row = row.translated (0.0f, lineH);
    }
}

// A field that opens a menu, as the preset selector on the wood, with its name printed under it as a fader's
void Piston::paintChoice (yup::Graphics& g)
{
    lastChoice = choice();
    auto b = getLocalBounds();
    const float ts = dims::kPlateText;
    g.setFillColor (ink());
    skin::text (g, text, skin::sans (6.8f * ts), R (b.getX(), b.getBottom() - 11.0f * ts, b.getWidth(), 10.0f * ts), yup::Justification::center, 0.03f, 1.0f);
    b.removeFromBottom (11.0f * ts);
    const auto field = b.reduced (2.0f, 0.0f).withTrimmedTop (b.getHeight() * fieldInset).withTrimmedBottom (b.getHeight() * fieldInset);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff080706), field.getY(), yup::Color (0xff1b1816), field.getBottom()));
    g.fillRoundedRect (field, 4.0f);
    g.setStrokeColorGradient (skin::vgrad (yup::Colors::black, field.getY(), yup::Colors::white.withAlpha (hover ? 0.60f : 0.34f), field.getBottom()));
    g.setStrokeWidth (1.0f);
    g.strokeRoundedRect (field.reduced (0.5f), 4.0f);
    const float cx = field.getCenterX(), cy = field.getCenterY();
    g.setFillColor (yup::Color (0xfff1e9d8));
    skin::text (g, lastChoice, skin::sans (8.8f), R (field.getX() + 2.0f, cy - 11.0f, field.getWidth() - 4.0f, 11.0f), yup::Justification::center, 0.0f, 0.8f);
    yup::Path tri;
    tri.addTriangle ({ cx - 5.0f, cy + 5.0f }, { cx + 5.0f, cy + 5.0f }, { cx, cy + 10.5f });
    g.setFillColor (sc::silk);
    g.fillPath (tri);
}

// the plate's sliders: the slot, and the tip's travel in it
static constexpr float kSlideEnd = 7.0f, kSlideTravel = 6.0f, kSlideLine = 13.9f;
static constexpr float kTipHalfW = 8.5f, kTipHalfH = 5.0f, kTipHaloW = 30.0f, kTipHaloH = 18.0f;

// The lit keys' light on the panel round them, in a layer of its own behind them
void LowreyAudioProcessorEditor::paintKeyGlow (yup::Graphics& g)
{
    const auto off = keyGlow.getBounds().getTopLeft();
    // the sliders' tips first: a wide light on the metal and in the slot, behind everything that is printed
    for (auto* f : plateSlides)
        if (f->isVisible() && ! (f->isDisabled && f->isDisabled()))
            paintTipGlow (g, f->getBounds().getTopLeft() + f->tipCentre() - off, f->capColour);
    for (auto* k : plateKeys)
        if (k->isVisible() && k->isLatched && k->isLatched())
        {
            const auto b = k->getBounds().translated (-off.getX(), -off.getY());
            for (const float spread : { 1.0f, 2.0f, 3.2f, 4.6f, 6.2f })
            {
                g.setFillColor (k->lampColor.withAlpha (0.11f));
                g.fillRoundedRect (b.enlarged (spread), 2.0f + spread);
            }
        }
}

void LowreyAudioProcessorEditor::paintTipGlow (yup::Graphics& g, yup::Point<float> tip, yup::Color colour) const
{
    using Stop = yup::ColorGradient::ColorStop;
    // a round gradient drawn flat: an ellipse of light
    auto st = g.saveState();
    skin::transformInside (g, yup::AffineTransform::scaling (1.0f, kTipHaloH / kTipHaloW).translated (tip.getX(), tip.getY()));
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Radial, {
        Stop (colour.withAlpha (1.0f), 0.0f, 0.0f, 0.0f), Stop (colour.withAlpha (0.68f), kTipHaloW * 0.35f, 0.0f, 0.35f),
        Stop (colour.withAlpha (0.20f), kTipHaloW * 0.7f, 0.0f, 0.7f), Stop (colour.withAlpha (0.0f), kTipHaloW, 0.0f, 1.0f) }));
    g.fillEllipse (R (-kTipHaloW, -kTipHaloW, 2.0f * kTipHaloW, 2.0f * kTipHaloW));
}

void Piston::paint (yup::Graphics& g)
{
    if (heel) { paintHeel (g); return; }
    if (wall) { lastLatched = isLatched && isLatched(); return; }   // seen in paintWallSwitch
    if (rail != NotOnRail) { paintRail (g); return; }
    if (lamp) { paintLamp (g); return; }
    if (paddle != 0) { paintPaddle (g); return; }
    if (choice) { paintChoice (g); return; }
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

void Fader::mouseDown (const yup::MouseEvent& e)
{
    if (e.isRightButtonDown()) { if (onMenu) onMenu(); return; }
    if (isDisabled && isDisabled()) return;
    dragging = true;
    if (onGesture) onGesture (true);
    dragStartValue = getValue ? getValue() : 0.0f;
    dragStartY = e.getPosition().getY();
    if (kind == Mini && setValue) setValue (valueAtY (e.getPosition().getY()));
    if (kind == Slide && setValue) setValue (valueAtX (e.getPosition().getX()));
    repaint();
}

void Fader::mouseDrag (const yup::MouseEvent& e)
{
    if (! dragging) return;
    if (kind == Mini) { if (setValue) setValue (valueAtY (e.getPosition().getY())); }
    else if (kind == Slide) { if (setValue) setValue (valueAtX (e.getPosition().getX())); }
    else if (kind == Pedal)
    {
        // it follows the foot and never jumps to where it was clicked; 90 units of travel from heel to toe
        if (setValue) setValue (yup::jlimit (0.0f, 1.0f, dragStartValue + (dragStartY - e.getPosition().getY()) / 90.0f));
        const float x = e.getPosition().getX();
        pushSide (x < 0.0f ? -1 : x > getWidth() ? 1 : 0);
    }
    repaint();
}

void Fader::letGo()
{
    if (! dragging) return;
    dragging = false;
    pushSide (0);
    if (onGesture) onGesture (false);
}

void Fader::pushSide (int to)
{
    if (to == side) return;
    if (onSide && side != 0) onSide (side, false);
    side = to;
    if (onSide && side != 0) onSide (side, true);
}

// ---------------------------------------------------------------- drawbars
// In the proportions of the owner's photo (2027-01-01), measured there: the bar 0.83 of the distance from one to the next, its lip about as high as it
// is wide, and the whole bar drawn out about 2.8 times as long as it is wide.
static constexpr float kBarLip = 16.0f, kBarGrip = 27.0f, kBarFoot = 3.5f;   // the strip with the pitches at the top, the finger lip, the room under it drawn out
static constexpr float kBarIn = 4.0f, kBarWidth = 0.83f;                     // the slide still seen when it is pushed in, and its width in its place

float DrawbarControl::travel() const { return (getHeight() - kBarLip - kBarIn - kBarGrip - kBarFoot) / (float) kDrawbarSteps; }

void DrawbarControl::mouseDown (const yup::MouseEvent& e)
{
    if (e.isRightButtonDown()) { if (onMenu) onMenu(); return; }
    if (! getPlace || ! setPlace) return;
    dragging = true;
    if (onGesture) onGesture (true);
    dragY = e.getPosition().getY();
    dragPlace = getPlace();
    // on the grip it is taken where it stands; beside it the bar comes to the mouse
    const float top = kBarLip + kBarIn + travel() * (float) dragPlace;
    if (dragY < top || dragY > top + kBarGrip)
    {
        dragPlace = yup::jlimit (0, kDrawbarSteps, (int) std::lround ((dragY - kBarLip - kBarIn - 0.5f * kBarGrip) / travel()));
        setPlace (dragPlace);
    }
    repaint();
}

void DrawbarControl::mouseDrag (const yup::MouseEvent& e)
{
    if (! dragging) return;
    setPlace (yup::jlimit (0, kDrawbarSteps, dragPlace + (int) std::lround ((e.getPosition().getY() - dragY) / travel())));
    if (isStale()) repaint();
}

// The wheel only turns a sounding flute up and down (owner, 2026-12-31): it never puts one on or off, and goes one place at a
// time, however many steps a touchpad sends in one stroke. So brushing against it does little.
bool DrawbarControl::mouseWheel (const yup::MouseEvent&, const yup::MouseWheelData& wheel)
{
    const float d = wheel.getDeltaY() != 0.0f ? wheel.getDeltaY() : wheel.getDeltaX();
    if (! getPlace || ! setPlace) return false;
    const auto now = std::chrono::steady_clock::now();
    const int place = getPlace();
    if (d == 0.0f || dragging || place == 0 || now - lastWheel < std::chrono::milliseconds (120)) return true;
    lastWheel = now;
    setPlace (yup::jlimit (1, kDrawbarSteps, place + (d > 0.0f ? 1 : -1)));
    repaint();
    return true;
}

// After the wide drawbars of a 1970s portable (owner's photos, 2026-12-31): a flat plastic slide the whole width of the bar with its
// scale printed on it, turned up at the end into a lip for the finger. In the plastics of the console's own tabs. Seen from above
// and a little from the front; the pitch is on the strip the slide comes out from under.
void DrawbarControl::paint (yup::Graphics& g)
{
    using Stop = yup::ColorGradient::ColorStop;
    const auto b = getLocalBounds();
    lastPlace = getPlace ? getPlace() : 0;
    const float step = travel(), cx = b.getCenterX(), top = kBarLip + kBarIn + step * (float) lastPlace, low = top + kBarGrip;
    const float half = 0.5f * kBarWidth * b.getWidth(), flat = half - 0.9f;
    const bool ivory = colour == lowrey::TabColour::Ivory;
    const auto look = lookFor ({ "", "", "", "", "", colour, "" }, false, true, false, 0.0f);
    const auto plastic = colour == lowrey::TabColour::Black ? skin::brighter (look.base, 0.07f) : look.base;   // black still has to show its shape on the black tray
    const bool lit = hover || dragging;

    // the slide
    {
        const R slide = skin::edges (cx - flat, kBarLip, cx + flat, top + 5.0f);
        yup::Path outline;
        outline.addRectangle (slide);
        skin::softShadow (g, outline, 1.5f, 3.0f, 4.0f, 0.8f);
        g.setFillColorGradient (skin::vgrad (skin::darker (plastic, 0.10f), kBarLip, skin::brighter (plastic, ivory ? 0.0f : 0.06f), top + 5.0f));
        g.fillRect (slide);
        // its two long edges: light on the left, its side in shade on the right
        g.setFillColor (yup::Colors::white.withAlpha (ivory ? 0.75f : 0.28f));
        g.fillRect (slide.withWidth (0.9f));
        g.setFillColor (yup::Colors::black.withAlpha (ivory ? 0.30f : 0.50f));
        g.fillRect (R (slide.getRight() - 1.8f, slide.getY(), 1.8f, slide.getHeight()));
        // the scale: the number at the strip is the level
        const auto ink = ivory ? yup::Color (0xff2a1a16) : colour == lowrey::TabColour::Black ? yup::Color (0xffe0cf9c) : sc::inkLight;
        for (int n = 1; n <= lastPlace; ++n)
        {
            const float y = top - step * ((float) n - 0.5f);
            g.setFillColor (ink.withAlpha (ivory ? 0.55f : 0.6f));
            g.fillRect (R (cx - flat + 3.5f, y + 0.5f * step - 0.3f, 2.0f * flat - 8.0f, 0.6f));
            g.setFillColor (ink);
            skin::text (g, yup::String (n), skin::sans (std::min (8.8f, step * 1.02f)), R (cx - flat, y - 0.5f * step, 2.0f * flat, step), yup::Justification::center, 0.0f, 1.0f);
        }
        // in the strip's shade where it comes out
        g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (ivory ? 0.5f : 0.7f), kBarLip, yup::Colors::black.withAlpha (0.0f), kBarLip + 5.0f));
        g.fillRect (slide.withHeight (std::min (5.0f, slide.getHeight())));
    }

    // the lip: its rim a little wider than the slide, the front hollowed for the finger, the lower edge coming forward again
    const float l = cx - half, r = cx + half, h = kBarGrip;
    yup::Path lip;
    lip.moveTo (l, top + 1.5f);
    lip.quadTo (l + 2.0f, top, l, top);
    lip.lineTo (r - 2.0f, top);
    lip.quadTo (r, top + 1.5f, r, top);
    lip.cubicTo (r - 1.4f, top + h * 0.35f, r - 1.4f, top + h * 0.6f, r - 0.4f, low - 3.0f);
    lip.quadTo (r - 3.4f, low, r - 0.4f, low);
    lip.lineTo (l + 3.4f, low);
    lip.quadTo (l + 0.4f, low - 3.0f, l + 0.4f, low);
    lip.cubicTo (l + 1.4f, top + h * 0.6f, l + 1.4f, top + h * 0.35f, l, top + 1.5f);
    lip.close();
    // the crease where the slide turns up
    {
        g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.0f), top - 4.5f, yup::Colors::black.withAlpha (ivory ? 0.32f : 0.55f), top));
        g.fillRect (R (cx - flat, top - 4.5f, 2.0f * flat, 4.5f));
    }
    skin::softShadow (g, lip, 1.5f, 5.0f, 5.0f, 0.95f);
    const auto bright = skin::brighter (plastic, ivory ? 0.6f : lit ? 0.34f : 0.24f);
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        Stop (bright, 0.0f, top, 0.0f), Stop (bright, 0.0f, top + h * 0.12f, 0.12f), Stop (skin::darker (plastic, ivory ? 0.20f : 0.34f), 0.0f, top + h * 0.24f, 0.24f),
        Stop (skin::darker (plastic, ivory ? 0.10f : 0.14f), 0.0f, top + h * 0.5f, 0.5f), Stop (skin::brighter (plastic, ivory ? 0.2f : 0.12f), 0.0f, top + h * 0.8f, 0.8f),
        Stop (skin::darker (plastic, ivory ? 0.22f : 0.36f), 0.0f, low, 1.0f) }));
    g.fillPath (lip);
    // rounded off at both sides
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        Stop (yup::Colors::black.withAlpha (0.22f), l, 0.0f, 0.0f), Stop (yup::Colors::black.withAlpha (0.0f), l + 4.0f, 0.0f, 0.1f),
        Stop (yup::Colors::black.withAlpha (0.0f), r - 5.0f, 0.0f, 0.88f), Stop (yup::Colors::black.withAlpha (0.36f), r, 0.0f, 1.0f) }));
    g.fillPath (lip);
    // the window's light along the rim
    g.setFillColor (yup::Colors::white.withAlpha (ivory ? 0.95f : 0.5f));
    g.fillRoundedRect (R (l + 2.5f, top + 0.7f, 2.0f * half - 6.0f, 1.0f), 0.5f);
    g.setStrokeColor (yup::Colors::black.withAlpha (0.6f));
    g.setStrokeWidth (0.6f);
    g.strokePath (lip);

    g.setFillColor (sc::inkLight);
    skin::text (g, pitch, skin::sans (11.0f), R (b.getX(), 0.5f, b.getWidth(), kBarLip - 2.0f), yup::Justification::center, 0.0f, 0.9f);
}

// A name that is a switch: a small lamp before it (the Wow Wow pedal's)
static void paintLampName (yup::Graphics& g, const char* name, R area, bool lit, bool onWood)
{
    const R lamp (area.getCenterX() - 19.0f, area.getCenterY() - 2.5f, 5.0f, 5.0f);
    g.setFillColor (lit ? sc::lcd : yup::Color (0xff16240f));
    g.fillEllipse (lamp);
    g.setStrokeColor (lit ? yup::Colors::black.withAlpha (0.7f) : yup::Colors::white.withAlpha (0.35f));
    g.setStrokeWidth (0.6f);
    g.strokeEllipse (lamp);
    g.setFillColor (onWood ? sc::inkWood : lit ? sc::lcd : sc::inkLight);
    skin::text (g, name, skin::sans (10.0f), area.translated (4.0f, 0.0f), yup::Justification::center, 0.06f);
}

void Piston::paintHeel (yup::Graphics& g)
{
    lastLatched = isLatched && isLatched();
    paintLampName (g, "WOW", getLocalBounds(), lastLatched, onWood);
}

// The Lowrey's expression pedal (owner's photos, 2026-12-26): a long black shoe, its rubber ribbed lengthwise in a raised
// black frame. It tips toe or heel first only; the plates either side of the foot are its switches (Piston::paintPaddle).
void Fader::paintPedal (yup::Graphics& g)
{
    const auto b = getLocalBounds();
    lastDrawn = getValue ? getValue() : 0.0f;
    lastDisabled = false;
    const float v = lastDrawn;

    // a plate on an axle across its middle, in perspective: toe down (open) its top end is far and small
    const float left = b.getX() + 1.0f, right = b.getRight() - 1.0f, mid = 0.5f * (left + right), half = 0.5f * (right - left);
    const float topHalf = half * (1.0f - 0.12f * v), lowHalf = half * (0.90f + 0.10f * v);
    const float topY = b.getY() + 2.0f + 9.0f * v, lowY = b.getBottom() - 5.0f - 8.0f * (1.0f - v);
    // a point of the plate: u across (-1..1), t from the toe (0) to the heel (1), `in` units in from its edges
    auto at = [&] (float u, float t, float in = 0.0f)
    {
        const float y = topY + in + (lowY - topY - 2.0f * in) * t, h = topHalf + (lowHalf - topHalf) * (y - topY) / (lowY - topY) - in;
        return yup::Point<float> (mid + u * h, y);
    };
    auto quad = [&] (float in, float t1 = 1.0f)
    {
        const yup::Point<float> c[4] = { at (-1, 0, in), at (1, 0, in), at (1, t1, in), at (-1, t1, in) };
        yup::Path p;
        // rounded corners: from a little before each to a little after
        for (int i = 0; i < 4; ++i)
        {
            const auto k = c[i], a = c[(i + 3) % 4], n = c[(i + 1) % 4];
            const float r = in > 0.0f ? 1.5f : 4.0f;
            auto toward = [&] (yup::Point<float> q) { const float dx = q.getX() - k.getX(), dy = q.getY() - k.getY(), l = std::sqrt (dx * dx + dy * dy); return yup::Point<float> (k.getX() + dx * r / l, k.getY() + dy * r / l); };
            const auto s = toward (a), e = toward (n);
            if (i == 0) p.moveTo (s.getX(), s.getY()); else p.lineTo (s.getX(), s.getY());
            p.quadTo (e.getX(), e.getY(), k.getX(), k.getY());
        }
        p.close();
        return p;
    };
    const auto plate = quad (0.0f);
    skin::softShadow (g, plate, 0.0f, 4.0f, 5.0f, 0.85f);
    if (v > 0.1f)
    {
        // open, the heel is up: its front edge shows
        auto saved = g.saveState();
        g.setTransform (yup::AffineTransform::translation (0.0f, 4.0f * v).followedBy (g.getTransform()));
        g.setFillColor (yup::Color (0xff060607));
        g.fillPath (plate);
    }
    // the frame, black plastic: the end nearer to the eye catches the light
    g.setFillColorGradient (skin::vgrad (skin::mix (yup::Color (0xff4b4d51), yup::Color (0xff25262a), v), topY, skin::mix (yup::Color (0xff1a1b1d), yup::Color (0xff3c3e42), v), lowY));
    g.fillPath (plate);
    g.setStrokeColor (yup::Colors::white.withAlpha (0.28f));
    g.setStrokeWidth (0.8f);
    g.strokePath (plate);
    // the rubber, ribbed lengthwise
    const auto pad = quad (4.5f, 0.89f);
    g.setFillColor (yup::Color (0xff09090a));
    g.fillPath (pad);
    {
        auto saved = g.saveState();
        g.setClipPath (pad);
        for (int i = 0; i < 13; ++i)
        {
            const float u = -0.95f + 1.9f * (float) i / 12.0f;
            const auto a = at (u, 0.0f, 4.5f), e = at (u, 0.89f, 4.5f);
            g.setStrokeWidth (1.9f);
            g.setStrokeColor (yup::Color (0xff303134));
            g.strokeLine (a.getX(), a.getY(), e.getX(), e.getY());
            g.setStrokeWidth (0.6f);
            g.setStrokeColor (yup::Colors::white.withAlpha (0.22f));
            g.strokeLine (a.getX() - 0.6f, a.getY(), e.getX() - 0.6f, e.getY());
        }
        // light and shade over its slope
        g.setFillColorGradient (skin::vgrad (yup::Colors::black.withAlpha (0.45f * v), topY, yup::Colors::black.withAlpha (0.45f * (1.0f - v)), lowY));
        g.fillRect (b);
    }
    // its name on the frame, at the heel
    const auto n0 = at (-1, 0.89f, 4.5f), n1 = at (1, 1.0f);
    g.setFillColor (sc::inkLight);
    const R nameArea = skin::edges (left - 4.0f, n0.getY() + 0.5f, right + 4.0f, n1.getY() - 0.5f);
    skin::text (g, shoeName, skin::sans (8.8f), nameArea, yup::Justification::center, 0.02f);

    // how far it is open: a scale on the frame's left side, its marker over the rubber
    g.setStrokeColor (yup::Color (0xffe6dcc0).withAlpha (0.85f));
    for (int i = 0; i <= 10; ++i)
    {
        const auto k = at (-1.0f, 0.81f - 0.74f * (float) i / 10.0f);
        g.setStrokeWidth (i % 5 == 0 ? 1.2f : 0.7f);
        g.strokeLine (k.getX() + 1.5f, k.getY(), k.getX() + (i % 5 == 0 ? 5.5f : 4.0f), k.getY());
    }
    const auto k = at (-1.0f, 0.81f - 0.74f * v);
    yup::Path m;
    m.moveTo (k.getX() + 5.5f, k.getY()); m.lineTo (k.getX() + 14.0f, k.getY() - 5.0f); m.lineTo (k.getX() + 14.0f, k.getY() + 5.0f);
    m.close();
    g.setFillColor (yup::Color (0xfff2efe7));
    g.fillPath (m);
}

// A switch of the expression pedal (owner's photos, 2026-12-26): a narrow lever standing up beside the shoe's toe, leaning
// outwards. Its foot is in the pedal's rail, the rest comes out over the rail's side; ribbed where the side of the foot pushes it. Red, as what is played by hand on this console (owner,
// 2026-12-23). Its name is printed over it, on the line of the groups' names; the shoe covers its foot.
void Piston::paintPaddle (yup::Graphics& g)
{
    const auto b = getLocalBounds();
    lastLatched = isLatched && isLatched();
    const bool pressed = down || lastLatched;
    const float dir = (float) paddle, outer = dir < 0.0f ? b.getX() : b.getRight();
    const float top = b.getY() + dims::kPaddleNameH, h = b.getHeight() - dims::kPaddleNameH;
    // measured from the side away from the shoe
    const float inX = outer - dir * 45.0f, outX = outer - dir * (pressed ? 16.0f : 29.0f);
    const float rise = h * (pressed ? 0.08f : 0.13f), tall = h * 0.70f, inY = top + h * 0.17f;
    // u from its foot (0) to its far edge (1), t from its top to its bottom
    auto at = [&] (float u, float t) { return yup::Point<float> (inX + (outX - inX) * u, inY - rise * u + tall * t); };
    auto shape = [] (std::initializer_list<yup::Point<float>> pts)
    {
        yup::Path p;
        bool first = true;
        for (auto q : pts) { if (first) p.moveTo (q.getX(), q.getY()); else p.lineTo (q.getX(), q.getY()); first = false; }
        p.close();
        return p;
    };
    const auto a = at (0, 0), c = at (1, 0), d = at (1, 1), e = at (0, 1);
    const float thick = dir * 4.0f;
    const auto c2 = c.translated (thick, 2.0f), d2 = d.translated (thick, 1.0f);
    skin::softShadow (g, shape ({ a, c2, d2, e }), dir * 2.0f, pressed ? 2.0f : 6.0f, pressed ? 2.5f : 5.0f, 0.75f);
    const auto red = pressed ? skin::brighter (sc::bordo, 0.10f) : sc::bordo;
    // its back, turned away from the foot, and its lower edge
    g.setFillColor (skin::darker (red, 0.45f));
    g.fillPath (shape ({ c, c2, d2, d }));
    g.setFillColor (skin::darker (red, 0.65f));
    g.fillPath (shape ({ e, d, d2, d2.translated (0.0f, 2.0f), d.translated (0.0f, 3.0f), e.translated (0.0f, 3.0f) }));
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (skin::darker (red, 0.35f), inX, 0.0f, 0.0f),
        yup::ColorGradient::ColorStop (skin::brighter (red, hover && ! pressed ? 0.14f : 0.09f), outX, 0.0f, 1.0f) }));
    g.fillPath (shape ({ a, c, d, e }));
    // the ribs of its face
    for (int i = 1; i < 13; ++i)
    {
        const float t = (float) i / 13.0f;
        const auto p = at (0.06f, t), q = at (0.96f, t);
        g.setStrokeWidth (1.6f);
        g.setStrokeColor (yup::Colors::black.withAlpha (0.38f));
        g.strokeLine (p.getX(), p.getY(), q.getX(), q.getY());
        g.setStrokeWidth (0.6f);
        g.setStrokeColor (yup::Colors::white.withAlpha (0.20f));
        g.strokeLine (p.getX(), p.getY() + 1.2f, q.getX(), q.getY() + 1.2f);
    }
    g.setStrokeWidth (1.0f);
    g.setStrokeColor (yup::Colors::white.withAlpha (0.40f));
    g.strokeLine (a.getX(), a.getY(), c.getX(), c.getY());
    g.strokeLine (c.getX(), c.getY(), d.getX(), d.getY());
    g.setFillColor (onWood ? sc::inkWood : lastLatched ? sc::lcd : sc::inkLight);
    skin::text (g, text, skin::sans (11.0f), b.withHeight (dims::kPaddleNameH + 1.0f), dir < 0.0f ? yup::Justification::centerLeft : yup::Justification::centerRight, 0.04f);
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

void Fader::paint (yup::Graphics& g)
{
    if (kind == Pedal) paintPedal (g); else if (kind == Slide) paintSlide (g); else paintMini (g);
}

// The synthesizer's faders: a long slot cut in the metal, the scale's lines printed at both sides of it, a white
// cap; the name printed under it. Its travel: from miniTop to the height less miniFoot.
static constexpr float miniTop (float caps) { return 6.5f * caps; }
static constexpr float miniFoot (float caps, float text) { return 7.0f * caps + 11.0f * text; }

// The part that slides, after the owner's photos of a LinnDrum's mixer (2026-12-24), in white: the vinyl sleeve on the
// slider's lever, seen exactly end on, so that only its glossy tip shows, in the middle of the slot and a little wider
// than it. The lever is a flat blade that stands along the slot, so the tip over it is a capsule, not a ball (owner).
// Behind it, down in the slot, the slider's own metal carriage.
static constexpr float kCapSlotHalf = 3.5f;   // half the slot's width, in units of the cap's scale
static constexpr float kCapSlotEnd = 5.8f;    // how far the slot runs past each end of the travel
static void paintSliderCap (yup::Graphics& g, R slot, float cx, float y, float k, yup::Color colour)
{
    using skin::darker;
    using Stop = yup::ColorGradient::ColorStop;
    const float rx = 4.4f * k, ry = 6.2f * k, carriage = 9.0f * k;
    auto oval = [cx] (float cy, float w, float h) { return R (cx - w, cy - h, 2.0f * w, 2.0f * h); };
    {
        const float top = std::max (slot.getY(), y - carriage), bottom = std::min (slot.getBottom(), y + carriage);
        g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
            Stop (yup::Color (0xff534d47), 0.0f, y - carriage, 0.0f), Stop (yup::Color (0xff1c1a18), 0.0f, y, 0.5f), Stop (yup::Color (0xff35312d), 0.0f, y + carriage, 1.0f) }));
        g.fillRect (R (slot.getX() + 0.5f * k, top, slot.getWidth() - k, bottom - top));
    }
    // between an oval and a capsule: vinyl drawn tight over the blade
    yup::Path tip;
    constexpr int points = 48;
    for (int i = 0; i < points; ++i)
    {
        const float a = yup::MathConstants<float>::twoPi * (float) i / (float) points, c = std::cos (a), n = std::sin (a);
        const float px = cx + std::copysign (std::pow (std::abs (c), 0.84f), c) * rx, py = y + std::copysign (std::pow (std::abs (n), 0.84f), n) * ry;
        if (i == 0) tip.moveTo (px, py); else tip.lineTo (px, py);
    }
    tip.closeSubPath();
    skin::softShadow (g, tip, 0.0f, 1.2f * k, 1.8f * k, 0.95f);
    // full towards the player along its middle, falling away into shade at the sides and then at the two ends
    const auto edge = darker (colour, 0.60f), turn = darker (colour, 0.24f), face = darker (colour, 0.05f);
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        Stop (edge, cx - rx, 0.0f, 0.0f), Stop (turn, cx - rx * 0.72f, 0.0f, 0.14f), Stop (face, cx - rx * 0.24f, 0.0f, 0.38f),
        Stop (face, cx + rx * 0.24f, 0.0f, 0.62f), Stop (turn, cx + rx * 0.72f, 0.0f, 0.86f), Stop (edge, cx + rx, 0.0f, 1.0f) }));
    g.fillPath (tip);
    const auto shade = darker (colour, 0.75f);
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        Stop (shade.withAlpha (0.55f), 0.0f, y - ry, 0.0f), Stop (shade.withAlpha (0.12f), 0.0f, y - ry * 0.74f, 0.13f), Stop (shade.withAlpha (0.0f), 0.0f, y - ry * 0.40f, 0.30f),
        Stop (shade.withAlpha (0.0f), 0.0f, y + ry * 0.30f, 0.65f), Stop (shade.withAlpha (0.20f), 0.0f, y + ry * 0.72f, 0.86f), Stop (shade.withAlpha (0.70f), 0.0f, y + ry, 1.0f) }));
    g.fillPath (tip);
    // the gloss: a window mirrored above the middle, as long as the tip is
    g.setFillColor (yup::Colors::white.withAlpha (0.45f));
    g.fillEllipse (oval (y - ry * 0.26f, rx * 0.36f, ry * 0.44f));
    g.setFillColor (yup::Colors::white);
    g.fillEllipse (oval (y - ry * 0.30f, rx * 0.21f, ry * 0.31f));
    g.setStrokeColor (yup::Colors::black.withAlpha (0.7f));
    g.setStrokeWidth (0.5f);
    g.strokePath (tip);
}
float Fader::valueAtY (float y) const
{
    const float y0 = miniTop (capScale), y1 = (float) getHeight() - miniFoot (capScale, textScale);
    return yup::jlimit (0.0f, 1.0f, (y1 - y) / yup::jmax (1.0f, y1 - y0));
}

void Fader::paintMini (yup::Graphics& g)
{
    const auto b = getLocalBounds().to<float>();
    lastDrawn = getValue ? getValue() : 0.0f;
    lastTitle = title ? title() : yup::String();
    lastDisabled = isDisabled && isDisabled();
    auto fade = g.saveState();
    if (lastDisabled) g.setOpacity (0.3f);
    const float cx = std::floor (b.getCenterX()) + 0.5f;
    const float k = capScale, y0 = miniTop (k), y1 = b.getHeight() - miniFoot (k, textScale);
    const yup::Color ink = this->ink();   // printed on the organ's dark panel metal (owner, 2026-12-22), or on the H25R's wood
    // the scale: eleven marks at each side of the slot, the ends and the middle longer
    const float reach = b.getWidth() * 0.5f - 1.5f;
    for (int i = 0; i <= 10; ++i)
    {
        const float ty = std::floor (y1 - (y1 - y0) * (float) i / 10.0f) + 0.5f;
        const bool major = i % 5 == 0;
        g.setFillColor (ink.withAlpha (major ? 0.9f : 0.45f));
        const float h = major ? 1.0f : 0.7f, x0 = 6.0f * k, w = std::min (reach, (major ? 15.0f : 11.5f) * k) - x0;
        const float wl = scaleNumbers ? std::min (w, 11.5f * k - x0) : w;   // the numbers' place
        g.fillRect (R (cx - x0 - wl, ty - h * 0.5f, wl, h));
        if (endLabel && (i < 2 || i > 8)) continue;   // the end words' place
        g.fillRect (R (cx + x0, ty - h * 0.5f, w, h));
    }
    if (scaleNumbers)
        for (const int n : { 0, 5, 10 })
        {
            g.setFillColor (ink.withAlpha (0.8f));
            skin::text (g, yup::String (n), skin::sans (5.6f * textScale), R (b.getX(), y1 - (y1 - y0) * (float) n / 10.0f - 5.0f, cx - 12.2f * k - b.getX(), 10.0f),
                        yup::Justification::centerRight, 0.0f, 1.0f);
        }
    if (endLabel)
    {
        // the words at the two ends of the travel, right of the slot
        const auto f = skin::sans (5.9f * textScale);
        g.setFillColor (ink);
        for (const bool high : { false, true })
            skin::text (g, endLabel (high), f, R (cx + 9.5f * k, (high ? y0 : y1) - 4.0f, b.getRight() - cx - 9.0f * k, 8.0f), yup::Justification::centerLeft, 0.02f, 1.0f);
    }
    // the slot: cut square in the metal, its left and lower edges catching the light
    const R slot (cx - kCapSlotHalf * k, y0 - kCapSlotEnd * k, 2.0f * kCapSlotHalf * k, y1 - y0 + 2.0f * kCapSlotEnd * k);
    const float corner = 0.7f * k;
    g.setFillColor (yup::Colors::black.withAlpha (0.55f));
    g.fillRoundedRect (slot.enlarged (0.9f), corner + 0.9f);
    g.setFillColorGradient (yup::ColorGradient (yup::Colors::white.withAlpha (0.42f), slot.getX(), 0.0f, yup::Colors::white.withAlpha (0.10f), slot.getRight(), 0.0f, yup::ColorGradient::Linear));
    g.fillRoundedRect (slot.enlarged (0.5f), corner + 0.5f);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff000000), slot.getY(), yup::Color (0xff121110), slot.getBottom()));
    g.fillRoundedRect (slot, corner);
    paintSliderCap (g, slot, cx, y1 - (y1 - y0) * lastDrawn, k, capColour);
    // the name
    g.setFillColor (ink);
    auto tf = skin::sans (6.8f * textScale);
    // a name with its note value ("SPEED 1/16T") is a little smaller rather than cut
    for (float fs = 6.8f * textScale; fs > 5.0f * textScale && skin::textWidth (lastTitle, tf, 0.03f) > b.getWidth(); ) tf = skin::sans (fs -= 0.1f);
    skin::text (g, lastTitle, tf, R (b.getX() - 6.0f, b.getBottom() - 11.0f * textScale, b.getWidth() + 12.0f, 10.0f * textScale),
                yup::Justification::center, 0.03f, 1.0f);
}

// ---------------------------------------------------------------- the plate's level sliders

float Fader::valueAtX (float x) const
{
    const float x0 = kSlideEnd + kSlideTravel, x1 = (float) getWidth() - x0;
    return yup::jlimit (0.0f, 1.0f, (x - x0) / yup::jmax (1.0f, x1 - x0));
}

yup::Point<float> Fader::tipCentre() const
{
    const float x0 = kSlideEnd + kSlideTravel, v = getValue ? yup::jlimit (0.0f, 1.0f, getValue()) : 0.0f;
    return { x0 + ((float) getWidth() - 2.0f * x0) * v, kSlideLine };
}

void Fader::paintSlide (yup::Graphics& g)
{
    using Stop = yup::ColorGradient::ColorStop;
    const auto b = getLocalBounds().to<float>();
    lastDrawn = getValue ? getValue() : 0.0f;
    lastTitle = title ? title() : yup::String();
    lastDisabled = isDisabled && isDisabled();
    auto fade = g.saveState();
    if (lastDisabled) g.setOpacity (0.35f);
    const yup::Color print (0xff15161a), light = skin::mix (capColour, yup::Colors::white, 0.62f), dark = skin::mix (capColour, yup::Colors::black, 0.55f);
    g.setFillColor (print);
    auto tf = skin::sans (8.2f);
    for (float fs = 8.2f; fs > 6.0f && skin::textWidth (lastTitle, tf, 0.03f) > b.getWidth(); ) tf = skin::sans (fs -= 0.1f);
    skin::text (g, lastTitle, tf, R (b.getX() - 4.0f, 0.0f, b.getWidth() + 8.0f, 8.4f), yup::Justification::center, 0.03f, 1.0f);
    // the slot, cut in the aluminium, its lower edge catching the light
    const R slot (kSlideEnd, kSlideLine - 3.0f, b.getWidth() - 2.0f * kSlideEnd, 6.0f);
    g.setFillColor (yup::Colors::white.withAlpha (0.65f));
    g.fillRoundedRect (slot.translated (0.0f, 0.8f), 1.0f);
    g.setFillColor (yup::Color (0xff08090a));
    g.fillRoundedRect (slot, 1.0f);
    for (int i = 0; i < 8; ++i)
    {
        const float x = kSlideEnd + kSlideTravel + (b.getWidth() - 2.0f * (kSlideEnd + kSlideTravel)) * (float) i / 7.0f;
        const bool end = i == 0 || i == 7;
        if (endLabel && ! end) continue;
        g.setFillColor (yup::Color (0xff24262b));
        // the words at the two ends of a balance, instead of the numbers
        skin::text (g, endLabel ? endLabel (i == 7) : yup::String (i + 1), skin::sans (endLabel ? 6.2f : 6.4f),
                    endLabel ? R (i == 0 ? kSlideEnd : b.getWidth() - kSlideEnd - 40.0f, 18.4f, 40.0f, 8.0f) : R (x - 6.0f, 18.4f, 12.0f, 8.0f),
                    ! endLabel ? yup::Justification::center : i == 0 ? yup::Justification::centerLeft : yup::Justification::centerRight, 0.0f, 1.0f);
    }
    // the metal carriage in the slot, and over it the organ's own oval tip lying down (owner, 2027-01-02), lit from inside
    const auto c = tipCentre();
    auto oval = [&c] (float w, float h) { return R (c.getX() - w, c.getY() - h, 2.0f * w, 2.0f * h); };
    auto clip = g.saveState();
    const R carriage = skin::edges (std::max (slot.getX(), c.getX() - 12.0f), slot.getY() + 0.3f, std::min (slot.getRight(), c.getX() + 12.0f), slot.getBottom() - 0.3f);
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff6b645a), carriage.getY(), yup::Color (0xff332e29), carriage.getBottom()));
    g.fillRect (carriage);
    if (! lastDisabled)
    {
        // its light runs along the slot
        g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
            Stop (light.withAlpha (0.0f), c.getX() - 26.0f, 0.0f, 0.0f), Stop (light.withAlpha (0.85f), c.getX(), 0.0f, 0.5f), Stop (light.withAlpha (0.0f), c.getX() + 26.0f, 0.0f, 1.0f) }));
        g.fillRect (skin::edges (std::max (slot.getX(), c.getX() - 26.0f), c.getY() - 1.3f, std::min (slot.getRight(), c.getX() + 26.0f), c.getY() + 1.3f));
        for (const float spread : { 2.6f, 1.7f, 0.9f })
        {
            g.setFillColor (capColour.withAlpha (0.28f));
            g.fillRoundedRect (oval (kTipHalfW + spread, kTipHalfH + spread), kTipHalfH + spread);
        }
    }
    g.setFillColor (dark);
    g.fillRoundedRect (oval (kTipHalfW + 0.3f, kTipHalfH + 0.3f), kTipHalfH + 0.3f);
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Radial, {
        Stop (light, c.getX(), c.getY() - 0.8f, 0.0f), Stop (capColour, c.getX() + 5.6f, c.getY() - 0.8f, 0.55f), Stop (skin::mix (capColour, dark, 0.6f), c.getX() + 10.5f, c.getY() - 0.8f, 1.0f) }));
    g.fillRoundedRect (oval (kTipHalfW, kTipHalfH), kTipHalfH);
    // white-hot in the middle
    const float hot = lastDisabled ? 0.4f : 1.0f;
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Radial, {
        Stop (yup::Colors::white.withAlpha (hot), c.getX(), c.getY() - 1.2f, 0.0f), Stop (yup::Colors::white.withAlpha (0.85f * hot), c.getX() + 3.2f, c.getY() - 1.2f, 0.5f),
        Stop (yup::Colors::white.withAlpha (0.0f), c.getX() + 6.4f, c.getY() - 1.2f, 1.0f) }));
    g.fillEllipse (R (c.getX() - 6.4f, c.getY() - 4.1f, 12.8f, 5.8f));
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

LowreyAudioProcessorEditor::Menu LowreyAudioProcessorEditor::newMenu (yup::Component* target, yup::Point<float> at, bool above)
{
    menuActions.clear();
    nextMenuId = 1;
    yup::PopupMenu::Options options;
    options.withParentComponent (this);
    if (target != nullptr)
        options.withRelativePosition (target, above ? yup::PopupMenu::Placement::above() : yup::PopupMenu::Placement::below());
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
    // The events that pass here never say they come from a finger, but only a finger enters a control with its press
    // already under way (see hoverChanged): the mouse enters first and presses later.
    if (type == T::mouseDown) owner.pressUnderWay = true;
    else if (type == T::mouseUp || type == T::mouseMove) owner.pressUnderWay = false;
    if (type == T::mouseDown)
    {
        owner.ownPressAt = yup::Time::getMillisecondCounterHiRes();
        owner.helpMuted = true;
        if (! owner.noticeShown) owner.hideBubble();
    }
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
        if (auto* f = dynamic_cast<Fader*> (c))
            return f->mouseWheel (e.withPosition (f->getLocalPoint (this, e.getPosition())).withSourceComponent (f), wheel);
        if (auto* d = dynamic_cast<DrawbarControl*> (c))
            return d->mouseWheel (e.withPosition (d->getLocalPoint (this, e.getPosition())).withSourceComponent (d), wheel);
    }
    return false;
}

bool LowreyAudioProcessorEditor::MenuClickGuard::mouseWheelFiltered (yup::Component& root, const yup::MouseEvent& e, const yup::MouseWheelData&)
{
    // the wheel over a menu scrolls it; elsewhere it must not move a fader hidden by the menu
    return &root == owner.getTopLevelComponent() && owner.isMenuShowing() && ! owner.isInMenu (root, e.getPosition());
}

// Every button, switch and fader of the panel is tied to its parameter here, once: its menu, its help
// balloon (the text helpId in HelpTexts.h), what the host finds under the mouse, and its repaint when the
// parameter moves by itself all come from this.
void LowreyAudioProcessorEditor::wire (Control& c, const char* helpId, ParamOf id)
{
    jassert (lowrey::helpText (helpId) != nullptr);
    c.paramID = id;
    if (id) c.onMenu = [this, &c, id] { if (const char* now = id()) showParamMenu (now, c); };
    c.onHover = [this, &c, helpId] (bool in) { hoverChanged (&c, helpId, in); };
    panelControls.push_back (&c);
    surface.addAndMakeVisible (c);
}

void LowreyAudioProcessorEditor::wireFader (Fader& f, const char* helpId, ParamOf id)
{
    f.getValue = [this, id] { auto* p = proc.param (id()); return p != nullptr ? p->getNormalizedValue() : 0.0f; };
    f.setValue = [this, id] (float v) { if (auto* p = proc.param (id())) p->setValueNotifyingHost (p->convertToDenormalizedValue (v)); };
    f.onGesture = [this, id] (bool begin) { if (auto* p = proc.param (id())) { if (begin) p->beginChangeGesture(); else p->endChangeGesture(); } };
    f.onReset = [this, id, &f] { if (auto* p = proc.param (id())) proc.setPlain (id(), p->getDefaultValue()); f.repaint(); };
    wire (f, helpId, std::move (id));
}

void LowreyAudioProcessorEditor::wireToggle (Piston& b, const char* helpId, ParamOf id, std::function<void()> also)
{
    // an amount (the synthesizer's Ensemble send) is on from the first bit of it
    b.isLatched = [this, id]
    {
        const char* now = id();
        auto* p = now != nullptr ? proc.param (now) : nullptr;
        return p != nullptr && (p->isStepped() ? p->getValue() >= 0.5f : p->getValue() > 0.0f);
    };
    b.onPress = [this, id, also, &b]
    {
        if (const char* now = id()) proc.setPlain (now, b.isLatched() ? 0.0f : 1.0f);
        b.repaint();
        if (also) also();
    };
    wire (b, helpId, std::move (id));
}

// one of the lit keys that share a stepped parameter: a press picks its value and puts the others out
void LowreyAudioProcessorEditor::wireChoice (Piston& b, const char* helpId, const char* id, int value, yup::Color colour, const char* name)
{
    b.lamp = true;
    b.lampColor = colour;
    b.setText (name);
    b.isLatched = [this, id, value] { return (int) std::lround (proc.getPlain (id)) == value; };
    b.onPress = [this, id, value] { proc.setPlain (id, (float) value); timerCallback(); };
    wire (b, helpId, [id] { return id; });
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

    prevButton.onPress   = [this] { stepPreset (-1); };
    nextButton.onPress   = [this] { stepPreset (1); };
    saveButton.onPress   = [this] { savePresetAs(); };
    loadButton.onPress   = [this] { loadPresetFromFile(); };
    vuUpper.onHover = [this] (bool in) { hoverChanged (&vuUpper, "ui_vu_upper", in); };
    vuLower.onHover = [this] (bool in) { hoverChanged (&vuLower, "ui_vu_lower", in); };
    wire (prevButton, "ui_prev");
    wire (nextButton, "ui_next");
    wire (saveButton, "ui_save");
    wire (loadButton, "ui_load");

    // the two that sound only while they are held
    auto held = [this] (Piston& b, const char* id)
    {
        b.onPress   = [this, id] { proc.setPlain (id, 1.0f); };
        b.onRelease = [this, id] { proc.setPlain (id, 0.0f); };
        wire (b, id, [id] { return id; });
    };
    held (glideButton, kParamGlide);
    held (harpButton, kParamHarp);
    // pushed in and lit whatever holds them: the mouse, the pedal pushed onto them or a MIDI pedal
    glideButton.isLatched = [this] { return proc.getPlain (kParamGlide) > 0.5f; };
    harpButton.isLatched = [this] { return proc.getPlain (kParamHarp) > 0.5f; };

    // lit while its page is open and for as long as the split is on: with the page closed nothing else
    // showed it, and a split left on by mistake went unnoticed (owner, 2026-12-25)
    splitButton.isLatched = [this] { return proc.getPlain (kParamMidiLayout) >= 0.5f; };
    splitButton.onPress   = [this] { showSplitMenu(); };
    wire (splitButton, "ui_split");
    // the Symphonizer section on/off (owner, 2026-12-22): off, its plate leaves the panel and the window
    // gets shorter; on, it comes back
    wireToggle (symphButton, kParamSymphOn, [] { return kParamSymphOn; }, [this] { proc.symphByHand = symphShown(); timerCallback(); });
    {
        // the stop tabs' shadows on the metal, behind every tab (they follow each tablet as it moves)
        tabShadows.fn = [this] (yup::Graphics& g) { for (auto& t : tabs) if (t->isVisible()) t->paintShadow (g); };
        surface.addAndMakeVisible (tabShadows);
        tabShadows.toBack();
        plateNames.fn = [this] (yup::Graphics& g) { paintPlateNames (g); };
        surface.addAndMakeVisible (plateNames);
        plateNames.toBack();
        background.toBack();   // the console's cached painting stays at the very back
    }
    // the String Symphonizer (the Lowrey "Brass and String Symphonizer" panel, owner's photo): each
    // button latches on its own; Cancel Preset puts out the three strings. With the H25-4 model the same
    // six buttons are Cancel Lower and its five Symphonic Strings (Cello 16', Viola 8', Violina 4' upper,
    // Viola 8', Violina 4' lower).
    {
        static const char* ids[6] = { kParamStringCancel, kParamStringLow, kParamStringHigh, kParamStringChorus, kParamStringTouchVib, nullptr };
        static const char* h25Ids[6] = { kParamStringCancel, kParamH25StringIds[0], kParamH25StringIds[1], kParamH25StringIds[2],
                                         kParamH25StringIds[3], kParamH25StringIds[4] };
        for (auto* k : { &synthEnsKey, &synthSoloKey, &synthCancelKey }) plateKeys.push_back (k);
        auto lit = [this] (auto& list) { for (auto& k : list) plateKeys.push_back (&k); };
        lit (strLamps); lit (strManualKeys); lit (choirLamps); lit (synthWaveKeys); lit (synthTypeKeys); lit (synthManualKeys);
        lit (soloWaveKeys); lit (soloManualKeys); plateKeys.push_back (&soloOnKey); plateKeys.push_back (&strBassKey);
        keyGlow.fn = [this] (yup::Graphics& g) { paintKeyGlow (g); };
        surface.addAndMakeVisible (keyGlow);
        for (int i = 0; i < 6; ++i)
        {
            auto& b = strLamps[i];
            b.lamp = true;
            b.lampColor = stringLampColour (false, i);
            // the Symphonic set's help: see helpNow
            wireToggle (b, ids[i] != nullptr ? ids[i] : "ui_str_off", [this, i] { return symStrings() ? h25Ids[i] : ids[i]; },
                        [this] { timerCallback(); });
        }
        // the Freeman's sixth is no switch: Cancel Preset, which puts the voices out
        strLamps[5].onPress = [this, flip = strLamps[5].onPress]
        {
            if (! symStrings()) for (auto* v : { kParamStringLow, kParamStringHigh }) proc.setPlain (v, 0.0f);
            flip();
        };
    }
    {
        // the strings' own model (owner, 2026-12-22): the Freeman, or the H25-4's and D575's Symphonic Strings
        // The keys' colours say what they do (owner, 2026-12-25): white only for what cancels, as on the GAK25H; UPPER
        // green and LOWER yellow, as its string buttons under KEYBOARD; PEDALS and the filter's types blue; solos red
        // four sets of strings and a name for each: a menu, not four small keys (owner, 2026-12-26)
        strModelButton.choice = [this]
        {
            static const char* sets[] = { "SYMPHONIC", "TGS", "COTILLION" };
            return yup::String (symStrings() ? sets[std::clamp ((int) std::lround (proc.getPlain (kParamStringsSet)), 0, 2)] : "FREEMAN");
        };
        strModelButton.onPress = [this] { showStringsMenu(); };
        wire (strModelButton, kParamStringsModel, [] { return kParamStringsModel; });

        // where the sound comes out (owner, 2026-12-28): one of the real Leslies, by the name on its label, or none
        outputButton.choice = [this]
        {
            const int mode = leslieMode();
            return yup::String (mode == kLeslieLine ? "LINE" : mode == kLeslieStereo ? (electronicRotor() ? "MX-1" : "STEREO") : lowrey::leslie::Speakers::kUnitNames[proc.getLeslieUnit()]);
        };
        outputButton.onPress = [this] { showOutputMenu(); };
        // which notes the AOC adds and who plays them, beside its rocker (owner, 2027-01-02)
        aocButton.choice = [this] { return yup::String (proc.getPlain (kParamAocOpen) >= 0.5f ? "OPEN" : "CLOSE"); };
        aocButton.onPress = [this] { showAocMenu(); };
        wire (aocButton, kParamAocOpen, [] { return kParamAocOpen; });
        ensembleButton.choice = [this] { return yup::String (proc.getPlain (kParamEnsembleCircuit) >= 0.5f ? "MX-1" : "H25-4"); };
        ensembleButton.onPress = [this] { showEnsembleMenu(); };
        wire (ensembleButton, kParamEnsembleCircuit, [] { return kParamEnsembleCircuit; });
        wire (outputButton, kParamLeslieExt, [] { return kParamLeslieExt; });

        // the Symphonizer synthesizer (owner, 2026-12-22): its faders, then its lit keys
        for (int i = 0; i < kNumSynthFaders; ++i)
        {
            auto& f = synthFaders[i];
            const auto& d = kSynthFaders[i];
            f.kind = Fader::Slide;
            f.title = [&d] { return yup::String (d.label); };
            wireFader (f, d.id, [&d] { return d.id; });
            // in time with the DAW (SYNC on) the Repeat and the Tremolo's Speed go by note values, written after the name
            const bool isRepeat = std::strcmp (d.id, "synth_repeat") == 0;
            if (! isRepeat && std::strcmp (d.id, "synth_trem_speed") != 0) continue;
            auto synced = [this] { return proc.getPlain (kParamRepeatSync) >= 0.5f; };
            f.title = [this, &d, synced, isRepeat]
            {
                if (! synced()) return yup::String (d.label);
                if (! isRepeat) return "TREM " + yup::String (kTremNoteNames[synthTremNote (proc.getPlain (d.id))]);
                const int n = synthRepeatNote (proc.getPlain (d.id));
                return n < 0 ? yup::String (d.label) : "REPEAT " + yup::String (kRepeatNoteNames[n]);
            };
            f.steps = [synced, isRepeat] { return ! synced() ? 0 : isRepeat ? kNumRepeatNotes : kNumTremNotes - 1; };
            f.setValue = [&f, set = f.setValue] (float v)
            {
                const int n = f.steps();
                set (n > 0 ? std::round (v * (float) n) / (float) n : v);
            };
        }
        for (int i = -1; i < kNumSynthExtraFaders; ++i)   // the brass networks after the filter's level have no faders any more (owner, 2027-01-02)
        {
            auto& f = i < 0 ? synthFilteredFader : synthExtraFaders[i];
            const auto& d = i < 0 ? kSynthMixFaders[0] : kSynthExtraFaders[i];
            f.kind = Fader::Slide;
            f.title = [&d] { return yup::String (d.label); };
            wireFader (f, d.id, [&d] { return d.id; });
        }
        synthBreathFader.kind = Fader::Slide;
        synthBreathFader.title = [] { return yup::String (kSynthBreathFader.label); };
        wireFader (synthBreathFader, kSynthBreathFader.id, [] { return kSynthBreathFader.id; });
        // the wave, the filter's type and the manual, one key lit in each; the sends and switches, each on its own
        const auto red = kBlockColours[kOrchestralBlock], blue = kBlockColours[kCustomBlock], green = kBlockColours[kSoloBlock], yellow = kBlockColours[kStringsBlock];
        for (int i = 0; i < kNumSynthFaders; ++i) synthFaders[i].capColour = i >= 5 && i <= 16 ? blue : red;
        synthBreathFader.capColour = red; synthFilteredFader.capColour = blue;
        for (auto& f : synthExtraFaders) f.capColour = red;
        static const char* waveHelp[3] = { "ui_wave_square", "ui_wave_saw", "ui_wave_pulse" };
        static const char* waves[3] = { "SQUARE", "SAW", "PULSE" };
        static const char* manuals[3] = { "LOWER", "UPPER", "PEDALS" };
        for (int i = 0; i < 3; ++i)
        {
            wireChoice (synthWaveKeys[i], waveHelp[i], kParamSynthWave, i, red, waves[i]);
            wireChoice (synthManualKeys[i], kParamSynthManual, kParamSynthManual, i, red, manuals[i]);
            wireChoice (soloWaveKeys[i], kParamSoloWave, kParamSoloWave, i, green, waves[i]);
            if (i < 2) wireChoice (soloManualKeys[i], kParamSoloManual, kParamSoloManual, i, green, manuals[i]);
        }
        for (int i = 0; i < kNumSoloFaders; ++i)
        {
            auto& f = soloFaders[i];
            const auto& d = kSoloFaders[i];
            f.kind = Fader::Slide;
            f.title = [&d] { return yup::String (d.label); };
            f.capColour = green;
            wireFader (f, d.id, [&d] { return d.id; });
        }
        // the filter's type: the two Low Passes are one type and the switch that gives it four poles
        static const char* types[4] = { "LOW\n12 dB", "BAND", "HIGH", "LOW\n24 dB" };
        for (int i = 0; i < 4; ++i)
        {
            const bool four = i == 3;
            auto& k = synthTypeKeys[i];
            wireChoice (k, four ? kParamSynthFourPole : kParamSynthFilter, four ? kParamSynthFourPole : kParamSynthFilter, i, blue, types[i]);
            const int type = four ? 0 : i;
            k.isLatched = [this, type, four]
            {
                return (int) std::lround (proc.getPlain (kParamSynthFilter)) == type && (type != 0 || (proc.getPlain (kParamSynthFourPole) >= 0.5f) == four);
            };
            k.onPress = [this, type, four]
            {
                proc.setPlain (kParamSynthFilter, (float) type);
                if (type == 0) proc.setPlain (kParamSynthFourPole, four ? 1.0f : 0.0f);
                timerCallback();
            };
        }
        auto lampKey = [this] (Piston& b, const char* helpId, const char* id, yup::Color colour, const char* name)
        {
            b.lamp = true;
            b.lampColor = colour;
            b.setText (name);
            wireToggle (b, helpId, [id] { return id; });
        };
        lampKey (synthEnsKey, "ui_synth_ens", "synth_ensemble", red, "ENSEMBLE");
        lampKey (synthSoloKey, kParamSynthMode, kParamSynthMode, red, "ONE\nNOTE");
        lampKey (synthCancelKey, kParamSynthCancel, kParamSynthCancel, sc::keyWhite, "CANCEL\nORGAN");
        lampKey (soloOnKey, kParamSoloOn, kParamSoloOn, green, "SOLO\nON");
        lampKey (strBassKey, kParamStringsBass, kParamStringsBass, yellow, "DOUBLE\nBASS");
    }

    sizeButton.onPress = [this] { showSizeMenu(); };
    wire (sizeButton, "ui_size");
    for (int i = 0; i < kNumDrawbars; ++i)
    {
        auto& bar = drawbars[i];
        const auto& d = kDrawbars[i];
        bar.colour = d.colour;
        bar.pitch = printedFeet (d.pitch);
        bar.getPlace = [this, &d] { return proc.getPlain (d.tab) > 0.5f ? 1 + (int) std::lround (proc.getPlain (d.id)) : 0; };
        bar.setPlace = [this, &d] (int place)
        {
            if (auto* p = proc.param (d.id); place > 0 && p->getValue() != (float) (place - 1)) p->setValueNotifyingHost ((float) (place - 1));
            proc.setPlain (d.tab, place > 0 ? 1.0f : 0.0f);
        };
        bar.onGesture = [this, &d] (bool begin) { auto* p = proc.param (d.id); if (begin) p->beginChangeGesture(); else p->endChangeGesture(); };
        wire (bar, d.id, [&d] { return d.id; });
    }
    // the organs in sight, pressed in at the one that plays (neither for a preset that mixes them)
    organSwitch.fn = [this] (yup::Graphics& g) { Piston::paintWallSwitch (g, organSwitch.getLocalBounds(), organKeys); };
    surface.addAndMakeVisible (organSwitch);
    for (int i = 0; i < LowreyAudioProcessor::kNumOrgans; ++i)
    {
        organKeys[i].isLatched = [this, i] { return proc.getOrgan() == i; };
        organKeys[i].onPress = [this, i]
        {
            if (proc.getOrgan() == i) return;
            proc.setOrgan (i);
            proc.changedByHand();
            dressPanel();
            for (auto& k : organKeys) k.repaint();
        };
        organKeys[i].wall = true;
        wire (organKeys[i], "ui_organ");
    }
    // not a parameter: saved with the project, as in the right-click menu
    limiterButton.isLatched = [this] { return proc.getLimiter(); };
    limiterButton.isIdle = [this] { return leslieMode() == kLeslieLine; };
    limiterButton.onPress = [this] { proc.setLimiter (! proc.getLimiter()); proc.changedByHand(); limiterButton.repaint(); };
    wire (limiterButton, "ui_limiter");
    splitButton.opensMenu = sizeButton.opensMenu = layoutButton.opensMenu = true;
    layoutButton.onPress = [this] { showLayoutMenu(); };
    wire (layoutButton, "ui_layout");

    auto setupFader = [this] (Fader& f, const char* id) { wireFader (f, id, [id] { return id; }); };
    // the hardware is on the metal strip above the Swell stops: T-handle slide levers, each with
    // its name printed above and the ends of its travel below (owner, 2026-12-17)
    // an upright fader with a white cap, as the synthesizer's; the organ's own have black ones (owner, 2026-12-26)
    for (auto* f : { &expressionFader, &wowPedalFader, &driveFader, &masterFader, &harpSpeedFader, &chorusSpeedFader, &repeatFader })
    {
        f->capColour = yup::Color (0xff2b2a2c);
        f->capScale = 1.4f;
    }
    auto mini = [] (Fader& f, const char* name)
    {
        f.kind = Fader::Mini;
        f.title = [name] { return yup::String (name); };
        f.textScale = 1.1f;
    };
    // the expression pedal with its two side switches, as on the organs: Glide at its left, the Golden Harp at its right
    // (owner, 2026-12-26; D575 description, H25-4 and GAK25H manuals)
    // one shoe, as on the H25R: with WOW, the switch on the metal beside its heel, it plays the wah instead of the volume
    // (owner, 2026-12-31: a second pedal is rare). Two faders in one place, each with its own parameter; one is shown
    expressionFader.kind = wowPedalFader.kind = Fader::Pedal;
    wowPedalFader.shoeName = "WOW";
    glideButton.paddle = -1;
    harpButton.paddle = 1;
    expressionFader.onSide = wowPedalFader.onSide = [this] (int side, bool on) { proc.setPlain (side < 0 ? kParamGlide : kParamHarp, on ? 1.0f : 0.0f); (side < 0 ? glideButton : harpButton).repaint(); };
    mini (driveFader, "DRIVE");
    mini (masterFader, "MASTER");
    setupFader (expressionFader, kParamExpression);
    setupFader (wowPedalFader, kParamPedalWowFoot);
    wowSwitch.heel = true;
    wireToggle (wowSwitch, kParamPedalWow, [] { return kParamPedalWow; }, [this] { timerCallback(); });
    setupFader (masterFader, kParamMaster);
    // each beside what it sets (owner, 2026-12-24): the Golden Harp's speed after HARP, the chorus's under its
    // rocker, the Wow Wow's three after its rockers
    mini (harpSpeedFader, "HARP");
    setupFader (harpSpeedFader, kParamHarpSpeed);
    mini (chorusSpeedFader, "PHASE");
    mini (wowAttackFader, "ATTACK");
    mini (wowDecayFader, "DECAY");
    mini (wowVolumeFader, "VOLUME");
    for (auto* f : { &wowAttackFader, &wowDecayFader, &wowVolumeFader }) { f->capColour = sc::green; f->capScale = 1.4f; }   // green, as their rockers (owner)
    setupFader (wowAttackFader, kParamWowAttack);
    setupFader (wowDecayFader, kParamWowDecay);
    setupFader (wowVolumeFader, kParamBrassVolume);
    // the strings' faders (the Freeman's own controls)
    auto slide = [] (Fader& f, const char* name, PlateBlock block)
    {
        f.kind = Fader::Slide;
        f.title = [name] { return yup::String (name); };
        f.capColour = kBlockColours[block];
    };
    slide (strVolumeFader, "UPPER VOLUME", kStringsBlock);
    slide (strVolumeLowerFader, "LOWER VOLUME", kStringsBlock);
    slide (strVolumePedalFader, "PEDAL VOLUME", kStringsBlock);
    slide (strSustainFader, "SUSTAIN", kStringsBlock);
    slide (strBassFader, "BASS", kStringsBlock);
    slide (strTrebleFader, "TREBLE", kStringsBlock);
    slide (strAnimFader, "ANIMATION", kStringsBlock);
    slide (strReverbFader, "REVERB", kStringsBlock);
    slide (strBalanceFader, "BALANCE", kStringsBlock);
    slide (choirVolumeFader, "VOLUME", kChoirBlock);
    // the Freeman's Keyboard Balance sets the keyboard's low half against its high half; the H25-4's
    // balance lever the lower strings against the upper ones
    strBalanceFader.endLabel = [this] (bool high) { return yup::String (symStrings() ? (high ? "UPPER" : "LOWER") : (high ? "HIGH" : "LOW")); };
    for (auto* f : { &strVolumeFader, &strVolumeLowerFader, &strVolumePedalFader, &strSustainFader, &strBassFader, &strTrebleFader, &strAnimFader, &strReverbFader, &strBalanceFader, &choirVolumeFader })
        plateSlides.push_back (f);
    for (int i = 0; i < kNumSynthFaders - 1; ++i) plateSlides.push_back (&synthFaders[i]);   // the last, the Ensemble send, is a key
    plateSlides.push_back (&synthFilteredFader);
    plateSlides.push_back (&synthBreathFader);
    for (auto& f : synthExtraFaders) plateSlides.push_back (&f);
    for (auto& f : soloFaders) plateSlides.push_back (&f);
    setupFader (strBassFader, kParamStringBass);
    setupFader (strTrebleFader, kParamStringTreble);
    setupFader (strSustainFader, kParamStringSustain);
    setupFader (strVolumeFader, kParamStringVolume);
    setupFader (strVolumeLowerFader, kParamStringVolumeLower);
    setupFader (strVolumePedalFader, kParamStringsPedalVolume);
    setupFader (strAnimFader, kParamStringAnim);
    setupFader (strBalanceFader, kParamStringBalance);
    setupFader (strReverbFader, kParamStringReverb);
    wireChoice (strManualKeys[0], kParamStringManual, kParamStringManual, 0, kBlockColours[kStringsBlock], "LOWER");
    wireChoice (strManualKeys[1], kParamStringManual, kParamStringManual, 1, kBlockColours[kStringsBlock], "UPPER");
    // the Symphonic Strings have voices for each manual instead: there these two rest, unlit, as the tone faders do
    for (auto& k : strManualKeys)
    {
        k.isLatched = [this, lit = k.isLatched] { return ! symStrings() && lit(); };
        k.onPress = [this, press = k.onPress] { if (! symStrings()) press(); };
    }
    // the Symphonic strings have no such controls: they rest, faded
    for (auto* f : { &strBassFader, &strTrebleFader, &strAnimFader, &strReverbFader }) f->isDisabled = [this] { return symStrings(); };
    // the D575 Choir: Upper Choir, Lower Choir, Solo Voice (each on its own), the volume, the vowel
    {
        setupFader (choirVolumeFader, kParamChoirVolume);
        static const char* names[3] = { "UPPER", "LOWER", "SOLO\nVOICE" };
        for (int i = 0; i < 3; ++i)
        {
            auto& b = choirLamps[i];
            b.lamp = true;
            b.lampColor = kBlockColours[kChoirBlock];
            wireToggle (b, kParamChoirIds[i], [i] { return kParamChoirIds[i]; },
                        [this] { timerCallback(); });
            b.setText (names[i]);
            b.onStale = [this] { choirVowels.repaint(); };
        }
        // the vowel of the moment: six keys, the sounding one lit. A click on one holds that vowel, framed in white; a click on
        // the held one lets them take turns again, as on the organ (owner, 2026-12-26)
        const auto held = [this] { return (int) std::lround (proc.getPlain (kParamChoirVowel)); };   // 0: none
        choirVowels.fn = [this, held] (yup::Graphics& g)
        {
            const int keep = held(), v = keep > 0 ? keep - 1 : proc.getChoirVowel();
            choirVowelShown = proc.getChoirVowel();
            choirHeldShown = keep;
            const bool on = proc.getPlain (kParamChoirIds[0]) >= 0.5f || proc.getPlain (kParamChoirIds[1]) >= 0.5f
                         || proc.getPlain (kParamChoirIds[2]) >= 0.5f;
            const auto violet = kBlockColours[kChoirBlock];
            for (int i = 0; i < 6; ++i)
            {
                const R c = choirVowels.cell (i);
                const bool lit = on && i == v, kept = i == keep - 1;
                g.setFillColor (yup::Color (0xff101114));
                g.fillRoundedRect (c, 2.4f);
                const R cap = c.reduced (2.2f);
                if (lit)
                    g.setFillColorGradient (yup::ColorGradient (skin::mix (violet, yup::Colors::white, 0.92f), cap.getCenterX(), cap.getCenterY(), skin::mix (violet, yup::Colors::white, 0.25f),
                                                                cap.getRight(), cap.getCenterY(), yup::ColorGradient::Radial));
                else
                    g.setFillColorGradient (skin::vgrad (skin::mix (violet, yup::Colors::black, 0.50f), cap.getY(), skin::mix (violet, yup::Colors::black, 0.64f), cap.getBottom()));
                g.fillRoundedRect (cap, 1.6f);
                g.setFillColor (yup::Colors::white.withAlpha (lit ? 0.35f : 0.16f));
                g.fillRoundedRect (cap.reduced (1.0f, 0.8f).withHeight (cap.getHeight() * 0.26f), 1.4f);
                if (kept)
                {
                    g.setStrokeColor (yup::Colors::white);
                    g.setStrokeWidth (1.3f);
                    g.strokeRoundedRect (c.reduced (0.8f), 2.2f);
                }
                g.setFillColor (lit ? yup::Color (0xff0c0d10) : yup::Colors::white);
                skin::text (g, lowrey::ChoirD575::kVowelNames[i], skin::sans (8.8f), c, yup::Justification::center, 0.04f, 1.0f);
            }
        };
        choirVowels.stale = [this, held] { return held() != choirHeldShown; };
        choirVowels.onPress = [this, held] (int i) { proc.setPlain (kParamChoirVowel, held() == i + 1 ? 0.0f : (float) (i + 1)); choirVowels.repaint(); };
        wire (choirVowels, kParamChoirVowel, [] { return kParamChoirVowel; });
    }
    setupFader (chorusSpeedFader, kParamChorusSpeed);
    setupFader (driveFader, kParamDrive);
    // The MX-1's two sliders. Its sustain has one, and the rocker's Long is that one at its top: so the cap stands there, and
    // moving it takes the rocker back to its middle.
    mini (sustainFader, "SUSTAIN");
    mini (percussFader, "PERCUSS");
    for (auto* f : { &sustainFader, &percussFader }) f->capScale = 1.4f;
    sustainFader.capColour = sc::green; percussFader.capColour = yup::Color (0xff2347b8);   // as their rockers on that panel, among the black ones
    setupFader (sustainFader, kParamMX1Sustain);
    setupFader (percussFader, kParamMX1Percuss);
    sustainFader.getValue = [this, value = sustainFader.getValue] { return proc.getPlain ("fx_sust_long") > 0.5f ? 1.0f : value(); };
    auto fromLong = [this] { if (proc.getPlain ("fx_sust_long") > 0.5f) proc.setPlain ("fx_sust_long", 0.0f); };
    sustainFader.setValue = [set = sustainFader.setValue, fromLong] (float v) { set (v); fromLong(); };
    sustainFader.onReset = [reset = sustainFader.onReset, fromLong] { fromLong(); reset(); };
    // There is no CLEAN any more (owner, 2026-12-09): on the Leslies and on Stereo the signal goes from
    // the power amp into a speaker, so the tubes are always there; LINE is the clean signal. The
    // "clean" parameter stays registered (old projects and automation open), but does nothing.
    driveFader.onReset = [this]
    {
        if (driveFader.isDisabled()) return;
        proc.setPlain (kParamDrive, 0.0f); driveFader.repaint();
    };
    // a line output has no Drive (owner, 2026-12-09): with MODE on LINE the fader rests
    driveFader.isDisabled = [this] { return leslieMode() == kLeslieLine; };

    // Marimba Repeat speed: strikes per second, or with SYNC on a note value at the DAW's tempo.
    // The one lever moves whichever of the two parameters is in use.
    {
        auto synced = [this] { return proc.getPlain (kParamRepeatSync) >= 0.5f; };
        auto activeId = [synced] { return synced() ? kParamRepeatNote : kParamRepeatSpeed; };
        wireFader (repeatFader, kParamRepeatSpeed, activeId);
        mini (repeatFader, "REPEAT");
        repeatFader.title = [this, synced]
        {
            if (! synced()) return yup::String ("REPEAT");
            const int n = yup::jlimit (0, kNumRepeatNotes - 1, (int) std::lround (proc.getPlain (kParamRepeatNote)));
            return "REP. " + yup::String (kRepeatNoteNames[n]);
        };
        repeatFader.getValue = [this, synced]
        {
            if (synced()) return proc.getPlain (kParamRepeatNote) / (float) (kNumRepeatNotes - 1);
            auto* p = proc.param (kParamRepeatSpeed);
            return p != nullptr ? p->getNormalizedValue() : 0.0f;
        };
        repeatFader.setValue = [this, synced, activeId] (float v)
        {
            auto* p = proc.param (activeId());
            if (p == nullptr) return;
            if (synced()) p->setValueNotifyingHost ((float) std::lround (v * (float) (kNumRepeatNotes - 1)));
            else p->setValueNotifyingHost (p->convertToDenormalizedValue (v));
        };
        repeatFader.steps = [synced] { return synced() ? kNumRepeatNotes - 1 : 0; };
        wireToggle (syncButton, kParamRepeatSync, [] { return kParamRepeatSync; }, [this] { repeatFader.repaint(); timerCallback(); });
    }

    bubble.setVisible (false);
    addChildComponent (bubble);

    arrangement = lowrey::UserSettings::getPanel();
#if YUP_EMSCRIPTEN
    // the page keeps no settings file: the browser remembers the choice, and a link can make it (?panel=1 to 3)
    arrangement = EM_ASM_INT ({
        const asked = /[?&]panel=([123])/.exec (location.search);
        let kept = null;
        try { kept = localStorage.getItem ("sso25.panel"); } catch (e) {}
        const n = asked ? asked[1] : kept;
        return n === "2" ? 1 : n === "3" ? 2 : 0;
    });
#endif
    arrangement = arrangementHeard (arrangement);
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
    // closed with the mouse still down, its release never comes: GLIDE or HARP stayed on, and the DAW's automation
    // went on waiting for the end of a fader's move
    for (auto* c : panelControls) c->letGo();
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
    return sizeAt (s);
}

// Whole points, rounded the same way wherever the window is given its size
yup::Size<int> LowreyAudioProcessorEditor::sizeAt (float s) const
{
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
    plateScale = 0.0f;
#if YUP_EMSCRIPTEN
    // The page decides the size of the window, and stretched a smaller one back: the panel looked soft beside a huge
    // keyboard. So the window stays, and the console takes the size in it, up to the one that fits.
    heldScale = 0.0f;
    viewZoom = 1.0f;
    if (s < fitScale())
    {
        heldScale = s;
        heldSize = getSize();
        heldTop = (getHeight() - (float) baseH * s) * 0.5f;
    }
    resized();
    repaint();
#else
    askedScale = s;
    askedFrom = getSize();
    askedSince = nowMs();
    askedAgain = 0;
    setSize (sizeAt (s).to<float>());
#endif
}

float LowreyAudioProcessorEditor::getScale() const
{
#if YUP_EMSCRIPTEN
    return fitScale();
#else
    return baseW > 0 ? getWidth() / (float) baseW : 1.0f;
#endif
}

void LowreyAudioProcessorEditor::resized()
{
    if (baseW <= 0) return;
    if (heldScale > 0.0f && getSize() != heldSize) heldScale = 0.0f;   // the page was resized: fit it again
    // resized by hand: that is the scale now. Counted in frames too: on a slow computer the answer to the plate's own
    // change of size came later than that, and was taken for the user's
    if (plateScale > 0.0f && plateFrames > 40 && nowMs() - plateSince > 700) plateScale = 0.0f;
    // the console scales as a whole; if a host forces another aspect ratio it is centred
    surface.setBounds (0.0f, 0.0f, (float) baseW, (float) baseH);
    tabShadows.setBounds (0.0f, 0.0f, (float) baseW, (float) baseH);
    applyView();
    proc.setUiScale (fitScale());
    // the help bubble waits until the size stops changing, or it flashed on and off while dragging
    hideBubble();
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
    hideBubble();
}

void LowreyAudioProcessorEditor::moveView (yup::Point<float> delta)
{
    if (viewZoom <= 1.0f) return;
    viewOrigin += delta;
    applyView();
    hideBubble();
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
    // the finger went down on a button: SYMPH moves the panel under it, and on a slow phone the finger could seem to rest
    // on the wood by now
    for (auto* control : panelControls)
        if (auto* p = dynamic_cast<Piston*> (control); p != nullptr && p->isHeld()) return;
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
    for (auto& t : tabs) if (t->isVisible() && t->getBounds().contains (p)) return ptr (t->activeId());
    for (auto it = panelControls.rbegin(); it != panelControls.rend(); ++it)   // the last added lies on top
        if (auto* c = *it; c->isVisible() && c->paramID && c->getBounds().contains (p))
        {
            const char* id = c->paramID();
            return id != nullptr ? ptr (id) : nullptr;
        }
    return nullptr;
}

// ------------------------------------------------------------------------------- menus

void LowreyAudioProcessorEditor::showSizeMenu()
{
    auto m = newMenu (&sizeButton);
    const float cur = getScale();
    // sizes bigger than the screen would leave part of the console outside it
    float fits = kMaxScale;
#if YUP_EMSCRIPTEN
    fits = baseW > 0 ? yup::jmin (getWidth() / (float) baseW, getHeight() / (float) baseH) : 1.0f;
    const float always = 0.0f, whole = fits;
#else
    const float always = 1.0f, whole = defaultScale();
    if (auto screen = yup::Desktop::getInstance()->getPrimaryScreen())
        fits = yup::jmin ((float) screen->workArea.getWidth() / (float) baseW, (float) screen->workArea.getHeight() / (float) baseH);
#endif
    for (float s : { 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f })
        m.item (yup::String (yup::roundToInt (s * 100.0f)) + "%", s <= fits + 0.01f || s <= always, std::abs (cur - s) < 0.02f, [this, s] { setScale (s); proc.changedByHand(); });
    m.separator();
    m.item ("Fit to screen", true, false, [this, whole] { setScale (whole); proc.changedByHand(); });
    showMenu (m);
}

// Whose strings the plate's section plays: the Freeman's, or one of the three sets of Symphonic Strings
void LowreyAudioProcessorEditor::showStringsMenu()
{
    const int set = symStrings() ? (int) std::lround (proc.getPlain (kParamStringsSet)) : -1;
    auto m = newMenu (&strModelButton, {}, true);
    m.item ("Freeman: the String Symphonizer", true, set < 0, [this] { chooseStrings (0, -1); });
    m.item ("TGS: the Symphonic Holiday's", true, set == 1, [this] { chooseStrings (1, 1); });
    m.item ("Symphonic: the H25-4's", true, set == 0, [this] { chooseStrings (1, 0); });
    m.item ("Cotillion: the D575's", true, set == 2, [this] { chooseStrings (1, 2); });
    showMenu (m);
}

// The way out: a Leslie is two things, the parameter on Internal and the unit the speaker's choice holds
void LowreyAudioProcessorEditor::showOutputMenu()
{
    using lowrey::leslie::Speakers;
    const int mode = leslieMode();
    auto m = newMenu (&outputButton, {}, true);
    static constexpr const char* notes[Speakers::kNumUnits] = { "the Heritage's Leslie, 8\" speaker", "the Lincolnwood's Leslie, 10\" speaker",
                                                                "the Lincolnwood Deluxe's Rotosonic, the speaker turns",
                                                                "the Multi-Rank system, two cabinets with a celeste" };
    for (int u = 0; u < Speakers::kNumUnits; ++u)
        m.item (yup::String (Speakers::kUnitNames[u]) + ": " + notes[u], true, mode == kLeslieInternal && proc.getLeslieUnit() == u, [this, u]
        {
            proc.setLeslieUnit (u);
            proc.setPlain (kParamLeslieExt, (float) kLeslieInternal);
            proc.changedByHand();
            timerCallback();
        });
    const bool multiRank = mode == kLeslieInternal && proc.getLeslieUnit() == Speakers::k102, celeste = proc.getPlain (kParamLeslieCeleste) > 0.5f;
    m.item ("Multi-Rank Celeste (102/103 only)", multiRank, celeste, [this, celeste] { proc.setPlain (kParamLeslieCeleste, celeste ? 0.0f : 1.0f); timerCallback(); });
    auto way = [&] (const char* text, int value, bool rotor)
    {
        m.item (text, true, mode == value && (mode != kLeslieStereo || electronicRotor() == rotor), [this, value, rotor]
        {
            if (value == kLeslieStereo) proc.setPlain (kParamMX1Trem, rotor ? 1.0f : 0.0f);
            proc.setPlain (kParamLeslieExt, (float) value);
            timerCallback();
        });
    };
    way ("MX-1: its electronic Leslie, on the flutes, no speaker", kLeslieStereo, true);
    m.separator();
    way ("Stereo: the amplifier, no Leslie", kLeslieStereo, false);
    way ("Line: no amplifier, each keyboard on its own output", kLeslieLine, false);
    showMenu (m);
}

// The MX-1's three AOC tabs (Organ, Open Harmony, Symphonic): which notes are added, and who plays them
void LowreyAudioProcessorEditor::showEnsembleMenu()
{
    auto m = newMenu (&ensembleButton, {}, true);
    auto line = [&] (const char* text, int value)
    {
        m.item (text, true, (int) std::lround (proc.getPlain (kParamEnsembleCircuit)) == value, [this, value] { proc.setPlain (kParamEnsembleCircuit, (float) value); timerCallback(); });
    };
    line ("H25-4: the deeper swing", 0);
    line ("MX-1: calmer, with the flutes wider in stereo", 1);
    showMenu (m);
}

void LowreyAudioProcessorEditor::showAocMenu()
{
    auto m = newMenu (&aocButton, {}, true);
    const bool symph = symphShown();   // with the SYMPH key off the tabs play them, whatever is chosen
    auto line = [&] (const char* text, const char* id, int value)
    {
        m.item (text, symph || id != kParamAocPlays || value == 0, (int) std::lround (! symph && id == kParamAocPlays ? 0.0f : proc.getPlain (id)) == value, [this, id, value] { proc.setPlain (id, (float) value); timerCallback(); });
    };
    line ("Close: the chord right under the melody", kParamAocOpen, 0);
    line ("Open: the notes near the melody an octave lower", kParamAocOpen, 1);
    m.separator();
    line ("Played by the Swell's tabs", kParamAocPlays, 0);
    line ("Played by the Symphonizer on the Swell", kParamAocPlays, 1);
    line ("Played by both", kParamAocPlays, 2);
    showMenu (m);
}

void LowreyAudioProcessorEditor::chooseStrings (int model, int set)
{
    if (set >= 0) proc.setPlain (kParamStringsSet, (float) set);
    proc.setPlain (kParamStringsModel, (float) model);
    timerCallback();
}

// The panel is the chosen organ's: black metal for the Lincolnwood, wood for the H25R. The plate below keeps its own look.
void LowreyAudioProcessorEditor::nameFlutes()
{
    for (auto& t : tabs) t->setFluteNames (proc.getOrgan());
}

yup::String LowreyAudioProcessorEditor::shownName (const yup::AudioParameter& p) const { return withFluteNames (p.getName(), proc.getOrgan()); }

void LowreyAudioProcessorEditor::dressPanel()
{
    nameFlutes();
    const int organ = std::max (0, proc.getOrgan());   // a preset that mixes them: the Lincolnwood's
    if (shownPlate >= 0 && (organ == 2) != mx1Stops) layout();   // other tabs on the MX-1
    const bool changed = organ != panelOf;
    if (! changed && ! placesChanged) return;
    placesChanged = false;
    panelOf = organ;
    woodPanel = organ == 1;
    for (auto* f : { &sustainFader, &percussFader }) { if (organ != 2) f->letGo(); f->setVisible (organ == 2); }
    for (auto& t : tabs) t->setGlass (organ == 2);
    // (the aluminium lies where the layout has the rockers, so this is also asked after the layout changed)
    const auto onPlate = plateControls();
    for (auto* c : panelControls)
    {
        const bool dark = std::find (onPlate.begin(), onPlate.end(), c) == onPlate.end() && (woodPanel || (organ == 2 && onAlloy (c->getBounds())));
        if (c == &strModelButton) { if (! c->onWood) { c->onWood = true; c->repaint(); } continue; }   // its name is printed on the plate's aluminium
        if (c->onWood != dark) { c->onWood = dark; c->repaint(); }   // its lettering changes colour
    }
    if (! changed) return;
    background.repaint();
    tabShadows.repaint();
    for (auto* c : panelControls) c->repaint();
}

// The MX-1's aluminium: under each row of rockers and faders, from its title's line down to the next row
std::vector<yup::Rectangle<float>> LowreyAudioProcessorEditor::alloyBands() const
{
    std::vector<R> bands;
    for (const auto& s : sections)
    {
        bool hanging = false;
        for (const auto& grp : s.groups) for (auto* t : grp.tabs) hanging = hanging || ! t->isRocker();
        if (hanging) continue;
        float end = panelUpper.getBottom();
        for (const auto& other : sections) if (other.area.getY() > s.area.getY() + 1.0f) end = std::min (end, other.area.getY());
        const R band = skin::edges (panelUpper.getX(), s.area.getY() - 2.0f, panelUpper.getRight(), end == panelUpper.getBottom() ? end : end - 2.0f);
        if (! bands.empty() && std::abs (bands.back().getBottom() - band.getY()) < 3.0f) bands.back() = bands.back().unionWith (band);
        else if (bands.empty() || ! bands.back().intersects (band)) bands.push_back (band);
    }
    return bands;
}

bool LowreyAudioProcessorEditor::onAlloy (R place) const
{
    for (const auto& b : alloyBands()) if (b.contains (place.getCenter())) return true;
    return false;
}

void LowreyAudioProcessorEditor::showLayoutMenu()
{
    auto m = newMenu (&layoutButton);
    m.item ("Lincolnwood: placed as on the real organ", true, arrangement == kLincolnwood, [this] { setArrangement (kLincolnwood); });
    m.item ("Performance: each stop over its like, for playing", true, arrangement == kPerformer, [this] { setArrangement (kPerformer); });
    m.item ("Average Organist: the Swell's flutes on drawbars", true, arrangement == kDrawbarPanel, [this] { setArrangement (kDrawbarPanel); });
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
    m.header (shownName (*prm));
    if (paramID == kParamPercussion && proc.getGenerator() == 2)
    {
        // the MX-1's two buttons: the flute its percussion strikes
        const bool third = proc.getPlain (kParamPercHarmonic) > 0.5f;
        m.item ("Harmonic 4'", true, ! third, [this] { proc.setPlain (kParamPercHarmonic, 0.0f); });
        m.item ("Harmonic 2 2/3'", true, third, [this] { proc.setPlain (kParamPercHarmonic, 1.0f); });
        m.separator();
    }
    if (lastTouched == &from)   // a finger has no balloon of its own
        m.item ("What it does", true, false, [this, &from, helpId = hoveredHelp] { showHelp (from, helpId, true); });

    const bool learning = proc.getMidiLearnParam() == idx;
    m.item (learning ? "Cancel MIDI Learn" : "MIDI Learn: move a control or press a key", true, learning,
            [this, idx, learning] { if (learning) proc.cancelMidiLearn(); else proc.startMidiLearn (idx); timerCallback(); });

    const bool stepped = prm->isStepped();
    for (int key : proc.getMidiKeys (idx))
    {
        auto sub = m.sub();
        const bool toggle = proc.isMidiToggle (key);
        sub.item (stepped ? "Switch: on from 64 up, or while the key is held" : "Follow the control", true, ! toggle,
                  [this, key] { proc.setMidiToggle (key, false); proc.changedByHand(); });
        sub.item (stepped ? "Toggle: every press flips it" : "Toggle: every press jumps between min and max", true, toggle,
                  [this, key] { proc.setMidiToggle (key, true); proc.changedByHand(); });
        sub.separator();
        sub.item ("Forget this control", true, false, [this, key] { proc.forgetMidiKey (key); proc.changedByHand(); });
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
    m.note (yup::String ("SSO-25, version ") + YupPlugin_Version);
    m.header ("MIDI");

    const int layoutChoice = yup::roundToInt (proc.getPlain (kParamMidiLayout));
    auto layoutMenu = m.sub();
    layoutMenu.note ("Presets never change it");
    layoutMenu.item ("By channel: " + channelsText(), true, layoutChoice == 0, [this] { proc.setPlain (kParamMidiLayout, 0.0f); });
    layoutMenu.item ("One channel, split at " + LowreyAudioProcessor::midiNoteName (proc.splitNote()) + " (pedal below C2)", true, layoutChoice == 1, [this] { proc.setPlain (kParamMidiLayout, 1.0f); });
    layoutMenu.separator();
    addChannelsMenu (layoutMenu);
    m.addSub ("Keyboard layout", layoutMenu);

    if (proc.getMidiLearnParam() >= 0)
        m.item ("Cancel MIDI Learn", true, true, [this] { proc.cancelMidiLearn(); timerCallback(); });

    const auto keys = proc.getMidiKeys();
    auto maps = m.sub();
    maps.note ("Click one to forget it");
    for (int key : keys)
        if (auto* prm = proc.paramAt (proc.getMidiMapParam (key)))
            maps.item (LowreyAudioProcessor::midiKeyName (key) + "  >  " + shownName (*prm) + (proc.isMidiToggle (key) ? "  (toggle)" : ""),
                       true, false, [this, key] { proc.forgetMidiKey (key); proc.changedByHand(); });
    m.addSub ("Learned controls (" + yup::String ((int) keys.size()) + ")", maps, ! keys.empty());
    m.item ("Forget all learned controls", ! keys.empty(), false, [this] { proc.clearMidiMap(); proc.changedByHand(); showLcdMessage ("MIDI - all learned controls forgotten", 3000); });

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
    // a line output has no amplifier (owner, 2026-12-09), so with MODE on LINE the tube,
    // their oversampling and the Leslie's speaker do nothing: their entries are greyed
    const bool onLine = leslieMode() == kLeslieLine;
    const yup::String offLine = onLine ? "  (off on LINE)" : "";
    m.addSub ("Amp oversampling: " + (os == 1 ? yup::String ("Off") : yup::String (os) + "x") + offLine, osMenu, ! onLine);

    // the pre-amps' tube (owner, 2026-12-08): Drive keeps its travel, the tube decides how it breaks
    // up; the level is matched, and both reach the same distortion at the same Drive. Only the
    // organ's own and the 300B, and no choice of power tubes (owner, 2026-12-24)
    using lowrey::tube::TubeAmp;
    static constexpr const char* tubeNotes[] = { "the organ's, dirties early and bit by bit", "clean for longer, then breaks up all at once, warmer" };
    static_assert (std::size (tubeNotes) == (size_t) lowrey::tube::kNumTriodes);
    const int pre = proc.getPreampTube();
    auto preMenu = m.sub();
    preMenu.note ("Heard with some Drive. Saved in presets");
    for (int i = 0; i < TubeAmp::numPreampTubes(); ++i)
        preMenu.item (yup::String (TubeAmp::preampTubeName (i)) + "  (" + tubeNotes[i] + ")", true, pre == i, [this, i] { proc.setPreampTube (i); proc.changedByHand(); });
    m.addSub (yup::String ("Pre-amp tube: ") + TubeAmp::preampTubeName (pre) + offLine, preMenu, ! onLine);

    // the H25R's lamp and photocell (owner, 2027-01-01), on either organ
    {
        const bool limiter = proc.getLimiter();
        auto limMenu = m.sub();
        limMenu.note ("Keeps a full registration from breaking up. Drive comes after it. Saved with the project");
        limMenu.item ("Off", true, ! limiter, [this] { proc.setLimiter (false); proc.changedByHand(); });
        limMenu.item ("On  (the H25R's lamp and photocell: loud chords are held, and breathe back)", true, limiter, [this] { proc.setLimiter (true); proc.changedByHand(); });
        m.addSub (yup::String ("Limiter: ") + (limiter ? "On" : "Off") + offLine, limMenu, ! onLine);
    }

    // whose circuits (owner, 2026-12-31): the tone generator with its foldback and flute filters, and the key envelopes, as one
    {
        const int organ = proc.getOrgan();
        auto organMenu = m.sub();
        organMenu.note ("Tone generator, flute filters and key envelopes. Saved in presets");
        organMenu.item ("SSO-25  (the Lincolnwood's tubes: crisp keys, 4' and 2' fold back from the high F)", true, organ == 0, [this] { proc.setOrgan (0); proc.changedByHand(); });
        organMenu.item ("H25R  (transistors: softer keys, mellower flutes, tones that go higher)", true, organ == 1, [this] { proc.setOrgan (1); proc.changedByHand(); });
        organMenu.item ("MX-1  (integrated circuits: near sine flutes, an electronic tremolo, harmonic percussion)", true, organ == 2, [this] { proc.setOrgan (2); proc.changedByHand(); });
        if (organ < 0)   // a preset from when they were two choices
            organMenu.note (yup::String ("This preset mixes them: tones ") + LowreyAudioProcessor::generatorName (proc.getGenerator())
                            + ", keys " + LowreyAudioProcessor::keyingName (proc.getKeying()));
        m.addSub (yup::String ("Organ: ") + (organ == 0 ? "SSO-25" : LowreyAudioProcessor::organName (organ)), organMenu);   // as on the switch; saved as Lincolnwood
    }

    // the speaker response of Leslie Internal (owner, 2026-12-11): the Festival curves from before
    // PR #76, named "Jensen legacy", or Lucy (PR #76/#78); since 2026-12-12 Jensen ideal is the default
    using lowrey::leslie::Speakers;
    const int spk = proc.getLeslieSpeaker();
    auto spkMenu = m.sub();
    spkMenu.note ("The 10L-2S only: the others have their own. Saved in presets");
    spkMenu.item ("Jensen legacy  (the speaker before 0.8.4)", true, spk == Speakers::Festival, [this] { proc.setLeslieSpeaker (Speakers::Festival); proc.changedByHand(); });
    // more 8" drivers (owner, 2026-12-12): only the cone changes, the drum stays
    spkMenu.note ("Other 8\" speakers (only the cone changes; \"ideal\" = a type, not a product):");
    for (int v = Speakers::JensenIdeal; v < Speakers::kNumVoicings; ++v)
    {
        if (Speakers::unitOf (v) != Speakers::k10L2S) continue;   // another Leslie: the MODE field
        const auto* d = Speakers::driver (v);
        const bool isDefault = v == LowreyAudioProcessor::kDefaultSpeaker;
        spkMenu.item (yup::String (d->name) + "  (" + d->note + (isDefault ? "; default)" : ")"), true, spk == v, [this, v] { proc.setLeslieSpeaker (v); proc.changedByHand(); });
    }
    spkMenu.item ("Lucy  (bright, thin: the Lucy in the Sky record)", true, spk == Speakers::Lucy, [this] { proc.setLeslieSpeaker (Speakers::Lucy); proc.changedByHand(); });
    // off while another of the Leslies plays, whose speaker is its own; Stereo sends the amplifier's output on, with no speaker
    const bool own = proc.getLeslieUnit() == Speakers::k10L2S;
    m.addSub (own ? yup::String ("10L-2S speaker: ") + LowreyAudioProcessor::speakerName (spk) + offLine : yup::String ("10L-2S speaker  (another Leslie is chosen)"),
              spkMenu, own && ! onLine);
    showMenu (m);
}

void LowreyAudioProcessorEditor::Background::mouseDown (const yup::MouseEvent& e)
{
    lastTouch = owner.getLocalPoint (this, e.getPosition());
    if (e.isRightButtonDown()) owner.showGlobalMenu (owner.toEditor (e.getPosition()));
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
    if (e.isRightButtonDown()) owner.showGlobalMenu (owner.toEditor (e.getPosition() + getPosition()));
    else if (e.isTouch())
    {
        // a finger acts when it lifts, like on the tabs: a pinch or a hold that starts here is no tap
        touchPending = true;
        touchGesturesAtPress = TabButton::touchGestures;
    }
    else owner.showPresetMenu();
}

void LowreyAudioProcessorEditor::Display::mouseUp (const yup::MouseEvent&)
{
    if (! std::exchange (touchPending, false) || TabButton::touchGestures != touchGesturesAtPress) return;
    owner.showPresetMenu();
}

bool LowreyAudioProcessorEditor::Display::mouseWheel (const yup::MouseEvent& e, const yup::MouseWheelData& wheel)
{
    // before the editor has the keyboard focus the wheel comes here, not to the editor
    return owner.mouseWheel (e.withPosition (owner.getLocalPoint (this, e.getPosition())), wheel);
}

// The same page for a finger. On a phone its rows are about 6 points high, so a finger meant for the title
// bar (back) switched the split on: here each choice has a menu row of its own.
void LowreyAudioProcessorEditor::showSplitMenu()
{
    const bool on = proc.getPlain (kParamMidiLayout) >= 0.5f;
    const int at = proc.splitNote();
    auto m = newMenu (&splitButton);
    m.header ("KEYBOARD SPLIT");
    m.item ("Off: " + channelsText(), true, ! on, [this] { proc.setPlain (kParamMidiLayout, 0.0f); timerCallback(); });
    m.item ("On: one keyboard, Swell from " + LowreyAudioProcessor::midiNoteName (at), true, on, [this] { proc.setPlain (kParamMidiLayout, 1.0f); timerCallback(); });
    m.separator();
    for (int step : { -12, -1, 1, 12 })
        if (const int to = at + step; to >= kSplitFirstMidi && to <= kSplitLastMidi)
            m.item ("Split point to " + LowreyAudioProcessor::midiNoteName (to), true, false, [this, step] { moveSplit (step); timerCallback(); });
    addChannelsMenu (m);
    showMenu (m);
}

// Without the split each division answers one MIDI channel: 1, 2 and 3, unless the player's organ sends others.
yup::String LowreyAudioProcessorEditor::channelsText() const
{
    return "ch " + yup::String (proc.midiChannel (0)) + " Swell, " + yup::String (proc.midiChannel (1)) + " Great, "
         + yup::String (proc.midiChannel (2)) + " Pedal";
}

// One row, so that the SPLIT menu still fits on a phone without scrolling
void LowreyAudioProcessorEditor::addChannelsMenu (Menu& m)
{
    const char* names[] = { "Swell", "Great", "Pedal" };
    auto divisions = m.sub();
    for (int part = 0; part < 3; ++part)
    {
        auto channels = divisions.sub();
        for (int c = 1; c <= 16; ++c)
            channels.item ("Channel " + yup::String (c), true, c == proc.midiChannel (part),
                           [this, part, c] { proc.setPlain (kParamMidiChannels[part], (float) (c - 1)); });
        divisions.addSub (yup::String (names[part]) + ": channel " + yup::String (proc.midiChannel (part)), channels);
    }
    m.addSub ("MIDI channels", divisions);
}

void LowreyAudioProcessorEditor::moveSplit (int semitones)
{
    const int i = yup::roundToInt (proc.getPlain (kParamSplitNote)) + semitones;
    proc.setPlain (kParamSplitNote, (float) yup::jlimit (0, kSplitLastMidi - kSplitFirstMidi, i));
}

void LowreyAudioProcessorEditor::showLcdMessage (const yup::String& text, int forMs)
{
    lcdMessage = text;
    lcdMessageUntil = forMs > 0 ? nowMs() + (yup::uint32) forMs : 0;
}

bool LowreyAudioProcessorEditor::keyDown (const yup::KeyPress& key, const yup::Point<float>&)
{
    using Key = yup::KeyPress;
    const int k = key.getKey();   // letters come as capitals; YUP's getTextCharacter() is the key's place, not its letter
    const auto mods = key.getModifiers();
    if (isCtrlOrCmd (mods))
    {
        if (k == Key::equalKey || k == Key::kpAddKey)      { setScale (getScale() + 0.25f); return true; }
        if (k == Key::minusKey || k == Key::kpSubtractKey) { setScale (getScale() - 0.25f); return true; }
        return false;
    }
    if (k == Key::leftKey)  { stepPreset (-1); return true; }
    if (k == Key::rightKey) { stepPreset (1);  return true; }

    // In the standalone app, the computer keyboard plays the Swell from C4 (A W S E D F T G Y H U J K)
    if (yup::AudioProcessor::getWrapperType() == yup::AudioPluginWrapperType::standalone && ! mods.isAltDown() && ! mods.isControlDown() && ! mods.isCommandDown())
    {
        static const char* row = "AWSEDFTGYHUJK";
        if (const char* at = k >= 'A' && k <= 'Z' ? std::strchr (row, k) : nullptr)
        {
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

// Another window has the keyboard now. The key-up of a note would go there, and the framework forgets the control a mouse
// button holds (not a finger's): GLIDE or HARP stayed on, and a fader's move never ended for the DAW. In REAPER on the Mac
// the space bar is enough for that: its window has the keyboard for a moment.
void LowreyAudioProcessorEditor::focusLost()
{
    releaseKeyboardNotes();
    if (yup::Desktop::getInstance()->isMouseButtonDown())
        for (auto* c : panelControls) c->letGo();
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

void LowreyAudioProcessorEditor::showPresetMenu()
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

    auto m = newMenu (&display);
    m.item ("Init", true, false, [this] { proc.initPreset(); presetDone (true, {}, {}); });
    m.header ("FACTORY");
    // factory presets from a book go in a submenu per book; the one holding the current preset is ticked
    struct Book { yup::String name; Menu menu; bool current = false; };
    std::vector<Book> books;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& e = list[(size_t) i];
        if (e.factory < 0 || ! e.listed) continue;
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

// Saving never picks a place by itself (a Cubase user on macOS found a preset written into Cubase's
// Auto Saves folder): SAVE always opens the system's save window, in front of the plugin, starting
// in the user preset folder (or where the current user preset is) with the preset's name typed in.
// Only the place the user confirms there is written, and the full path is shown afterwards.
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

        if (pedalLevel >= 0)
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
                    if (other->isVisible() && other->getBounds().contains (pos))
                    {
                        if (other->setOn && other->sweepsWithRockers == sweepRockers) other->setOn (sweep == 1);
                        break;
                    }
            };
            t->onRelease = [this] { sweep = -1; };
            if (id == kParamLeslieTrem)
            {
                // three positions (owner, 2026-12-11): SLOW top, STOP middle, FAST bottom; a sweep across the
                // rockers leaves this one alone. The values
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
            }

            if (id == kParamAccompLevel)
            {
                // a project or preset with the old Accomp 8' voice: the tab takes over from it when it is moved
                t->onPress = [this, id]
                {
                    if (proc.getPlain (kGreatTabs[0].id) > 0.5f) proc.setPlain (kGreatTabs[0].id, 0.0f);
                    proc.setPlain (id, proc.getPlain (id) > 0.5f ? 0.0f : 1.0f);
                };
                t->setOn = nullptr;   // a sweep over the Great's voices passes it by
            }
        }
        t->onHover = [this, raw, helpId = d.id] (bool in) { hoverChanged (raw, helpId, in); };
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
        raw->threeName = c.printed;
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
        t->onHover = [this, raw, helpId = c.onId] (bool in) { hoverChanged (raw, helpId, in); };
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

    stock[gSw16] = group ("16'", kSwellTabs, 0, 4, false, false, false);
    stock[gSw8]  = group ("8'", kSwellTabs, 4, 11, false, false, false);
    stock[gSw4]  = group ("4'", kSwellTabs, 11, 14, false, false, false);
    stock[gSw2]  = group ("2'", kSwellTabs, 14, 16, false, false, false);
    stock[gSwMut] = group ("MUTATIONS", kSwellTabs, 16, kNumSwellTabs, false, false, false);
    // Kinura 8' (an addition, 2026-12-19) after Oboe, at the end of the 8' group
    stock[gSw8].tabs.push_back (add (kKinuraTab, false, false, false));
    // the H25R's Diapason (an addition, 2026-12-31) after the String, as on the Great
    stock[gSw8].tabs.insert (stock[gSw8].tabs.begin() + 2, add (kSwellDiapasonTab, false, false, false));
    // the MX-1's two 16' reeds: in no group, the layout puts them where that organ has no Solo
    for (auto* def : { &kClarinet16Tab, &kCornet16Tab }) add (*def, false, false, false);
    // Nazard 2 2/3' (an addition, 2026-12-18) next to Tone Color
    stock[gSwMut].tabs.push_back (add (kNazardTab, false, false, false));
    // the H25R's two high Tibias (additions, 2026-12-30), each at the end of its pitch's group
    stock[gSw2].tabs.push_back (add (kTibia1Tab, false, false, false));
    stock[gSwMut].tabs.push_back (add (kTibia135Tab, false, false, false));
    stock[gSwMut].tabs.push_back (add (kTibia113Tab, false, false, false));
    // with the flutes on drawbars the rest of the Swell stands together: what is no bar
    for (auto [to, label, from] : { std::tuple { gBar16, "16'", gSw16 }, { gBar8, "8'", gSw8 }, { gBar4, "4'", gSw4 }, { gBarHigh, "2' - MUTATIONS", gSw2 }, { gBarHigh, "2' - MUTATIONS", gSwMut } })
    {
        stock[to].label = label;
        for (auto* t : stock[from].tabs)
            if (std::none_of (std::begin (kDrawbars), std::end (kDrawbars), [t] (const Drawbar& d) { return t->paramID == d.tab; })) stock[to].tabs.push_back (t);
    }
    // the GAK25H's Percussion and the two repeats, which act on the Swell's keys (additions, 2026-12-17 and 12-23;
    // rockers since 12-30)
    auto* percussion = addCombo (kComboPercussion);
    auto* repeat = addCombo (kComboRepeat);
    // two parameters on one rocker, one at a time: Off at the top, the first in the middle, the second at the bottom (which
    // shows if both are on). Two menus: MIDI Learn is for the one printed where it is clicked (the first also at Off)
    auto oneOfTwo = [this] (TabButton* t, const char* first, const char* second)
    {
        t->getState = [this, first, second] { return proc.getPlain (second) > 0.5f ? 2 : (proc.getPlain (first) > 0.5f ? 1 : 0); };
        t->onPress = [this, t, first, second]
        {
            const float y = t->pressY();
            const bool two = y >= 2.0f / 3.0f, one = ! two && y >= 1.0f / 3.0f;
            auto set = [this] (const char* id, bool on) { if ((proc.getPlain (id) > 0.5f) != on) proc.setPlain (id, on ? 1.0f : 0.0f); };
            if (! one) set (first, false);
            if (! two) set (second, false);
            if (one) set (first, true);
            if (two) set (second, true);
            sweep = -1;
        };
        t->onMenu = [this, t, first, second] { showParamMenu (t->pressY() < 2.0f / 3.0f ? first : second, *t); };
    };
    oneOfTwo (repeat, kParamMarimbaRepeat, kParamPlainRepeat);   // the plain Repeat plays if both are on
    stock[gPerc] = comboGroup ("PERCUSSION - REPEAT", { percussion, repeat, add (kChiffTab, true, false, false) });
    // rockers among the others (2026-12-31): their room went to the Great's two Tibias. Clicked with the right button on Long,
    // MIDI Learn is for Med. / Long, elsewhere for Off / On
    auto* manualSust = addCombo (kComboManualSust);
    manualSust->onMenu = [this, manualSust] { showParamMenu (manualSust->pressY() < 2.0f / 3.0f ? "fx_sust_on" : "fx_sust_long", *manualSust); };
    manualSust->wordsNow = [this]() -> const char* const* { return proc.getOrgan() == 2 ? kSustainWordsMX1 : nullptr; };
    stock[gSustain] = comboGroup ("SUST. - ATTACK", { manualSust, add (kAccompSustTab, true, false, true), add (kEffectTabs[2], true, true, false) });
    stock[gVoices] = group ("EFFECT VOICES", kEffectTabs, kNumEffectSwitches, kNumEffectTabs, false, true, false);
    // the H25R's Piano (an addition, 2026-12-31) after Harpsichord
    stock[gVoices].tabs.insert (stock[gVoices].tabs.begin() + 2, add (kPianoTab, false, true, false));
    // and its Xylophone, before the Vibra-Harp
    stock[gVoices].tabs.insert (stock[gVoices].tabs.begin() + 3, add (kXylophoneTab, false, true, false));
    stock[gGr8] = group ("8'", &kAccompTab, 0, 1, false, false, true);
    for (int i = 1; i < 11; ++i) stock[gGr8].tabs.push_back (add (kGreatTabs[i], false, false, true));
    stock[gGr4] = group ("4'", kGreatTabs, 11, kNumGreatTabs, false, false, true);
    stock[gGr4].tabs.push_back (add (kOctaveTab, false, false, true));   // the H25R's (2026-12-31)
    // the H25R's two high Tibias of the Great (additions, 2026-12-31)
    stock[gGr2] = comboGroup ("2⅔' - 2'", { add (kGreatTibia223Tab, false, false, true), add (kGreatTibia2Tab, false, false, true) });

    // the rockers, three positions where the organ had a pair (owner, 2026-12-19)
    auto rocker = [&] (int i) { return add (kRockerTabs[i], true, false, false); };
    auto* tremVib = rocker (0);
    auto* vibrato = addCombo (kComboVibrato);
    auto* chorus = add (kChorusTab, true, false, false);
    auto* ensemble = addCombo (kComboEnsemble);
    auto* ensTibia = add (kEnsTibiaTab, true, false, false);
    auto* ensReed = add (kEnsReedTab, true, false, false);
    auto* toGreat = addCombo (kComboS2g);
    auto* swellTrem = rocker (9);
    auto* swellCancel = rocker (10);
    auto* brilliance = rocker (14);
    auto* leslieTrem = add (kLeslieTabs[0], true, false, false);
    stock[gVibrato] = comboGroup ("VIBRATO", { tremVib, vibrato });
    stock[gChorus]  = comboGroup ("PHASE - ENSEMBLE", { chorus, ensemble, ensTibia, ensReed });
    stock[gGlide]   = comboGroup ("GLIDE - AOC", { rocker (3), rocker (4), add (kGlideDepthTab, true, false, false), addCombo (kComboAoc) });
    // the GAK25H's Wow Wow, a voice of the Swell (back on 2026-12-24)
    stock[gWow]     = comboGroup ("WOW WOW", { addCombo (kComboWow), add (kWowRangeTab, true, false, false) });
    stock[gWow].faders = { &wowAttackFader, &wowDecayFader, &wowVolumeFader };
    stock[gVolumes] = comboGroup ("VOLUME", { rocker (11), rocker (12), rocker (13) });
    // the organ's own faders stand together (owner, 2026-12-26): alone beside a group it was not clear whose speed one was
    // the Lincolnwood's block beside the lower manual, in its order: Glide, Repeat, Auto Orch., the volumes
    stock[gGlideOnly] = stock[gGlide];
    stock[gGlideOnly].label = "GLIDE";
    auto* aoc = stock[gGlideOnly].tabs.back();
    stock[gGlideOnly].tabs.pop_back();
    stock[gRepeat] = stock[gPerc];
    stock[gRepeat].label = "REPEAT - PERCUSS.";
    std::swap (stock[gRepeat].tabs[0], stock[gRepeat].tabs[1]);
    stock[gAoc] = comboGroup ("AOC", { aoc });
    stock[gGlide].field = stock[gAoc].field = &aocButton;
    aocButton.fieldInset = 0.055f;
    stock[gChorus].field = &ensembleButton;
    ensembleButton.fieldInset = 0.055f;
    stock[gSpeed].label = "SPEED";
    stock[gSpeed].faders = { &chorusSpeedFader, &harpSpeedFader, &repeatFader };
    stock[gLevel].label = "OUTPUT";
    stock[gLevel].faders = { &driveFader, &masterFader };
    stock[gCoupler] = comboGroup ("SWELL - TONE", { toGreat, swellTrem, swellCancel, brilliance });
    stock[gTone]    = comboGroup ("TONE - SWELL", { brilliance, toGreat, swellTrem, swellCancel });
    auto* pedBourdon = addCombo (kComboPedFlute);
    pedBourdon->onMenu = [this, pedBourdon] { showParamMenu (pedBourdon->pressY() < 2.0f / 3.0f ? "ped_bourdon16" : kParamPedFlute, *pedBourdon); };
    auto* pedBass = addCombo (kComboPedBass);
    oneOfTwo (pedBass, "ped_stringbass8", kParamPedGuitar);
    stock[gPedal]   = comboGroup ("PEDAL", { pedBourdon, add (kPedTromboneTab, true, false, false), pedBass, addCombo (kComboPedSust), addCombo (kComboPedLevel) });
    // the two amplifiers (stereo, 2026-12-20): Lincolnwood Main/Leslie Swell and Great, GAK Tibia and Reed/String
    stock[gStereo]  = comboGroup ("STEREO", { addCombo (kComboStereoSwell), addCombo (kComboStereoGreat), addCombo (kComboStereoTibia), addCombo (kComboStereoReed) });
    stock[gLeslie]  = comboGroup ("LESLIE", { leslieTrem });
    stock[gLeslie].field = &outputButton;
    outputButton.fieldInset = 0.055f;   // as tall as the rocker beside it

    // A line output has no amplifier and no Leslie (owner, 2026-12-09), so with OUTPUT on
    // LINE the two amplifiers' controls do nothing: they are drawn faded, like the DRIVE fader
    // (owner, 2026-12-20), and say so in their help.
    for (auto& t : tabs)
    {
        const yup::String id = t->paramID;
        if (id == kParamStereoSwell || id == kParamStereoGreat || id == kParamStereoTibia || id == kParamStereoReed)
        {
            // and with the MX-1's electronic Leslie the flutes take both sides by themselves (owner, 2027-01-02)
            const bool flutes = id == kParamStereoTibia;
            t->isDisabled = [this, flutes] { const int mode = leslieMode(); return mode == kLeslieLine || (flutes && mode == kLeslieStereo && electronicRotor()); };
            // outside the built-in Leslie the same rocker pans, with a setting of its own
            t->altParamID = id == kParamStereoSwell ? kParamPanSwell : id == kParamStereoGreat ? kParamPanGreat
                          : id == kParamStereoTibia ? kParamPanTibia : kParamPanReed;
            t->altWords = kPanWords;
            t->useAlt = [this] { return leslieMode() != kLeslieInternal; };
            // the 102 and 103 are two cabinets, not still and turning speakers
            t->wordsNow = [this]() -> const char* const* { return proc.getLeslieUnit() == lowrey::leslie::Speakers::k102 ? kCabinetWords : nullptr; };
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
    const float fadersW = g.faders.empty() ? 0.0f : (g.tabs.empty() ? 0.0f : dims::kGroupFaderGap) + (float) g.faders.size() * g.faderW;
    const float fieldW = g.field == nullptr ? 0.0f : dims::kGroupFaderGap + dims::kGroupFieldW;
    return std::max (groupWidth (g) + fadersW + fieldW, labelW) + g.after;
}

void LowreyAudioProcessorEditor::layout()
{
    placesChanged = true;
    using namespace dims;

    // The Lincolnwood has its sustain and attack tabs at the head of the Special Effects, in one line with them (photo;
    // owner, 2027-01-01); for playing they are rockers in the set-up row
    for (auto* t : stock[gSustain].tabs) t->setRocker (arrangement == kPerformer);
    for (auto& t : tabs) t->setSize (t->isRocker() ? yup::Size<float> (rockW, rockH) : yup::Size<float> (stopW, stopH));

    const bool organ = arrangement != kPerformer, bars = arrangement == kDrawbarPanel;
    for (auto& t : tabs)
        for (auto& d : kDrawbars) if (t->paramID == d.tab) t->setVisible (! bars);
    for (auto& d : drawbars) { if (! bars) d.letGo(); d.setVisible (bars); }
    drawbarWell = {};
    shownWow = proc.getPlain (kParamPedalWow) >= 0.5f;
    const float pedalsW = kPedalW, beforePedals = 12.0f;
    auto sectionWidth = [this] (const std::vector<Group>& list, float gap)
    {
        float w = 0;
        for (auto& g : list) w += groupAdvance (g);
        return w + gap * ((float) list.size() - 1);
    };
    const std::vector<Group> topRow { stock[gSw16], stock[gSw8], stock[gSw4], stock[gSw2], stock[gSwMut] };
    constexpr float rowGroups = 10.0f;
    const float widest = yup::jmax (sectionWidth (topRow, rowGroups),
                                    sectionWidth ({ stock[gVoices], stock[gGr8], stock[gGr4], stock[gGr2] }, rowGroups) + rowGroups);
    // The console's width in whole fours: at 75% or 125% a half point would be left, and the window that opened one point wider
    // than after the first change of its height
    const float around = 2.0f * (panelPadX + frameX), inner = 4.0f * std::ceil ((widest + around) / 4.0f) - around;

    const float headH = silkH + silkGap + footH + 3 + railPadTop;
    const float stopRow = headH + stopH + railPadBottom, rockRow = headH + rockH + railPadBottom;
    const float panelW = inner + 2 * panelPadX;
    // the Symphonizer plate leaves the panel when the section is off (owner, 2026-12-22)
    const bool plateShown = symphShown();
    const float pH = plateShown ? kSynthH : 0.0f;
    // the Swell row's distance from what is above it: the fader strip brings its own
    const float padTop = panelPadTop;
    // opened below everything, the plate leaves room for the pedal's rail, which goes down to the wood
    const float upperH = pH + padTop + 3 * stopRow + rockRow + 3 * rowGap + panelPadBottom + (pH > 0.0f ? 7.0f : 0.0f);

    baseW = (int) (panelW + 2 * frameX);
    baseH = (int) (frameTop + woodH + upperH + frameBottom);
    // the wood and metal are rendered once for the tallest console (the plate shown), and only
    // their top part shows: turning a section on or off then needs no new textures (a new pair each time
    // grew the memory by ~28 MB in a DAW automating those switches)
    texH = baseH + (int) std::ceil (kSynthH - pH);
    surface.setBounds (0.0f, 0.0f, (float) baseW, (float) baseH);
    tabShadows.setBounds (0.0f, 0.0f, (float) baseW, (float) baseH);
    // the background keeps the tallest console's size too, so YUP keeps one cached texture for it, not one
    // per height (the part below the window is never seen)
    background.setBounds (0.0f, 0.0f, (float) baseW, (float) texH);

    woodArea   = { frameX, frameTop, panelW, woodH };
    panelUpper = { frameX, frameTop + woodH, panelW, upperH };
    brandArea  = { frameX + panelPadX, panelUpper.getY(), inner, 0.0f };

    sections.clear();
    // a row of groups: `spread` shares out the room left between them
    auto place = [&] (const char* silk, std::vector<Group> list, R area, bool spread)
    {
        const float total = sectionWidth (list, groupGap);
        // the room left is shared out exactly, each group on a whole point: the last one ends where the row does
        const float gap = spread && list.size() > 1 ? groupGap + (area.getWidth() - total) / ((float) list.size() - 1) : groupGap;
        const float railY = area.getY() + silkH + silkGap + footH + 3;
        float x = area.getX(), next = x;
        for (auto& g : list)
        {
            x = std::round (x);
            const float th = g.tabs.empty() ? rockH : g.tabs.front()->getHeight();
            g.rail = { x, railY, groupWidth (g), railPadTop + th + railPadBottom };
            float tx = x + railPadX;
            // stop tabs sit higher, their black rail just under the group's name (owner, 2026-12-21)
            const float ty = railY + railPadTop - (g.tabs.empty() || g.tabs.front()->isRocker() ? 0.0f : 4.0f);
            for (auto* t : g.tabs) { t->setTopLeft ({ tx, ty }); tx += t->getWidth() + railGap; }
            // its small faders stand after the rockers, on the bare metal
            float fx = g.tabs.empty() ? x : g.rail.getRight() + kGroupFaderGap;
            for (auto* f : g.faders) { f->setBounds ({ fx, railY - 1.0f, g.faderW, rockH + 9.0f }); fx += g.faderW; }
            if (g.field != nullptr) g.field->setBounds ({ fx, railY, kGroupFieldW, g.rail.getHeight() });
            next += groupAdvance (g) + gap;
            x = next;
        }
        sections.push_back ({ silk, std::move (list), area });
    };
    const float left = panelUpper.getX() + panelPadX;
    // the plate opens below everything, so nothing on the console moves (owner, 2026-12-26)
    brassPlate = { left, brandArea.getBottom() + upperH - panelPadBottom - pH + 4.0f, inner, pH };
    shownPlate = plateShown ? 1 : 0;
    plateNames.setBounds (brassPlate);
    keyGlow.setBounds (brassPlate);
    plateNames.setVisible (plateShown);
    plateNames.repaint();
    {
        // the sheet of 1190 by 284 that was drawn for the owner, fitted to the panel: in each block its keys at the left and its
        // sliders after them, the volume at the foot of the last column; what is played above, what makes the tone below
        const float s = inner / kPlateW, top = brassPlate.getY();
        auto at = [&] (float x, float yy, float w, float hh) { return R (left + x * s, top + yy * s, w * s, hh * s); };
        constexpr float above = 22.0f, below = 164.0f, pitch = 28.0f, rowH = 112.0f;
        auto column = [&] (std::initializer_list<Fader*> list, float x, float yy, float w) { for (auto* f : list) { if (f != nullptr) f->setBounds (at (x, yy, w, 27.0f)); yy += pitch; } };
        // keys in lines of `across`, over `lines` lines of the block's height
        auto keys = [&] (std::initializer_list<Piston*> list, float x, float yy, int across, float w, int lines, float high = 112.0f)
        {
            const float hh = high / (float) lines;
            int n = 0;
            for (auto* k : list) { k->setBounds (at (x + w * (float) (n % across) + 1.5f, yy + hh * (float) (n / across) + 1.0f, w - 3.0f, hh - 3.0f)); ++n; }
        };
        constexpr float c = 96.0f, gap = 22.0f;
        float x = 8.0f;
        // the strings; the Freeman's LOW, HIGH, ENSEMBLE, TOUCH VIBRATO and the two cancels are on the Symphonic set its five voices and one
        keys ({ &strLamps[1], &strLamps[2], &strBassKey, &strLamps[3], &strLamps[4], &strLamps[5], &strManualKeys[1], &strManualKeys[0], &strLamps[0] }, x, above, 3, 46.0f, 3);
        column ({ &strVolumeFader, &strVolumeLowerFader, &strVolumePedalFader, &strSustainFader }, x + 140.0f, above, c);
        column ({ &strBassFader, &strTrebleFader, &strAnimFader, &strReverbFader }, x + 140.0f + c, above, c);
        strModelButton.setBounds (at (x + 140.0f + 2.0f * c + 4.0f, above + 8.0f, c - 8.0f, 62.0f));
        column ({ nullptr, nullptr, nullptr, &strBalanceFader }, x + 140.0f + 2.0f * c, above, c);
        plateBlock[kStringsBlock] = at (x, 4.0f, 140.0f + 3.0f * c, 134.0f);
        x += 140.0f + 3.0f * c + gap;
        keys ({ &choirLamps[0], &choirLamps[1], &choirLamps[2] }, x, above, 3, 42.0f, 3);
        choirVowels.setBounds (at (x, above + rowH / 3.0f, 126.0f, rowH * 2.0f / 3.0f));
        column ({ nullptr, nullptr, nullptr, &choirVolumeFader }, x + 127.0f, above, c);
        plateBlock[kChoirBlock] = at (x, 4.0f, 127.0f + c, 134.0f);
        x += 127.0f + c + gap;
        keys ({ &soloOnKey, &soloWaveKeys[0], &soloManualKeys[1], &soloWaveKeys[1], &soloManualKeys[0], &soloWaveKeys[2] }, x, above, 2, 46.0f, 3);
        for (int i = 0; i < kNumSoloFaders; ++i) soloFaders[i].setBounds (at (x + 95.0f + c * (float) (i / 4), above + pitch * (float) (i % 4), c, 27.0f));
        plateBlock[kSoloBlock] = at (x, 4.0f, 95.0f + 4.0f * c, 134.0f);
        // below: the synthesizer, what makes its tone and moves it, then its filter and envelopes
        constexpr float d = (kPlateW - 16.0f - 140.0f - 96.0f - gap) / 7.0f;
        auto* f = synthFaders;
        x = 8.0f;
        keys ({ &synthWaveKeys[0], &synthManualKeys[1], &synthEnsKey, &synthWaveKeys[1], &synthManualKeys[0], &synthSoloKey, &synthWaveKeys[2], &synthManualKeys[2], &synthCancelKey }, x, below, 3, 46.0f, 3);
        column ({ &f[0], &f[1], &f[2], &synthBreathFader }, x + 140.0f, below, d);
        column ({ &synthExtraFaders[0], &synthExtraFaders[1], &synthExtraFaders[2], &synthExtraFaders[3] }, x + 140.0f + d, below, d);
        column ({ &f[3], &f[4], &f[20], &f[21] }, x + 140.0f + 2.0f * d, below, d);
        column ({ &f[18], &f[17], &f[19], &f[22] }, x + 140.0f + 3.0f * d, below, d);
        f[kNumSynthFaders - 1].setBounds ({});   // the Ensemble send is its key
        plateBlock[kOrchestralBlock] = at (x, 146.0f, 140.0f + 4.0f * d, 134.0f);
        x += 140.0f + 4.0f * d + gap;
        column ({ &f[5], &f[6], &f[7], &f[8] }, x, below, d);
        keys ({ &synthTypeKeys[0], &synthTypeKeys[1], &synthTypeKeys[3], &synthTypeKeys[2] }, x + d + 2.0f, below, 2, 46.0f, 2, 3.0f * pitch);
        column ({ nullptr, nullptr, nullptr, &synthFilteredFader }, x + d, below, 96.0f);   // the filter's level, under its types
        column ({ &f[9], &f[10], &f[11], &f[12] }, x + d + 96.0f, below, d);
        column ({ &f[13], &f[14], &f[15], &f[16] }, x + 2.0f * d + 96.0f, below, d);
        plateBlock[kCustomBlock] = at (x, 146.0f, 3.0f * d + 96.0f, 134.0f);
        applyPlateFace();
        if (! plateShown) hidePlate();
    }
    // the two gaps look the same: a row of stop tabs has empty room under it, where the longest ones are pressed (3 rowGap in all)
    float y = panelUpper.getY() + padTop;
    const float railTop = silkH + silkGap + footH + 3;
    keySlipArea = {};
    const float slipW = skin::keySlipWidth (keySlipH, "derickgtwk");
    auto playButtons = [&] (float x, float top, float w, float h)
    {
        const float py = top - kPaddleNameH, ph = h + kPaddleNameH;   // the names' room over the levers
        // the rail holds the shoe and the levers' feet; from the line of the names down to the wood (owner, 2026-12-26)
        pedalRail = { x + 37.0f, py + 1.0f, w - 74.0f, stopRow - railTop + kPaddleNameH + 8.0f };
        // a little apart: a repaint of the shoe that drew a strip of a lever too made it pass for up to date, half drawn
        glideButton.setBounds ({ x, py, kPaddleW, ph });
        harpButton.setBounds ({ x + w - kPaddleW, py, kPaddleW, ph });
        const float sy = pedalRail.getY() + 4.0f, sh = pedalRail.getHeight() - 8.0f;
        const R shoe (pedalRail.getX() + 12.0f, sy, kShoeW, sh);
        (shownWow ? expressionFader : wowPedalFader).letGo();   // changed over under the mouse
        expressionFader.setVisible (! shownWow);
        wowPedalFader.setVisible (shownWow);
        expressionFader.setBounds (shoe);
        wowPedalFader.setBounds (shoe);
        wowSwitch.setBounds ({ shoe.getX() - 65.0f, sy + sh - 25.0f, 46.0f, 23.0f });
    };
    auto swellRow = [&] (float rowY) { place ("SWELL", topRow, { left, rowY, inner, stopRow }, true); };
    // the tabs of the Great with these ids, in this order
    auto great = [&] (const char* label, std::initializer_list<const char*> ids)
    {
        Group g;
        g.label = yup::String::fromUTF8 (label);
        for (auto* id : ids)
            for (auto from : { gGr8, gGr4, gGr2 })
                for (auto* t : stock[from].tabs) if (t->paramID == id) g.tabs.push_back (t);
        return g;
    };
    // a row of groups whose tabs stand at these places, one after the other: how two rows make columns
    auto columns = [&] (std::vector<Group> list, const std::vector<float>& xs, float rowY)
    {
        const float railY = rowY + railTop;
        size_t n = 0;
        for (auto& g : list)
        {
            const bool rockers = g.tabs.front()->isRocker();
            for (auto* t : g.tabs) t->setTopLeft ({ xs[n++], railY + railPadTop - (rockers ? 0.0f : 4.0f) });
            const auto first = g.tabs.front()->getBounds();
            g.rail = { first.getX() - railPadX, railY, g.tabs.back()->getBounds().getRight() - first.getX() + 2.0f * railPadX, railPadTop + first.getHeight() + railPadBottom };
        }
        return list;
    };
    // The Average Organist's two upper rows: the Lincolnwood's (the effects with the sustain and attack at their head, then the Great),
    // the drawbars standing over the effects, and each tab left on the Swell over its like on the Great (owner, 2027-01-01)
    auto barRows = [&] (float rowY)
    {
        const float lowerY = rowY + stopRow + stopGap;
        std::vector<Group> swell { stock[gBar16], stock[gBar8], stock[gBar4], stock[gBarHigh] };
        Group fx = stock[gVoices];
        fx.label = "";
        fx.tabs.insert (fx.tabs.begin(), stock[gSustain].tabs.begin(), stock[gSustain].tabs.end());
        // two of the Great's flutes by the drawbars, which are the Swell's; then the order of the Swell
        const std::vector<Group> gr { great ("8' - 4'", { "gr_melodia8", "gr_flute4", "gr_trombone8", kParamAccompLevel }),
                                      great ("8'", { "gr_solo8", "gr_diapason8", "gr_viola8", "gr_clarinet8", "gr_cornet8", "gr_frenchhorn8", "gr_englishhorn8", "gr_voxhumana8" }),
                                      great ("4'", { "gr_solo4", "gr_string4" }), great ("4' - 2' - 2⅔'", { kOctaveTab.id, kGreatTibia2Tab.id, kGreatTibia223Tab.id }) };
        constexpr float between = rowGroups + 2.0f * railPadX - railGap, parted = between + 10.0f;   // from one group's last tab to the next one's first, above the tabs' own gap
        size_t count = fx.tabs.size();
        for (auto& g : gr) count += g.tabs.size();
        const float pitch = (inner - 2.0f * railPadX + railGap - 3.0f * between - parted) / (float) count;
        for (auto* t : fx.tabs) t->setSize ({ pitch - railGap, stopH });
        for (auto* list : { &gr, static_cast<const std::vector<Group>*> (&swell) })
            for (auto& g : *list) for (auto* t : g.tabs) t->setSize ({ pitch - railGap, stopH });
        std::vector<float> fxX, grX;
        float x = left + railPadX;
        for (size_t n = 0; n < fx.tabs.size(); ++n, x += pitch) fxX.push_back (x);
        x += parted;
        for (auto& g : gr)
        {
            for (size_t n = 0; n < g.tabs.size(); ++n, x += pitch) grX.push_back (x);
            x += between;
        }
        // one tab less than the Great has: what stands over the effects reaches over its first. The Percussion and Repeat, which play on the Swell, beside
        // the drawbars, as on the portable of the photo: so the bars keep that one's proportions
        Group perc = stock[gRepeat];
        const float percW = groupWidth (perc), percX = grX[0] + pitch - railGap - 8.0f - percW;
        drawbarWell = { left + 2.0f, rowY + railTop - 1.0f, percX - 12.0f - left - 2.0f, railPadTop + stopH };
        const float w = (drawbarWell.getWidth() - 10.0f) / (float) kNumDrawbars;
        for (int i = 0; i < kNumDrawbars; ++i) drawbars[i].setBounds ({ drawbarWell.getX() + 5.0f + w * (float) i, drawbarWell.getY() + 1.0f, w, drawbarWell.getHeight() - 2.0f });
        auto upper = columns (swell, { grX.begin() + 1, grX.end() }, rowY);
        Group name; name.label = "DRAWBARS"; name.rail = drawbarWell.withX (left).withY (rowY + railTop);
        upper.push_back (name);
        std::vector<float> percAt;
        for (size_t n = 0; n < perc.tabs.size(); ++n) percAt.push_back (percX + railPadX + (rockW + railGap) * (float) n);
        upper.push_back (columns ({ perc }, percAt, rowY).front());
        sections.push_back ({ "SWELL", std::move (upper), { left, rowY, inner, stopRow } });
        const float fxEnd = fxX.back() + pitch - railGap + railPadX, grStart = grX[0] - railPadX;
        sections.push_back ({ "SPECIAL EFFECTS", columns ({ fx }, fxX, lowerY), { left, lowerY, fxEnd - left, stopRow } });
        sections.push_back ({ "GREAT", columns (gr, grX, lowerY), { grStart, lowerY, left + inner - grStart, stopRow } });
    };
    // side by side on one row, the effects before the Great as on the organ, the sustain and attack tabs at their head
    auto effectsAndGreat = [&] (float rowY)
    {
        std::vector<Group> fx { stock[gVoices] }, gr { stock[gGr8], stock[gGr4], stock[gGr2] };
        auto& voices = fx.front();
        voices.label = "";
        voices.tabs.insert (voices.tabs.begin(), stock[gSustain].tabs.begin(), stock[gSustain].tabs.end());
        // three tabs more than the row has room for: every tab of it a little narrower, as high as ever
        size_t count = voices.tabs.size();
        for (auto& g : gr) count += g.tabs.size();
        const float pads = 4.0f * 2.0f * railPadX + 4.0f * rowGroups, tabW = (inner - pads + 4.0f * railGap) / (float) count - railGap;
        for (auto* list : { &fx, &gr })
            for (auto& g : *list)
                for (auto* t : g.tabs) t->setSize ({ tabW, stopH });
        const float fxW = sectionWidth (fx, rowGroups), grW = sectionWidth (gr, rowGroups);
        place ("SPECIAL EFFECTS", fx, { left, rowY, fxW, stopRow }, true);
        place ("GREAT", gr, { left + inner - grW, rowY, grW, stopRow }, true);
    };
    if (organ)
    {
        // The Lincolnwood (its photos): the stop tabs in one line above the keys, Swell, Special Effects, Great, here
        // in two rows. At the left of the upper manual the pedal; beside the lower one Repeat, Auto Orch. and the volumes.
        // The Leslie takes the corner, where it is found without looking (owner, 2026-12-26), and with it stands what else makes the way out of
        // the organ: the stereo and the output's faders (owner, 2027-01-02). Glide and vibrato took their room above; the maker's name between the two manuals, in the
        // middle. Its expression pedal stands in the corner, as under its keys, which makes two places found without
        // looking: over it the rockers used while playing, beside it the Wow Wow (owner, 2027-01-01).
        if (bars) barRows (y);
        else { swellRow (y); effectsAndGreat (y + stopRow + stopGap); }
        y += stopRow + stopGap;
        y += stopRow + stopGap;
        Group chorus = stock[gChorus], speed = stock[gSpeed];
        chorus.after = speed.after = 24.0f;
        place ("PEDAL - MODULATION", { stock[gPedal], chorus, speed, stock[gGlideOnly], stock[gVibrato], stock[gTone] }, { left, y, inner, rockRow }, true);
        y += rockRow + rockGap;
        std::vector<Group> low { stock[gLeslie], stock[gStereo], stock[gLevel], stock[gRepeat], stock[gAoc], stock[gVolumes], stock[gWow] };
        if (bars) low.erase (low.begin() + 3);   // beside the drawbars
        place ("", low,
               { left, y, inner - pedalsW - beforePedals, stopRow }, true);
        sections.back().area = { left, y, inner, stopRow };
        playButtons (left + inner - pedalsW, y + railTop, pedalsW, 96.0f);
        keySlipArea = { left + 0.5f * (inner - slipW), y + silkH * 0.5f - keySlipH * 0.5f, slipW, keySlipH };
    }
    else
    {
        // For playing (owner, 2027-01-01: a console is read fastest from the top down, and the hand moves most easily downwards, so
        // nothing used together should need a move sideways). The stops stand in columns: each tab of the Great under its
        // like on the Swell, the Solo tabs, dark, one under the other, as what the eye catches first. The two lower corners are found without
        // looking, and what goes with each is straight above it: the vibrato over the Leslie, what changes the keys' sound over the pedal.
        // At the top what is set once, the volumes over the pedal's side.
        Group tone = stock[gVolumes], sound = stock[gSustain], effects = stock[gVoices];
        tone.label = "VOLUME - TONE";
        sound.label = "SUST. - ATTACK - SWELL";
        effects.label = "SPECIAL EFFECTS";
        for (auto* t : stock[gCoupler].tabs) (t == stock[gCoupler].tabs.back() ? tone : sound).tabs.push_back (t);   // the last is Brilliance
        Group speed = stock[gSpeed];
        speed.after = speed.faderW - dims::groupGap;      // for the MX-1's PERCUSS
        effects.after = speed.faderW - dims::groupGap;    // and its SUSTAIN
        // with two fields in it the row is full: its rockers a little narrower, so that the groups stay apart
        for (auto* list : { &stock[gPedal], &stock[gChorus], &stock[gPerc], &stock[gGlide], &tone })
            for (auto* t : list->tabs) t->setSize ({ rockW - 1.5f, rockH });
        place ("SET-UP", { stock[gPedal], stock[gChorus], speed, stock[gPerc], stock[gGlide], tone }, { left, y, inner, rockRow }, true);
        y += rockRow + rockGap;
        swellRow (y);
        y += stopRow + stopGap;
        std::vector<float> xs;
        for (auto& g : sections.back().groups) for (auto* t : g.tabs) xs.push_back (t->getX());
        // the Great in the order of the Swell above it, from the Trombone under the Trombone 16'; the Accomp beside its Solo
        const auto low = great ("8'", { "gr_trombone8", kParamAccompLevel }),
                   eight = great ("", { "gr_solo8", "gr_melodia8", "gr_diapason8", "gr_viola8", "gr_clarinet8", "gr_cornet8", "gr_frenchhorn8", "gr_englishhorn8", "gr_voxhumana8" }),
                   four = great ("4'", { "gr_solo4", "gr_flute4", "gr_string4" }), high = great ("4' - 2' - 2⅔'", { kOctaveTab.id, kGreatTibia2Tab.id, kGreatTibia223Tab.id });
        // the two rockers stand under two tabs of the Swell with the Great's first one close by: a little narrower, for their slot
        for (auto* t : stock[gVibrato].tabs) t->setSize ({ rockW - 2.0f, rockH });
        for (auto* t : effects.tabs) t->setSize ({ 38.0f, stopH });
        sections.push_back ({ "GREAT", columns ({ stock[gVibrato], low, eight, four, high, sound }, xs, y), { left, y, inner, stopRow } });
        y += stopRow + stopGap;
        // the Leslie in one corner, found without looking, the expression pedal in the other, as on the organ (owner, 2026-12-26);
        // beside the Leslie the rest of the way out, the stereo and the output's faders (owner, 2027-01-02)
        keySlipArea = { left + 0.5f * (inner - slipW), y + silkH * 0.5f - keySlipH * 0.5f, slipW, keySlipH };
        place ("", { stock[gLeslie], stock[gStereo], stock[gLevel], effects, stock[gWow] },
               { left, y, inner - pedalsW - beforePedals, stopRow }, true);
        sections.back().area = { left, y, inner, stopRow };
        playButtons (left + inner - pedalsW, y + railTop, pedalsW, 96.0f);
    }
    // The MX-1 has no Solo tab: its Clarinet 16' takes the place of the Solo 16', its Cornet 16' comes after the last of the 16' stops, in
    // that of the Solo 8', and the other Solo tabs leave their room empty, so that no tab stands elsewhere than on the other organs (owner, 2027-01-02)
    mx1Stops = proc.getOrgan() == 2;
    {
        auto isSolo = [] (const TabButton* t) { return std::any_of (std::begin (kFamilySolo), std::end (kFamilySolo), [t] (int v) { return t->paramID == voiceTabId (v); }); };
        auto tabOf = [this] (const char* id) { return std::find_if (tabs.begin(), tabs.end(), [id] (const auto& t) { return t->paramID == id; })->get(); };
        auto* clarinet = tabOf (kParamClarinet16);
        auto* cornet = tabOf (kParamCornet16);
        for (auto& t : tabs) if (isSolo (t.get())) t->setVisible (! mx1Stops);
        for (auto* t : { clarinet, cornet }) t->setVisible (mx1Stops);
        if (mx1Stops)
            for (auto& section : sections)
                for (size_t n = 0; n < section.groups.size(); ++n)
                {
                    auto& list = section.groups[n].tabs;
                    const auto at = std::find_if (list.begin(), list.end(), isSolo);
                    if (at == list.end()) continue;
                    if ((*at)->paramID == voiceTabId (kFamilySolo[FamSw16]))
                    {
                        clarinet->setBounds ((*at)->getBounds());
                        *at = clarinet;
                        const auto last = list.back()->getBounds();
                        cornet->setBounds (last.translated (last.getWidth() + railGap, 0.0f));
                        list.push_back (cornet);
                    }
                    else if (at == list.begin()) list.erase (at, std::find_if_not (at, list.end(), isSolo));   // by the drawbars, two in one group
                    else   // the Great's, after the Accomp, which then stands alone
                    {
                        Group rest = section.groups[n];
                        rest.tabs.assign (at + 1, list.end());
                        list.erase (at, list.end());
                        section.groups[n].label = "";
                        section.groups.insert (section.groups.begin() + (std::ptrdiff_t) n + 1, rest);
                        ++n;
                    }
                    auto& g = section.groups[n];
                    g.rail = g.rail.withX (g.tabs.front()->getX() - railPadX).withWidth (g.tabs.back()->getBounds().getRight() - g.tabs.front()->getX() + 2.0f * railPadX);
                    if (skin::textWidth (g.label, skin::sans (9.2f, true), 0.14f) > g.rail.getWidth()) g.label = "";   // one tab left, with its pitch on it
                }
    }
    // The MX-1's sliders in the room between two groups, so that nothing moves from one organ to another: with the other faders;
    // for playing, the sustain's over the rockers of the sustain and the percussion's beside its own
    {
        auto between = [&] (Fader& f, float from, float to, const Fader& like)
        {
            const float w = std::floor (std::min (like.getWidth(), to - from - 1.0f));
            f.setBounds ({ std::round ((from + to - w) * 0.5f), like.getY(), w, like.getHeight() });
        };
        auto endOf = [] (const TabButton* t) { return t->getBounds().getRight() + railPadX; };
        if (arrangement == kPerformer)
        {
            between (sustainFader, endOf (stock[gVoices].tabs.back()), stock[gWow].tabs.front()->getX() - railPadX, driveFader);
            between (percussFader, repeatFader.getBounds().getRight(), stock[gPerc].tabs.front()->getX() - railPadX, repeatFader);
        }
        else
        {
            between (sustainFader, ensembleButton.getBounds().getRight(), chorusSpeedFader.getX(), chorusSpeedFader);
            between (percussFader, repeatFader.getBounds().getRight(), stock[gGlideOnly].tabs.front()->getX() - railPadX, repeatFader);
        }
    }
    // SYNC over the speed it changes, on the line of the group's name
    syncButton.setBounds ({ repeatFader.getBounds().getCenterX() - 21.0f, repeatFader.getBounds().getY() - 15.0f, 42.0f, 18.0f });

    // the wooden rail: the name, the buttons that open something, the preset selector (the arrows, the name whose click
    // opens the list), SAVE and LOAD
    {
        const float h = 24.0f, wy = woodArea.getCenterY() - h * 0.5f, gap = 12.0f;
        // one black insert for each group: the organ, the switches, the menus, the presets
        struct Key { Piston* key; float width; };
        auto insert = [&] (float x, std::initializer_list<Key> keys)
        {
            int i = 0;
            for (const auto& [key, width] : keys)
            {
                key->rail = (i == 0 ? Piston::First : 0) | (i == (int) keys.size() - 1 ? Piston::Last : 0);
                key->setBounds ({ x, wy, width, h });
                x += width;
                ++i;
            }
            return x + gap;
        };
        // which organ plays, beside the plugin's name (owner, 2026-12-31)
        float x = insert (woodArea.getX() + 224.0f, { { &organKeys[0], 46.0f }, { &organKeys[1], 46.0f }, { &organKeys[2], 46.0f } });
        for (auto& k : organKeys) k.setBounds ({ k.getX(), wy - 2.0f, k.getWidth(), 31.0f });
        organSwitch.setBounds ({ organKeys[0].getX(), wy - 2.0f, 138.0f, 31.0f });
        x = insert (x, { { &symphButton, 64.0f }, { &limiterButton, 70.0f }, { &splitButton, 66.0f } });
        x = insert (x, { { &layoutButton, 68.0f }, { &sizeButton, 50.0f } });
        // the two manuals' levels, one over the other
        vuUpper.setBounds ({ x, wy - 1.0f, 104.0f, 12.5f });
        vuLower.setBounds ({ x, wy + 12.5f, 104.0f, 12.5f });
        x += 104.0f + gap;
        // the presets: the arrows either side of the name, then SAVE and LOAD
        const float arrowW = 26.0f, fileW = 48.0f, x1 = woodArea.getRight() - 6.0f;
        insert (x, { { &prevButton, arrowW } });
        insert (x1 - 2.0f * fileW - arrowW, { { &nextButton, arrowW }, { &saveButton, fileW }, { &loadButton, fileW } });
        prevButton.rail = Piston::First;   // the name's field goes on from it, to the other arrow
        nextButton.rail = Piston::Inner;
        lcdArea = skin::edges (x + arrowW, wy, x1 - 2.0f * fileW - arrowW, wy + h);
        display.setBounds (lcdArea);
    }
}

// The other arrangement of the console: the window keeps its scale where it can
void LowreyAudioProcessorEditor::setArrangement (int which)
{
    if (which == arrangement) return;
#if YUP_EMSCRIPTEN
    EM_ASM ({ try { localStorage.setItem ("sso25.panel", String ($0 + 1)); } catch (e) {} }, which);
#else
    lowrey::UserSettings::setPanel (which);
#endif
    proc.setBarsCount (which == kDrawbarPanel);
    showArrangement (which);
    proc.changedByHand();
}

// The drawbars' levels count only where they are seen (owner, 2027-01-01). So a project that was left with some of them lowered opens
// with the flutes as it plays them, on drawbars or as tabs, whatever the computer's own layout; in any other the layout decides.
int LowreyAudioProcessorEditor::arrangementHeard (int wanted)
{
    if (proc.anyBarLowered() && proc.getBarsCount() != (wanted == kDrawbarPanel)) return proc.getBarsCount() ? kDrawbarPanel : kLincolnwood;
    proc.setBarsCount (wanted == kDrawbarPanel);
    return wanted;
}

void LowreyAudioProcessorEditor::showArrangement (int which)
{
    arrangement = which;
    shownPlate = 2;   // the timer's own way of changing the console's height does the rest
    timerCallback();
    skin::Textures::get().acquire (baseW, texH);
    background.repaint();
}

// ------------------------------------------------------------------------------- display

bool LowreyAudioProcessorEditor::symStrings() const { return proc.getPlain (kParamStringsModel) >= 0.5f; }
bool LowreyAudioProcessorEditor::symphShown() const { return proc.getPlain (kParamSymphOn) >= 0.5f; }

std::vector<yup::Component*> LowreyAudioProcessorEditor::plateControls()
{
    std::vector<yup::Component*> all { &keyGlow, &synthEnsKey, &synthSoloKey, &synthCancelKey, &choirVolumeFader, &choirVowels, &strSustainFader, &strVolumeFader,
                                       &strBalanceFader, &strBassFader, &strTrebleFader, &strAnimFader, &strReverbFader, &strVolumeLowerFader, &strVolumePedalFader, &strBassKey, &soloOnKey };
    auto add = [&all] (auto& list) { for (auto& c : list) all.push_back (&c); };
    add (synthFaders); all.push_back (&synthBreathFader); all.push_back (&synthFilteredFader); add (synthExtraFaders); add (synthWaveKeys); add (synthTypeKeys); add (synthManualKeys);
    add (strLamps); all.push_back (&strModelButton); add (strManualKeys); add (choirLamps);
    add (soloFaders); add (soloWaveKeys); add (soloManualKeys);
    return all;
}

// the section off: every control of the plate leaves the panel (applyPlateFace has shown its face)
void LowreyAudioProcessorEditor::hidePlate()
{
    for (auto* c : plateControls()) c->setVisible (false);
}

// The strings' buttons: in their block's yellow on both faces; what cancels is white.
yup::Color LowreyAudioProcessorEditor::stringLampColour (bool symphonic, int i)
{
    return i == 0 || (i == 5 && ! symphonic) ? sc::keyWhite : kBlockColours[kStringsBlock];
}

// the plate shown: every control, and the names and colours of the strings' face
void LowreyAudioProcessorEditor::applyPlateFace()
{
    static const char* symphonicNames[6] = { "CANCEL\nLOWER", "CELLO 16'\nUPPER", "VIOLA 8'\nUPPER", "VIOLINA 4'\nUPPER", "VIOLA 8'\nLOWER", "VIOLINA 4'\nLOWER" };
    static const char* freemanNames[6] = { "CANCEL\nORGAN", "LOW", "HIGH", "ENSEMBLE", "TOUCH\nVIBRATO", "CANCEL\nPRESET" };
    const bool ss = symStrings();
    stringFace = ss ? 1 : 0;
    for (auto* c : plateControls()) c->setVisible (true);
    synthFaders[kNumSynthFaders - 1].setVisible (false);   // the Ensemble send is its key
    for (int i = 0; i < 6; ++i)
    {
        strLamps[i].lampColor = stringLampColour (ss, i);
        strLamps[i].setText ((ss ? symphonicNames : freemanNames)[i]);
    }
    for (auto* f : { &strBassFader, &strTrebleFader, &strAnimFader, &strReverbFader }) f->repaint();
}

// The Symphonizer's face (owner, 2027-01-02): a sheet of brushed aluminium, as the MX-1's above its manuals, with every organ
void LowreyAudioProcessorEditor::paintBrassPlate (yup::Graphics& g)
{
    const auto sheet = brassPlate.withHeight (dims::kPlateSheetH * brassPlate.getWidth() / dims::kPlateW);
    g.setFillColor (yup::Color (0xff050505));
    g.fillRoundedRect (sheet.enlarged (1.2f), 4.0f);
    if (! brushedImage.isValid()) brushedImage = skin::makeBrushed (1600, 500, 11u);
    {
        auto saved = g.saveState();
        yup::Path clip;
        clip.addRoundedRectangle (sheet, 3.0f);
        g.setClipPath (clip);
        g.drawImage (brushedImage, sheet.withHeight (sheet.getWidth() * (float) brushedImage.getHeight() / (float) brushedImage.getWidth()));
        g.setFillColorGradient (skin::vgrad (yup::Colors::white.withAlpha (0.22f), sheet.getY(), yup::Colors::black.withAlpha (0.10f), sheet.getBottom()));
        g.fillRect (sheet);
    }
    g.setFillColor (yup::Colors::white.withAlpha (0.55f));
    g.fillRect (R (sheet.getX() + 3.0f, sheet.getY(), sheet.getWidth() - 6.0f, 0.7f));
    // the fold between its two rows
    const float y = 0.5f * (plateBlock[kStringsBlock].getBottom() + plateBlock[kOrchestralBlock].getY());
    g.setFillColor (yup::Color (0xff5a5d62));
    g.fillRect (R (sheet.getX() + 6.0f, y, sheet.getWidth() - 12.0f, 0.8f));
    g.setFillColor (yup::Colors::white.withAlpha (0.6f));
    g.fillRect (R (sheet.getX() + 6.0f, y + 0.9f, sheet.getWidth() - 12.0f, 0.8f));
}

// The plate's lettering, in a layer of its own over the console's cached painting: that one is made once at the
// base size, and small print scaled up from it is soft beside the faders' own names
void LowreyAudioProcessorEditor::paintPlateNames (yup::Graphics& g)
{
    auto unshifted = g.saveState();
    skin::transformInside (g, yup::AffineTransform::translation (-plateNames.getX(), -plateNames.getY()));
    static const char* names[kNumPlateBlocks] = { "SYMPHONIC STRINGS", "CHOIR", "SOLO SYMPHONIZER", "ORCHESTRAL SYMPHONIZER", "CUSTOM SYMPHONIZER" };
    for (int i = 0; i < kNumPlateBlocks; ++i)
    {
        // the name between two rules with the block's colour under them, as on the MX-1
        const auto head = plateBlock[i].withHeight (13.0f);
        const auto font = skin::sans (10.4f);
        const float half = skin::textWidth (names[i], font, 0.12f) * 0.5f + 7.0f, y = head.getCenterY(), x0 = head.getX() + 2.0f, x1 = head.getRight() - 2.0f;
        for (const R& rule : { skin::edges (x0, y - 1.0f, head.getCenterX() - half, y), skin::edges (head.getCenterX() + half, y - 1.0f, x1, y) })
        {
            g.setFillColor (yup::Color (0xff1b1c20));
            g.fillRect (rule);
            g.setFillColor (kBlockColours[i]);
            g.fillRect (rule.translated (0.0f, 1.2f).withHeight (1.8f));
        }
        g.setFillColor (yup::Color (0xff111216));
        skin::text (g, names[i], font, head, yup::Justification::center, 0.12f, 1.0f);
    }
}

yup::StringArray LowreyAudioProcessorEditor::lcdText() const
{
    yup::StringArray lines;
    yup::String head = lcdMessage, where;
    if (head.isEmpty())
    {
        head = proc.getPresetName() + (proc.isPresetModified() ? " *" : "");
        const int i = proc.getPresetIndex(), pos = proc.getMenuPosition();   // numbered in the order BROWSE shows
        const auto& list = proc.getPresetList();
        if (i >= 0 && pos >= 0) where = (list[(size_t) i].factory >= 0 ? "FACTORY " : "USER ") + yup::String (pos + 1) + "/" + yup::String (proc.getMenuSize());
        else if (proc.getPresetFile() != yup::File()) where = "FILE";
        if (proc.getPlain (kParamMidiLayout) >= 0.5f)
            where = "SPLIT " + LowreyAudioProcessor::midiNoteName (proc.splitNote()) + (where.isEmpty() ? "" : "  " + where);
    }
    lines.add (head);
    lines.add (where);
    return lines;
}

void LowreyAudioProcessorEditor::showNotice (const yup::String& text, int forMs)
{
    noticeText = text;
    noticeUntil = nowMs() + (yup::uint32) forMs;
    bubble.setTexts ({}, noticeText, {});
    noticeShown = true;
    placeBubble (display);
}

void LowreyAudioProcessorEditor::hideBubble()
{
    bubble.setVisible (false);
    noticeShown = false;
    touchHelpUntil = 0;
}

// Beside the control, below it where there is room, and always inside the window.
void LowreyAudioProcessorEditor::placeBubble (const yup::Component& anchor)
{
    const float s = viewScale;
    const auto o = viewOrigin;
    const auto b = anchor.getBounds();
    const float w = bubble.neededSize().getWidth(), h = bubble.neededSize().getHeight();
    float x = (b.getCenterX() + 18.0f) * s + o.getX(), yy = (b.getBottom() + 4.0f) * s + o.getY();
    if (x + w > getWidth()) x = (b.getCenterX() - 18.0f) * s + o.getX() - w;
    if (yy + h > getHeight()) yy = b.getY() * s + o.getY() - h - 4.0f;
    bubble.setBounds (yup::jmax (0.0f, x), yup::jmax (0.0f, yy), w, h);
    bubble.setVisible (true);
    bubble.toFront (false);
    bubble.repaint();
}

void LowreyAudioProcessorEditor::hoverChanged (yup::Component* c, const char* helpId, bool entered)
{
    constexpr yup::uint32 kHelpWaitMs = 600, kNextHelpWaitMs = 150, kNextHelpWithinMs = 400;
    const auto now = nowMs();
    if (entered)
    {
        hovered = c;
        hoveredHelp = helpId;
        hoverSince = now;
        hoverWait = helpSeenAt != 0 && now - helpSeenAt < kNextHelpWithinMs ? kNextHelpWaitMs : kHelpWaitMs;
        helpMuted = pressUnderWay;   // a finger: its menu offers the balloon instead
        lastTouched = pressUnderWay ? c : nullptr;
    }
    else if (hovered == c)
    {
        // a finger that lifts leaves the control too: what it asked for in the menu stays
        if (bubble.isVisible() && ! noticeShown && touchHelpUntil == 0) { helpSeenAt = now; hideBubble(); }
        hovered = nullptr;
    }
}

// Some controls mean another thing in another mode: the balloon tells the one they mean now.
const char* LowreyAudioProcessorEditor::helpNow (const char* helpId)
{
    using lowrey::sameId;
    if (symStrings())
    {
        // the same six lit buttons are Cancel Lower and the five Symphonic strings
        static const char* freeman[6]  = { kParamStringCancel, kParamStringLow, kParamStringHigh, kParamStringChorus, kParamStringTouchVib, "ui_str_off" };
        static const char* symphonic[6] = { "ui_str_cancel_symphonic", kParamH25StringIds[0], kParamH25StringIds[1], kParamH25StringIds[2],
                                            kParamH25StringIds[3], kParamH25StringIds[4] };
        for (int i = 0; i < 6; ++i) if (sameId (helpId, freeman[i])) return symphonic[i];
        if (sameId (helpId, kParamStringBalance)) return "ui_str_balance_symphonic";
    }
    if (proc.getOrgan() == 2)   // the MX-1's own
    {
        static const char* mx1[][2] = { { "fx_sust_on", "ui_mx1_sustain" }, { kParamPercussion, "ui_mx1_percussion" } };
        for (auto& m : mx1) if (sameId (helpId, m[0])) return m[1];
    }
    const int leslie = leslieMode();
    static const char* stereo[4][2] = { { kParamStereoSwell, kParamPanSwell }, { kParamStereoGreat, kParamPanGreat },
                                        { kParamStereoTibia, kParamPanTibia }, { kParamStereoReed, kParamPanReed } };
    if (leslie == kLeslieStereo && electronicRotor() && sameId (helpId, kParamStereoTibia)) return "ui_stereo_mx1";
    if (leslie != kLeslieInternal)
    {
        for (auto& rocker : stereo) if (sameId (helpId, rocker[0])) return leslie == kLeslieLine ? "ui_stereo_line" : rocker[1];
    }
    else if (proc.getLeslieUnit() == lowrey::leslie::Speakers::k102)
    {
        if (sameId (helpId, kParamLeslieTrem)) return "ui_trem_102";
        for (auto& rocker : stereo) if (sameId (helpId, rocker[0])) return "ui_stereo_102";
    }
    return helpId;
}

void LowreyAudioProcessorEditor::showHelp (const yup::Component& control, const char* helpId, bool byTouch)
{
    helpId = helpNow (helpId);
    const auto* help = lowrey::helpText (helpId);
    if (help == nullptr) return;

    // the small letters at its foot, for the mouse: what a right-click and a double-click do there
    yup::String foot;
    if (! byTouch)
    {
        const auto* tab = dynamic_cast<const TabButton*> (&control);
        const auto* button = dynamic_cast<const Piston*> (&control);
        const auto* fader = dynamic_cast<const Fader*> (&control);
        if (fader != nullptr) foot = "Double-click: default.   Right-click: MIDI Learn.";
        else if (tab != nullptr
                 || (button != nullptr && button->onMenu && ! lowrey::sameId (helpId, "ui_str_off"))) foot = "Right-click: MIDI Learn.";
    }
    // the flutes as the chosen organ calls them (the pedals have a Flute of their own)
    const int organ = startsWith (helpId, "ped_") ? 0 : proc.getOrgan();
    const auto text = withFluteNames (yup::String::fromUTF8 (help->body), organ);
    bubble.setTexts (withFluteNames (yup::String::fromUTF8 (help->title), organ), text, foot);
    noticeShown = false;
    touchHelpUntil = byTouch ? nowMs() + 3000u + 60u * (yup::uint32) text.length() : 0;   // time to read it
    placeBubble (control);
}

void LowreyAudioProcessorEditor::Bubble::setTexts (const yup::String& title, const yup::String& body, const yup::String& foot)
{
    constexpr float kMaxTextW = 290.0f, kPadX = 11.0f, kPadY = 8.0f, kGap = 4.0f;
    const yup::String* texts[3] = { &title, &body, &foot };
    const yup::Font fonts[3] = { skin::sans (13.0f), skin::sans (13.0f, false), skin::sans (10.5f, false) };
    float w = 0.0f, h = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        {
            auto m = lines[i].startUpdate();
            m.clear();
            m.setMaxSize ({ kMaxTextW, 0.0f });
            m.setWrap (yup::StyledText::wrap);
            m.setVerticalAlign (yup::StyledText::top);
            if (texts[i]->isNotEmpty()) m.appendText (*texts[i], fonts[i]);
        }
        if (texts[i]->isEmpty()) continue;
        const auto b = lines[i].getComputedTextBounds();
        w = yup::jmax (w, b.getWidth());
        h += b.getHeight() + (h > 0.0f ? kGap : 0.0f);
    }
    needed = { std::ceil (yup::jmin (w, kMaxTextW)) + 2.0f * kPadX, std::ceil (h) + 2.0f * kPadY };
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
    float y = 8.0f;
    for (int i = 0; i < 3; ++i)
    {
        if (lines[i].isEmpty()) continue;
        g.setFillColor (i == 2 ? sc::inkGreat.withAlpha (0.6f) : sc::inkGreat);
        const float h = lines[i].getComputedTextBounds().getHeight();
        g.fillFittedText (lines[i], { 11.0f, y, getWidth() - 22.0f, h });
        y += h + 4.0f;
    }
}

void LowreyAudioProcessorEditor::timerCallback()
{
    // the frame clock for the tab animations
    const double now = yup::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = lastFrame > 0.0 ? (float) yup::jlimit (0.0, 0.1, now - lastFrame) : 0.0f;
    lastFrame = now;

    dismissMenuOnForeignPress (now * 1000.0);

    // another project was loaded into the open window
    if (proc.getBarsCount() != (arrangement == kDrawbarPanel))
        if (const int heard = arrangementHeard (arrangement); heard != arrangement) return showArrangement (heard);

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
        for (int i = 0; i < 4; ++i) walnutImage[i] = skin::Textures::get().walnut (i);
        background.repaint();
    }

    // MIDI learn feedback on the display
    dressPanel();
    const int learned = proc.takeLearnedKey();
    const int learning = proc.getMidiLearnParam();
    if (learned >= 0)
    {
        yup::String name;
        if (auto* prm = proc.paramAt (proc.getMidiMapParam (learned))) name = shownName (*prm);
        showLcdMessage ("LEARNED " + LowreyAudioProcessor::midiKeyName (learned) + " > " + name, 4000);
        showingLearn = false;
    }
    else if (learning >= 0)
    {
        if (auto* prm = proc.paramAt (learning)) lcdMessage = "MIDI LEARN " + shownName (*prm) + ": move a control";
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
        if (t->takeShadowChange())
        {
            // whole neighbours, never a part of one: where the repainted area ends between two pixels it leaves a thin
            // dark line, which would stand across the next tablet until that one moved
            const auto moved = panelOf == 2 ? t->getBounds().enlarged (34.0f, 34.0f) : t->getBounds().enlarged (8.0f, 10.0f);   // (a lit tab's light goes further)
            auto area = moved;
            for (auto& other : tabs) if (other->getBounds().intersects (moved)) area = area.unionWith (other->getBounds());
            // (a lit tab's light reaches past the tablets' ends, where such a line would show: the whole row)
            if (panelOf == 2) area = skin::edges (panelUpper.getX(), area.getY(), panelUpper.getRight(), area.getBottom());
            tabShadows.repaint (area);
        }
    }
    // the controls follow their parameters (host automation, MIDI, presets): repainted only when they moved
    for (auto* c : panelControls)
        if (c->isVisible() && c->isStale())
        {
            c->repaint();
            if (c->onStale) c->onStale();
        }
    yup::uint64 lit = 0;
    for (size_t i = 0; i < plateKeys.size(); ++i) if (plateKeys[i]->isLatched && plateKeys[i]->isLatched()) lit |= (yup::uint64) 1 << i;
    if (lit != shownGlow) { shownGlow = lit; keyGlow.repaint(); }
    // the tips' light follows them: only what it leaves and where it goes is painted again
    if (keyGlow.isVisible())
        for (size_t i = 0; i < plateSlides.size() && i < std::size (shownTips); ++i)
        {
            const auto tip = plateSlides[i]->getBounds().getTopLeft() + plateSlides[i]->tipCentre() - keyGlow.getBounds().getTopLeft();
            if (tip.distanceTo (shownTips[i]) < 0.05f) continue;
            auto round = [] (yup::Point<float> p) { return R (p.getX() - kTipHaloW, p.getY() - kTipHaloH, 2.0f * kTipHaloW, 2.0f * kTipHaloH); };
            keyGlow.repaint (round (shownTips[i]).unionWith (round (tip)));
            shownTips[i] = tip;
        }
    if (choirVowels.isVisible() && proc.getChoirVowel() != choirVowelShown) choirVowels.repaint();
    // the Symphonizer section on/off: the plate leaves or joins the panel and the window follows
    ++plateFrames;
    // the Wow Wow switched on or off, here, by a preset or by the DAW: the pedal changes over
    if (shownPlate >= 0 && shownPlate == (symphShown() ? 1 : 0) && shownWow != (proc.getPlain (kParamPedalWow) >= 0.5f))
    {
        layout();
        background.repaint();
        repaint();
    }
    const bool heightChanged = (symphShown() ? 1 : 0) != shownPlate;
    if (heightChanged && shownPlate >= 0)
    {
        // The scale from before the plate came or went, not the one that fits now: a window that could not
        // take the exact size (a small screen, the Standalone's bar) got smaller at every change, and
        // presets open and close the plate too (2026-12-23)
        // The width gives it, where the window has the panel's shape: from the height, half as many points, a rounded window
        // came out a point narrower
        const float byWidth = getWidth() / (float) baseW;
        const float s = plateScale > 0.0f ? plateScale : sizeAt (byWidth) == getSize().to<int>() ? byWidth : fitScale();
        layout();   // the textures already cover the tallest console (texH): no new ones
#if YUP_EMSCRIPTEN
        if (heldScale <= 0.0f) heldTop = viewOrigin.getY();
        heldScale = s;
        heldSize = getSize();
#else
        plateScale = s;
        plateSince = nowMs();
        plateFrames = 0;
        setSize (sizeAt (s).to<float>());
#endif
        resized();
        background.repaint();
        repaint();
    }
#if ! YUP_EMSCRIPTEN
    // SIZE chose a smaller panel and the DAW put the old size back: it is asked again. Ardour does not let its window get
    // smaller than what it last measured the panel to need, and measures anew only after it has refused (9.11, 2026-12-27)
    if (askedScale > 0.0f && nowMs() - askedSince > 150)
    {
        if (getSize() == askedFrom && std::abs (getScale() - askedScale) > 0.005f && askedAgain++ < 3)
        {
            askedSince = nowMs();
            setSize (sizeAt (askedScale).to<float>());
        }
        else
            askedScale = 0.0f;
    }
#endif
    // the strings' model: their row changes its face
    if ((symStrings() ? 1 : 0) != stringFace && stringFace >= 0 && symphShown())
    {
        layout();
        background.repaint();
    }

    // the help balloon, after the pointer has rested on a control for a moment
    if (hovered != nullptr && ! helpMuted && (! bubble.isVisible() || noticeShown) && nowMs() - hoverSince > hoverWait
        && ! isMenuShowing())
        showHelp (*hovered, hoveredHelp);
    if (touchHelpUntil != 0 && nowMs() > touchHelpUntil) hideBubble();
    // a notice (where a preset was saved) stays a few seconds under the display
    if (noticeUntil != 0)
    {
        if (nowMs() > noticeUntil)
        {
            noticeUntil = 0;
            if (noticeShown) hideBubble();
        }
        else if ((hovered == nullptr || helpMuted) && ! bubble.isVisible())
            showNotice (noticeText, (int) (noticeUntil - nowMs()));
    }

    // The text compares every control with the preset's (the " *" after its name), which was most of
    // this thread's work at every frame: 15 times a second is enough, and a new message shows at once.
    const bool readText = ++lcdTick % 4 == 0 || lastLcd.isEmpty() || lcdMessage != lastLcdMessage;
    if (readText) lastLcdMessage = lcdMessage;
    auto text = readText ? lcdText() : lastLcd;
    if (text != lastLcd) { lastLcd = std::move (text); display.repaint(); }
}

void LowreyAudioProcessorEditor::paintBackground (yup::Graphics& g)
{
    const R all (0.0f, 0.0f, (float) baseW, (float) baseH);
    const R tex (0.0f, 0.0f, (float) baseW, (float) std::max (texH, baseH));   // the textures' own size, cropped by the window
    const bool haveTextures = texturesShown && woodImage.isValid() && metalImage.isValid();

    // cabinet wood
    if (haveTextures) g.drawImage (woodImage, tex);
    else skin::drawWoodFallback (g, all);
    const bool mx1 = panelOf == 2;
    if (mx1)   // that console is of dark walnut, waxed like the others
    {
        // the pictures' edges come out soft: the same wood, stained, lies under them so that no light teak shows there
        g.setFillColor (yup::Color (0xff2c1004).withAlpha (0.70f));
        g.fillRect (all);
        for (int i = 0; haveTextures && i < 4; ++i)
        {
            const auto part = skin::Textures::walnutPart (i, tex.getWidth(), tex.getHeight());
            g.drawImage (walnutImage[i], i == 3 ? part.withY (all.getBottom() - part.getHeight()) : part);
        }
    }
    skin::drawLacquer (g, all);

    // the wooden top rail keeps the name engraved in it (owner: the wood stays as it was)
    skin::drawEngraved (g, "SSO-25", { woodArea.getX() + 6.0f, woodArea.getY(), 150.0f, woodArea.getHeight() }, skin::sans (20.0f), yup::Justification::centerLeft, 0.42f, mx1);
    // the maker over the version (issue #167)
    const R maker { woodArea.getX() + 139.0f, woodArea.getY(), 130.0f, woodArea.getHeight() };
    skin::drawEngraved (g, "derickgtwk", maker.translated (0.0f, -5.5f), skin::sans (10.0f, false), yup::Justification::centerLeft, 0.35f, mx1);
    skin::drawEngraved (g, yup::String ("version ") + YupPlugin_Version, maker.translated (0.0f, 6.5f), skin::sans (10.0f), yup::Justification::centerLeft, 0.12f, mx1);

    const auto* metal = haveTextures ? &metalImage : nullptr;
    // the H25R's panel is of the cabinet's wood; another part of the plank, so its grain does not run on from the frame's
    const auto bands = mx1 ? alloyBands() : std::vector<R>();
    if (mx1)
    {
        if (! brushedImage.isValid()) brushedImage = skin::makeBrushed (1600, 500, 11u);
        skin::drawPanelMX1 (g, panelUpper, brushedImage, bands);
    }
    else if (woodPanel) skin::drawPanel (g, panelUpper, haveTextures ? &woodImage : nullptr, { -0.22f * tex.getWidth(), -0.30f * tex.getHeight(), 1.4f * tex.getWidth(), 1.4f * tex.getHeight() }, true);
    else skin::drawPanel (g, panelUpper, metal, tex);

    if (shownPlate == 1) paintBrassPlate (g);
    // on the wood a little smaller, on a plate like those of the manuals' names
    const float slipH = woodPanel ? 13.0f : dims::keySlipH;
    const float slipW = skin::keySlipWidth (slipH, "derickgtwk");
    const R slip (keySlipArea.getCenterX() - slipW * 0.5f, keySlipArea.getCenterY() - slipH * 0.5f, slipW, slipH);
    skin::drawKeySlip (g, slip, "derickgtwk", mx1 && onAlloy (slip) ? skin::On::Alloy : woodPanel ? skin::On::Wood : skin::On::Metal);
    // the expression pedal's rail: an aluminium frame round the dark well in which the shoe rocks and the levers stand
    {
        const auto well = pedalRail.reduced (3.0f);
        g.setFillColorGradient (skin::vgrad (yup::Color (0xffc9cbcd), pedalRail.getY(), yup::Color (0xff7d8083), pedalRail.getBottom()));
        g.fillRoundedRect (pedalRail, 5.0f);
        g.setStrokeColor (yup::Colors::black.withAlpha (0.7f));
        g.setStrokeWidth (0.8f);
        g.strokeRoundedRect (pedalRail, 5.0f);
        g.setFillColorGradient (skin::vgrad (yup::Color (0xff020202), well.getY(), yup::Color (0xff141517), well.getBottom()));
        g.fillRoundedRect (well, 3.0f);
    }

    if (! drawbarWell.isEmpty())
    {
        // the drawbars' well: a black tray in a thin metal frame, across its upper end the strip with the pitches that the slides come out from under
        const auto w = drawbarWell;
        g.setFillColorGradient (skin::vgrad (yup::Color (0xffb9bbbd), w.getY(), yup::Color (0xff5d5f62), w.getBottom()));
        g.fillRoundedRect (w, 4.0f);
        const auto in = w.reduced (1.6f);
        g.setFillColorGradient (skin::vgrad (yup::Color (0xff101012), in.getY(), yup::Color (0xff232427), in.getBottom()));
        g.fillRoundedRect (in, 3.0f);
        const float edge = w.getY() + 1.0f + kBarLip;
        g.setFillColorGradient (skin::vgrad (yup::Colors::black, edge, yup::Colors::black.withAlpha (0.0f), edge + 9.0f));
        g.fillRect (in.withY (edge).withHeight (9.0f));
        g.setFillColorGradient (skin::vgrad (yup::Color (0xff3a3b3f), in.getY(), yup::Color (0xff1c1d20), edge));
        g.fillRoundedRect (in.withHeight (edge - in.getY()), 3.0f);
        g.setFillColor (yup::Colors::white.withAlpha (0.30f));
        g.fillRect (R (in.getX(), edge - 0.9f, in.getWidth(), 0.9f));
    }

    for (auto& section : sections)
    {
        const auto* s = &section;
        const auto line = s->area.withHeight (dims::silkH);
        const bool named = slip.getCenterY() > line.getY() && slip.getCenterY() < line.getBottom()
                        && slip.getX() >= line.getX() && slip.getRight() <= line.getRight();
        skin::drawSilk (g, s->silk, line, named ? slip : R(), mx1 ? (onAlloy (line) ? skin::On::Alloy : skin::On::Gloss) : woodPanel ? skin::On::Wood : skin::On::Metal);
        for (auto& grp : s->groups)
        {
            const bool dark = woodPanel || (mx1 && onAlloy (line));
            g.setFillColor (dark ? (mx1 ? yup::Color (0xff101012) : sc::inkWood) : mx1 ? yup::Color (0xffd5d6d8) : sc::silk.withAlpha (0.9f));
            skin::text (g, grp.label, skin::sans (9.2f, dark || mx1), { grp.rail.getX() + 3.0f, grp.rail.getY() - dims::footH - (mx1 && ! dark ? 5.0f : 3.0f), grp.rail.getWidth() + 200.0f, dims::footH },
                        yup::Justification::bottomLeft, 0.14f, 1.0f);
            // The dark slot round the tabs (owner, 2026-12-21): none round the stop tabs, which
            // stand straight on the metal and cast their own shadow on it; round the rockers it
            // stays, about half as wide on every side (its outline hugs the tablets closer).
            const bool rockers = ! grp.tabs.empty() && grp.tabs.front()->isRocker();
            if (! rockers && ! grp.tabs.empty() && mx1)
            {
                // the MX-1's: a white frame printed round the slot, half way down the tabs, which hang in front of it
                auto tabs = grp.tabs.front()->getBounds();
                for (auto* t : grp.tabs) tabs = tabs.unionWith (t->getBounds());
                const R frame = skin::edges (tabs.getX() - 4.0f, tabs.getY() - 2.6f, tabs.getRight() + 4.0f, tabs.getY() + tabs.getHeight() * dims::kGlassFrame);
                g.setFillColor (yup::Color (0xff020202));
                g.fillRect (frame);
                g.setStrokeColor (yup::Color (0xffc9cacc));
                g.setStrokeWidth (1.5f);
                g.strokeRect (frame);
            }
            else if (! rockers && ! grp.tabs.empty())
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

// A dark field let into the wood like the preset display's, lying down (owner, 2026-12-30): the manual's letter and a row
// of LEDs that glow when lit and show faintly when dark.
void LowreyAudioProcessorEditor::paintVu (yup::Graphics& g, const VuMeter& m)
{
    const R all (0.0f, 0.0f, m.getWidth(), m.getHeight());
    g.setFillColorGradient (skin::vgrad (yup::Color (0xff080706), all.getY(), yup::Color (0xff1b1816), all.getBottom()));
    g.fillRoundedRect (all, 3.0f);
    g.setStrokeColorGradient (skin::vgrad (yup::Colors::black, all.getY(), yup::Colors::white.withAlpha (0.30f), all.getBottom()));
    g.setStrokeWidth (1.0f);
    g.strokeRoundedRect (all.reduced (0.5f), 3.0f);

    auto inner = all.reduced (4.0f, 3.0f);
    g.setFillColor (sc::silk);
    skin::text (g, m.which == 0 ? "U" : "L", skin::sans (8.5f), inner.removeFromLeft (8.0f).withY (0.0f).withHeight (all.getHeight()), yup::Justification::center, 0.0f, 1.0f);
    inner.removeFromLeft (2.0f);
    const float gap = 1.0f;
    const float w = (inner.getWidth() - gap * (float) (vu::kLeds - 1)) / (float) vu::kLeds;
    for (int i = 0; i < vu::kLeds; ++i)
    {
        const R led (inner.getX() + (float) i * (w + gap), inner.getY(), w, inner.getHeight());
        const auto c = vu::ledColour (i);
        if (i < m.lit || i == m.peakSeg)
        {
            for (float e : { 2.0f, 1.1f })                // bloom
            {
                g.setFillColor (c.withAlpha (0.12f));
                g.fillRoundedRect (led.enlarged (e), 1.0f + e);
            }
            g.setFillColorGradient (skin::vgrad (skin::brighter (c, 0.35f), led.getY(), c, led.getBottom()));
        }
        else g.setFillColor (skin::mix (c, yup::Colors::black, 0.78f));
        g.fillRoundedRect (led, 0.8f);
    }
}

void LowreyAudioProcessorEditor::paintDisplay (yup::Graphics& g)
{
    // a dark field let into the wood: the preset's name in the middle, where it comes from at the right
    const R all (0.0f, 0.0f, lcdArea.getWidth(), lcdArea.getHeight());
    g.setFillColor (yup::Color (0xff060505));
    g.fillRect (all);
    g.setFillColor (yup::Colors::white.withAlpha (0.20f));   // the insert's lower lip, as under the keys either side
    g.fillRect (skin::edges (0.0f, all.getBottom() - 0.8f, all.getRight(), all.getBottom()));
    if (lastLcd.isEmpty()) return;
    auto row = all.reduced (10.0f, 0.0f);
    const auto arrow = row.removeFromRight (12.0f);
    yup::Path tri;
    tri.addTriangle ({ arrow.getX() + 2.0f, arrow.getCenterY() - 2.5f }, { arrow.getRight(), arrow.getCenterY() - 2.5f }, { arrow.getX() + 7.0f, arrow.getCenterY() + 3.5f });
    g.setFillColor (sc::silk);
    g.fillPath (tri);
    row.removeFromRight (6.0f);
    const auto small = skin::sans (9.0f, false), font = skin::sans (14.0f);
    if (lastLcd[1].isNotEmpty())
    {
        g.setFillColor (sc::silk.withAlpha (0.55f));
        const float w = skin::textWidth (lastLcd[1], small, 0.1f) + 4.0f;
        skin::text (g, lastLcd[1], small, row.removeFromRight (w), yup::Justification::centerRight, 0.1f, 1.0f);
        row.removeFromLeft (w - 18.0f > 0.0f ? w * 0.5f : 0.0f);
    }
    g.setFillColor (yup::Color (0xfff1e9d8));
    skin::text (g, skin::fitText (lastLcd[0], font, row.getWidth() - 6.0f), font, row, yup::Justification::center, 0.02f, 1.0f);
}
