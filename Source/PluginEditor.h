#pragma once
#include <yup_gui/yup_gui.h>
#include <yup_gui_dialogs/yup_gui_dialogs.h>
#include <yup_audio_processors/yup_audio_processors.h>
#include <functional>
#include <map>
#include "PluginProcessor.h"
#include "Skin.h"

// A stop tab or rocker tab, drawn like the plastic tablets of the real console.
// It acts on mouse down, and a drag across neighbouring tabs sets them the same way.
// New in the YUP version: a tab moves from one position to the other over a few frames
// (it tips instead of jumping), and its shadows are real soft shadows.
class TabButton : public yup::Component
{
public:
    TabButton (const lowrey::TabDef& d, bool isRocker, bool isEffect, bool isGreat);

    std::function<int()> getState;         // 0 = up / off, 1 = down / on, 2 = second "on" state (Accomp Med.)
    std::function<void()> onPress;
    std::function<void (bool)> setOn;      // plain two-state tabs only: lets a sweep set them
    std::function<void (const yup::MouseEvent&)> onDrag;
    std::function<void()> onRelease;
    std::function<void()> onMenu;          // right-click: MIDI learn and the DAW's menu
    std::function<void (bool)> onHover;    // the help bubble

    void paint (yup::Graphics&) override;
    void mouseDown (const yup::MouseEvent& e) override;
    void mouseDrag (const yup::MouseEvent& e) override;
    void mouseUp (const yup::MouseEvent& e) override;
    void mouseEnter (const yup::MouseEvent&) override { hover = true; repaint(); if (onHover) onHover (true); }
    void mouseExit (const yup::MouseEvent&) override { hover = false; repaint(); if (onHover) onHover (false); }

    // Moves the drawn position towards the state; true while it is still moving.
    bool animate (float dt);
    void jumpToState();
    // its shadow on the metal, painted by the editor's layer behind the tabs, in the parent's coordinates
    void paintShadow (yup::Graphics&);
    bool takeShadowChange();               // true once each time the drawn position (and so the shadow) changed

    bool isRocker() const noexcept { return rocker; }
    // A three-position rocker (LESLIE: Internal / External / Line): states 0, 1, 2 rest upper end
    // in, level, lower end in. A press picks the position by where it lands (upper, middle or
    // lower third of the tablet); pressY() is that place, 0 top .. 1 bottom.
    bool threeWay = false;
    const char* const* threeWords = nullptr;   // a three-way rocker's words, top/middle/bottom (null: Internal/External/Line)
    const char* threeName = nullptr;           // a three-way rocker's name, printed between its top and middle words
    float pressY() const noexcept { return lastPressY; }
    float pressPixelY() const noexcept { return lastPressPixelY; } // where the press landed, in the tab's own pixels
    // true: drawn faded and not moved by a click (the STEREO rockers while the Leslie rocker is on
    // LINE, which has no amplifiers); the pointer still rests on it for its help
    std::function<bool()> isDisabled;
    yup::String paramID;                   // the parameter this tab drives
    // a rocker with a second set of values for another mode (the STEREO rockers: Main/Both/Leslie inside the
    // built-in Leslie, Left/Centre/Right pan outside it): while useAlt() is true it drives altParamID and
    // shows altWords
    yup::String altParamID;
    const char* const* altWords = nullptr;
    std::function<bool()> useAlt;
    bool lastAlt = false;
    bool alt() const { return useAlt && ! altParamID.isEmpty() && useAlt(); }
    const yup::String& activeId() const { return alt() ? altParamID : paramID; }
    yup::String hint;                      // help text

