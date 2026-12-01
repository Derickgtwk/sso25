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
const juce::Colour silk (0xff9c9383), silkLine (0xff34302b);
const juce::Colour ivory (0xffeee6d2), bordo (0xff7a1a26), black (0xff1d1c1b), slate (0xff3b4550);
const juce::Colour inkSwell (0xff3a2f28), inkGreat (0xff15120f), inkEffect (0xff7d1a22), inkLight (0xfff1ebdf);
const juce::Colour engrave (0xff3b220f);
const juce::Colour lcdBg (0xff120a03), lcd (0xffffb347), lcdDim (0xff7a5224);
const juce::Colour lampOn (0xffffb030), lampOff (0xff4a3010), lampRed (0xffff4030);
} // namespace colours

// Value-noise wood grain, w x h pixels, with pxPerUnit pixels per editor unit.
// shouldStop is polled once per row so that a background render can be cancelled.
juce::Image makeWood (int w, int h, float pxPerUnit, juce::uint32 seed, const std::function<bool()>& shouldStop);

// The wood is rendered once per process, on a background thread, at twice the console size.
class WoodCache : public juce::ChangeBroadcaster, private juce::Thread, private juce::AsyncUpdater
{
public:
    static constexpr float kPxPerUnit = 2.0f;
    WoodCache() : juce::Thread ("Lowrey wood") {}
    ~WoodCache() override { stopThread (4000); cancelPendingUpdate(); }

    // Message thread. Returns the texture for this console size, or an invalid image (and starts
    // the render) when it is not ready yet; a change message follows when it is.
    juce::Image get (int w, int h);
    void generateNow (int w, int h); // for tests and snapshots

private:
    void run() override;
    void handleAsyncUpdate() override;

    juce::CriticalSection lock;
    juce::Image ready, pending;
    int readyW = 0, readyH = 0, reqW = 0, reqH = 0;
};

void drawWoodFallback (juce::Graphics&, juce::Rectangle<float>);
void drawLacquer (juce::Graphics&, juce::Rectangle<float>);
void drawPanel (juce::Graphics&, juce::Rectangle<float>, bool withScrews);
void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angleRad);
void drawSlot (juce::Graphics&, juce::Rectangle<float>);
void drawEngraved (juce::Graphics&, const juce::String&, juce::Rectangle<float>, const juce::Font&, juce::Justification);
void drawSilk (juce::Graphics&, const juce::String&, juce::Rectangle<float>, float lineY, bool withLines);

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
