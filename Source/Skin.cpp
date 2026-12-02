#include "Skin.h"
#include "BinaryData.h"
#include <cmath>

namespace skin
{
namespace
{
struct Typefaces
{
    juce::Typeface::Ptr bold    = juce::Typeface::createSystemTypefaceFor (BinaryData::LiberationSansBold_ttf, (size_t) BinaryData::LiberationSansBold_ttfSize);
    juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (BinaryData::LiberationSansRegular_ttf, (size_t) BinaryData::LiberationSansRegular_ttfSize);
    juce::Typeface::Ptr mono    = juce::Typeface::createSystemTypefaceFor (BinaryData::LiberationMonoRegular_ttf, (size_t) BinaryData::LiberationMonoRegular_ttfSize);
};

// ------------------------------------------------------------------ value noise for the wood
inline float hash2 (int x, int y, juce::uint32 seed) noexcept
{
    juce::uint32 h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

inline float vnoise (float x, float y, juce::uint32 seed) noexcept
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

inline float fbm (float x, float y, juce::uint32 seed, int octaves) noexcept
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i)
    {
        sum += amp * vnoise (x, y, seed + (juce::uint32) i * 101u);
        norm += amp;
        x *= 2.03f; y *= 2.03f; amp *= 0.5f;
    }
    return sum / norm;
}

inline float smooth (float a, float b, float x) noexcept
{
    x = juce::jlimit (0.0f, 1.0f, (x - a) / (b - a));
    return x * x * (3.0f - 2.0f * x);
}
} // namespace

juce::Font sans (float height, bool bold)
{
    juce::SharedResourcePointer<Typefaces> tf;
    return juce::Font (juce::FontOptions (bold ? tf->bold : tf->regular).withHeight (height));
}

juce::Font mono (float height)
{
    juce::SharedResourcePointer<Typefaces> tf;
    return juce::Font (juce::FontOptions (tf->mono).withHeight (height));
}

// ------------------------------------------------------------------ wood
// Straight-grained teak veneer like the cabinet in the photos: growth lines run along x and
// wander slowly, with fine fibres, open pores and broad colour drift, under a coat of wax.
juce::Image makeWood (int w, int h, float k, juce::uint32 seed, const std::function<bool()>& shouldStop)
{
    juce::Image img (juce::Image::RGB, w, h, false, juce::SoftwareImageType());
    juce::Image::BitmapData px (img, juce::Image::BitmapData::writeOnly);
    const float light[3] = { 203.0f, 148.0f, 90.0f }, mid[3] = { 174.0f, 115.0f, 62.0f }, dark[3] = { 120.0f, 72.0f, 34.0f };
    const float W = (float) w / k, H = (float) h / k; // console size in editor units
    auto sq = [] (float v) { return v * v; };

    for (int y = 0; y < h; ++y)
    {
        if (shouldStop && shouldStop()) return {};
        const float Y = (float) y / k;
        for (int x = 0; x < w; ++x)
        {
            const float X = (float) x / k;
            const float warp  = fbm (X * 0.0022f, Y * 0.012f, seed, 3) * 4.0f;
            const float g     = Y * 0.15f + warp + vnoise (X * 0.01f, Y * 0.06f, seed + 7) * 0.5f;
            const float r     = g - std::floor (g);
            const float late  = smooth (0.62f, 0.90f, r) * (1.0f - smooth (0.93f, 1.0f, r));
            const float fibre = vnoise (X * 0.04f, Y * 1.1f, seed + 13);
            const float fine  = vnoise (X * 0.15f, Y * 2.6f, seed + 17);
            const float broad = fbm (X * 0.006f, Y * 0.012f, seed + 29, 2);
            float t = 0.32f + 0.34f * late + 0.18f * (fibre - 0.5f) + 0.12f * (fine - 0.5f) + 0.45f * (broad - 0.5f);
            t = juce::jlimit (0.0f, 1.0f, t);

            float c[3];
            for (int i = 0; i < 3; ++i)
                c[i] = t < 0.5f ? light[i] + (mid[i] - light[i]) * (t * 2.0f) : mid[i] + (dark[i] - mid[i]) * (t * 2.0f - 1.0f);
            const bool pore = fine > 0.86f && fibre > 0.5f;
            if (pore)
                for (auto& v : c) v *= 0.86f; // open pores

            // Wax: the polished wood mirrors the room. The light above and two windows show as
            // soft reflections along the top rail, fainter ones run down the sides and along the
            // bottom; the buffed wax breaks them up a little along the grain, and the pores stay matt.
            float spec = 0.0f;
            {
                const float xs = X + 0.35f * Y;                                     // the panes lean a little
                auto pane = [xs] (float a, float b)
                {
                    const float m = 0.5f * (a + b);
                    const float bar = smooth (1.5f, 5.0f, std::abs (xs - m));       // the window's middle bar
                    return smooth (a, a + 26.0f, xs) * (1.0f - smooth (b - 26.0f, b, xs)) * (0.35f + 0.65f * bar);
                };
                const float windows = pane (W * 0.07f, W * 0.30f) + 0.8f * pane (W * 0.55f, W * 0.74f);
                const float rail = std::exp (-sq ((Y - 17.0f) / 9.0f));             // the top rail of the cabinet
                const float ceiling = 0.16f * std::exp (-sq ((Y - 12.0f) / 16.0f)); // the light above, along the whole rail
                const float sides = 0.28f * (std::exp (-sq ((X - 6.0f) / 5.0f)) + std::exp (-sq ((X - (W - 6.0f)) / 5.0f)))
                                          * (0.4f + 0.6f * smooth (H, 0.0f, Y));
                const float bottom = 0.22f * std::exp (-sq ((Y - (H - 5.0f)) / 4.0f));
                spec = (0.58f * windows + ceiling) * rail + sides + bottom;
                spec *= 0.82f + 0.36f * (fibre - 0.5f) + 0.20f * (fine - 0.5f);
                if (pore) spec *= 0.25f;
                spec = juce::jlimit (0.0f, 0.8f, spec);
            }
            const float waxTint[3] = { 255.0f, 242.0f, 222.0f };
            for (int i = 0; i < 3; ++i)
                c[i] = c[i] + (waxTint[i] - c[i]) * spec;

            auto* p = px.getPixelPointer (x, y);
            // RGB images are stored as PixelRGB, in the platform's byte order
            reinterpret_cast<juce::PixelRGB*> (p)->setARGB (255, (juce::uint8) juce::jlimit (0.0f, 255.0f, c[0]),
                                                           (juce::uint8) juce::jlimit (0.0f, 255.0f, c[1]),
                                                           (juce::uint8) juce::jlimit (0.0f, 255.0f, c[2]));
        }
    }
    return img;
}