    // Touch screens (the browser version on phones and tablets): a finger acts when it lifts, or
    // when it slides on (a sweep, the Accomp 8' drag), not when it lands, so that a finger which
    // lands on a tab to start a pinch or a hold for the menu leaves the tab alone. The editor
    // counts those gestures here; a finger that saw one go by since it landed does nothing.
    static inline int touchGestures = 0;

private:
    // A tablet's look for one resting position; positions in between are interpolated.
    struct Pose
    {
        float insetTop = 0, insetBottom = 0, dropTop = 0, liftBottom = 0;
        float shadeTop = 0, shadeTopTo = 0.5f;          // shade from the top down to a fraction
        float shadeBottom = 0, shadeBottomFrom = 0.5f;  // shade from a fraction down to the bottom
        float bandCentre = 0.22f, bandH = 0.30f, bandAlpha = 0.11f, bandAdd = 0.0f;
        float glint = 1.0f, topEdge = 1.0f, shadowLift = 1.0f; // shadowLift 1: stands out, 0: swung in
        float label = 0;                                       // which printed word is lit: 0 none, 1 upper, 2 lower
    };
    Pose poseFor (int mode) const;
    static Pose lerp (const Pose& a, const Pose& b, float t);
    int modeForState (int state) const;
    void paintTablet (yup::Graphics&, const Pose&, bool level);
    void paintRocker (yup::Graphics&, float pos);   // pos 0: upper end in, 1: lower end in (three-way: 0.5 level)
    void paintLabel (yup::Graphics&, yup::Rectangle<float> face, int state);

    const lowrey::TabDef& def;
    bool rocker, effect, great, menuClick = false, hover = false;
    float age = 0.0f, lastPressY = 0.5f, lastPressPixelY = 0.0f;
    bool touchPending = false;            // a finger landed and has not acted yet (see touchGestures)
    int touchGesturesAtPress = 0;
    yup::Point<float> touchPressAt;
    bool commitTouchPress();              // acts for the pending finger; false if a gesture took it
    bool lastDisabled = false;            // as painted last
    int shownMode = -99, fromMode = -99;
    float progress = 1.0f;                // 0..1 from fromMode to shownMode
    float lastShadowKey = -1.0e9f;
    yup::Image marble;                    // the green marbled tabs' plastic, made on first paint
};

// A piston: the preset buttons, the glide switch and size. It fires on mouse down.
class Piston : public yup::Component
{
public:
    enum Style { Ivory, Bordo, Black };
    Piston (yup::String t, Style s) : text (std::move (t)), style (s) {}

    std::function<void()> onPress, onRelease;
    std::function<void()> onMenu;
    std::function<void (bool)> onHover;
    yup::String hint;
    bool round = false;   // a small round preset button, as on 70s/80s home organs
    bool stud = false;    // a chrome toe stud (the glide switch)
    bool lamp = false;    // a square lit push button (Brass Symphonizer), in lampColor
    yup::Color lampColor;
    bool additive = false; // the last press came with Shift (or Cmd): add to the lit ones
    std::function<bool()> isLatched;   // a latching button (SYNC): drawn pushed in and lit while true
    bool lastLatched = false;          // as painted last

    void paint (yup::Graphics&) override;
    void mouseDown (const yup::MouseEvent& e) override;
    void mouseUp (const yup::MouseEvent&) override;
    void mouseEnter (const yup::MouseEvent&) override { hover = true; repaint(); if (onHover) onHover (true); }
    void mouseExit (const yup::MouseEvent&) override { hover = false; repaint(); if (onHover) onHover (false); }

private:
    void paintRound (yup::Graphics&);
    void paintStud (yup::Graphics&);
    void paintLamp (yup::Graphics&);
    yup::String text;
    Style style;
    bool menuClick = false, down = false, hover = false;
};

// A small two-way slide switch printed on the Symphonizer plate's title line (owner, 2026-12-22): the
// Symphonizer model, GAK25H (the GAK25H Brass and the Freeman strings), H25-4 or D575 (three positions)
class ModelSwitch : public yup::Component
{
public:
    std::function<int()> get;
    std::function<void (int)> set;
    std::function<void()> onMenu;
    std::function<void (bool)> onHover;
    int lastDrawn = -1;
    const char* names[3] { "GAK25H", "H25-4", "D575" };   // left to right
    int count = 2;                                         // positions: 2 or 3
    float nameX[4] {};                                     // where the three names were printed
    bool vertical = false;                                 // a small upright slide, the names stacked at its right

