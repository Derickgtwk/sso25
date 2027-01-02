#include "Skin.h"
#include "BinaryData.h"
#include <yup_gui_widgets/yup_gui_widgets.h>
#include <cmath>
#include <map>

namespace skin
{
namespace
{
yup::Font loadFont (const uint8_t* data, std::size_t size)
{
    auto r = yup::Font::loadFontFromData (yup::Span<const yup::uint8> (data, size));
    jassert (r.wasOk());
    return r.wasOk() ? r.getValue() : yup::Font();
}

struct Typefaces
{
    yup::Font bold    = loadFont (BinaryData::SansBold_data, BinaryData::SansBold_size);
    yup::Font regular = loadFont (BinaryData::SansRegular_data, BinaryData::SansRegular_size);
    yup::Font mono    = loadFont (BinaryData::MonoRegular_data, BinaryData::MonoRegular_size);
    yup::Font serif   = loadFont (BinaryData::SerifRegular_data, BinaryData::SerifRegular_size);
    yup::Font italic  = loadFont (BinaryData::SerifItalic_data, BinaryData::SerifItalic_size);
};

Typefaces& typefaces()
{
    static Typefaces tf;
    return tf;
}

// ------------------------------------------------------------------ value noise for the wood
inline float hash2 (int x, int y, yup::uint32 seed) noexcept
{
    yup::uint32 h = (yup::uint32) x * 374761393u + (yup::uint32) y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

inline float vnoise (float x, float y, yup::uint32 seed) noexcept
{
    const float fx0 = std::floor (x), fy0 = std::floor (y);
    const int xi = (int) fx0, yi = (int) fy0;
    float fx = x - fx0, fy = y - fy0;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    const float a = hash2 (xi, yi, seed), b = hash2 (xi + 1, yi, seed);
    const float c = hash2 (xi, yi + 1, seed), d = hash2 (xi + 1, yi + 1, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

inline float fbm (float x, float y, yup::uint32 seed, int octaves) noexcept
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i)
    {
        sum += amp * vnoise (x, y, seed + (yup::uint32) i * 101u);
        norm += amp;
        x *= 2.03f; y *= 2.03f; amp *= 0.5f;
    }
    return sum / norm;
}

inline float smooth (float a, float b, float x) noexcept
{
    x = yup::jlimit (0.0f, 1.0f, (x - a) / (b - a));
    return x * x * (3.0f - 2.0f * x);
}

inline yup::uint8 byte (float v) noexcept { return (yup::uint8) yup::jlimit (0.0f, 255.0f, v); }

void putPixel (yup::Image& img, yup::uint8* raw, int x, int y, float r, float g, float b)
{
    if (raw != nullptr)
    {
        auto* p = raw + ((size_t) y * (size_t) img.getWidth() + (size_t) x) * 4;
        p[0] = byte (r); p[1] = byte (g); p[2] = byte (b); p[3] = 255;
    }
    else img.setPixelColor (x, y, yup::Color (255, byte (r), byte (g), byte (b)));
}

yup::uint8* rawPixels (yup::Image& img)
{
    auto data = img.getRawData();
    return data.size() == (size_t) img.getWidth() * (size_t) img.getHeight() * 4 ? data.data() : nullptr;
}

} // namespace (the marble is used by the tabs)

// ------------------------------------------------------------------ marble
// Pearlescent marbled plastic (the green Wow Wow tab, owner's photo 2026-12-21): colour folded by
// warped noise into deeper and paler clouds, silky pearly veins through it and a faint sheen.
// k = pixels per unit, so the pattern keeps its size whatever the resolution.
yup::Image makeMarble (int w, int h, float k, yup::uint32 seed)
{
    yup::Image img (w, h, yup::PixelFormat::RGBA);
    auto* raw = rawPixels (img);
    const float base[3] = { 18.0f, 150.0f, 86.0f }, deep[3] = { 12.0f, 124.0f, 70.0f }, pearl[3] = { 175.0f, 238.0f, 205.0f };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const float X = (float) x / k / 22.0f, Y = (float) y / k / 22.0f;
            const float qx = fbm (X, Y, seed, 4), qy = fbm (X + 5.2f, Y + 1.3f, seed + 1, 4);
            const float rx = fbm (X + 4.0f * qx + 1.7f, Y + 4.0f * qy + 9.2f, seed + 2, 4);
            const float ry = fbm (X + 4.0f * qx + 8.3f, Y + 4.0f * qy + 2.8f, seed + 3, 4);
            const float v = fbm (X + 4.0f * rx, Y + 4.0f * ry, seed + 4, 4);
            const float t = 0.6f * smooth (0.35f, 0.75f, v);
            const float s = 0.5f + 0.5f * std::sin (14.0f * v + 6.0f * rx);
            const float vein = 0.55f * smooth (0.80f, 0.98f, s) * smooth (0.3f, 0.7f, qx);
            const float sh = 0.15f * smooth (0.5f, 0.9f, ry);
            float c[3];
            for (int i = 0; i < 3; ++i)
            {
                c[i] = base[i] + (deep[i] - base[i]) * t;
                c[i] = c[i] * (1.0f - vein) + pearl[i] * vein;
            }
            c[0] = c[0] * (1.0f - sh) + 220.0f * sh; c[1] = c[1] * (1.0f - sh) + 255.0f * sh; c[2] = c[2] * (1.0f - sh) + 240.0f * sh;
            putPixel (img, raw, x, y, c[0], c[1], c[2]);
        }
    return img;
}

namespace
{
// ------------------------------------------------------------------ wood
// Straight-grained teak veneer like the cabinet in the photos: growth lines run along x and
// wander slowly, with fine fibres, open pores and broad colour drift, under a coat of wax.
// `part`: which part of a W x H console to render, in units. Walnut: the MX-1's dark stain, under the same wax, so that
// the reflections keep their light (owner, 2027-01-02).
yup::Image makeWood (yup::Rectangle<float> part, float W, float H, float k, yup::uint32 seed, bool walnut, const std::atomic<bool>& stop)
{
    const int w = yup::roundToInt (part.getWidth() * k), h = yup::roundToInt (part.getHeight() * k);
    yup::Image img (w, h, yup::PixelFormat::RGBA);
    auto* raw = rawPixels (img);
    const float light[3] = { 203.0f, 148.0f, 90.0f }, mid[3] = { 174.0f, 115.0f, 62.0f }, dark[3] = { 120.0f, 72.0f, 34.0f };
    const float stain[3] = { 81.0f, 42.0f, 20.0f };   // the walnut where the teak is of its mid colour
    auto sq = [] (float v) { return v * v; };

    for (int y = 0; y < h; ++y)
    {
        if (stop.load()) return {};
        const float Y = part.getY() + (float) y / k;
        for (int x = 0; x < w; ++x)
        {
            const float X = part.getX() + (float) x / k;
            const float warp  = fbm (X * 0.0022f, Y * 0.012f, seed, 3) * 4.0f;
            const float g     = Y * 0.15f + warp + vnoise (X * 0.01f, Y * 0.06f, seed + 7) * 0.5f;
            const float r     = g - std::floor (g);
            const float late  = smooth (0.62f, 0.90f, r) * (1.0f - smooth (0.93f, 1.0f, r));
            const float fibre = vnoise (X * 0.04f, Y * 1.1f, seed + 13);
            const float fine  = vnoise (X * 0.15f, Y * 2.6f, seed + 17);
            const float broad = fbm (X * 0.006f, Y * 0.012f, seed + 29, 2);
            float t = 0.32f + 0.34f * late + 0.18f * (fibre - 0.5f) + 0.12f * (fine - 0.5f) + 0.45f * (broad - 0.5f);
            t = yup::jlimit (0.0f, 1.0f, t);

            float c[3];
            for (int i = 0; i < 3; ++i)
                c[i] = t < 0.5f ? light[i] + (mid[i] - light[i]) * (t * 2.0f) : mid[i] + (dark[i] - mid[i]) * (t * 2.0f - 1.0f);
            const bool pore = fine > 0.86f && fibre > 0.5f;
            if (walnut)
                for (int i = 0; i < 3; ++i) c[i] = stain[i] + 0.42f * (c[i] - mid[i]);
            if (pore)
                for (auto& v : c) v *= 0.86f;

            // wax: soft reflections of the windows and the light above along the top rail
            float spec = 0.0f;
            {
                const float xs = X + 0.35f * Y;
                auto pane = [xs] (float a, float b)
                {
                    const float m = 0.5f * (a + b);
                    const float bar = smooth (1.5f, 5.0f, std::abs (xs - m));
                    return smooth (a, a + 26.0f, xs) * (1.0f - smooth (b - 26.0f, b, xs)) * (0.35f + 0.65f * bar);
                };
                const float windows = pane (W * 0.07f, W * 0.30f) + 0.8f * pane (W * 0.55f, W * 0.74f);
                const float rail = std::exp (-sq ((Y - 17.0f) / 9.0f));
                const float ceiling = 0.16f * std::exp (-sq ((Y - 12.0f) / 16.0f));
                const float sides = 0.28f * (std::exp (-sq ((X - 6.0f) / 5.0f)) + std::exp (-sq ((X - (W - 6.0f)) / 5.0f)))
                                          * (0.4f + 0.6f * smooth (H, 0.0f, Y));
                const float bottom = 0.22f * std::exp (-sq ((Y - (H - 5.0f)) / 4.0f));
                spec = (0.58f * windows + ceiling) * rail + sides + bottom;
                spec *= 0.82f + 0.36f * (fibre - 0.5f) + 0.20f * (fine - 0.5f);
                if (pore) spec *= 0.25f;
                spec = yup::jlimit (0.0f, 0.8f, spec);
                if (walnut) spec *= 0.50f;   // the same light stands out more on the dark wood
            }
            const float waxTint[3] = { 255.0f, walnut ? 204.0f : 242.0f, walnut ? 158.0f : 222.0f };   // the walnut's red shows through
            for (int i = 0; i < 3; ++i)
                c[i] = c[i] + (waxTint[i] - c[i]) * spec;
            putPixel (img, raw, x, y, c[0], c[1], c[2]);
        }
    }
    return img;
}

// Satin black paint on metal: the window in front of the organ shows as a broad, even, slightly
// cool grey sheen that fades at the ends, with the orange-peel texture of the spray coat.
yup::Image makeMetal (int w, int h, float k, yup::uint32 seed, const std::atomic<bool>& stop)
{
    yup::Image img (w, h, yup::PixelFormat::RGBA);
    auto* raw = rawPixels (img);
    const float W = (float) w / k, H = (float) h / k;
    auto sq = [] (float v) { return v * v; };
    for (int y = 0; y < h; ++y)
    {
        if (stop.load()) return {};
        const float Y = (float) y / k;
        const float ly = 0.72f + 0.28f * std::exp (-sq ((Y - 0.38f * H) / (0.55f * H)));
        for (int x = 0; x < w; ++x)
        {
            const float X = (float) x / k;
            const float streak = vnoise (X * 0.012f, Y * 2.4f, seed);
            const float broad  = fbm (X * 0.008f, Y * 0.02f, seed + 9, 2);
            const float peel   = vnoise (X * 1.3f, Y * 1.3f, seed + 3);
            const float grain  = hash2 (x, y, seed + 21);
            const float drift  = fbm (X * 0.006f, Y * 0.008f, seed + 41, 2);

            const float lx = smooth (0.0f, 0.36f * W, X) * (1.0f - 0.50f * smooth (0.70f * W, W, X));
            // darker paint (owner, 2026-12-17): a dimmer sheen over a deeper black, and the spray
            // coat's orange peel and fine metallic flecks a little more present where it is lit
            const float fine   = vnoise (X * 4.2f, Y * 4.2f, seed + 57);
            float sheen = 40.0f * lx * ly * (0.86f + 0.28f * drift);
            sheen *= 1.0f + 0.26f * (peel - 0.5f) + 0.14f * (fine - 0.5f) + 0.22f * (grain - 0.5f);
            const float fleck = grain > 0.992f ? (grain - 0.992f) * 1100.0f * (0.35f + 0.65f * lx * ly) : 0.0f;

            const float v = 12.0f + 1.6f * (streak - 0.5f) + 2.6f * (broad - 0.5f) + 2.0f * (grain - 0.5f) + 1.4f * (peel - 0.5f) + fleck;
            putPixel (img, raw, x, y, v + 0.90f * sheen, v + 0.97f * sheen, v + 1.06f * sheen);
        }
    }
    return img;
}
} // namespace

// The sizes are the JUCE version's font heights. JUCE measures a font by ascent + descent,
// YUP by its em size: at the same number YUP's letters come out about 7.5% larger
// (measured against the JUCE screenshots), so the heights are scaled to match.
static constexpr float kJuceHeight = 0.93f;

yup::Font sans (float height, bool bold)
{
    return (bold ? typefaces().bold : typefaces().regular).withHeight (height * kJuceHeight);
}

yup::Font mono (float height)
{
    return typefaces().mono.withHeight (height * kJuceHeight);
}

yup::Font serif (float height)
{
    return typefaces().serif.withHeight (height * kJuceHeight);
}

yup::Font serifItalic (float height)
{
    return typefaces().italic.withHeight (height * kJuceHeight);
}

void useOwnFontsWhereThemeHasNone()
{
    auto theme = yup::ApplicationTheme::getGlobalTheme();
    if (theme == nullptr)
        return;
    const auto heightOf = [] (const yup::Font& f) { return f.getHeight() > 0.0f ? f.getHeight() : 14.0f; };
    if (theme->getDefaultFont().isEmpty() && ! typefaces().regular.isEmpty())
        theme->setDefaultFont (typefaces().regular.withHeight (heightOf (theme->getDefaultFont())));
    if (theme->getDefaultMonospaceFont().isEmpty() && ! typefaces().mono.isEmpty())
        theme->setDefaultMonospaceFont (typefaces().mono.withHeight (heightOf (theme->getDefaultMonospaceFont())));
}

// ------------------------------------------------------------------ menus and Standalone windows

namespace
{
const yup::Color menuTop (0xff2a231c), menuBottom (0xff1b1612), menuEdge (0xff6e5a39), menuHair (0xff3e3226);
const yup::Color menuInk (0xffefe6d2), menuInkDim (0xff8f8371), menuBrass (0xffc9a660);
const yup::Color menuHotTop (0xff962c33), menuHotBottom (0xff6e1a22), menuOpen (0xff4a2a24);

void paintOrganMenu (yup::Graphics& g, const yup::ApplicationTheme&, const yup::PopupMenu& p)
{
    using R = yup::Rectangle<float>;
    const auto bounds = p.getLocalBounds();
    constexpr float radius = 5.0f;

    // the drop shadow, in the margin the menu has around it inside a parent
    if (const auto paint = p.getPaintBounds(); paint != bounds)
    {
        const float room = yup::jmin (bounds.getX() - paint.getX(), bounds.getY() - paint.getY(),
                                      paint.getRight() - bounds.getRight(), paint.getBottom() - bounds.getBottom());
        g.setFillColor (yup::Colors::black.withAlpha (0.65f));
        g.setFeather (room * 0.6f);
        g.fillRoundedRect (bounds.translated (0.0f, room * 0.3f), radius);
        g.setFeather (0.0f);
    }

    // a warm black plate, lit a little from above, with a brass hairline round it
    g.setFillColorGradient (vgrad (menuTop, bounds.getY(), menuBottom, bounds.getBottom()));
    g.fillRoundedRect (bounds, radius);
    g.setFillColorGradient (vgrad (yup::Colors::white.withAlpha (0.06f), bounds.getY(), yup::Colors::white.withAlpha (0.0f), bounds.getY() + 14.0f));
    g.fillRoundedRect (bounds.reduced (1.0f), radius - 1.0f);
    g.setStrokeColor (menuEdge.withAlpha (0.85f));
    g.setStrokeWidth (1.0f);
    g.strokeRoundedRect (bounds.reduced (0.5f), radius);

    const auto font = sans (13.0f, false);
    const auto headingFont = sans (10.0f, true);
    const yup::String headingMark = yup::String::fromUTF8 (kMenuHeading), noteMark = yup::String::fromUTF8 (kMenuNote);
    int index = -1;
    for (const auto& item : p)
    {
        ++index;
        const R area = item->area;
        if (area.isEmpty() || item->isCustomComponent()) continue;
        g.setOpacity (1.0f);

        if (item->isSeparator())
        {
            const float y = std::floor (area.getCenterY()) + 0.5f;
            g.setStrokeWidth (1.0f);
            g.setStrokeColor (yup::Colors::black.withAlpha (0.5f));
            g.strokeLine (area.getX() + 10.0f, y, area.getRight() - 10.0f, y);
            g.setStrokeColor (menuHair);
            g.strokeLine (area.getX() + 10.0f, y + 1.0f, area.getRight() - 10.0f, y + 1.0f);
            continue;
        }

        const auto textArea = p.getItemTextBounds (index);
        if (item->text.startsWith (noteMark))
        {
            // a short explanation under a heading: smaller, dimmer letters
            g.setFillColor (menuInkDim);
            text (g, item->text.substring (noteMark.length()), sans (11.5f, false),
                  R (area.getX() + 12.0f, area.getY(), area.getWidth() - 24.0f, area.getHeight()), yup::Justification::centerLeft, 0.0f, 0.75f);
            continue;
        }
        if (item->text.startsWith (headingMark))
        {
            // a section heading: small brass capitals, a hairline running on to the right edge
            const auto label = item->text.substring (headingMark.length()).toUpperCase();
            const R row (area.getX() + 12.0f, area.getY(), area.getWidth() - 24.0f, area.getHeight());
            g.setFillColor (menuBrass);
            text (g, label, headingFont, row.withTrimmedTop (2.0f), yup::Justification::centerLeft, 0.12f, 0.6f);
            const float used = textWidth (label, headingFont, 0.12f) + 8.0f;
            if (used < row.getWidth() - 6.0f)
            {
                g.setStrokeColor (menuBrass.withAlpha (0.25f));
                g.setStrokeWidth (1.0f);
                const float y = std::floor (row.getCenterY() + 1.0f) + 0.5f;
                g.strokeLine (row.getX() + used, y, row.getRight(), y);
            }
            continue;
        }

        const bool open = item->isEnabled && p.isItemShowingSubmenu (index);
        const bool hot = item->isHovered && item->isEnabled;
        const R pill = area.reduced (4.0f, 1.0f);
        if (hot && ! open)
        {
            g.setFillColorGradient (vgrad (menuHotTop, pill.getY(), menuHotBottom, pill.getBottom()));
            g.fillRoundedRect (pill, 3.0f);
            g.setFillColor (yup::Colors::white.withAlpha (0.10f));
            g.fillRoundedRect (pill.withHeight (pill.getHeight() * 0.45f), 3.0f);
        }
        else if (open)
        {
            g.setFillColor (menuOpen);
            g.fillRoundedRect (pill, 3.0f);
        }

        const auto ink = ! item->isEnabled ? menuInkDim : (hot ? yup::Color (0xfffff8ea) : item->textColor.value_or (menuInk));
        g.setFillColor (ink);
        text (g, item->text, font, textArea, yup::Justification::centerLeft, 0.0f, 0.8f);

        if (item->isTicked)
        {
            // a brass tick (ivory on the highlight)
            const auto c = p.getItemTickBounds (index).reduced (1.0f);
            yup::Path tick;
            tick.moveTo (c.getX() + 1.0f, c.getCenterY());
            tick.lineTo (c.getX() + c.getWidth() * 0.42f, c.getBottom() - 2.0f);
            tick.lineTo (c.getRight() - 1.0f, c.getY() + 2.0f);
            g.setStrokeColor (hot ? ink : menuBrass);
            g.setStrokeWidth (2.0f);
            g.setStrokeJoin (yup::StrokeJoin::Round);
            g.setStrokeCap (yup::StrokeCap::Round);
            g.strokePath (tick);
        }
        if (item->shortcutKeyText.isNotEmpty())
        {
            g.setFillColor (ink.withAlpha (0.6f));
            text (g, item->shortcutKeyText, sans (12.0f, false), p.getItemShortcutBounds (index), yup::Justification::centerRight, 0.0f, 0.8f);
        }
        if (item->isSubMenu())
        {
            const auto a = p.getItemArrowBounds (index).reduced (3.0f, 2.0f);
            yup::Path chevron;
            chevron.moveTo (a.getCenterX() - 2.0f, a.getY() + 1.0f);
            chevron.lineTo (a.getCenterX() + 2.5f, a.getCenterY());
            chevron.lineTo (a.getCenterX() - 2.0f, a.getBottom() - 1.0f);
            g.setStrokeColor (hot || open ? ink : menuInkDim);
            g.setStrokeWidth (1.6f);
            g.setStrokeJoin (yup::StrokeJoin::Round);
            g.setStrokeCap (yup::StrokeCap::Round);
            g.strokePath (chevron);
        }
    }

    if (p.needsScrolling())
    {
        g.setFillColor (menuBrass);
        auto arrow = [&g] (yup::Point<float> c, float dir)
        {
            yup::Path t;
            t.moveTo (c.getX(), c.getY() - 2.5f * dir);
            t.lineTo (c.getX() - 4.5f, c.getY() + 2.5f * dir);
            t.lineTo (c.getX() + 4.5f, c.getY() + 2.5f * dir);
            t.close();
            g.fillPath (t);
        };
        if (p.canScrollUp()) arrow (p.getScrollUpBounds().getCenter(), 1.0f);
        if (p.canScrollDown()) arrow (p.getScrollDownBounds().getCenter(), -1.0f);
    }
}
// the Standalone's buttons (MIDI, Keyboard, Settings, Test, Close): raised warm-black caps with a brass
// edge, bordeaux while pressed
void paintOrganButton (yup::Graphics& g, const yup::Rectangle<float>& bounds, bool down, bool over, bool lit)
{
    const auto r = bounds.reduced (1.0f);
    if (down || lit) g.setFillColorGradient (vgrad (menuHotTop, r.getY(), menuHotBottom, r.getBottom()));
    else g.setFillColorGradient (vgrad (over ? yup::Color (0xff463a30) : yup::Color (0xff3a3029), r.getY(),
                                        over ? yup::Color (0xff2b231d) : yup::Color (0xff221c17), r.getBottom()));
    g.fillRoundedRect (r, 4.0f);
    g.setFillColorGradient (vgrad (yup::Colors::white.withAlpha (down ? 0.04f : 0.10f), r.getY(), yup::Colors::white.withAlpha (0.0f), r.getCenterY()));
    g.fillRoundedRect (r.reduced (1.0f), 3.0f);
    g.setStrokeColor ((down || lit ? yup::Color (0xffb4545b) : menuEdge).withAlpha (over ? 1.0f : 0.8f));
    g.setStrokeWidth (1.0f);
    g.strokeRoundedRect (r.reduced (0.5f), 4.0f);
}

void paintOrganTextButton (yup::Graphics& g, const yup::ApplicationTheme&, const yup::TextButton& b)
{
    paintOrganButton (g, b.getLocalBounds(), b.isButtonDown(), b.isButtonOver(), false);
    g.setFillColor (b.isButtonDown() ? yup::Color (0xfffff8ea) : menuInk);
    g.fillFittedText (b.getStyledText(), b.getTextBounds());
}

void paintOrganToggleButton (yup::Graphics& g, const yup::ApplicationTheme&, const yup::ToggleButton& b)
{
    paintOrganButton (g, b.getLocalBounds(), b.isButtonDown(), b.isButtonOver(), b.getToggleState());
    g.setFillColor (b.getToggleState() ? yup::Color (0xfffff8ea) : menuInk);
    if (b.getButtonText().isNotEmpty()) g.fillFittedText (b.getStyledText(), b.getLocalBounds());
}

// a choice box: a field sunk in the plate, brass chevron
void paintOrganComboBox (yup::Graphics& g, const yup::ApplicationTheme&, const yup::ComboBox& c)
{
    const auto r = c.getLocalBounds().reduced (0.5f);
    g.setFillColorGradient (vgrad (yup::Color (0xff0c0a08), r.getY(), yup::Color (0xff1a1511), r.getBottom()));
    g.fillRoundedRect (r, 4.0f);
    g.setFillColorGradient (vgrad (yup::Colors::black.withAlpha (0.45f), r.getY(), yup::Colors::black.withAlpha (0.0f), r.getY() + 5.0f));
    g.fillRoundedRect (r, 4.0f);
    const bool focus = c.hasKeyboardFocus() || c.isPopupShown();
    g.setStrokeColor (focus ? menuBrass : yup::Color (0xff5c4a31));
    g.setStrokeWidth (1.0f);
    g.strokeRoundedRect (r, 4.0f);
    g.setFillColor (c.isEnabled() ? menuInk : menuInkDim);
    if (! c.getStyledText().isEmpty()) g.fillFittedText (c.getStyledText(), c.getTextBounds());
    const auto a = c.getArrowBounds().getCenter();
    yup::Path chevron;
    chevron.moveTo (a.getX() - 4.0f, a.getY() - 2.0f);
    chevron.lineTo (a.getX(), a.getY() + 2.5f);
    chevron.lineTo (a.getX() + 4.0f, a.getY() - 2.0f);
    g.setStrokeColor (menuBrass);
    g.setStrokeWidth (1.6f);
    g.setStrokeJoin (yup::StrokeJoin::Round);
    g.setStrokeCap (yup::StrokeCap::Round);
    g.strokePath (chevron);
}
} // namespace

void useOrganLook()
{
    auto theme = yup::ApplicationTheme::getGlobalTheme();
    if (theme == nullptr)
        return;
    static bool done = false;
    if (done) return;
    done = true;

    // the Standalone's bar, Settings and MIDI windows take the palette
    using Role = yup::ThemePalette::Role;
    auto palette = theme->getPalette();
    palette.setColor (Role::background, yup::Color (0xff17130f));
    palette.setColor (Role::surface, yup::Color (0xff100d0a));
    palette.setColor (Role::surfaceRaised, yup::Color (0xff2a231c));
    palette.setColor (Role::outline, yup::Color (0xff5c4a31));
    palette.setColor (Role::text, menuInk);
    palette.setColor (Role::textMuted, menuInkDim);
    palette.setColor (Role::accent, yup::Color (0xff9a2f36));
    palette.setColor (Role::onAccent, yup::Color (0xfffff8ea));
    theme->setPalette (palette);

    theme->setProperty (yup::PopupMenu::Style::itemHeightId, 24.0f);
    theme->setProperty (yup::PopupMenu::Style::verticalPaddingId, 6.0f);
    theme->setComponentStyle<yup::PopupMenu> (yup::ComponentStyle::createStyle<yup::PopupMenu> (paintOrganMenu));
    theme->setComponentStyle<yup::TextButton> (yup::ComponentStyle::createStyle<yup::TextButton> (paintOrganTextButton));
    theme->setComponentStyle<yup::ToggleButton> (yup::ComponentStyle::createStyle<yup::ToggleButton> (paintOrganToggleButton));
    theme->setComponentStyle<yup::ComboBox> (yup::ComponentStyle::createStyle<yup::ComboBox> (paintOrganComboBox));
}

// ------------------------------------------------------------------ colours

yup::Color brighter (yup::Color c, float amount)
{
    const float k = 1.0f / (1.0f + amount);
    auto ch = [k] (yup::uint8 v) { return (yup::uint8) (255 - (int) std::lround ((255.0f - (float) v) * k)); };
    return yup::Color (c.getAlpha(), ch (c.getRed()), ch (c.getGreen()), ch (c.getBlue()));
}

yup::Color darker (yup::Color c, float amount)
{
    const float k = 1.0f / (1.0f + amount);
    auto ch = [k] (yup::uint8 v) { return (yup::uint8) std::lround ((float) v * k); };
    return yup::Color (c.getAlpha(), ch (c.getRed()), ch (c.getGreen()), ch (c.getBlue()));
}

yup::Color mix (yup::Color a, yup::Color b, float t)
{
    auto ch = [t] (yup::uint8 x, yup::uint8 y) { return (yup::uint8) std::lround ((float) x + ((float) y - (float) x) * t); };
    return yup::Color (ch (a.getAlpha(), b.getAlpha()), ch (a.getRed(), b.getRed()), ch (a.getGreen(), b.getGreen()), ch (a.getBlue(), b.getBlue()));
}

// ------------------------------------------------------------------ text

namespace
{
struct TextKey
{
    yup::String s; const void* font; float height, spacing; int just;
    bool operator< (const TextKey& o) const
    {
        if (font != o.font) return font < o.font;
        if (height != o.height) return height < o.height;
        if (spacing != o.spacing) return spacing < o.spacing;
        if (just != o.just) return just < o.just;
        return s < o.s;
    }
};

void fillLayout (yup::StyledText& st, const yup::String& s, const yup::Font& f, float spacing, yup::Justification j)
{
    auto m = st.startUpdate();
    m.setWrap (yup::StyledText::noWrap);
    m.setMaxSize ({ -1.0f, 0.0f });
    m.setHorizontalAlign (yup::StyledText::left);
    m.setVerticalAlign (j.testFlags (yup::Justification::top) ? yup::StyledText::top
                        : j.testFlags (yup::Justification::bottom) ? yup::StyledText::bottom : yup::StyledText::middle);
    m.appendText (s, f, -1.0f, spacing * f.getHeight());
}

// Laying out text is the slow part of drawing it, and the panel prints the same words again
// and again: the laid out lines are kept (the panel has a few hundred of them). Not forever:
// a laid out line takes about 50 KB, and the display prints a new one for every registration,
// so with the tabs automated or browsed through presets the cache grew by megabytes a second
// until the DAW ran out of memory (2026-12-21). Past kMaxCachedLines (about 40 MB) it starts again empty;
// the panel's own few hundred lines are laid out again on the next frame.
constexpr size_t kMaxCachedLines = 800;   // the panel's own: about 350

const yup::StyledText& layout (const yup::String& s, const yup::Font& f, float spacing, yup::Justification j)
{
    static std::map<TextKey, std::unique_ptr<yup::StyledText>> cache;
    const auto& tf = typefaces();
    const void* id = &f; // the cache is keyed by typeface: compare with those we have
    if (f.getFamilyName() == tf.mono.getFamilyName()) id = &tf.mono;
    else if (f.getFamilyName() == tf.italic.getFamilyName()) id = &tf.italic;
    else if (f.getWeight() == tf.bold.getWeight()) id = &tf.bold;
    else id = &tf.regular;
    TextKey key { s, id, f.getHeight(), spacing, (int) j.getFlags() };
    if (const auto it = cache.find (key); it != cache.end()) return *it->second;
    // (a reference handed out earlier is never kept past the call that asked for it)
    if (cache.size() >= kMaxCachedLines) cache.clear();
    auto& entry = cache[key];
    entry = std::make_unique<yup::StyledText>();
    fillLayout (*entry, s, f, spacing, j);
    return *entry;
}
} // namespace

float textWidth (const yup::String& s, const yup::Font& f, float spacing)
{
    if (s.isEmpty()) return 0.0f;
    return layout (s, f, spacing, yup::Justification::centerLeft).getComputedTextBounds().getWidth();
}

float textWidthOnce (const yup::String& s, const yup::Font& f, float spacing)
{
    if (s.isEmpty()) return 0.0f;
    yup::StyledText st;
    fillLayout (st, s, f, spacing, yup::Justification::centerLeft);
    return st.getComputedTextBounds().getWidth();
}

yup::String fitText (const yup::String& s, const yup::Font& f, float width, float spacing)
{
    if (textWidthOnce (s, f, spacing) <= width) return s;
    // the longest start of s that fits with the ellipsis after it, found by halving (each try is
    // laid out once and thrown away: kept, every shorter start of every line filled the cache)
    const auto ellipsis = yup::String::fromUTF8 ("\xe2\x80\xa6");
    int lo = 0, hi = s.length();   // s.substring (0, lo) + ellipsis fits (or lo is 0); hi does not
    while (hi - lo > 1)
    {
        const int mid = (lo + hi) / 2;
        if (textWidthOnce (s.substring (0, mid) + ellipsis, f, spacing) <= width) lo = mid;
        else hi = mid;
    }
    return s.substring (0, lo) + ellipsis;
}

void text (yup::Graphics& g, const yup::String& s, const yup::Font& f, yup::Rectangle<float> r,
           yup::Justification j, float spacing, float minScale)
{
    if (s.isEmpty() || r.getWidth() <= 0.0f) return;
    // The lines are laid out without a width (YUP would bake the alignment into the glyphs
    // against that width), so the horizontal justification is applied here.
    const auto& st = layout (s, f, spacing, j);
    const float w = st.getComputedTextBounds().getWidth();
    // the letters end one spacing before w (the extra space after the last letter is empty):
    // centre and fit the letters themselves, not that trailing gap
    const float ink = yup::jmax (1.0f, w - spacing * f.getHeight());
    const bool left = j.testFlags (yup::Justification::left), right = j.testFlags (yup::Justification::right);
    auto place = [&] (yup::Rectangle<float> box)
    {
        // JUCE adds the extra spacing after the last letter too: a right-justified line ends that much short
        const float x = left ? box.getX() : right ? box.getRight() - w - spacing * f.getHeight() : box.getCenterX() - ink * 0.5f;
        g.fillFittedText (st, { x, box.getY(), w, box.getHeight() });
    };
    if (ink <= r.getWidth() + 0.01f)
    {
        place (r);
        return;
    }
    // too wide: squeeze it (as JUCE's drawFittedText does), anchored where it is justified
    const float sx = yup::jmax (minScale, r.getWidth() / ink);
    const float ax = left ? r.getX() : right ? r.getRight() : r.getCenterX();
    const float wide = r.getWidth() / sx;
    auto saved = g.saveState();
    transformInside (g, yup::AffineTransform::scaling (sx, 1.0f, ax, r.getCenterY()));
    const float x0 = left ? r.getX() : right ? r.getRight() - wide : r.getCenterX() - wide * 0.5f;
    place ({ x0, r.getY(), wide, r.getHeight() });
}

// ------------------------------------------------------------------ textures

Textures& Textures::get()
{
    static Textures t;
    return t;
}

Textures::~Textures()
{
    stop = true;
    if (worker.joinable()) worker.join();
}

yup::Rectangle<float> Textures::walnutPart (int i, float w, float h)
{
    constexpr float rail = 48.0f, side = 20.0f, foot = 20.0f;
    if (i == 0) return { 0.0f, 0.0f, w, rail };
    if (i == 3) return { 0.0f, h - foot, w, foot };
    return { i == 1 ? 0.0f : w - side, rail, side, h - rail };
}

void Textures::acquire (int w, int h)
{
    ++users;
    if (w == reqW && h == reqH && (isReady || worker.joinable())) return;
    stop = true;
    if (worker.joinable()) worker.join();
    stop = false;
    isReady = false;
    reqW = w; reqH = h;
    worker = std::thread ([this, w, h]
    {
        const int pw = yup::roundToInt ((float) w * kPxPerUnit), ph = yup::roundToInt ((float) h * kPxPerUnit);
        auto wood = makeWood ({ 0.0f, 0.0f, (float) w, (float) h }, (float) w, (float) h, kPxPerUnit, 11, false, stop);
        if (! wood.isValid() || stop) return;
        // in walnut only what shows around the panel: the rail, the sides, the foot
        yup::Image dark[4];
        for (int i = 0; i < 4; ++i)
        {
            dark[i] = makeWood (walnutPart (i, (float) w, (float) h), (float) w, (float) h, kPxPerUnit, 11, true, stop);
            if (! dark[i].isValid() || stop) return;
        }
        auto metal = makeMetal (pw, ph, kPxPerUnit, 5, stop);
        if (! metal.isValid() || stop) return;
        woodImage = std::move (wood);
        for (int i = 0; i < 4; ++i) walnutImage[i] = std::move (dark[i]);
        metalImage = std::move (metal);
        isReady = true;
    });
}

void Textures::release()
{
    if (users > 0 && --users > 0) return;
    stop = true;
    if (worker.joinable()) worker.join();
    stop = false;
    // an unfinished render is started again by the next window; finished images are kept
}

// ------------------------------------------------------------------ panel drawing

void softShadow (yup::Graphics& g, const yup::Path& shape, float dx, float dy, float feather, float alpha)
{
    auto saved = g.saveState();
    g.setFillColor (yup::Colors::black.withAlpha (alpha));
    g.setFeather (feather);
    g.fillPath (shape.transformed (yup::AffineTransform::translation (dx, dy)));
}

void drawWoodFallback (yup::Graphics& g, yup::Rectangle<float> r)
{
    g.setFillColorGradient (vgrad (yup::Color (0xffc58e55), r.getY(), yup::Color (0xffa06a38), r.getBottom()));
    g.fillRect (r);
}

void drawLacquer (yup::Graphics& g, yup::Rectangle<float> r)
{
    yup::ColorGradient sheen (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.10f), 0.0f, r.getY(), 0.0f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.0f), 0.0f, r.getY() + r.getHeight() * 0.35f, 0.35f),
        yup::ColorGradient::ColorStop (yup::Colors::black.withAlpha (0.0f), 0.0f, r.getY() + r.getHeight() * 0.75f, 0.75f),
        yup::ColorGradient::ColorStop (yup::Colors::black.withAlpha (0.16f), 0.0f, r.getBottom(), 1.0f) });
    g.setFillColorGradient (sheen);
    g.fillRect (r);
}

