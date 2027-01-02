#pragma once
#include <yup_gui/yup_gui.h>
#include <atomic>
#include <thread>

// Everything the console needs to look like the real organ: the embedded fonts, the wood and
// metal textures, the black panels with their screws, engraved and printed lettering.
// Same look as the JUCE version (Skin.cpp there); the drawing is redone with YUP's GPU renderer,
// which gives real soft shadows (feathered fills) instead of stacked translucent shapes.
namespace skin
{
yup::Font sans (float height, bool bold = true);
yup::Font mono (float height);
yup::Font serif (float height);   // the key slip's lettering
yup::Font serifItalic (float height);   // the MX-1's tabs

// YUP's menus, tooltips and the Standalone's Settings window draw with the theme's font, which YUP
// loads from a few fixed paths (/usr/share/fonts/truetype/dejavu/..., C:\Windows\Fonts\segoeui.ttf).
// Where none is there (Fedora, openSUSE, minimal installs) their text was missing; they then use
// SSO-25's own Liberation fonts.
void useOwnFontsWhereThemeHasNone();

// The menus (right-click, BROWSE, SIZE) and the Standalone's own bar and windows in the console's
// colours (owner, 2026-12-19): warm black, ivory letters, bordeaux for the item under the mouse,
// brass section headings. A menu item whose text starts with kMenuHeading is drawn as a heading.
void useOrganLook();
inline const char* const kMenuHeading = "\xee\x80\x80";   // U+E000, never printed
inline const char* const kMenuNote    = "\xee\x80\x81";   // U+E001: a small explanatory line

namespace colours
{
inline const yup::Color panelTop (0xff181716), panelBottom (0xff0b0a0a);
inline const yup::Color slot (0xff040404);
inline const yup::Color silk (0xffcabd9f), silkLine (0xff4a4338);
// the Symphonizer's lit keys, after the buttons of the GAK25H's
inline const yup::Color keyWhite (0xfff1efe6), keyRed (0xff9a1c2c), keyBlue (0xff3f6fe0), keyGreen (0xff1fa08a), keyYellow (0xfff2c418);
inline const yup::Color ivory (0xffeee6d2), ivoryAged (0xffe3d1a6), ivoryNew (0xfff2efe7), bordo (0xff7a1a26), black (0xff1d1c1b), slate (0xff3b4550), green (0xff12a05a);
inline const yup::Color inkSwell (0xff6a3a34), inkGreat (0xff15120f), inkEffect (0xff7a3a30), inkLight (0xfff1ebdf);
inline const yup::Color engrave (0xff3b220f);
inline const yup::Color inkWood (0xff24120a);   // what is printed on the panel while it is of wood (the H25R)
// the display: an old computer screen in a beige case (owner, 2026-12-17), orange gas plasma or
// green phosphor
inline constexpr bool kOrangeDisplay = false;
inline const yup::Color lcd    = kOrangeDisplay ? yup::Color (0xffff8a2a) : yup::Color (0xff5cff7f);
} // namespace colours

// JUCE-style colour helpers (YUP's brighter/darker add, JUCE's scale)
yup::Color brighter (yup::Color c, float amount);
yup::Color darker (yup::Color c, float amount);
yup::Color mix (yup::Color a, yup::Color b, float t);

// A rectangle from its edges (YUP's withTop/withBottom move a rectangle, JUCE's trim it).
inline yup::Rectangle<float> edges (float left, float top, float right, float bottom)
{
    return { left, top, yup::jmax (0.0f, right - left), yup::jmax (0.0f, bottom - top) };
}

inline yup::Rectangle<float> moved (yup::Rectangle<float> r, float dx, float dy)
{
    return { r.getX() + dx, r.getY() + dy, r.getWidth(), r.getHeight() };
}

inline yup::ColorGradient vgrad (yup::Color top, float y0, yup::Color bottom, float y1)
{
    return yup::ColorGradient (top, 0.0f, y0, bottom, 0.0f, y1);
}

// A transform in the component's own units. Graphics::addTransform applies one after the panel's scale, so its
// centre or shift would be in the window's pixels: right only in a window at the base size.
inline void transformInside (yup::Graphics& g, const yup::AffineTransform& t) { g.setTransform (t.followedBy (g.getTransform())); }

// One line of text in r. spacing: extra space after each glyph, as a fraction of the height
// (JUCE's extra kerning factor). Text wider than r is squeezed horizontally down to minScale.
void text (yup::Graphics& g, const yup::String& s, const yup::Font& f, yup::Rectangle<float> r,
           yup::Justification j, float spacing = 0.0f, float minScale = 0.7f);
float textWidth (const yup::String& s, const yup::Font& f, float spacing = 0.0f);
// The same, without keeping the laid out line: for text that keeps changing (the display's lines)
float textWidthOnce (const yup::String& s, const yup::Font& f, float spacing = 0.0f);
// s, or its longest start that fits in width followed by an ellipsis
yup::String fitText (const yup::String& s, const yup::Font& f, float width, float spacing = 0.0f);

// Wood and metal for a console of w x h units, rendered on a background thread at kPxPerUnit
// pixels per unit. ready() turns true once both are there.
class Textures
{
public:
    static constexpr float kPxPerUnit = 2.0f;
    static Textures& get();
    // Each open window holds the textures: the first starts the render (once per size), the last
    // to close stops and joins the thread, so no thread is left running when the host unloads the plugin.
    void acquire (int w, int h);
    void release();
    bool ready() const noexcept { return isReady.load(); }
    const yup::Image& wood() const     { return woodImage; }
    const yup::Image& metal() const    { return metalImage; }
    // the MX-1's dark wood: the rail, the left and right sides, the foot (0..3), each with its place on the w x h console
    const yup::Image& walnut (int i) const { return walnutImage[i]; }
    static yup::Rectangle<float> walnutPart (int i, float w, float h);
    ~Textures();

private:
    std::thread worker;
    std::atomic<bool> isReady { false }, stop { false };
    yup::Image woodImage, metalImage, walnutImage[4];
    int reqW = 0, reqH = 0, users = 0;
};

void drawWoodFallback (yup::Graphics&, yup::Rectangle<float>);
void drawLacquer (yup::Graphics&, yup::Rectangle<float>);
// pearlescent green marbled plastic, w x h pixels at k pixels per unit
yup::Image makeMarble (int w, int h, float k, yup::uint32 seed);

void drawPanel (yup::Graphics&, yup::Rectangle<float>, const yup::Image* metal, yup::Rectangle<float> console, bool ofWood = false);
// what the lettering is printed on: the Lincolnwood's metal, the H25R's wood, the MX-1's gloss black and its aluminium
enum class On { Metal, Wood, Gloss, Alloy };
yup::Image makeBrushed (int w, int h, yup::uint32 seed);
void drawPanelMX1 (yup::Graphics&, yup::Rectangle<float>, const yup::Image& brushed, const std::vector<yup::Rectangle<float>>& bands);
void drawScrew (yup::Graphics&, yup::Point<float> centre, float radius, float angleRad);
void drawSlot (yup::Graphics&, yup::Rectangle<float>);
// The beige plastic case around such a screen (outer: the case, screen: the glass in it).
void drawBeigeBezel (yup::Graphics&, yup::Rectangle<float> outer, yup::Rectangle<float> screen, float radius);
// The maker's name and emblem in gold leaf, printed on the panel between the manuals' rows; on the wood, dark on an ivory plate.
void drawKeySlip (yup::Graphics&, yup::Rectangle<float>, const yup::String& name, On where = On::Metal);
float keySlipWidth (float height, const yup::String& name);   // emblem + name, for a row of that height
void drawEngraved (yup::Graphics&, const yup::String&, yup::Rectangle<float>, const yup::Font&, yup::Justification, float spacing, bool silver = false);
void drawSilk (yup::Graphics&, const yup::String&, yup::Rectangle<float>, yup::Rectangle<float> gapInLine = {}, On where = On::Metal);
// a soft shadow under a shape: the GPU renderer feathers its edge
void softShadow (yup::Graphics&, const yup::Path& shape, float dx, float dy, float feather, float alpha);
} // namespace skin
