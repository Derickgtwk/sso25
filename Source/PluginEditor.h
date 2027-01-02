#pragma once
#include <chrono>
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

    std::function<int()> getState;         // 0 = up / off, 1 = down / on, 2 = a three-way rocker's lower end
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
    float bloomNow();   // the MX-1's light round a tab that is on
    void paintBloom (yup::Graphics&, const yup::Path& shape, float glow) const;
    void paintShadow (yup::Graphics&);
    bool takeShadowChange();               // true once each time the drawn position (and so the shadow) changed

    bool isRocker() const noexcept { return rocker; }
    // the same switch as a rocker or as a stop tab, where an arrangement has it among those (see layout())
    void setRocker (bool shouldBeRocker) { if (rocker != shouldBeRocker) { rocker = shouldBeRocker; jumpToState(); } }
    const bool sweepsWithRockers;          // what a drag over the tabs takes along, whatever it looks like
    // A three-position rocker (LESLIE: Internal / External / Line): states 0, 1, 2 rest upper end
    // in, level, lower end in. A press picks the position by where it lands (upper, middle or
    // lower third of the tablet); pressY() is that place, 0 top .. 1 bottom.
    bool threeWay = false;
    const char* const* threeWords = nullptr;   // a three-way rocker's words, top/middle/bottom (null: Internal/External/Line)
    void setFluteNames (int organ);
    // the MX-1's tabs (owner's photos, 2027-01-02): clear coloured plastic with a lamp inside, lit while the tab is on
    void setGlass (bool shouldBeGlass) { if (glass != shouldBeGlass) { glass = shouldBeGlass; lastShadowKey = -1.0e9f; repaint(); } }
    const char* otherName = nullptr;           // what the chosen organ calls it (null: the tab's own name), see fluteNameOn
    const char* name() const { return otherName != nullptr ? otherName : threeName != nullptr ? threeName : def.name; }
    const char* threeName = nullptr;           // a three-way rocker's name, printed between its top and middle words
    float pressY() const noexcept { return lastPressY; }
    // true: drawn faded and not moved by a click (the STEREO rockers while the Leslie's MODE is on
    // LINE, which has no amplifiers); the pointer still rests on it for its help
    std::function<bool()> isDisabled;
    yup::String paramID;                   // the parameter this tab drives
    // a rocker with a second set of values for another mode (the STEREO rockers: Main/Both/Leslie inside the
    // built-in Leslie, Left/Centre/Right pan outside it): while useAlt() is true it drives altParamID and
    // shows altWords
    yup::String altParamID;
    const char* const* altWords = nullptr;
    std::function<bool()> useAlt;
    // other words for the same values (null: threeWords), asked for while useAlt() is false
    std::function<const char* const* ()> wordsNow;
    const char* const* lastWords = nullptr;
    const char* const* words() const { if (alt() && altWords != nullptr) return altWords; auto* w = wordsNow ? wordsNow() : nullptr; return w != nullptr ? w : threeWords; }
    bool lastAlt = false;
    bool alt() const { return useAlt && ! altParamID.isEmpty() && useAlt(); }
    const yup::String& activeId() const { return alt() ? altParamID : paramID; }

    // Touch screens (the browser version on phones and tablets): a finger acts when it lifts, or
    // when it slides on (a sweep), not when it lands, so that a finger which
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

    // the clear plastic: its body, its lamp (glow 0..1), and how far its ends are tipped in
    void paintGlass (yup::Graphics&, const yup::Path& shape, yup::Rectangle<float> face, float glow, float topIn, float bottomIn);
    bool litIn (int mode) const;           // whether the lamp burns in that resting position
    float glowNow() const;
    yup::Font letters (float height) const;
    yup::String printed (const yup::String&) const;
    bool glass = false;

    const lowrey::TabDef& def;
    bool rocker, effect, great, menuClick = false, hover = false;
    float age = 0.0f, lastPressY = 0.5f;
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