void drawScrew (yup::Graphics& g, yup::Point<float> c, float rad, float angle)
{
    g.setFillColor (yup::Colors::black.withAlpha (0.6f));
    g.fillEllipse ({ c.getX() - rad - 0.6f, c.getY() - rad + 0.4f, 2.0f * rad + 1.2f, 2.0f * rad + 1.2f });
    g.setFillColorGradient (yup::ColorGradient (yup::Color (0xff6d6a66), c.getX() - rad * 0.5f, c.getY() - rad * 0.6f,
                                                yup::Color (0xff1e1d1c), c.getX() + rad, c.getY() + rad, yup::ColorGradient::Radial));
    g.fillEllipse ({ c.getX() - rad, c.getY() - rad, 2.0f * rad, 2.0f * rad });
    g.setStrokeColor (yup::Color (0xff0d0c0b));
    g.setStrokeWidth (rad * 0.32f);
    for (int i = 0; i < 2; ++i)
    {
        const float a = angle + (float) i * yup::MathConstants<float>::halfPi;
        const float dx = std::cos (a) * rad * 0.62f, dy = std::sin (a) * rad * 0.62f;
        g.strokeLine (c.getX() - dx, c.getY() - dy, c.getX() + dx, c.getY() + dy);
    }
    g.setStrokeColor (yup::Colors::white.withAlpha (0.18f));
    g.setStrokeWidth (0.5f);
    g.strokeEllipse ({ c.getX() - rad + 0.5f, c.getY() - rad + 0.5f, 2.0f * rad - 1.0f, 2.0f * rad - 1.0f });
}

