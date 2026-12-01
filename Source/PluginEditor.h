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

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onPress) onPress(); }
    void mouseDrag (const juce::MouseEvent& e) override { if (onDrag) onDrag (e); }
    void mouseUp (const juce::MouseEvent&) override { if (onRelease) onRelease(); }

    bool isRocker() const noexcept { return rocker; }
    int lastState = -1;

private:
    void paintTablet (juce::Graphics&, int mode);    // stop rows: long thin tablets
    void paintTilt (juce::Graphics&, bool on);        // plain rocker (chunky)
    void paintSeesaw (juce::Graphics&, int pressed); // -1 level, 0 upper half in, 1 lower half in
    void paintLabel (juce::Graphics&, juce::Rectangle<float> face, int state);

    const lowrey::TabDef& def;
    bool rocker, effect, great;
    float age = 0.0f;           // ivory yellowing, different on every tab
    juce::uint32 seed = 0;
};

// A piston for the memories, SET, the glide switch and the size menu.
// It fires on mouse down and has a small jewel lamp.
class Piston : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum Style { Ivory, Bordo, Black };
    Piston (juce::String t, Style s, bool lamp) : text (std::move (t)), style (s), hasLamp (lamp) { setRepaintsOnMouseActivity (true); }

    std::function<void()> onPress, onRelease;
    bool lit = false, litRed = false;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onPress) onPress(); repaint(); }
    void mouseUp (const juce::MouseEvent&) override { if (onRelease) onRelease(); repaint(); }

private:
    juce::String text;
    Style style;
    bool hasLamp;
};

class LowreyAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer, private juce::ChangeListener
{
public:
    explicit LowreyAudioProcessorEditor (LowreyAudioProcessor&);
    ~LowreyAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    void setScale (float scale);
    float getScale() const noexcept { return baseW > 0 ? (float) getWidth() / (float) baseW : 1.0f; }
    juce::Point<int> getBaseSize() const noexcept { return { baseW, baseH }; }
    void prepareWoodNow(); // renders the wood on this thread (snapshots and tests)

    static constexpr float kMinScale = 0.6f, kMaxScale = 2.5f;

private:
    struct Group   { juce::String label; std::vector<TabButton*> tabs; juce::Rectangle<int> rail; };
    struct Section { juce::String silk; std::vector<Group> groups; juce::Rectangle<int> area; };

    // Everything is laid out once at the base size inside the surface; the editor scales it.
    struct Surface : public juce::Component
    {
        explicit Surface (LowreyAudioProcessorEditor& e) : owner (e) { setOpaque (true); }
        void paint (juce::Graphics& g) override { owner.paintSurface (g); }
        LowreyAudioProcessorEditor& owner;
    };

    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { surface.repaint(); }
    void paintSurface (juce::Graphics&);
    void paintDisplay (juce::Graphics&);
    void buildTabs();
    void layout();
    int groupWidth (const Group& g) const;
    void setPlain (const juce::String& id, float plain);
    float getPlain (const juce::String& id) const;
    juce::String lcdLine (int which) const;
    juce::StringArray lcdText() const;
    void pressPiston (int number);
    void toggleSet();
    void showSizeMenu();
    float defaultScale() const;

    LowreyAudioProcessor& proc;
    skin::LookAndFeel lnf;                                // declared first: destroyed after the components
    juce::SharedResourcePointer<skin::WoodCache> wood;
    Surface surface { *this };
    int baseW = 0, baseH = 0;

    std::vector<std::unique_ptr<TabButton>> tabs;
    Section swell, effects, great, vibGlide, controls;
    juce::Rectangle<int> panelUpper, panelLower, presetArea, lcdArea, brandArea, presetBox, expressionLabel, masterLabel;

    std::vector<std::unique_ptr<Piston>> pistons; // 1..8, 0, SET
    Piston glideButton { "GLIDE", Piston::Black, false };
    Piston sizeButton  { "SIZE", Piston::Black, false };
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;
    bool setMode = false;
    juce::String lcdMessage;
    juce::StringArray lastLcd;

    int sweep = -1;           // while dragging across tabs: -1 none, 0 switch off, 1 switch on
    bool sweepRockers = false;

    juce::Slider masterKnob, expressionSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAttach, expressionAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowreyAudioProcessorEditor)
};