// What every button, switch and fader of the panel has. The editor's wire() fills it in and keeps them all
// in one list, which answers "which parameter is under this point" for the host and repaints what moved.
class Control : public yup::Component
{
public:
    std::function<const char*()> paramID;   // the parameter it moves now (a few change with a mode); none: not one
    std::function<void()> onMenu;
    std::function<void (bool)> onHover;
    std::function<void()> onStale;          // what else is drawn from it (the light round a lit button)
    bool onWood = false;                    // it stands on the H25R's wood: its lettering is dark
    yup::Color ink() const { return onWood ? skin::colours::inkWood : skin::colours::silk; }
    virtual bool isStale() const = 0;       // moved since it was painted: automation, MIDI, a preset
    virtual void letGo() {}                 // the mouse's release will not come: what it holds ends here

    void mouseEnter (const yup::MouseEvent&) override { if (onHover) onHover (true); }
    void mouseExit (const yup::MouseEvent&) override { if (onHover) onHover (false); }
};

// A piston: the preset buttons, the glide switch and size. It fires on mouse down.
class Piston : public Control
{
public:
    enum Style { Ivory, Bordo, Black };
    Piston (yup::String t, Style s) : text (std::move (t)), style (s) {}

    std::function<void()> onPress, onRelease;
    // a key of the wooden rail (owner, 2027-01-01): each group is one black insert in the wood, its keys side by side. What a key does shows
    // on it: a lamp before its name for a switch (isLatched), an arrow after it for a menu (opensMenu), the name alone for an action.
    enum { Inner = 0, First = 1, Last = 2, NotOnRail = -1 };
    int rail = NotOnRail;                  // where it stands in its insert: First and Last round the insert's ends
    bool opensMenu = false;
    bool wall = false;                     // half of a white wall switch, as for a light or a doorbell: which organ plays (owner, 2027-01-01)
    std::function<bool()> isIdle;          // true: its lamp and name are dimmed, as it does nothing at the moment (LIMITER on LINE)
    int paddle = 0;       // the pedal's side switches, the plates either side of the foot: -1 left, 1 right
    bool heel = false;    // the Wow Wow pedal's switch: a lamp and a name on the metal
    bool lamp = false;    // a lit key with its name on it (the Symphonizer plate), in lampColor
    yup::Color lampColor;
    float fieldInset = 0.20f;              // of its height, above and below that field
    std::function<yup::String()> choice;   // a field that opens a menu, as the preset selector: the choice it shows
    bool additive = false; // the last press came with Shift (or Cmd): add to the lit ones
    std::function<bool()> isLatched;   // a latching button (SYNC): drawn pushed in and lit while true
    bool lastLatched = false, lastIdle = false;   // as painted last
    bool isHeld() const { return down; }
    void letGo() override { if (std::exchange (down, false) && onRelease) onRelease(); }
    static void paintWallSwitch (yup::Graphics&, yup::Rectangle<float> area, Piston (&halves)[3]);
    void setText (const yup::String& t) { if (t != text) { text = t; repaint(); } }
    bool isStale() const override { return (isLatched && isLatched() != lastLatched) || (isIdle && isIdle() != lastIdle) || (choice && choice() != lastChoice); }

    void paint (yup::Graphics&) override;
    void mouseDown (const yup::MouseEvent& e) override;
    void mouseUp (const yup::MouseEvent&) override;
    void mouseEnter (const yup::MouseEvent& e) override { hover = true; repaint(); Control::mouseEnter (e); }
    void mouseExit (const yup::MouseEvent& e) override { hover = false; repaint(); Control::mouseExit (e); }

private:
    void paintRail (yup::Graphics&);
    void paintLamp (yup::Graphics&);
    void paintPaddle (yup::Graphics&);
    void paintHeel (yup::Graphics&);
    void paintChoice (yup::Graphics&);
    yup::String lastChoice;            // as painted last
    yup::String text;
    Style style;
    bool menuClick = false, down = false, hover = false;
};