void drawPanel (yup::Graphics& g, yup::Rectangle<float> r, const yup::Image* metal, yup::Rectangle<float> console, bool ofWood)
{
    // the waxed wood around the opening: its rounded edge catches the light above
    {
        const auto lipTint = yup::Color (0xfffff0dc);
        yup::ColorGradient lip (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (lipTint.withAlpha (0.0f), r.getX(), 0.0f, 0.0f),
            yup::ColorGradient::ColorStop (lipTint.withAlpha (0.45f), r.getX() + r.getWidth() * 0.12f, 0.0f, 0.12f),
            yup::ColorGradient::ColorStop (lipTint.withAlpha (0.24f), r.getX() + r.getWidth() * 0.40f, 0.0f, 0.40f),
            yup::ColorGradient::ColorStop (lipTint.withAlpha (0.38f), r.getX() + r.getWidth() * 0.66f, 0.0f, 0.66f),
            yup::ColorGradient::ColorStop (lipTint.withAlpha (0.18f), r.getX() + r.getWidth() * 0.90f, 0.0f, 0.90f),
            yup::ColorGradient::ColorStop (lipTint.withAlpha (0.0f), r.getRight(), 0.0f, 1.0f) });
        g.setFillColorGradient (lip);
        g.fillRect ({ r.getX() + 3.0f, r.getY() - 3.4f, r.getWidth() - 6.0f, 1.3f });
    }

    // the plate sits in the wood: a real soft shadow around it
    if (! ofWood)
    {
        yup::Path p;
        p.addRoundedRectangle (r, 4.0f);
        softShadow (g, p, 0.0f, 3.0f, 9.0f, 0.55f);
    }
    if (! ofWood)
    {
        g.setFillColor (yup::Color (0xff050403));
        g.fillRoundedRect (r.enlarged (1.2f), 5.0f);
    }

    yup::Path plate;
    plate.addRoundedRectangle (r, 4.0f);
    {
        auto saved = g.saveState();
        g.setClipPath (plate);
        if (metal != nullptr && metal->isValid())
            g.drawImage (*metal, console);
        else
        {
            g.setFillColorGradient (ofWood ? vgrad (yup::Color (0xffb97f47), r.getY(), yup::Color (0xff96602f), r.getBottom()) : vgrad (colours::panelTop, r.getY(), colours::panelBottom, r.getBottom()));
            g.fillRect (r);
        }

        if (ofWood)
        {
            // walnut, a deeper stain than the cabinet's, so that the panel still stands apart from its frame
            g.setFillColor (yup::Color (0xff8a4413).withAlpha (0.20f));
            g.fillRect (r);

            // no plate and no screws: a field sunk in the same plank, as the H25R's music desk (owner, 2026-12-31).
            // Its cut edge throws a soft shadow from above and the left, and catches the light below and on the right.
            const auto dark = yup::Color (0xff1c0b02);
            const auto lit = yup::Color (0xffffdcae);
            g.setFillColorGradient (vgrad (dark.withAlpha (0.50f), r.getY(), dark.withAlpha (0.0f), r.getY() + 9.0f));
            g.fillRect (r.withHeight (9.0f));
            g.setFillColorGradient (yup::ColorGradient (dark.withAlpha (0.34f), r.getX(), 0.0f, dark.withAlpha (0.0f), r.getX() + 7.0f, 0.0f, yup::ColorGradient::Linear));
            g.fillRect (r.withWidth (7.0f));
            g.setFillColor (lit.withAlpha (0.30f));
            g.fillRect (edges (r.getX() + 3.0f, r.getBottom() - 1.4f, r.getRight() - 3.0f, r.getBottom()));
            g.setFillColor (lit.withAlpha (0.18f));
            g.fillRect (edges (r.getRight() - 1.4f, r.getY() + 3.0f, r.getRight(), r.getBottom() - 3.0f));
            return;
        }

        const float topH = r.getHeight() * 0.5f;
        g.setFillColorGradient (vgrad (yup::Colors::white.withAlpha (0.045f), r.getY(), yup::Colors::white.withAlpha (0.0f), r.getY() + topH));
        g.fillRect (r.withHeight (topH));

        g.setFillColorGradient (vgrad (yup::Color (0xffc58e55).withAlpha (0.20f), r.getY() + 1.0f, yup::Color (0xffc58e55).withAlpha (0.0f), r.getY() + 20.0f));
        g.fillRect (r.withHeight (20.0f));

        g.setFillColorGradient (vgrad (yup::Colors::black.withAlpha (0.0f), r.getBottom() - 16.0f, yup::Colors::black.withAlpha (0.35f), r.getBottom()));
        g.fillRect (edges (r.getX(), r.getBottom() - 16.0f, r.getRight(), r.getBottom()));
    }

    // rolled edge: bright along the top, faint on the left, dark on the right and below
    auto line = [&g] (yup::Color c, float w, float x0, float y0, float x1, float y1)
    {
        g.setStrokeColor (c);
        g.setStrokeWidth (w);
        g.strokeLine (x0, y0, x1, y1);
    };
    line (yup::Colors::white.withAlpha (0.24f), 0.9f, r.getX() + 4.0f, r.getY() + 0.8f, r.getRight() - 4.0f, r.getY() + 0.8f);
    line (yup::Colors::white.withAlpha (0.07f), 0.8f, r.getX() + 0.8f, r.getY() + 4.0f, r.getX() + 0.8f, r.getBottom() - 4.0f);
    line (yup::Colors::black.withAlpha (0.6f), 0.8f, r.getRight() - 0.8f, r.getY() + 4.0f, r.getRight() - 0.8f, r.getBottom() - 4.0f);
    line (yup::Colors::black.withAlpha (0.6f), 0.9f, r.getX() + 4.0f, r.getBottom() - 0.8f, r.getRight() - 4.0f, r.getBottom() - 0.8f);

    const float in = 7.0f;
    drawScrew (g, { r.getX() + in, r.getY() + in }, 2.6f, 0.4f);
    drawScrew (g, { r.getRight() - in, r.getY() + in }, 2.6f, 1.1f);
    drawScrew (g, { r.getX() + in, r.getBottom() - in }, 2.6f, 0.9f);
    drawScrew (g, { r.getRight() - in, r.getBottom() - in }, 2.6f, 0.2f);
}

