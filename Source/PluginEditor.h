#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Skin.h"

// A stop tab or rocker tab, drawn like the plastic tablets of the real console.
// It acts on mouse down, and a drag across neighbouring tabs sets them the same way.
class TabButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    TabButton (const lowrey::TabDef& d, bool isRocker, bool isEffect, bool isGreat);

    std::function<int()> getState;         // 0 = up / off, 1 = down / on, 2 = second "on" state (Accomp Med.)
    std::function<void()> onPress;         // mouse down
    std::function<void (bool)> setOn;      // plain two-state tabs only: lets a sweep set them
    std::function<void (const juce::MouseEvent&)> onDrag;
    std::function<void()> onRelease;
    std::function<void()> onMenu;          // right-click (Ctrl-click on a Mac): MIDI learn and the DAW's menu

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override
    {
        menuClick = e.mods.isPopupMenu();
        if (menuClick) { if (onMenu) onMenu(); }
        else if (onPress) onPress();
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! menuClick && onDrag) onDrag (e); }
    void mouseUp (const juce::MouseEvent&) override { if (! menuClick && onRelease) onRelease(); menuClick = false; }

    bool isRocker() const noexcept { return rocker; }
    int lastState = -1;
    juce::String paramID;                  // the parameter this tab drives

private:
    void paintTablet (juce::Graphics&, int mode);    // stop rows: long thin tablets
    void paintRocker (juce::Graphics&, int mode);     // rocker rows: 0 upper end in, 1 lower end in
    void paintLabel (juce::Graphics&, juce::Rectangle<float> face, int state);

    const lowrey::TabDef& def;
    bool rocker, effect, great, menuClick = false;
    float age = 0.0f;           // ivory yellowing, different on every tab
    juce::uint32 seed = 0;
};

// A piston for the preset buttons, the glide switch and the size menu. It fires on mouse down.
class Piston : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum Style { Ivory, Bordo, Black };
    Piston (juce::String t, Style s) : text (std::move (t)), style (s)
    {
        setRepaintsOnMouseActivity (true);
        setBufferedToImage (true); // redrawn only when it changes
    }

    std::function<void()> onPress, onRelease;
    std::function<void()> onMenu;          // if set, a right-click opens it instead of pressing

    // a latching piston (CLEAN) stays pressed in, with its legend lit, while its switch is on
    void setLatched (bool l) { if (l != latched) { latched = l; repaint(); } }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override
    {
        menuClick = onMenu != nullptr && e.mods.isPopupMenu();
        if (menuClick) onMenu(); else if (onPress) onPress();
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { if (! menuClick && onRelease) onRelease(); menuClick = false; repaint(); }

private:
    juce::String text;
    Style style;
    bool menuClick = false;
    bool latched = false;
};

// A slider whose right-click opens the parameter menu instead of moving it.
class ParamSlider : public juce::Slider
{
public:
    std::function<void()> onMenu;
    void mouseDown (const juce::MouseEvent& e) override
    {
        menuClick = onMenu != nullptr && e.mods.isPopupMenu();
        if (menuClick) onMenu(); else juce::Slider::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! menuClick) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (! menuClick) juce::Slider::mouseUp (e); menuClick = false; }

private:
    bool menuClick = false;
};

class LowreyAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer, private juce::ChangeListener
{
public:
    explicit LowreyAudioProcessorEditor (LowreyAudioProcessor&);
    ~LowreyAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    int getControlParameterIndex (juce::Component&) override; // lets the DAW know which parameter is under the mouse

    void setScale (float scale);
    float getScale() const noexcept { return baseW > 0 ? (float) getWidth() / (float) baseW : 1.0f; }
    juce::Point<int> getBaseSize() const noexcept { return { baseW, baseH }; }
    void prepareTexturesNow(); // renders the wood and metal on this thread (snapshots and tests)

    static constexpr float kMinScale = 0.6f, kMaxScale = 2.5f;

private:
    struct Group   { juce::String label; std::vector<TabButton*> tabs; juce::Rectangle<int> rail; };
    struct Section { juce::String silk; std::vector<Group> groups; juce::Rectangle<int> area; };

    // Everything is laid out once at the base size inside the surface; the editor scales it.
    struct Surface : public juce::Component
    {
        explicit Surface (LowreyAudioProcessorEditor& e) : owner (e) { setOpaque (true); }
        void paint (juce::Graphics& g) override { owner.paintSurface (g); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) owner.showGlobalMenu();
            else if (owner.lcdArea.contains (e.getPosition())) owner.showPresetMenu (false); // the preset name opens the list
        }
        LowreyAudioProcessorEditor& owner;
    };

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { background = {}; surface.repaint(); } // the textures are ready
    void paintSurface (juce::Graphics&);
    void paintBackground (juce::Graphics&);
    void paintDisplay (juce::Graphics&);
    void buildTabs();
    void layout();
    int groupWidth (const Group& g) const;
    void setPlain (const juce::String& id, float plain);
    float getPlain (const juce::String& id) const;
    juce::String lcdLine (int which) const;
    juce::StringArray lcdText() const;
    void showPresetMenu (bool fromButton);
    void saveCurrentPreset();               // overwrites a user preset, else asks for a file
    void savePresetAs();
    void loadPresetFromFile();
    void deleteCurrentPreset();
    void presetDone (bool ok, const juce::String& what, const juce::String& error);
    void showSizeMenu();
    void showParamMenu (const juce::String& paramID);
    void showGlobalMenu();
    void showLcdMessage (const juce::String& text, int forMs = 0); // 0 = until the next message
    void stepPreset (int delta);            // the arrow pistons and the arrow keys
    float defaultScale() const;

    LowreyAudioProcessor& proc;
    skin::LookAndFeel lnf;                                // declared first: destroyed after the components
    juce::SharedResourcePointer<skin::TextureCache> textures;
    Surface surface { *this };
    int baseW = 0, baseH = 0;

    // Everything on the surface that does not change (wood, panels, lettering, the preset box) is
    // drawn once into this image at the screen's pixel scale; a repaint copies it. Drawing it all
    // took about 40 ms, even for a repaint of one tab, and longer where software images have to
    // be sent to the graphics card on every paint (Direct2D on Windows).
    juce::Image background;
    float backgroundScale = 0.0f;
    bool backgroundHasWood = false;

    std::vector<std::unique_ptr<TabButton>> tabs;
    Section swell, effects, great, vibGlide, controls;
    juce::Rectangle<int> panelUpper, panelLower, presetArea, lcdArea, brandArea, presetBox, expressionLabel, masterLabel;

    Piston prevButton   { juce::String::fromUTF8 ("\xe2\x97\x84"), Piston::Ivory };  // left pointer
    Piston nextButton   { juce::String::fromUTF8 ("\xe2\x96\xba"), Piston::Ivory };  // right pointer
    Piston browseButton { juce::String::fromUTF8 ("BROWSE \xe2\x96\xbc"), Piston::Black };
    Piston saveButton   { "SAVE", Piston::Bordo };
    Piston loadButton   { "LOAD", Piston::Black };
    Piston glideButton  { "GLIDE", Piston::Black };
    Piston sizeButton   { "SIZE", Piston::Black };
    Piston cleanButton  { "CLEAN", Piston::Black };
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String lcdMessage;
    juce::uint32 lcdMessageUntil = 0;     // 0 = the message stays
    bool showingLearn = false;
    juce::StringArray lastLcd;

    int sweep = -1;           // while dragging across tabs: -1 none, 0 switch off, 1 switch on
    bool sweepRockers = false;

    ParamSlider masterKnob, expressionSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAttach, expressionAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowreyAudioProcessorEditor)
};
