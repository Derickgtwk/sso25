#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

// Everything the console needs to look like the real organ: the embedded fonts, the wood
// texture, the black panels with their screws, and a LookAndFeel for sliders, menus and tooltips.
namespace skin
{
// Liberation Sans / Mono, embedded so that the lettering is the same on every system.
juce::Font sans (float height, bool bold = true);
juce::Font mono (float height);

namespace colours
{
const juce::Colour panelTop (0xff181716), panelBottom (0xff0b0a0a);
const juce::Colour slot (0xff040404);
const juce::Colour silk (0xffaa9b7e), silkLine (0xff36312a);
const juce::Colour ivory (0xffeee6d2), bordo (0xff7a1a26), black (0xff1d1c1b), slate (0xff3b4550);
const juce::Colour inkSwell (0xff6a3a34), inkGreat (0xff15120f), inkEffect (0xff7a3a30), inkLight (0xfff1ebdf);
const juce::Colour engrave (0xff3b220f);
const juce::Colour lcdBg (0xff120a03), lcd (0xffffb347), lcdDim (0xff7a5224);
} // namespace colours

// Value-noise wood grain, w x h pixels, with pxPerUnit pixels per editor unit.
// shouldStop is polled once per row so that a background render can be cancelled.
juce::Image makeWood (int w, int h, float pxPerUnit, juce::uint32 seed, const std::function<bool()>& shouldStop);

// Satin black paint on the metal fascia, with the broad grey sheen of the window baked in.
juce::Image makeMetal (int w, int h, float pxPerUnit, juce::uint32 seed, const std::function<bool()>& shouldStop);

// The wood and metal textures are rendered once per process, on a background thread, at twice
// the console size.
class TextureCache : public juce::ChangeBroadcaster, private juce::Thread, private juce::AsyncUpdater
{
public:
    static constexpr float kPxPerUnit = 2.0f;
    TextureCache() : juce::Thread ("Lowrey textures") {}
    ~TextureCache() override { stopThread (4000); cancelPendingUpdate(); }

    // Message thread. Returns the wood for this console size, or an invalid image (and starts
    // the render) when it is not ready yet; a change message follows when it is.
    juce::Image get (int w, int h);
    juce::Image getMetal() const { return readyMetal; } // valid once get() has returned the wood
    void generateNow (int w, int h); // for tests and snapshots

private:
    static constexpr juce::uint32 kWoodSeed = 11, kMetalSeed = 5;
    // Both textures for a console of w x h units; false if shouldStop cut the render short.
    static bool render (int w, int h, const std::function<bool()>& shouldStop, juce::Image& wood, juce::Image& metal);
    void run() override;
    void handleAsyncUpdate() override;

    juce::CriticalSection lock;
    juce::Image ready, pending, readyMetal, pendingMetal;
    int readyW = 0, readyH = 0, reqW = 0, reqH = 0;
};

void drawWoodFallback (juce::Graphics&, juce::Rectangle<float>);
void drawLacquer (juce::Graphics&, juce::Rectangle<float>);
// a black metal fascia with four screws, let into the wood; metal is drawn mapped onto the whole console area
void drawPanel (juce::Graphics&, juce::Rectangle<float>, const juce::Image& metal, juce::Rectangle<float> console);
void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angleRad);
void drawSlot (juce::Graphics&, juce::Rectangle<float>);
void drawEngraved (juce::Graphics&, const juce::String&, juce::Rectangle<float>, const juce::Font&, juce::Justification);
// a section title printed on the panel, centred, with a rule on each side
void drawSilk (juce::Graphics&, const juce::String&, juce::Rectangle<float>);

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 8; }
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Font getPopupMenuFont() override { return sans (15.0f, false); }
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
};
} // namespace skin