// The MX-1's console (owner's photos, 2027-01-02): a gloss black face for the stop tabs, and bands of brushed aluminium, here under the
// rockers and the faders, each with a fine bright edge.
yup::Image makeBrushed (int w, int h, yup::uint32 seed)
{
    yup::Image img (w, h, yup::PixelFormat::RGBA);
    auto* raw = rawPixels (img);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            // long strokes one pixel high, over a slow change of the light along the sheet
            const float fine = hash2 (0, y, seed), stroke = fbm ((float) x / 160.0f, (float) y * 0.9f, seed + 1, 3);
            const float sheen = fbm ((float) x / 700.0f, 0.5f, seed + 2, 2);
            const float v = 176.0f + 14.0f * (fine - 0.5f) + 34.0f * (stroke - 0.5f) + 26.0f * (sheen - 0.5f);
            putPixel (img, raw, x, y, v, v + 0.5f, v + 2.0f);
        }
    return img;
}

void drawPanelMX1 (yup::Graphics& g, yup::Rectangle<float> r, const yup::Image& brushed, const std::vector<yup::Rectangle<float>>& bands)
{
    yup::Path plate;
    plate.addRoundedRectangle (r, 4.0f);
    softShadow (g, plate, 0.0f, 3.0f, 9.0f, 0.55f);
    g.setFillColor (yup::Color (0xff050403));
    g.fillRoundedRect (r.enlarged (1.2f), 5.0f);
    auto saved = g.saveState();
    g.setClipPath (plate);
    g.setFillColorGradient (vgrad (yup::Color (0xff1b1b1d), r.getY(), yup::Color (0xff08080a), r.getBottom()));
    g.fillRect (r);
    // gloss: the room in the black lacquer, soft, falling from the upper left
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.10f), r.getX(), r.getY(), 0.0f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.015f), r.getX() + r.getWidth() * 0.35f, r.getY() + r.getHeight() * 0.35f, 0.5f),
        yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.05f), r.getRight(), r.getBottom(), 1.0f) }));
    g.fillRect (r);
    for (const auto& b : bands)
    {
        {
            auto st = g.saveState();
            g.setClipPath (b);
            if (brushed.isValid()) g.drawImage (brushed, { r.getX(), b.getY(), r.getWidth(), yup::jmax (b.getHeight(), r.getWidth() * (float) brushed.getHeight() / (float) brushed.getWidth()) });
            else { g.setFillColor (yup::Color (0xffb0b1b3)); g.fillRect (b); }
        }
        g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.20f), 0.0f, b.getY(), 0.0f),
            yup::ColorGradient::ColorStop (yup::Colors::white.withAlpha (0.0f), 0.0f, b.getY() + b.getHeight() * 0.4f, 0.4f),
            yup::ColorGradient::ColorStop (yup::Colors::black.withAlpha (0.16f), 0.0f, b.getBottom(), 1.0f) }));
        g.fillRect (b);
        g.setFillColor (yup::Colors::white.withAlpha (0.75f));
        g.fillRect (b.withHeight (1.0f));
        g.setFillColor (yup::Colors::black.withAlpha (0.55f));
        g.fillRect (b.withY (b.getBottom() - 1.0f).withHeight (1.0f));
        g.fillRect (b.withY (b.getY() - 1.2f).withHeight (1.2f));
    }
    g.setFillColor (yup::Colors::white.withAlpha (0.22f));
    g.fillRect (r.withHeight (0.9f));
}