    void paint (yup::Graphics&) override;
    void mouseDown (const yup::MouseEvent& e) override;
    void mouseEnter (const yup::MouseEvent&) override { if (onHover) onHover (true); }
    void mouseExit (const yup::MouseEvent&) override { if (onHover) onHover (false); }
};

// A fader cut into the wood: dark groove, brass fill, ivory cap. Double-click: default.
class Fader : public yup::Component
{
public:
    // Slider: a groove in the wood. Knob: a rotary volume knob (drag up/down, wheel).
    // Shoe: the expression shoe, a rubber tread sliding in a chrome track.
    // Lever: a T-handle slide lever in a slot cut in the metal, its name printed above and the
    // ends of its travel printed either side of the scale line (Lowrey Symphonizer panel).
    // Mini: a short upright fader with a black cap, its name under it (the synthesizer's strip, after the
    // fader band of the owner's Lowrey photo, 2026-12-22).
    enum Kind { Slider, Knob, Shoe, Lever, Mini };
    Kind kind = Slider;
    std::function<float()> getValue;              // 0..1
    float lastDrawn = -1.0f;                      // the value painted last
    std::function<void (float)> setValue;
    std::function<void (bool)> onGesture;         // begin / end of a drag
    std::function<void()> onMenu, onReset;
    std::function<void (bool)> onHover;
    yup::String hint;
    std::function<bool()> isDisabled;             // true: drawn faded and not moved by the mouse (DRIVE in LINE)
    bool lastDisabled = false;                    // as painted last
    std::function<yup::String()> title;           // Lever: the name printed above it
    std::function<yup::String (bool)> endLabel;   // Lever: the words at the low (false) and high (true) ends
    float textScale = 1.0f;                       // Lever: lettering size (the Symphonizer plate's are larger)
    bool darkInk = false;                         // Lever: printed in black (on the brass plate's aluminium)
    yup::String lastTitle;                        // as painted last
    std::function<int()> steps;                   // > 0: the value moves in that many steps (a wheel notch = one)

    void paint (yup::Graphics&) override;
    void mouseDown (const yup::MouseEvent& e) override;
    void mouseDrag (const yup::MouseEvent& e) override;
    void mouseUp (const yup::MouseEvent&) override;
    void mouseDoubleClick (const yup::MouseEvent&) override { if (onReset) onReset(); }
    void mouseEnter (const yup::MouseEvent&) override { if (onHover) onHover (true); }
    void mouseExit (const yup::MouseEvent&) override { if (onHover) onHover (false); }
    bool mouseWheel (const yup::MouseEvent&, const yup::MouseWheelData& wheel) override;

private:
    float valueAt (float x) const;
    float valueAtY (float y) const;               // Mini
    void paintMini (yup::Graphics&);
    void paintKnob (yup::Graphics&);
    void paintShoe (yup::Graphics&);
    void paintLever (yup::Graphics&);
    yup::Range<float> leverTravel() const;        // the slot's x span: between the printed end words
    bool dragging = false;
    float dragStartValue = 0.0f, dragStartX = 0.0f, dragStartY = 0.0f;
};

class LowreyAudioProcessorEditor : public yup::AudioProcessorEditor, private yup::Timer
{
public:
    explicit LowreyAudioProcessorEditor (LowreyAudioProcessor&);
    ~LowreyAudioProcessorEditor() override;

    bool isResizable() const override { return true; }
    yup::Size<int> getPreferredSize() const override;
    yup::Size<int> getInitialSize() const override;
    // In the browser the page decides the window's shape (a phone held sideways is far wider than
    // the console): the console is centred in it and a touch screen can zoom into it.
#if YUP_EMSCRIPTEN
    bool shouldPreserveAspectRatio() const override { return false; }
#else
    bool shouldPreserveAspectRatio() const override { return true; }
#endif
    yup::AudioParameter::Ptr getParameterAt (yup::Point<float> position) const override;