// A fader cut into the wood: dark groove, brass fill, ivory cap. Double-click: default.
class Fader : public Control
{
public:
    // Mini: an upright fader, its name under it; the cap's colour says whose it is (white: the plate's, green: the Wow Wow's,
    // black: the organ's).
    // Pedal: the organ's expression pedal seen from above, between its two side switches: dragged up and down, it tips
    // toe or heel first; a drag that goes on sideways presses the paddle there, as the player's foot does.
    // Slide: the Symphonizer plate's (owner, 2027-01-02, after the MX-1's): it lies along a level slot, its name above and 1 .. 8
    // below, and its tip is a light in the block's colour.
    enum Kind { Mini, Pedal, Slide };
    Kind kind = Mini;
    std::function<float()> getValue;              // 0..1
    float lastDrawn = -1.0f;                      // the value painted last
    std::function<void (float)> setValue;
    std::function<void (bool)> onGesture;         // begin / end of a drag
    std::function<void()> onReset;
    std::function<bool()> isDisabled;             // true: drawn faded and not moved by the mouse (DRIVE in LINE)
    bool lastDisabled = false;                    // as painted last
    std::function<yup::String()> title;           // Mini: the name printed under it
    std::function<yup::String (bool)> endLabel;   // Mini: the words at the low (false) and high (true) ends
    float textScale = 1.0f;                       // Mini: lettering size
    float capScale = 1.0f;                        // Mini: the cap's and the slot's size
    yup::Color capColour { 0xfff2efe7 };          // Mini: white, or its rockers' colour
    bool scaleNumbers = false;                    // Mini: 0, 5 and 10 at the scale's left
    yup::String lastTitle;                        // as painted last
    const char* shoeName = "EXPRESSION";         // Pedal: printed at its heel
    std::function<void (int, bool)> onSide;       // Pedal: the drag went onto a side's switch (true) or left it
    std::function<int()> steps;                   // > 0: the value moves in that many steps (a wheel notch = one)
    bool isStale() const override
    {
        return (getValue && std::abs (getValue() - lastDrawn) > 1.0e-5f) || (isDisabled && isDisabled() != lastDisabled)
            || (title && title() != lastTitle);
    }

    void paint (yup::Graphics&) override;
    void mouseDown (const yup::MouseEvent& e) override;
    void mouseDrag (const yup::MouseEvent& e) override;
    void mouseUp (const yup::MouseEvent&) override { letGo(); }
    yup::Point<float> tipCentre() const;          // Slide: where its light is, in the component's own points
    void letGo() override;
    void mouseDoubleClick (const yup::MouseEvent&) override { if (onReset) onReset(); }
    bool mouseWheel (const yup::MouseEvent&, const yup::MouseWheelData& wheel) override;

private:
    float valueAtY (float y) const;               // Mini
    float valueAtX (float x) const;               // Slide
    void paintSlide (yup::Graphics&);
    void paintMini (yup::Graphics&);
    void paintPedal (yup::Graphics&);
    void pushSide (int side);                     // Pedal
    int side = 0;
    bool dragging = false;
    float dragStartValue = 0.0f, dragStartY = 0.0f;
};

// A drawbar: a stem that comes out of the panel towards the player with its numbers on it, the one at the slot being where it
// stands, and a moulded grip at its end. Nine places, 0 pushed in to 8 drawn right out.
class DrawbarControl : public Control
{
public:
    lowrey::TabColour colour = lowrey::TabColour::Ivory;
    yup::String pitch;
    std::function<int()> getPlace;          // 0..8
    std::function<void (int)> setPlace;
    std::function<void (bool)> onGesture;   // begin / end of a drag
    bool isStale() const override { return getPlace && getPlace() != lastPlace; }
    void letGo() override { if (std::exchange (dragging, false)) { if (onGesture) onGesture (false); repaint(); } }

    void paint (yup::Graphics&) override;
    void mouseDown (const yup::MouseEvent& e) override;
    void mouseDrag (const yup::MouseEvent& e) override;
    void mouseUp (const yup::MouseEvent&) override { letGo(); }
    void mouseEnter (const yup::MouseEvent& e) override { hover = true; repaint(); Control::mouseEnter (e); }
    void mouseExit (const yup::MouseEvent& e) override { hover = false; repaint(); Control::mouseExit (e); }
    bool mouseWheel (const yup::MouseEvent&, const yup::MouseWheelData& wheel) override;

private:
    float travel() const;
    int lastPlace = -1;                     // as painted last
    bool dragging = false, hover = false;
    float dragY = 0.0f; int dragPlace = 0;
    std::chrono::steady_clock::time_point lastWheel {};
};