void drawSlot (yup::Graphics& g, yup::Rectangle<float> r)
{
    g.setFillColor (colours::slot);
    g.fillRoundedRect (r, 2.5f);
    g.setFillColorGradient (vgrad (yup::Colors::black, r.getY(), yup::Colors::black.withAlpha (0.0f), r.getY() + 6.0f));
    g.fillRoundedRect (r, 2.5f);
    g.setStrokeColor (yup::Colors::white.withAlpha (0.07f));
    g.setStrokeWidth (1.0f);
    g.strokeLine (r.getX() + 3.0f, r.getBottom() + 0.5f, r.getRight() - 3.0f, r.getBottom() + 0.5f);
}

// The maker's name between the manuals, printed in gold leaf straight on the black metal (owner,
// 2026-12-17: no rail laid on top), wide-spaced serif capitals, and an emblem of our own (owner, 2026-12-17: the name is derickgtwk,
// and the emblem is not the organ maker's crest): three organ pipes standing in a ring, with a
// small diamond above.
// (On the H25R's wood it is a small ivory plate with dark lettering, as the names of the manuals: owner, 2026-12-31.)
static void ivoryPlate (yup::Graphics& g, yup::Rectangle<float> plate)
{
    yup::Path p;
    p.addRoundedRectangle (plate, 1.5f);
    softShadow (g, p, 0.0f, 1.0f, 1.5f, 0.6f);
    g.setFillColorGradient (vgrad (yup::Color (0xfffbf7ec), plate.getY(), yup::Color (0xffe2d9c4), plate.getBottom()));
    g.fillPath (p);
}