juce::Image makeMetal (int w, int h, float k, juce::uint32 seed, const std::function<bool()>& shouldStop)
{
    juce::Image img (juce::Image::RGB, w, h, false, juce::SoftwareImageType());
    juce::Image::BitmapData px (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
    {
        if (shouldStop && shouldStop()) return {};
        const float Y = (float) y / k;
        for (int x = 0; x < w; ++x)
        {
            const float X = (float) x / k;
            const float streak = vnoise (X * 0.012f, Y * 2.4f, seed);           // faint streaks from the spray coat
            const float fine   = vnoise (X * 0.08f, Y * 5.0f, seed + 3);
            const float broad  = fbm (X * 0.008f, Y * 0.02f, seed + 9, 2);      // slightly uneven coat
            const float grain  = hash2 (x, y, seed + 21);
            const float fleck  = grain > 0.996f ? 5.0f : 0.0f;                   // the odd bright speck in the satin coat
            const float v = 20.0f + 1.8f * (streak - 0.5f) + 0.8f * (fine - 0.5f) + 4.0f * (broad - 0.5f) + 2.6f * (grain - 0.5f) + fleck;
            auto* p = reinterpret_cast<juce::PixelRGB*> (px.getPixelPointer (x, y));
            p->setARGB (255, (juce::uint8) juce::jlimit (0.0f, 255.0f, v + 1.0f), (juce::uint8) juce::jlimit (0.0f, 255.0f, v),
                        (juce::uint8) juce::jlimit (0.0f, 255.0f, v - 1.0f));
        }
    }
    return img;
}

juce::Image WoodCache::get (int w, int h)
{
    if (ready.isValid() && readyW == w && readyH == h) return ready;
    if (! isThreadRunning() && (reqW != w || reqH != h))
    {
        reqW = w; reqH = h;
        startThread (juce::Thread::Priority::low);
    }
    return {};
}

void WoodCache::generateNow (int w, int h)
{
    stopThread (4000);
    reqW = w; reqH = h;
    ready = makeWood (juce::roundToInt ((float) w * kPxPerUnit), juce::roundToInt ((float) h * kPxPerUnit), kPxPerUnit, 11u, {});
    readyMetal = makeMetal (juce::roundToInt ((float) w * kPxPerUnit), juce::roundToInt ((float) h * kPxPerUnit), kPxPerUnit, 5u, {});
    readyW = w; readyH = h;
}

void WoodCache::run()
{
    const int w = juce::roundToInt ((float) reqW * kPxPerUnit), h = juce::roundToInt ((float) reqH * kPxPerUnit);
    auto stop = [this] { return threadShouldExit(); };
    auto img = makeWood (w, h, kPxPerUnit, 11u, stop);
    if (threadShouldExit() || ! img.isValid()) return;
    auto metal = makeMetal (w, h, kPxPerUnit, 5u, stop);
    if (threadShouldExit() || ! metal.isValid()) return;
    { const juce::ScopedLock sl (lock); pending = img; pendingMetal = metal; }
    triggerAsyncUpdate();
}

void WoodCache::handleAsyncUpdate()
{
    {
        const juce::ScopedLock sl (lock);
        if (! pending.isValid()) return;
        ready = pending; pending = {};
        readyMetal = pendingMetal; pendingMetal = {};
    }
    readyW = reqW; readyH = reqH;
    sendChangeMessage();
}

void drawWoodFallback (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc58e55), 0, r.getY(), juce::Colour (0xffa06a38), 0, r.getBottom(), false));
    g.fillRect (r);
}