class LowreyAudioProcessorEditor : public yup::AudioProcessorEditor, private yup::Timer
{
public:
    explicit LowreyAudioProcessorEditor (LowreyAudioProcessor&);
    ~LowreyAudioProcessorEditor() override;

    bool isResizable() const override { return true; }
    yup::Size<int> getPreferredSize() const override;
    yup::Size<int> getInitialSize() const override;
    yup::Size<int> sizeAt (float scale) const;   // of the window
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
    void focusLost() override;
    void releaseKeyboardNotes();

    void setScale (float scale);
    float getScale() const;

    static constexpr float kMinScale = 0.6f, kMaxScale = 2.5f;

private:
    struct Group   { yup::String label; std::vector<TabButton*> tabs; yup::Rectangle<float> rail;
                     std::vector<Fader*> faders; float faderW = 37.0f;   // small faders after the tabs (the Wow Wow's)
                     Piston* field = nullptr;           // or a field that opens a menu (the Leslie's)
                     float after = 0.0f; };              // room kept behind it, for one of the MX-1's sliders
    struct Section { yup::String silk; std::vector<Group> groups; yup::Rectangle<float> area; };
    // The arrangements of the console (owner, 2026-12-26): the Lincolnwood's places, and one for playing; since 2026-12-31 a
    // third, the Lincolnwood's with the Swell's flutes on drawbars. The numbers are saved (UserSettings::setPanel)
    enum Arrangement { kLincolnwood, kPerformer, kDrawbarPanel, kNumArrangements };
    enum GroupName { gSw16, gSw8, gSw4, gSw2, gSwMut, gPerc, gSustain, gVoices, gGr8, gGr4, gGr2, gPedal, gStereo, gLeslie, gChorus, gGlide,
                     gVolumes, gTone, gCoupler, gVibrato, gWow, gSpeed, gLevel, gGlideOnly, gAoc, gRepeat, gBar16, gBar8, gBar4, gBarHigh, kNumGroups };
    void setArrangement (int which);      // chosen in the menu: remembered for the next window
    void showArrangement (int which);
    int arrangementHeard (int wanted);    // the one whose flutes, tabs or drawbars, are what the project plays
    void showLayoutMenu();
    int arrangement = kLincolnwood;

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
        void mouseUp (const yup::MouseEvent&) override;
        bool mouseWheel (const yup::MouseEvent& e, const yup::MouseWheelData& wheel) override;
        LowreyAudioProcessorEditor& owner;
        bool touchPending = false;   // a finger landed and has not acted yet (see TabButton::touchGestures)
        int touchGesturesAtPress = 0;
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

    // The help balloon: a bold title, the text, and small letters at the foot. A notice (where a preset
    // was saved) uses it too, with a text alone.
    struct Bubble : public yup::Component
    {
        void setTexts (const yup::String& title, const yup::String& body, const yup::String& foot);
        yup::Size<float> neededSize() const noexcept { return needed; }   // for the texts as they wrap
        void paint (yup::Graphics& g) override;
        bool hitTest (float, float) override { return false; }            // never in the way of the control under it

    private:
        yup::StyledText lines[3];   // title, body, foot; empty: not there
        yup::Size<float> needed;
    };

    // A see-through layer that only paints (the light of the brass buttons on the plate).
    struct Painter : public yup::Component
    {
        std::function<void (yup::Graphics&)> fn;
        void paint (yup::Graphics& g) override { if (fn) fn (g); }
        bool hitTest (float, float) override { return false; }
    };