float keySlipWidth (float h, const yup::String& name)
{
    const auto font = serif (h * 0.64f);
    const float spacing = 0.30f;
    return h * 0.92f + h * 0.50f + textWidth (name.toUpperCase(), font, spacing) - spacing * font.getHeight();
}

void drawKeySlip (yup::Graphics& g, yup::Rectangle<float> r, const yup::String& name, On where)
{
    const bool onWood = where == On::Wood, dark = where != On::Metal;
    if (onWood) ivoryPlate (g, r.enlarged (7.0f, 0.5f));
    // gold leaf: warm, printed flat in one crisp layer (owner: it looked blurrier than the tabs)
    const auto gold = dark ? colours::inkWood : yup::Color (0xffdcb468), goldLight = dark ? colours::inkWood : yup::Color (0xfff0d48c);
    const float h = r.getHeight();
    const auto font = serif (h * 0.64f);
    const float spacing = 0.30f;
    const yup::String word = name.toUpperCase();
    const float tw = textWidth (word, font, spacing) - spacing * font.getHeight();
    const float em = h * 0.92f;                       // the emblem fits between the preset box and the tabs below
    const float gap = h * 0.50f;
    const float total = em + gap + tw;
    const float x0 = r.getCenterX() - total * 0.5f;
    const float cy = r.getCenterY();

    // emblem (owner's reference, 2026-12-17): a gold ring open at the bottom, a stacked geometric
    // mark like a pagoda (two bars across, a wing shape tapering down) and a stem that runs out
    // through the ring's gap. Drawn as bevelled gold bars, printed on the metal like the name.
    {
        const float cx = x0 + em * 0.5f, rad = em * 0.48f;
        const float sw = yup::jmax (0.5f, rad * 0.075f);
        auto P = [cx, cy, rad] (float x, float y) { return yup::Point<float> (cx + x * rad, cy + y * rad); };
        yup::Path mark;
        auto line = [&mark, &P] (std::initializer_list<std::pair<float, float>> pts)
        {
            bool first = true;
            for (auto& q : pts)
            {
                if (first) mark.moveTo (P (q.first, q.second)); else mark.lineTo (P (q.first, q.second));
                first = false;
            }
        };
        line ({ { -0.62f, -0.52f }, { 0.62f, -0.52f } });                              // top bar
        line ({ { -0.97f, -0.34f }, { 0.97f, -0.34f } });                              // long bar, out to the ring
        line ({ { -0.22f, -0.52f }, { -0.70f, -0.02f }, { -0.40f, 0.20f }, { 0.0f, 0.52f },
                { 0.40f, 0.20f }, { 0.70f, -0.02f }, { 0.22f, -0.52f } });             // the wing outline
        line ({ { -0.70f, -0.02f }, { 0.70f, -0.02f } });
        line ({ { -0.40f, 0.20f }, { 0.40f, 0.20f } });
        line ({ { 0.0f, -0.52f }, { 0.0f, 1.04f } });                                  // the stem

        yup::Path ring;   // open at the bottom where the stem leaves (angles from 3 o'clock, clockwise)
        const float halfGap = 0.16f;
        ring.addCenteredArc ({ cx, cy }, rad, rad, 0.0f, yup::MathConstants<float>::halfPi + halfGap,
                             yup::MathConstants<float>::halfPi + yup::MathConstants<float>::twoPi - halfGap, true);

        auto drawGold = [&g, gold, goldLight, cy, rad] (const yup::Path& path, float w)
        {
            g.setStrokeWidth (w);
            g.setStrokeColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
                yup::ColorGradient::ColorStop (goldLight, 0.0f, cy - rad, 0.0f),
                yup::ColorGradient::ColorStop (gold, 0.0f, cy + rad * 0.2f, 0.6f),
                yup::ColorGradient::ColorStop (darker (gold, 0.35f), 0.0f, cy + rad, 1.0f) }));
            g.strokePath (path);   // one crisp layer, printed flat like the panel's lettering
        };
        drawGold (ring, sw * 0.75f);
        drawGold (mark, sw);
    }

    // the name
    const yup::Rectangle<float> tr (x0 + em + gap, cy - h * 0.40f, tw + spacing * font.getHeight() + 2.0f, h * 0.80f);
    // a touch heavier (drawn twice, a hair apart) so the thin serif stays crisp on the grain
    g.setFillColor (gold);
    text (g, word, font, tr, yup::Justification::centerLeft, spacing, 1.0f);
    text (g, word, font, moved (tr, 0.35f, 0.0f), yup::Justification::centerLeft, spacing, 1.0f);
}