    void resized() override;
    void paint (yup::Graphics&) override;
    bool keyDown (const yup::KeyPress& key, const yup::Point<float>& position) override;
    bool keyUp (const yup::KeyPress& key, const yup::Point<float>& position) override;
    // YUP sends the wheel to the component that has the keyboard focus, which is this editor once
    // anything in the panel was clicked: it goes on to the fader under the mouse from here
    bool mouseWheel (const yup::MouseEvent& e, const yup::MouseWheelData& wheel) override;
    void focusLost() override { releaseKeyboardNotes(); } // the key-up would go to another window
    void releaseKeyboardNotes();

    void setScale (float scale);
    float getScale() const noexcept { return baseW > 0 ? getWidth() / (float) baseW : 1.0f; }

    static constexpr float kMinScale = 0.6f, kMaxScale = 2.5f;

private:
    struct Group   { yup::String label; std::vector<TabButton*> tabs; yup::Rectangle<float> rail; };
    struct Section { yup::String silk; std::vector<Group> groups; yup::Rectangle<float> area; };

    // Everything that does not change (wood, panels, lettering, rails, the preset box): drawn
    // once and kept in a GPU texture by YUP (setCachedToTexture).
    struct Background : public yup::Component
    {
        explicit Background (LowreyAudioProcessorEditor& e) : owner (e) { setOpaque (true); setCachedToTexture (true); }
        void paint (yup::Graphics& g) override { owner.paintBackground (g); }
        void mouseDown (const yup::MouseEvent& e) override;
        void mouseDrag (const yup::MouseEvent& e) override;          // touch: one finger moves a zoomed console
        LowreyAudioProcessorEditor& owner;
        yup::Point<float> lastTouch;   // the finger, in the editor's coordinates
    };

    struct Display : public yup::Component
    {
        explicit Display (LowreyAudioProcessorEditor& e) : owner (e) {}
        void paint (yup::Graphics& g) override { owner.paintDisplay (g); }
        void mouseDown (const yup::MouseEvent& e) override;
        bool mouseWheel (const yup::MouseEvent& e, const yup::MouseWheelData& wheel) override;
        LowreyAudioProcessorEditor& owner;
    };

    // A LED VU meter of one manual (0 Swell / upper, 1 Great / lower), lit like a 1980s display.
    struct VuMeter : public yup::Component
    {
        VuMeter (LowreyAudioProcessorEditor& e, int w) : owner (e), which (w) {}
        void paint (yup::Graphics& g) override { owner.paintVu (g, *this); }
        void mouseEnter (const yup::MouseEvent&) override { if (onHover) onHover (true); }
        void mouseExit (const yup::MouseEvent&) override  { if (onHover) onHover (false); }
        LowreyAudioProcessorEditor& owner;
        const int which;
        float levelDb = -120.0f, peakDb = -120.0f;   // the bar (fast up, slow down) and the held peak
        double peakUntil = 0.0;
        int lit = 0, peakSeg = -1;                    // what was drawn last
        std::function<void (bool)> onHover;
    };

    struct Bubble : public yup::Component
    {
        yup::String textToShow;
        void paint (yup::Graphics& g) override;
    };

    // A see-through layer that only paints (the light of the brass buttons on the plate).
    struct Painter : public yup::Component
    {
        std::function<void (yup::Graphics&)> fn;
        void paint (yup::Graphics& g) override { if (fn) fn (g); }
        bool hitTest (float, float) override { return false; }
    };

    // The whole console at its base size; the editor scales it.
    struct Surface : public yup::Component
    {
        Surface() { setWantsKeyboardFocus (false); }
    };

    // Popup menus whose items run functions (only while the editor exists).
    struct Menu
    {
        yup::PopupMenu::Ptr menu;
        std::map<int, std::function<void()>>* actions = nullptr;
        int* nextId = nullptr;
        void item (const yup::String& text, bool enabled, bool ticked, std::function<void()> fn);
        void header (const yup::String& text);
        void note (const yup::String& text);   // a small explanatory line
        void separator() { menu->addSeparator(); }
        Menu sub();
        void addSub (const yup::String& text, Menu& m, bool enabled = true) { menu->addSubMenu (text, m.menu, enabled); }
    };
    Menu newMenu (yup::Component* target = nullptr, yup::Point<float> at = {});
    void showMenu (Menu& m);
    std::map<int, std::function<void()>> menuActions;
    int nextMenuId = 1;