    // The Choir's six vowels: a click on one holds it, a second click lets them take turns again.
    struct VowelBoard : public Control
    {
        std::function<void (yup::Graphics&)> fn;
        std::function<void (int)> onPress;   // the vowel under the click, 0 .. 5
        std::function<bool()> stale;
        yup::Rectangle<float> cell (int i) const;
        void paint (yup::Graphics& g) override { if (fn) fn (g); }
        bool isStale() const override { return stale && stale(); }
        void mouseDown (const yup::MouseEvent& e) override;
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
    Menu newMenu (yup::Component* target = nullptr, yup::Point<float> at = {}, bool above = false);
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
    using ParamOf = std::function<const char*()>;
    void wire (Control& c, const char* helpId, ParamOf id = {});             // help, menu, the list of controls
    void wireFader (Fader& f, const char* helpId, ParamOf id);
    void wireToggle (Piston& b, const char* helpId, ParamOf id, std::function<void()> also = {});   // press: on, press: off
    void wireChoice (Piston& b, const char* helpId, const char* id, int value, yup::Color colour, const char* name);
    void layout();
    float groupWidth (const Group& g) const;
    float groupAdvance (const Group& g) const;
    yup::StringArray lcdText() const;
    void showPresetMenu();
    void savePresetAs();
    void loadPresetFromFile();
    void deleteCurrentPreset();
    void presetDone (bool ok, const yup::String& what, const yup::String& error);
    void showSizeMenu();
    void showParamMenu (const yup::String& paramID, yup::Component& from);
    void showGlobalMenu (yup::Point<float> at);
    void showLcdMessage (const yup::String& text, int forMs = 0);
    void stepPreset (int delta);
    void hoverChanged (yup::Component* c, const char* helpId, bool entered);
    const char* helpNow (const char* helpId);   // the text's name for the controls as they stand now
    void showHelp (const yup::Component& control, const char* helpId, bool byTouch = false);
    void hideBubble();
    void showNotice (const yup::String& text, int forMs);
    void placeBubble (const yup::Component& anchor);
    float defaultScale() const;

    LowreyAudioProcessor& proc;
    int baseW = 0, baseH = 0;
    int texH = 0;
    // the console's scale from before the Symphonizer plate came or went, until the window is resized by hand
    float plateScale = 0.0f;
    yup::uint32 plateSince = 0;
    int plateFrames = 0;
    // SIZE: what the DAW was asked for and the size from before, until it has answered (Ardour gives the old size back once)
    float askedScale = 0.0f;
    yup::Size<float> askedFrom;
    yup::uint32 askedSince = 0;
    int askedAgain = 0;
    // In the browser the page decides the canvas size and stretches it to fill the page (owner, 2026-12-22:
    // "desativando o symphonizer, o resto estica"): a section switched there keeps the console's scale and
    // its top, and the window its size, until the page is resized
    float heldScale = 0.0f;
    yup::Size<float> heldSize;
    float heldTop = 0.0f;   // the textures' height: the tallest the console gets (every plate shown), cropped to baseH
    Surface surface;
    Background background { *this };
    Display display { *this };
    VuMeter vuUpper { *this, 0 }, vuLower { *this, 1 };
    Bubble bubble;
    bool texturesShown = false;
    int testScaleTicks = -1;   // tests only: SSO25_TEST_SCALE makes the window change its size like the Size menu
    bool testScreenPos = false; // tests only: SSO25_TEST_SCREENPOS prints the window's and the mouse's screen positions
    int testScreenTicks = 0;
    // This window's own copies of the wood and metal. Drawing an image keeps a GPU texture inside
    // it, made on this window's GPU device: the shared images must never be drawn directly, or a
    // window opened later (or another instance) would draw a texture of a device that is gone.
    yup::Image woodImage, metalImage, walnutImage[4];

    std::vector<std::unique_ptr<TabButton>> tabs;
    DrawbarControl drawbars[lowrey::kNumDrawbars];
    yup::Rectangle<float> drawbarWell;     // empty where the flutes are tabs
    std::vector<Control*> panelControls;   // every button, switch and fader (wire), the tabs apart
    Group stock[kNumGroups];            // every group of tabs, by name; the arrangement picks and places them
    std::vector<Section> sections;
    yup::Rectangle<float> panelUpper, keySlipArea, pedalRail, lcdArea, brandArea, woodArea, brassPlate;