void drawBeigeBezel (yup::Graphics& g, yup::Rectangle<float> outer, yup::Rectangle<float> screen, float radius)
{
    // moulded beige plastic, lit from above, with the screen sunk in it
    g.setFillColor (yup::Colors::black.withAlpha (0.6f));
    g.fillRoundedRect (outer.enlarged (1.0f), radius + 1.0f);
    g.setFillColorGradient (yup::ColorGradient (yup::ColorGradient::Linear, {
        yup::ColorGradient::ColorStop (yup::Color (0xffe3dccd), 0.0f, outer.getY(), 0.0f),
        yup::ColorGradient::ColorStop (yup::Color (0xffcfc7b6), 0.0f, outer.getCenterY(), 0.5f),
        yup::ColorGradient::ColorStop (yup::Color (0xffb3aa98), 0.0f, outer.getBottom(), 1.0f) }));
    g.fillRoundedRect (outer, radius);
    g.setStrokeColor (yup::Colors::white.withAlpha (0.5f));
    g.setStrokeWidth (0.8f);
    g.strokeLine (outer.getX() + radius, outer.getY() + 0.6f, outer.getRight() - radius, outer.getY() + 0.6f);
    // the recess: dark on top and left (in shadow), a light lip below
    g.setFillColor (yup::Color (0xff6f6758));
    g.fillRoundedRect (screen.enlarged (1.6f), 3.5f);
    g.setStrokeColor (yup::Colors::white.withAlpha (0.45f));
    g.setStrokeWidth (0.8f);
    g.strokeLine (screen.getX() + 2.0f, screen.getBottom() + 2.0f, screen.getRight() - 2.0f, screen.getBottom() + 2.0f);
}