    // While a menu is open, a press outside it only closes the menu: it must not also reach the
    // tab, fader or button under the pointer (YUP closes the menu and then delivers the press).
    struct MenuClickGuard : public yup::DesktopInputFilter
    {
        explicit MenuClickGuard (LowreyAudioProcessorEditor& e) : owner (e) {}
        bool mouseEventFiltered (InputEventType type, yup::Component& root, const yup::MouseEvent& e) override;
        bool mouseWheelFiltered (yup::Component& root, const yup::MouseEvent& e, const yup::MouseWheelData&) override;
        LowreyAudioProcessorEditor& owner;
        bool swallowing = false; // the press was eaten: so are its drags and its release
    };
    MenuClickGuard menuGuard { *this };
    double menuClosedAt = -1.0e9; // when a menu last closed without a choice (ms, hi-res counter)
    // A press outside every window of ours (the host, another app, the title bar) never reaches
    // us as an event, so the menu would stay open: the timer watches the mouse buttons instead.
    double ownPressAt = -1.0e9;    // when one of our windows last got a press (ms, hi-res counter)
    double buttonsUpAt = -1.0e9;   // the last time the timer saw every mouse button up
    double pressSeenAt = -1.0;     // the timer saw a button go down while a menu was open
    double upBeforePress = -1.0e9; // buttonsUpAt just before that press
    void dismissMenuOnForeignPress (double nowMs);
    bool isMenuShowing();
    bool isInMenu (yup::Component& root, yup::Point<float> position);

    // Touch zoom (phones and tablets): pinch anywhere on the console, move it with two fingers (or
    // one on the wood and metal), double tap the wood or metal to zoom in or back out, hold a tab
    // or the wood for its menu. viewZoom 1 shows the whole console; viewOrigin is where its top
    // left corner is drawn. Mouse and trackpad use stays as it was.
    float viewZoom = 1.0f;
    yup::Point<float> viewOrigin;
    float viewScale = 1.0f;          // console units -> editor pixels, zoom included
    float fitScale() const;
    void applyView();
    void zoomAround (yup::Point<float> at, float factor);
    void moveView (yup::Point<float> delta);
    yup::Point<float> toEditor (yup::Point<float> consolePoint) const { return consolePoint * viewScale + viewOrigin; }
    void gesturePinch (const yup::GestureEvent& e) override;
    void gesturePan (const yup::GestureEvent& e) override;
    void gestureLongPress (const yup::GestureEvent& e) override;
    void gestureTap (const yup::GestureEvent& e) override;
    static constexpr float kMaxTouchZoom = 4.0f;

    void timerCallback() override;
    void paintBackground (yup::Graphics&);
    void paintDisplay (yup::Graphics&);
    void paintVu (yup::Graphics&, const VuMeter&);
    void updateVu (VuMeter&, float peak, double now, float dt);
    void buildTabs();
    void layout();
    float groupWidth (const Group& g) const;
    float groupAdvance (const Group& g) const;
    yup::String lcdLine (int which) const;
    yup::StringArray lcdText() const;
    void showPresetMenu (bool fromButton);
    void saveCurrentPreset();
    void savePresetAs();
    void loadPresetFromFile();
    void deleteCurrentPreset();
    void presetDone (bool ok, const yup::String& what, const yup::String& error);
    void showSizeMenu();
    void showParamMenu (const yup::String& paramID, yup::Component& from);
    void showGlobalMenu (yup::Point<float> at);
    void showLcdMessage (const yup::String& text, int forMs = 0);
    void stepPreset (int delta);
    void hoverChanged (yup::Component* c, const yup::String& text, bool entered);
    void showNotice (const yup::String& text, int forMs);
    void placeBubble (const yup::Component& anchor, const yup::String& text);
    float defaultScale() const;