    Piston prevButton   { yup::String::fromUTF8 ("\xe2\x97\x80"), Piston::Black };
    Piston nextButton   { yup::String::fromUTF8 ("\xe2\x96\xb6"), Piston::Black };
    Piston saveButton   { "SAVE", Piston::Black };
    Piston loadButton   { "LOAD", Piston::Black };
    Piston glideButton  { "GLIDE", Piston::Bordo };
    Piston wowSwitch    { "WOW", Piston::Bordo };
    Piston harpButton   { "HARP", Piston::Bordo };
    Piston splitButton  { "SPLIT", Piston::Black };
    Piston symphButton  { "SYMPH", Piston::Black };
    // each beside what it sets (owner, 2026-12-24): the Golden Harp's speed after HARP, on the top strip; the
    // Multi-Channel Chorus's under its rocker
    Fader harpSpeedFader, chorusSpeedFader;
    // the Wow Wow's own faders, after its rockers (back on 2026-12-24)
    Fader wowAttackFader, wowDecayFader, wowVolumeFader;
    Painter tabShadows, plateNames, organSwitch;
    // the String Symphonizer (after the Lowrey "Brass and String Symphonizer"), with the Freeman's own controls
    // (2026-12-22): Cancel (the organ on the strings' manual), Low, High, Ensemble, Touch Vibrato, Cancel Preset
    Piston strLamps[6] { { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black },
                         { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black } };
    Fader strBassFader, strTrebleFader, strSustainFader, strVolumeFader, strAnimFader, strBalanceFader, strReverbFader,
          strVolumeLowerFader, strVolumePedalFader;
    Piston strBassKey { "", Piston::Black };   // the MX-1's Double Bass 16' on the pedals
    Piston strModelButton { "MODEL", Piston::Black };   // whose strings: a field that opens a menu
    void showStringsMenu();
    Piston aocButton { "HARMONY", Piston::Black };    // the AOC's kinds: a field that opens a menu
    Piston outputButton { "MODE", Piston::Black };   // which Leslie, STEREO or LINE: a field that opens a menu
    void showOutputMenu();
    void showAocMenu();
    Piston ensembleButton { "ENSEMBLE", Piston::Black };   // whose circuit the Ensemble is, beside its rockers
    void showEnsembleMenu();
    bool electronicRotor() const { return proc.getPlain (lowrey::kParamMX1Trem) >= 0.5f; }   // on Stereo: the MX-1's
    int leslieMode() const { return (int) std::lround (proc.getPlain (lowrey::kParamLeslieExt)); }
    void chooseStrings (int model, int set);
    Piston strManualKeys[2] { { "", Piston::Black }, { "", Piston::Black } };   // the strings play the LOWER or the UPPER manual
    // the D575 Choir (owner, 2026-12-22): Upper Choir, Lower Choir, Solo Voice, the volume and the vowel of the moment
    Piston choirLamps[3] { { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black } };
    Fader choirVolumeFader;
    VowelBoard choirVowels;
    int choirVowelShown = -1, choirHeldShown = -1;
    // the Symphonizer synthesizer (owner, 2026-12-22): its faders and its lit keys
    Fader synthFaders[lowrey::kNumSynthFaders];
    Fader synthBreathFader, synthFilteredFader, synthExtraFaders[lowrey::kNumSynthExtraFaders];   // the filter's level, and the MX-1's sounds beside it (2027-01-02)
    Piston synthWaveKeys[3] { { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black } };
    Piston synthTypeKeys[4] { { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black } };   // LOW 12 dB, BAND, HIGH, LOW 24 dB
    Piston synthManualKeys[3] { { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black } };
    Piston synthEnsKey { "", Piston::Black }, synthSoloKey { "", Piston::Black }, synthCancelKey { "", Piston::Black };
    // the MX-1's Solo Symphonizer (2027-01-02): a second synthesizer beside it
    Fader soloFaders[lowrey::kNumSoloFaders];
    Piston soloOnKey { "", Piston::Black };
    Piston soloWaveKeys[3] { { "", Piston::Black }, { "", Piston::Black }, { "", Piston::Black } };
    Piston soloManualKeys[2] { { "", Piston::Black }, { "", Piston::Black } };
    // the plate's blocks, one instrument each: strings, Choir, Solo above; Orchestral and Custom below
    static constexpr int kNumPlateBlocks = 5;
    yup::Rectangle<float> plateBlock[kNumPlateBlocks];
    std::vector<Fader*> plateSlides;                       // and the light their tips throw on the metal
    yup::Point<float> shownTips[64];
    void paintTipGlow (yup::Graphics&, yup::Point<float> tip, yup::Color colour) const;
    std::vector<Piston*> plateKeys;                        // its lit keys, and the light they throw round them
    Painter keyGlow;
    yup::uint64 shownGlow = 0;
    void paintKeyGlow (yup::Graphics&);
    std::vector<yup::Component*> plateControls();         // everything that comes and goes with the plate
    int stringFace = -1;                        // the strings' face laid out: 0 Freeman, 1 Symphonic Strings
    bool symStrings() const;                    // the Symphonic Strings (H25-4 / D575) rather than the Freeman
    bool symphShown() const;
    void hidePlate();
    bool mx1Stops = false;                    // laid out with the MX-1's 16' reeds in the Solo tabs' room
    bool shownWow = false;                    // the pedal plays the wah (while WOW is on)
    int panelOf = 0;                          // the organ whose panel is shown: 0 black metal, 1 wood, 2 gloss black and aluminium (the MX-1, 2027-01-02)
    bool onAlloy (yup::Rectangle<float> place) const;
    std::vector<yup::Rectangle<float>> alloyBands() const;
    yup::Image brushedImage;
    bool placesChanged = false;               // the layout moved things: what is printed dark on the aluminium is asked again
    bool woodPanel = false;                   // the H25R plays: its panel is of wood (owner, 2026-12-31)
    void dressPanel();
    void nameFlutes();
    yup::String shownName (const yup::AudioParameter&) const;   // a parameter's, in the chosen organ's words
    int shownPlate = -1;                      // the Symphonizer model parameter
    void applyPlateFace();
    static yup::Color stringLampColour (bool symphonic, int i);                      // shows the chosen face's controls, places the H25-4's
    Piston sizeButton   { "SIZE", Piston::Black };
    Piston layoutButton { "LAYOUT", Piston::Black };
    Piston organKeys[LowreyAudioProcessor::kNumOrgans] { { "SSO-25", Piston::Black }, { "H25R", Piston::Black }, { "MX-1", Piston::Black } };   // which organ plays
    Piston limiterButton { "LIMITER", Piston::Black };
    Piston syncButton   { "SYNC", Piston::Black };
    Fader masterFader, expressionFader, wowPedalFader, driveFader, repeatFader;
    Fader sustainFader, percussFader;         // the MX-1's two, shown with it