// a clear lacquer: soft light from above, a little darker at the bottom edge
void drawLacquer (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.10f), 0, r.getY(), juce::Colours::black.withAlpha (0.16f), 0, r.getBottom(), false);
    sheen.addColour (0.35, juce::Colours::transparentWhite);
    sheen.addColour (0.75, juce::Colours::transparentBlack);
    g.setGradientFill (sheen);
    g.fillRect (r);
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, float rad, float angle)
{
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillEllipse (c.x - rad - 0.6f, c.y - rad + 0.4f, 2.0f * rad + 1.2f, 2.0f * rad + 1.2f);
    juce::ColourGradient head (juce::Colour (0xff6d6a66), c.x - rad * 0.5f, c.y - rad * 0.6f, juce::Colour (0xff1e1d1c), c.x + rad, c.y + rad, true);
    g.setGradientFill (head);
    g.fillEllipse (c.x - rad, c.y - rad, 2.0f * rad, 2.0f * rad);
    // Phillips cross
    g.setColour (juce::Colour (0xff0d0c0b));
    for (int i = 0; i < 2; ++i)
    {
        const float a = angle + (float) i * juce::MathConstants<float>::halfPi;
        const float dx = std::cos (a) * rad * 0.62f, dy = std::sin (a) * rad * 0.62f;
        g.drawLine (c.x - dx, c.y - dy, c.x + dx, c.y + dy, rad * 0.32f);
    }
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawEllipse (c.x - rad + 0.5f, c.y - rad + 0.5f, 2.0f * rad - 1.0f, 2.0f * rad - 1.0f, 0.5f);
}