    LowreyAudioProcessor& proc;
    int baseW = 0, baseH = 0;
    int texH = 0;
    // In the browser the page decides the canvas size and stretches it to fill the page (owner, 2026-12-22:
    // "desativando o symphonizer, o resto estica"): a section switched there keeps the console's scale and
    // its top, and the window its size, until the page is resized
    float heldScale = 0.0f;
    yup::Size<float> heldSize;
    float heldTop = 0.0f;   // the textures' height: the tallest the console gets (every plate shown), cropped to baseH
    Surface surface;
    Background background { *this };
    Display display { *this };
    bool cursorOn = true;   // the display's blinking cursor
    VuMeter vuUpper { *this, 0 }, vuLower { *this, 1 };
    Bubble bubble;
    bool texturesShown = false;
    int testScaleTicks = -1;   // tests only: SSO25_TEST_SCALE makes the window change its size like the Size menu
    bool testScreenPos = false; // tests only: SSO25_TEST_SCREENPOS prints the window's and the mouse's screen positions
    int testScreenTicks = 0;
    // This window's own copies of the wood and metal. Drawing an image keeps a GPU texture inside
    // it, made on this window's GPU device: the shared images must never be drawn directly, or a
    // window opened later (or another instance) would draw a texture of a device that is gone.
    yup::Image woodImage, metalImage;

    std::vector<std::unique_ptr<TabButton>> tabs;
    Section swell, effects, great, vibGlide, controls;
    yup::Rectangle<float> panelUpper, panelLower, keySlipArea, presetArea, lcdArea, brandArea, woodArea, presetBox, syncLabel, brassPlate;