    yup::FileChooser::Ptr chooser;
    yup::String lcdMessage;
    yup::uint32 lcdMessageUntil = 0;
    bool showingLearn = false;
    void paintPlateNames (yup::Graphics&);
    void paintBrassPlate (yup::Graphics&);   // the display row under a point of the display (0 = title bar)

    void showSplitMenu();
    void addChannelsMenu (Menu& m);
    yup::String channelsText() const;
    void moveSplit (int semitones);
    yup::StringArray lastLcd;
    yup::String lastLcdMessage;   // the message the text above was made with
    unsigned lcdTick = 0;

    // The help balloon comes when the pointer has rested on a control for kHelpWaitMs, or sooner on
    // the way from one whose balloon was open. A press puts it away until the pointer leaves. A
    // finger does not rest on a control: on a touch screen the menu of a long press offers it.
    yup::Component* hovered = nullptr;     // under the pointer
    yup::Component* lastTouched = nullptr; // a finger's last one (its menu offers the balloon)
    const char* hoveredHelp = nullptr;     // its text's name in HelpTexts.h
    yup::uint32 hoverSince = 0, hoverWait = 0, helpSeenAt = 0;
    bool helpMuted = false, pressUnderWay = false, noticeShown = false;
    yup::uint32 touchHelpUntil = 0;        // the balloon a finger asked for stays until then
    yup::String noticeText;
    yup::uint32 noticeUntil = 0;

    int sweep = -1;
    bool sweepRockers = false;
    double lastFrame = 0.0;
    std::map<int, int> heldNotes; // computer keyboard (standalone): key code -> note

    YUP_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowreyAudioProcessorEditor)
};