void drawEngraved (yup::Graphics& g, const yup::String& s, yup::Rectangle<float> r, const yup::Font& f, yup::Justification j, float spacing, bool silver)
{
    if (silver)   // on the dark walnut: metal letters let into it
    {
        g.setFillColor (yup::Colors::black.withAlpha (0.65f));
        text (g, s, f, moved (r, 0.0f, 1.0f), j, spacing, 1.0f);
        g.setFillColor (yup::Color (0xffd3d4d6));
        text (g, s, f, r, j, spacing, 1.0f);
        return;
    }
    g.setFillColor (yup::Colors::white.withAlpha (0.28f));
    text (g, s, f, moved (r, 0.0f, 0.9f), j, spacing, 1.0f);
    g.setFillColor (colours::engrave.withAlpha (0.92f));
    text (g, s, f, r, j, spacing, 1.0f);
}

void drawSilk (yup::Graphics& g, const yup::String& s, yup::Rectangle<float> r, yup::Rectangle<float> gapInLine, On where)
{
    const bool onWood = where == On::Wood, dark = onWood || where == On::Alloy;
    const auto f = sans (9.0f, where == On::Alloy || where == On::Gloss);
    const float tw = textWidth (s, f, 0.45f) + 4.0f;
    const float cx = r.getCenterX(), lineY = std::floor (r.getCenterY()) + 0.5f;
    // the rule either side of the name, broken where something else is printed on it
    // (on the wood a groove cut in it: its upper side in shadow, its lower one in the light)
    auto stroke = [&g, onWood, where] (float x0, float y, float x1)
    {
        g.setStrokeWidth (1.0f);
        g.setStrokeColor (onWood ? colours::inkWood.withAlpha (0.42f) : where == On::Alloy ? yup::Color (0xff1a1a1c) : where == On::Gloss ? yup::Color (0xffb9babc) : colours::silkLine);
        g.strokeLine (x0, y, x1, y);
        if (! onWood) return;
        g.setStrokeColor (yup::Color (0xffffdcae).withAlpha (0.34f));
        g.strokeLine (x0, y + 1.0f, x1, y + 1.0f);
    };
    auto rule = [&stroke, lineY, gapInLine] (float x0, float x1)
    {
        if (! gapInLine.isEmpty() && gapInLine.getRight() > x0 && gapInLine.getX() < x1)
        {
            if (gapInLine.getX() - 8.0f > x0) stroke (x0, lineY, gapInLine.getX() - 8.0f);
            if (gapInLine.getRight() + 8.0f < x1) stroke (gapInLine.getRight() + 8.0f, lineY, x1);
        }
        else stroke (x0, lineY, x1);
    };
    rule (r.getX(), cx - tw * 0.5f - 8.0f);
    rule (cx + tw * 0.5f + 8.0f, r.getRight());
    if (onWood && s.isNotEmpty())
    {
        // the H25R's names stand on small ivory plates fixed to the wood (owner's photo, 2026-12-31)
        const yup::Rectangle<float> plate (cx - tw * 0.5f - 7.0f, r.getCenterY() - 6.0f, tw + 14.0f, 12.0f);
        ivoryPlate (g, plate);
    }
    g.setFillColor (onWood ? colours::inkWood : dark ? yup::Color (0xff101012) : where == On::Gloss ? yup::Color (0xffdcdddf) : colours::silk);
    text (g, s, f, r, yup::Justification::center, 0.45f, 1.0f);
    text (g, s, f, moved (r, 0.3f, 0.0f), yup::Justification::center, 0.45f, 1.0f);   // a touch heavier, crisper on the grain
}
} // namespace skin