    Piston prevButton   { yup::String::fromUTF8 ("\xe2\x97\x80"), Piston::Black };
    Piston nextButton   { yup::String::fromUTF8 ("\xe2\x96\xb6"), Piston::Black };
    Piston browseButton { yup::String::fromUTF8 ("BROWSE \xe2\x96\xbc"), Piston::Black };
    Piston saveButton   { "SAVE", Piston::Bordo };
    Piston loadButton   { "LOAD", Piston::Black };
    Piston glideButton  { "GLIDE", Piston::Black };
    Piston harpButton   { "HARP", Piston::Bordo };
    Piston splitButton  { "SPLIT", Piston::Black };
    Piston symphButton  { "SYMPH", Piston::Black };
    Piston genieButton  { "GENIE", Piston::Black };
    // the Magic Genie plate (owner, 2026-12-22: the D575's Music Chord System, Genie accompaniment and bass,
    // no drums): the 18 rhythms; Start, Follow DAW, Music Chord System, Piano, Guitar, Banjo, Genie Bass;
    // Tempo, Genie Volume, Bass Volume
#define SSO25_LAMP { "", Piston::Black }
    Piston rhythmLamps[18] { SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP,
                             SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP };
    Piston genieLamps[7] { SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP };
#undef SSO25_LAMP
    Fader genieTempoFader, genieVolumeFader, genieBassVolumeFader;
    Painter genieGlow;
    yup::Rectangle<float> geniePlate, genieBand[2];
    int shownGenie = -1;
    bool genieShown() const;
    void paintGeniePlate (yup::Graphics&);
    // Brass Symphonizer plate (GAK25H): Cancel Upper, Flugel Horn, Cornet, Krumet Horn, Post Horn, Cancel Preset
    Piston brassLamps[6] { { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black },
                           { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black } };
    Fader harpSpeedFader, tremSpeedFader, tremDepthFader, brassVolumeFader, chorusSpeedFader, wowAttackFader, wowDecayFader;
    yup::Rectangle<float> brassWindows[3];   // the black windows cut in the brass plate
    Painter brassGlow;
    Painter tabShadows;
    // String Symphonizer row of the plate (above the brass row, as on the Lowrey "Brass and String
    // Symphonizer"), with the Freeman's own controls (2026-12-22): Cancel (the organ on the strings'
    // manual), Low, High, Ensemble, Touch Vibrato, Cancel Preset; the keyboard switch on the title line
    Piston strLamps[6] { { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black },
                         { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black } };
    Fader strBassFader, strTrebleFader, strSustainFader, strVolumeFader, strAnimFader, strBalanceFader, strReverbFader;
    ModelSwitch keyboardSwitch;   // the strings play the LOWER or the UPPER manual
    yup::Rectangle<float> stringBand;
    Painter strGlow;
    // the D575 Choir's row (owner, 2026-12-22): Upper Choir, Lower Choir, Solo Voice, the volume and the
    // vowel of the moment
    Piston choirLamps[3] { { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black } };
    Fader choirVolumeFader;
    Painter choirGlow, choirVowels;
    yup::Rectangle<float> choirBand;
    int choirVowelShown = -1;
    // the plate's H25-4 face (Symphonizer model H25-4, owner 2026-12-22): Cancel Upper, the 16 Orchestral
    // presets, the octave coupler (8', 16': both lit = 8'+16'), Orchestral to Lower; the strings' row
    // keeps its six buttons (Cancel Lower and the five Symphonic Strings)
#define SSO25_LAMP { "", Piston::Black }
    Piston orchLamps[20] { SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP,
                           SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP };
#undef SSO25_LAMP
    Painter orchGlow;
    // the plate's D575 face (owner, 2026-12-22): the Orchestral row's 22 lamps (Cancel Upper, 19 presets,
    // Repeat, Orch. Chorus), and a fourth row for the Solo Symphonizer (9 presets, Double Bass, its levers)
#define SSO25_LAMP { "", Piston::Black }
    Piston d575Lamps[22] { SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP,
                           SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP };
    Piston soloLamps[10] { SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP, SSO25_LAMP };
#undef SSO25_LAMP
    Fader d575SustainFader, d575VibratoFader, soloTuningFader, soloTremSpeedFader, soloTremDepthFader, soloVolumeFader;
    // the Symphonizer synthesizer's strip (owner, 2026-12-22): its faders and four small switches
    Fader synthFaders[lowrey::kNumSynthFaders];
    ModelSwitch synthWaveSw, synthFilterSw, synthModeSw, synthManualSw;
    yup::Rectangle<float> synthBand;
    float synthGroupX[8] {};   // where each of the seven groups starts, and the strip's end
    Painter d575Glow, soloGlow;
    yup::Rectangle<float> soloBand;
    ModelSwitch modelSwitch;
    int plateFace = -1;                         // the face laid out: 0 GAK25H, 1 H25-4, 2 D575
    int stringFace = -1;                        // the strings' face laid out: 0 Freeman, 1 Symphonic Strings
    ModelSwitch stringsSwitch;                  // the strings' own model (owner, 2026-12-22)
    bool symStrings() const;                    // the Symphonic Strings (H25-4 / D575) rather than the Freeman
    int symphModel() const;                     // 0 GAK25H, 1 H25-4, 2 D575
    bool h25Model() const;                      // H25-4 or D575: the Symphonic Strings' face
    bool d575Model() const;
    bool symphShown() const;
    void hidePlate();
    int shownPlate = -1;                      // the Symphonizer model parameter
    void applyPlateFace();
    static yup::Color stringLampColour (bool h25, int i);                      // shows the chosen face's controls, places the H25-4's
    Piston sizeButton   { "SIZE", Piston::Black };
    Piston syncButton   { "SYNC", Piston::Black };
    Fader masterFader, expressionFader, driveFader, repeatFader;

    yup::FileChooser::Ptr chooser;
    yup::String lcdMessage;
    yup::uint32 lcdMessageUntil = 0;
    bool showingLearn = false;
    // the display's KEYBOARD SPLIT page (owner, 2026-12-19), opened and closed by the SPLIT piston
    bool splitPage = false;
    int lcdPageRow (yup::Point<float> at) const;
    void paintBrassPlate (yup::Graphics&);   // the display row under a point of the display (0 = title bar)

    void splitPageClick (yup::Point<float> at);
    void splitPageStep (int row, int delta);
    yup::StringArray lastLcd;

    yup::Component* hovered = nullptr;
    yup::String hoveredText;
    yup::uint32 hoverSince = 0;
    yup::String noticeText;
    yup::uint32 noticeUntil = 0;

    int sweep = -1;
    bool sweepRockers = false;
    double lastFrame = 0.0;
    std::map<int, int> heldNotes; // computer keyboard (standalone): key code -> note

    YUP_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowreyAudioProcessorEditor)
};