// A fascia of black painted metal let into the wood: a dark seam and a shadow on the wood,
// smooth paint, soft light from above, a warm reflection of the cabinet along
// the top, a broad diagonal reflection of the room, a rolled top edge and screws.
void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, bool withScrews, const juce::Image& metal, juce::Rectangle<float> console)
{
    // the waxed wood around the opening: its rounded edge catches the light above
    {
        juce::ColourGradient lip (juce::Colour (0x00fff0dc), r.getX(), 0, juce::Colour (0x00fff0dc), r.getRight(), 0, false);
        lip.addColour (0.12, juce::Colour (0xfffff0dc).withAlpha (0.45f));
        lip.addColour (0.40, juce::Colour (0xfffff0dc).withAlpha (0.24f));
        lip.addColour (0.66, juce::Colour (0xfffff0dc).withAlpha (0.38f));
        lip.addColour (0.90, juce::Colour (0xfffff0dc).withAlpha (0.18f));
        g.setGradientFill (lip);
        g.fillRect (r.getX() + 3.0f, r.getY() - 3.4f, r.getWidth() - 6.0f, 1.3f);
    }
    juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 9, { 0, 3 }).drawForRectangle (g, r.toNearestInt());
    g.setColour (juce::Colour (0xff050403));
    g.fillRoundedRectangle (r.expanded (1.2f), 5.0f);

    juce::Path plate;
    plate.addRoundedRectangle (r, 4.0f);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plate);
        if (metal.isValid())
        {
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            g.drawImage (metal, console, juce::RectanglePlacement::stretchToFit);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (colours::panelTop, 0, r.getY(), colours::panelBottom, 0, r.getBottom(), false));
            g.fillRect (r);
        }

        // Satin black: the paint spreads the light above into a broad, soft sheen, brightest a
        // little left of the middle and towards the top, and fading to near black at the ends.
        {
            juce::Graphics::ScopedSaveState sheenState (g);
            const juce::Point<float> c (r.getX() + r.getWidth() * 0.40f, r.getY() + r.getHeight() * 0.30f);
            const float rad = r.getHeight() * 0.95f;
            g.addTransform (juce::AffineTransform::scale (juce::jmax (1.0f, r.getWidth() * 0.55f / rad), 1.0f, c.x, c.y));
            const juce::Colour day (0xffdfe8f2); // daylight from the window, a little cool
            juce::ColourGradient sheen (day.withAlpha (0.26f), c.x, c.y, day.withAlpha (0.0f), c.x + rad, c.y, true);
            sheen.addColour (0.35, day.withAlpha (0.15f));
            sheen.addColour (0.70, day.withAlpha (0.045f));
            g.setGradientFill (sheen);
            g.fillRect (juce::Rectangle<float> (c.x - rad, c.y - rad, 2.0f * rad, 2.0f * rad));
        }

        // the light above falls off down the plate
        const float topH = r.getHeight() * 0.5f;
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), 0, r.getY(),
                                                 juce::Colours::transparentWhite, 0, r.getY() + topH, false));
        g.fillRect (r.withHeight (topH));

        // the wood above reflected in the paint along the top edge
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc58e55).withAlpha (0.20f), 0, r.getY() + 1.0f,
                                                 juce::Colour (0xffc58e55).withAlpha (0.0f), 0, r.getY() + 20.0f, false));
        g.fillRect (r.withHeight (20.0f));

        // a window seen in the paint: two soft, leaning panes
        for (int i = 0; i < 2; ++i)
        {
            const float px = r.getX() + r.getWidth() * (i == 0 ? 0.16f : 0.64f), pw = r.getWidth() * (i == 0 ? 0.16f : 0.11f);
            juce::Path pane;
            pane.addQuadrilateral (px, r.getY(), px + pw, r.getY(), px + pw + r.getHeight() * 0.25f, r.getBottom(), px + r.getHeight() * 0.25f, r.getBottom());
            juce::ColourGradient fade (juce::Colour (0xffdfe8f2).withAlpha (i == 0 ? 0.07f : 0.05f), 0, r.getY(), juce::Colour (0x00dfe8f2), 0, r.getBottom(), false);
            g.setGradientFill (fade);
            g.fillPath (pane);
        }

        // lower edge in shadow
        g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, 0, r.getBottom() - 16.0f,
                                                 juce::Colours::black.withAlpha (0.35f), 0, r.getBottom(), false));
        g.fillRect (r.withTop (r.getBottom() - 16.0f));
    }

    // rolled edge: a bright line along the top, a faint one on the left, dark on the right and below
    g.setColour (juce::Colours::white.withAlpha (0.24f));
    g.drawLine (r.getX() + 4.0f, r.getY() + 0.8f, r.getRight() - 4.0f, r.getY() + 0.8f, 0.9f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawLine (r.getX() + 0.8f, r.getY() + 4.0f, r.getX() + 0.8f, r.getBottom() - 4.0f, 0.8f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawLine (r.getRight() - 0.8f, r.getY() + 4.0f, r.getRight() - 0.8f, r.getBottom() - 4.0f, 0.8f);
    g.drawLine (r.getX() + 4.0f, r.getBottom() - 0.8f, r.getRight() - 4.0f, r.getBottom() - 0.8f, 0.9f);

    if (withScrews)
    {
        const float in = 7.0f;
        drawScrew (g, { r.getX() + in, r.getY() + in }, 2.6f, 0.4f);
        drawScrew (g, { r.getRight() - in, r.getY() + in }, 2.6f, 1.1f);
        drawScrew (g, { r.getX() + in, r.getBottom() - in }, 2.6f, 0.9f);
        drawScrew (g, { r.getRight() - in, r.getBottom() - in }, 2.6f, 0.2f);
    }
}

// the recessed slot the tabs stand in
void drawSlot (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (colours::slot);
    g.fillRoundedRectangle (r, 2.5f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black, 0, r.getY(), juce::Colours::transparentBlack, 0, r.getY() + 6.0f, false));
    g.fillRoundedRectangle (r, 2.5f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine ((int) r.getBottom(), r.getX() + 3.0f, r.getRight() - 3.0f);
}

// lettering cut into the wood: dark ink with a light lower edge
void drawEngraved (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, const juce::Font& f, juce::Justification j)
{
    g.setFont (f);
    g.setColour (juce::Colours::white.withAlpha (0.28f));
    g.drawText (text, r.translated (0.0f, 0.9f), j, false);
    g.setColour (colours::engrave.withAlpha (0.92f));
    g.drawText (text, r, j, false);
}

void drawSilk (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, float lineY, bool withLines)
{
    const auto f = sans (9.0f, false).withExtraKerningFactor (0.45f);
    g.setFont (f);
    if (withLines)
    {
        const float tw = juce::GlyphArrangement::getStringWidth (f, text) + 4.0f;
        const float cx = r.getCentreX();
        g.setColour (colours::silkLine);
        g.drawHorizontalLine ((int) lineY, r.getX(), cx - tw * 0.5f - 8.0f);
        g.drawHorizontalLine ((int) lineY, cx + tw * 0.5f + 8.0f, r.getRight());
    }
    g.setColour (colours::silk);
    g.drawText (text, r, juce::Justification::centred, false);
}

// ------------------------------------------------------------------ LookAndFeel
LookAndFeel::LookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1a1816));
    setColour (juce::PopupMenu::textColourId, colours::inkLight);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff5a3a18));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xfff1ebdc));
    setColour (juce::TooltipWindow::textColourId, colours::inkGreat);
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
    {
        juce::SharedResourcePointer<Typefaces> tf;
        return f.isBold() ? tf->bold : tf->regular;
    }
    return LookAndFeel_V4::getTypefaceForFont (f);
}

