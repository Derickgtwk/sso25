#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

// A stop tab or rocker tab, drawn like the panel of sketch B v3.
class TabButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    TabButton (const lowrey::TabDef& d, bool isRocker, bool isEffect) : def (d), rocker (isRocker), effect (isEffect)
    {
        setRepaintsOnMouseActivity (true);
        setTitle (juce::String (d.name).replace ("-", "") + " " + d.foot);
    }

    std::function<int()> getState;    // 0 = up / off, 1 = down / on, 2 = second "on" state (Accomp Med.)
    std::function<void()> onClick;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }

    int lastState = -1;

private:
    const lowrey::TabDef& def;
    bool rocker, effect;
};

// A round-cornered piston for the preset box and the glide switch.
class Piston : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum Style { Ivory, Bordo, Black };
    Piston (juce::String t, Style s) : text (std::move (t)), style (s) { setRepaintsOnMouseActivity (true); }

    std::function<void()> onClick, onPress, onRelease;
    bool highlighted = false;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onPress) onPress(); repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (onRelease) onRelease();
        if (e.mouseWasClicked() && onClick) onClick();
        repaint();
    }

private:
    juce::String text;
    Style style;
};

class LowreyAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LowreyAudioProcessorEditor (LowreyAudioProcessor&);
    ~LowreyAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override {}

private:
    struct Group   { juce::String label; std::vector<TabButton*> tabs; juce::Rectangle<int> rail; };
    struct Section { juce::String silk; std::vector<Group> groups; juce::Rectangle<int> area; };

    void timerCallback() override;
    void buildTabs();
    void layout();
    int groupWidth (const Group& g) const;
    void setPlain (const juce::String& id, float plain);
    float getPlain (const juce::String& id) const;
    juce::String lcdLine (int which) const;

    LowreyAudioProcessor& proc;

    std::vector<std::unique_ptr<TabButton>> tabs;
    Section swell, effects, great, vibGlide, controls;
    juce::Rectangle<int> panelUpper, panelLower, presetArea, lcdArea, brandArea, presetBox;

    std::vector<std::unique_ptr<Piston>> pistons; // 1..8, 0, SET
    Piston glideButton { "GLIDE", Piston::Black };
    juce::TooltipWindow tooltipWindow { this, 600 };
    bool setMode = false;
    juce::String lcdMessage;

    juce::Slider masterKnob, expressionSlider;
    juce::Label masterLabel, expressionLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAttach, expressionAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowreyAudioProcessorEditor)
};