// a fader cut into the wood: dark groove, brass fill, ivory cap
void LookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style != juce::Slider::LinearHorizontal)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s);
        return;
    }
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float cy = b.getCentreY();
    auto groove = juce::Rectangle<float> (b.getX(), cy - 3.0f, b.getWidth(), 6.0f);

    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.fillRoundedRectangle (groove.translated (0.0f, 1.0f), 3.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1a0f06), 0, groove.getY(), juce::Colour (0xff3a2412), 0, groove.getBottom(), false));
    g.fillRoundedRectangle (groove, 3.0f);

    auto fill = groove.reduced (1.0f).withRight (pos);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8a24a), 0, fill.getY(), juce::Colour (0xff8a5a1c), 0, fill.getBottom(), false));
    g.fillRoundedRectangle (fill, 2.0f);

    // ticks
    g.setColour (colours::engrave.withAlpha (0.55f));
    for (int i = 0; i <= 10; ++i)
    {
        const float tx = b.getX() + b.getWidth() * (float) i / 10.0f;
        g.drawVerticalLine ((int) tx, cy + 5.0f, cy + (i % 5 == 0 ? 9.0f : 7.0f));
    }

    // cap
    auto cap = juce::Rectangle<float> (pos - 6.0f, cy - 9.0f, 12.0f, 18.0f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (cap.translated (0.8f, 1.6f), 2.5f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffbf6ea), 0, cap.getY(), juce::Colour (0xffc9bea6), 0, cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 2.5f);
    g.setColour (juce::Colour (0xff8c8270));
    g.drawRoundedRectangle (cap.reduced (0.4f), 2.5f, 0.7f);
    g.setColour (juce::Colour (0xff6f6656));
    for (int i = -1; i <= 1; ++i)
        g.drawVerticalLine ((int) (cap.getCentreX() + (float) i * 2.5f), cap.getY() + 5.0f, cap.getBottom() - 5.0f);
}

juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    const auto f = sans (13.0f, false);
    juce::AttributedString s; s.setJustification (juce::Justification::centredLeft); s.append (text, f, colours::inkGreat);
    juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (s, 340.0f);
    const int w = (int) std::ceil (tl.getWidth()) + 18, h = (int) std::ceil (tl.getHeight()) + 12;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
}

void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (juce::Colour (0xfff3ecdc));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colour (0xff8c8270));
    g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    juce::AttributedString s; s.setJustification (juce::Justification::centredLeft); s.append (text, sans (13.0f, false), colours::inkGreat);
    juce::TextLayout tl; tl.createLayoutWithBalancedLineLengths (s, 340.0f);
    tl.draw (g, r.reduced (9.0f, 6.0f));
}
} // namespace skin
