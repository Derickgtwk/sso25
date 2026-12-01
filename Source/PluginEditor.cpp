#include "PluginEditor.h"

using namespace lowrey;

namespace colours
{
const juce::Colour page   (0xff1a1714);
const juce::Colour panel  (0xff0e0d0c);
const juce::Colour silk   (0xff8d8579);
const juce::Colour silkLine (0xff2e2a26);
const juce::Colour ivory1 (0xfff6f1e4), ivory2 (0xffdcd3bf), ivoryInk (0xff1b1814);
const juce::Colour bordo1 (0xff86202c), bordo2 (0xff5a1019), bordoInk (0xfff3e6e6);
const juce::Colour black1 (0xff2c2a28), black2 (0xff0b0a0a), blackInk (0xffefeae0);
const juce::Colour slate1 (0xff46505c), slate2 (0xff1e242b), slateInk (0xffe8edf2);
const juce::Colour wood1  (0xffc08a52), wood2 (0xffa5713e), wood3 (0xff8a5a2e);
const juce::Colour lcdBg  (0xff140c04), lcd (0xffffb347), lcdDim (0xff7a5224);
const juce::Colour fxInk  (0xff7d1a22);
const juce::Colour brandInk (0xff3a2410);
} // namespace colours

namespace dims
{
constexpr int stopW = 50, stopH = 80, rockW = 52, rockH = 62;
constexpr int railGap = 3, railPadX = 4, railPadTop = 3, railPadBottom = 7;
constexpr int groupGap = 10, rowGap = 16, silkH = 14, footH = 14, colGap = 18;
constexpr int panelPadX = 16, panelPadTop = 12, panelPadBottom = 16;
constexpr int frameX = 14, frameTop = 12, brandH = 28, frameBottom = 14;
} // namespace dims

static juce::Font tabFont (float h, bool bold = true)
{
    return juce::Font (juce::FontOptions().withHeight (h).withStyle (bold ? "Bold" : "Regular"));
}

// ===================================================================================== TabButton

void TabButton::paint (juce::Graphics& g)
{
    using namespace colours;
    const int state = getState ? getState() : 0;
    const bool down = state > 0;
    auto b = getLocalBounds().toFloat();

    juce::Colour c1, c2, ink;
    switch (def.colour)
    {
        case TabColour::Ivory: c1 = ivory1; c2 = ivory2; ink = effect ? fxInk : ivoryInk; break;
        case TabColour::Bordo: c1 = bordo1; c2 = bordo2; ink = bordoInk; break;
        case TabColour::Black: c1 = black1; c2 = black2; ink = blackInk; break;
        case TabColour::Slate: c1 = slate1; c2 = slate2; ink = slateInk; break;
    }

    if (! rocker)
    {
        // stop tab: drops 4 px and darkens when on
        auto body = b.withTrimmedBottom (4.0f);
        if (down) body = body.translated (0.0f, 4.0f);
        else
        {
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (body.translated (0.0f, 3.0f), 3.0f);
        }
        juce::ColourGradient grad (c1, 0, body.getY(), c2, 0, body.getBottom(), false);
        if (down) grad.multiplyOpacity (1.0f);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (body, 3.0f);
        if (down)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.45f), 0, body.getY(),
                                                     juce::Colours::transparentBlack, 0, body.getY() + 14.0f, false));
            g.fillRoundedRectangle (body, 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.12f));
            g.fillRoundedRectangle (body, 3.0f);
        }
        else
        {
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.drawHorizontalLine ((int) body.getY() + 1, body.getX() + 2, body.getRight() - 2);
        }
        if (isMouseOver()) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (body, 3.0f); }

        // text
        auto area = body.reduced (2.0f, 5.0f);
        g.setColour (ink);
        const bool two = *def.up != 0;
        const float fs = 9.8f;
        if (two)
        {
            // Accomp 8' has three states (0 off, 1 Soft, 2 Med.); the others light the upper word when up
            const bool threeState = juce::String (def.id) == "gr_accomp8";
            const bool upLit = threeState ? state == 1 : state == 0;
            const bool med = threeState ? state == 2 : state == 1;
            g.setFont (tabFont (fs * 0.85f));
            g.setColour (ink.withAlpha (upLit ? 1.0f : 0.35f));
            g.drawFittedText (def.up, area.removeFromTop (11).toNearestInt(), juce::Justification::centred, 1);
            g.setColour (ink.withAlpha (med ? 1.0f : 0.35f));
            g.drawFittedText (def.dn, area.removeFromBottom (11).toNearestInt(), juce::Justification::centred, 1);
            g.setColour (ink);
        }
        if (*def.sub != 0)
        {
            g.setFont (tabFont (fs * 0.78f, false));
            g.setColour (ink.withAlpha (0.8f));
            g.drawFittedText (def.sub, area.removeFromBottom (20).toNearestInt(), juce::Justification::centredBottom, 2, 0.8f);
            g.setColour (ink);
        }

        juce::String name (def.name);
        juce::StringArray lines;
        if (name.contains ("-") && juce::GlyphArrangement::getStringWidth (tabFont (fs), name.removeCharacters ("-")) > area.getWidth())
        {
            lines.add (name.upToFirstOccurrenceOf ("-", true, false));
            lines.add (name.fromFirstOccurrenceOf ("-", false, false));
        }
        else if (! name.contains ("-") && juce::GlyphArrangement::getStringWidth (tabFont (fs), name) > area.getWidth() && name.contains (" "))
        {
            lines.add (name.upToLastOccurrenceOf (" ", false, false));
            lines.add (name.fromLastOccurrenceOf (" ", false, false));
        }
        else lines.add (name.removeCharacters ("-"));

        g.setFont (tabFont (fs));
        auto textArea = area.removeFromTop (12.0f * (float) juce::jmax (2, lines.size()));
        auto nameArea = textArea.removeFromTop (12.0f * (float) lines.size());
        for (auto& l : lines)
            g.drawFittedText (l.toUpperCase(), nameArea.removeFromTop (12.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        if (*def.foot != 0)
        {
            g.setFont (tabFont (fs * 0.95f, false));
            g.setColour (ink.withAlpha (0.85f));
            g.drawFittedText (def.foot, area.removeFromTop (12.0f).toNearestInt(), juce::Justification::centredTop, 1, 0.6f);
        }
    }
    else
    {
        // rocker tab: a seesaw between the upper and lower word
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (b.withTrimmedBottom (1.0f).translated (0.0f, 3.0f), 3.0f);
        auto body = b.withTrimmedBottom (4.0f);
        juce::ColourGradient grad (c1, 0, body.getY(), c1, 0, body.getBottom(), false);
        grad.addColour (0.5, c2);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (body, 3.0f);
        auto shade = down ? body.withHeight (14.0f) : body.withTrimmedTop (body.getHeight() - 14.0f);
        g.setColour (juce::Colours::black.withAlpha (0.38f));
        g.fillRoundedRectangle (shade, 3.0f);
        if (isMouseOver()) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (body, 3.0f); }

        auto area = body.reduced (2.0f, 4.0f);
        const float fs = 8.6f;
        const bool two = *def.up != 0;
        if (two)
        {
            g.setFont (tabFont (fs * 0.9f));
            g.setColour (ink.withAlpha (down ? 0.35f : 1.0f));
            g.drawFittedText (juce::String (def.up).toUpperCase(), area.removeFromTop (10).toNearestInt(), juce::Justification::centred, 1, 0.7f);
            g.setColour (ink.withAlpha (down ? 1.0f : 0.35f));
            g.drawFittedText (juce::String (def.dn).toUpperCase(), area.removeFromBottom (10).toNearestInt(), juce::Justification::centred, 1, 0.7f);
        }
        g.setFont (tabFont (fs));
        g.setColour (ink.withAlpha (two || down ? 1.0f : 0.75f));
        g.drawFittedText (juce::String (def.name).toUpperCase(), area.toNearestInt(), juce::Justification::centred, 4, 0.7f);
    }
}

// ===================================================================================== Piston

void Piston::paint (juce::Graphics& g)
{
    using namespace colours;
    auto b = getLocalBounds().toFloat().reduced (2.0f).withTrimmedBottom (2.0f);
    const bool pressed = isMouseButtonDown();
    if (pressed) b = b.translated (0.0f, 2.0f);
    else { g.setColour (juce::Colours::black); g.fillRoundedRectangle (b.translated (0.0f, 2.0f), 4.0f); }

    juce::Colour c1 = ivory1, c2 = ivory2, ink = ivoryInk;
    if (style == Bordo) { c1 = bordo1; c2 = bordo2; ink = bordoInk; }
    if (style == Black) { c1 = black1; c2 = black2; ink = highlighted ? lcd : blackInk; }
    g.setGradientFill (juce::ColourGradient (c1, 0, b.getY(), c2, 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 4.0f);
    if (highlighted)
    {
        g.setColour (lcd);
        g.drawRoundedRectangle (b.expanded (1.0f), 4.0f, 2.0f);
    }
    g.setColour (ink);
    g.setFont (tabFont (text.length() > 2 ? 10.0f : 12.0f));
    g.drawFittedText (text, b.toNearestInt(), juce::Justification::centred, 1);
}

// ===================================================================================== Editor

LowreyAudioProcessorEditor::LowreyAudioProcessorEditor (LowreyAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    buildTabs();

    for (int n : { 1, 2, 3, 4, 5, 6, 7, 8, 0 })
    {
        auto pi = std::make_unique<Piston> (juce::String (n), n == 0 ? Piston::Bordo : Piston::Ivory);
        pi->onClick = [this, n]
        {
            if (n == 0) { proc.recallPreset (0); lcdMessage = "CANCEL - all off"; setMode = false; }
            else if (setMode)
            {
                proc.storePreset (n);
                lcdMessage = "MEM " + juce::String (n) + " stored";
                setMode = false;
            }
            else if (! proc.getPreset (n).used)
                lcdMessage = "MEM " + juce::String (n) + " empty: use SET + " + juce::String (n);
            else { proc.recallPreset (n); lcdMessage = {}; }
            timerCallback();
        };
        pi->setTooltip (n == 0 ? juce::String ("Cancel: all tabs off.")
                               : "Memory " + juce::String (n) + ": click to recall. To store the current tabs here, press SET, then "
                                     + juce::String (n) + ".");
        addAndMakeVisible (*pi);
        pistons.push_back (std::move (pi));
    }
    auto set = std::make_unique<Piston> ("SET", Piston::Black);
    set->onClick = [this]
    {
        setMode = ! setMode;
        lcdMessage = setMode ? "SET - pick 1-8 to store" : "";
        timerCallback();
    };
    set->setTooltip ("Store: press SET, then a piston 1-8 to save the current tabs in it. Saved with the DAW project.");
    addAndMakeVisible (*set);
    pistons.push_back (std::move (set));

    glideButton.onPress   = [this] { setPlain (kParamGlide, 1.0f); };
    glideButton.onRelease = [this] { setPlain (kParamGlide, 0.0f); };
    glideButton.setTooltip ("Glide switch (toe switch). Also MIDI CC 64.");
    addAndMakeVisible (glideButton);

    masterKnob.setSliderStyle (juce::Slider::LinearHorizontal);
    masterKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    masterKnob.setColour (juce::Slider::trackColourId, colours::brandInk);
    masterKnob.setColour (juce::Slider::backgroundColourId, colours::wood3);
    masterKnob.setColour (juce::Slider::thumbColourId, colours::ivory1);
    addAndMakeVisible (masterKnob);
    masterAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, kParamMaster, masterKnob);

    expressionSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    expressionSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    expressionSlider.setColour (juce::Slider::trackColourId, colours::brandInk);
    expressionSlider.setColour (juce::Slider::backgroundColourId, colours::wood3);
    expressionSlider.setColour (juce::Slider::thumbColourId, colours::ivory1);
    addAndMakeVisible (expressionSlider);
    expressionAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, kParamExpression, expressionSlider);

    for (auto* l : { &masterLabel, &expressionLabel })
    {
        l->setFont (tabFont (10.0f));
        l->setColour (juce::Label::textColourId, colours::brandInk);
        l->setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (*l);
    }
    masterLabel.setText ("MASTER", juce::dontSendNotification);
    expressionLabel.setText ("EXPRESSION", juce::dontSendNotification);

    layout();
    startTimerHz (20);
}

LowreyAudioProcessorEditor::~LowreyAudioProcessorEditor() { stopTimer(); }

void LowreyAudioProcessorEditor::setPlain (const juce::String& id, float plain)
{
    if (auto* p = proc.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (plain));
        p->endChangeGesture();
    }
}

float LowreyAudioProcessorEditor::getPlain (const juce::String& id) const
{
    if (auto* v = proc.apvts.getRawParameterValue (id)) return v->load();
    return 0.0f;
}

void LowreyAudioProcessorEditor::buildTabs()
{
    auto add = [this] (const TabDef& d, bool rocker, bool fx) -> TabButton*
    {
        auto t = std::make_unique<TabButton> (d, rocker, fx);
        const juce::String id (d.id);
        auto* raw = t.get();

        if (id == "gr_accomp8")
        {
            // three states: Off -> Soft -> Med. -> Off
            t->getState = [this] { return (int) std::lround (getPlain ("gr_accomp8")); };
            t->onClick  = [this] { setPlain ("gr_accomp8", (float) (((int) std::lround (getPlain ("gr_accomp8")) + 1) % 3)); proc.clearCurrentPreset(); };
            t->setTooltip ("Accomp 8': click cycles Off, Soft, Med.");
        }
        else if (id == "ped_soft" || id == "ped_med" || id == "ped_full")
        {
            const int idx = id == "ped_soft" ? 0 : (id == "ped_med" ? 1 : 2);
            t->getState = [this, idx] { return (int) std::lround (getPlain (kParamPedLevel)) == idx ? 1 : 0; };
            t->onClick  = [this, idx] { setPlain (kParamPedLevel, (float) idx); proc.clearCurrentPreset(); };
        }
        else
        {
            t->getState = [this, id] { return getPlain (id) > 0.5f ? 1 : 0; };
            t->onClick  = [this, id] { setPlain (id, getPlain (id) > 0.5f ? 0.0f : 1.0f); proc.clearCurrentPreset(); };
            if (id.startsWith ("sw_solo") || id.startsWith ("gr_solo"))
                t->setTooltip ("Solo: no tone of its own. Raises the other tabs of its group by 8 dB.");
            else if (id == "sw_tonecolor")
                t->setTooltip ("Tone Color 2 2/3': sounds only while Quint 5 1/3' is on.");
            else if (*d.sub != 0)
                t->setTooltip (juce::String ("Switches on: ") + d.sub);
        }
        addAndMakeVisible (*t);
        tabs.push_back (std::move (t));
        return raw;
    };

    auto group = [&] (const char* label, const TabDef* defs, int from, int to, bool rocker, bool fx)
    {
        Group g; g.label = juce::CharPointer_UTF8 (label);
        for (int i = from; i < to; ++i) g.tabs.push_back (add (defs[i], rocker, fx));
        return g;
    };

    swell.silk = "SWELL";
    swell.groups = { group ("16'", kSwellTabs, 0, 4, false, false), group ("8'", kSwellTabs, 4, 11, false, false),
                     group ("4'", kSwellTabs, 11, 14, false, false), group ("2'", kSwellTabs, 14, 16, false, false),
                     group ("MUTATIONS", kSwellTabs, 16, 19, false, false) };
    effects.silk = "SPECIAL EFFECTS";
    effects.groups = { group ("SUSTAIN / ATTACK", kEffectTabs, 0, 3, false, true), group ("EFFECT VOICES", kEffectTabs, 3, 9, false, true) };
    great.silk = "GREAT";
    great.groups = { group ("8'", kGreatTabs, 0, 11, false, false), group ("4'", kGreatTabs, 11, 14, false, false) };
    vibGlide.silk = "VIBRATO - GLIDE";
    vibGlide.groups = { group ("VIBRATO", kRockerTabs, 0, 3, true, false), group ("GLIDE", kRockerTabs, 3, 5, true, false) };
    controls.silk = "CONTROLS";
    controls.groups = { group ("AUTO ORCH. (AOC)", kRockerTabs, 5, 7, true, false),
                        group ("SWELL TO GREAT - SWELL TREM - CANCEL", kRockerTabs, 7, 11, true, false),
                        group ("VOLUME - TONE", kRockerTabs, 11, 15, true, false),
                        group ("PEDAL", kRockerTabs, 15, 22, true, false) };
}

int LowreyAudioProcessorEditor::groupWidth (const Group& g) const
{
    if (g.tabs.empty()) return 0;
    const int w = g.tabs.front()->getWidth() > 0 ? g.tabs.front()->getWidth() : dims::stopW;
    return (int) g.tabs.size() * w + ((int) g.tabs.size() - 1) * dims::railGap + 2 * dims::railPadX;
}

void LowreyAudioProcessorEditor::layout()
{
    using namespace dims;

    // give every tab its size first, so that groupWidth() can use it
    for (auto* s : { &swell, &effects, &great })
        for (auto& g : s->groups) for (auto* t : g.tabs) t->setSize (stopW, stopH);
    for (auto* s : { &vibGlide, &controls })
        for (auto& g : s->groups) for (auto* t : g.tabs) t->setSize (rockW, rockH);

    auto sectionWidth = [this] (const Section& s, int gap)
    {
        int w = 0;
        for (auto& g : s.groups) w += groupWidth (g);
        return w + gap * ((int) s.groups.size() - 1);
    };

    const int presetMin = 5 * 34 + 4 * 6 + 20 + 230;
    const int inner = juce::jmax (sectionWidth (swell, groupGap),
                                  sectionWidth (effects, groupGap) + colGap + presetMin,
                                  sectionWidth (great, groupGap) + colGap + sectionWidth (vibGlide, groupGap),
                                  sectionWidth (controls, groupGap));

    const int rowH = silkH + 6 + footH + 3 + railPadTop + stopH + railPadBottom;
    const int lowerRowH = silkH + 6 + footH + 3 + railPadTop + rockH + railPadBottom;
    const int panelW = inner + 2 * panelPadX;
    const int upperH = panelPadTop + 3 * rowH + 2 * rowGap + panelPadBottom;
    const int lowerH = 10 + lowerRowH + panelPadBottom;

    const int W = panelW + 2 * frameX;
    const int H = frameTop + brandH + upperH + 10 + lowerH + frameBottom;
    setSize (W, H);

    brandArea  = { frameX, frameTop, panelW, brandH };
    panelUpper = { frameX, frameTop + brandH, panelW, upperH };
    panelLower = { frameX, panelUpper.getBottom() + 10, panelW, lowerH };

    // place a section: silk label on top, then footage labels and rails
    auto place = [&] (Section& s, juce::Rectangle<int> area, bool alignRight, bool spread)
    {
        s.area = area;
        int x = area.getX();
        const int total = sectionWidth (s, groupGap);
        int gap = groupGap;
        if (spread && s.groups.size() > 1) gap = (area.getWidth() - (total - groupGap * ((int) s.groups.size() - 1))) / ((int) s.groups.size() - 1);
        else if (alignRight) x = area.getRight() - total;

        const int railY = area.getY() + silkH + 6 + footH + 3;
        for (auto& g : s.groups)
        {
            const int gw = groupWidth (g);
            const int th = g.tabs.front()->getHeight();
            g.rail = { x, railY, gw, railPadTop + th + railPadBottom };
            int tx = x + railPadX;
            for (auto* t : g.tabs) { t->setTopLeftPosition (tx, railY + railPadTop); tx += t->getWidth() + railGap; }
            x += gw + gap;
        }
    };

    const int left = panelUpper.getX() + panelPadX;
    int y = panelUpper.getY() + panelPadTop;
    place (swell, { left, y, inner, rowH }, false, false);
    y += rowH + rowGap;

    const int fxW = sectionWidth (effects, groupGap);
    place (effects, { left, y, fxW, rowH }, false, false);
    presetArea = { left + fxW + colGap, y, inner - fxW - colGap, rowH };
    y += rowH + rowGap;

    const int grW = sectionWidth (great, groupGap);
    place (great, { left, y, grW, rowH }, false, false);
    place (vibGlide, { left + grW + colGap, y, inner - grW - colGap, rowH }, true, false);

    place (controls, { left, panelLower.getY() + 10, inner, lowerRowH }, false, true);

    // preset box: pistons in a 5 x 2 grid, display to the right
    presetBox = presetArea.withTrimmedTop (silkH + 6);
    auto box = presetBox.reduced (10);
    auto grid = box.removeFromLeft (5 * 34 + 4 * 6);
    const int gridH = 2 * 30 + 6;
    grid = grid.withSizeKeepingCentre (grid.getWidth(), gridH);
    for (int i = 0; i < (int) pistons.size(); ++i)
        pistons[(size_t) i]->setBounds (grid.getX() + (i % 5) * 40, grid.getY() + (i / 5) * 36, 34, 32);
    box.removeFromLeft (12);
    lcdArea = box;

    // brand bar: glide switch, expression, master
    auto bar = brandArea.reduced (6, 2);
    bar.removeFromLeft (140);
    auto right = bar.removeFromRight (500);
    masterKnob.setBounds (right.removeFromRight (90).withSizeKeepingCentre (90, 18));
    masterLabel.setBounds (right.removeFromRight (54));
    right.removeFromRight (12);
    expressionSlider.setBounds (right.removeFromRight (120).withSizeKeepingCentre (120, 18));
    expressionLabel.setBounds (right.removeFromRight (76));
    right.removeFromRight (12);
    glideButton.setBounds (right.removeFromRight (64).withSizeKeepingCentre (64, 24));
}

juce::String LowreyAudioProcessorEditor::lcdLine (int which) const
{
    juce::StringArray on;
    auto plainName = [] (const TabDef& t)
    {
        juce::String n = juce::String (t.name).removeCharacters ("-");
        if (*t.foot != 0) n << " " << t.foot;
        return n;
    };
    auto isOn = [this] (const char* id) { return getPlain (id) > 0.5f; };

    if (which == 0) for (auto& t : kSwellTabs) { if (isOn (t.id)) on.add (plainName (t)); }
    if (which == 1) for (auto& t : kEffectTabs) { if (isOn (t.id)) on.add (*t.up != 0 ? plainName (t) + " " + t.dn : plainName (t)); }
    if (which == 2)
        for (auto& t : kGreatTabs)
        {
            if (juce::String (t.id) == "gr_accomp8")
            {
                const int a = (int) std::lround (getPlain ("gr_accomp8"));
                if (a > 0) on.add (juce::String ("Accomp 8' ") + (a == 1 ? "Soft" : "Med."));
            }
            else if (isOn (t.id)) on.add (plainName (t));
        }
    if (which == 3)
    {
        auto shortName = [] (const juce::String& n)
        {
            if (n.startsWith ("Swell to Great")) return juce::String ("S>G");
            if (n.startsWith ("Swell Trem")) return juce::String ("Sw Trem");
            if (n.startsWith ("Swell Cancel")) return juce::String ("Sw Cancel");
            if (n.startsWith ("Trem. Vibrato")) return juce::String ("Trem");
            if (n.startsWith ("Auto Orch.")) return juce::String ("AOC");
            return n;
        };
        for (auto& t : kRockerTabs)
        {
            const juce::String id (t.id);
            if (id == "ped_soft" || id == "ped_med" || id == "ped_full") continue;
            if (isOn (t.id)) on.add (*t.up != 0 ? shortName (t.name) + " " + t.dn : shortName (t.name));
        }
        static const char* lv[] = { "Ped Soft", "Ped Med.", "Ped Full" };
        on.add (lv[juce::jlimit (0, 2, (int) std::lround (getPlain (kParamPedLevel)))]);
    }
    return on.isEmpty() ? juce::String ("-") : on.joinIntoString (" . ");
}

void LowreyAudioProcessorEditor::timerCallback()
{
    for (auto& t : tabs)
    {
        const int s = t->getState ? t->getState() : 0;
        if (s != t->lastState) { t->lastState = s; t->repaint(); }
    }
    const int cur = proc.getCurrentPreset();
    for (int i = 0; i < 8; ++i)
    {
        const bool h = cur == i + 1;
        if (pistons[(size_t) i]->highlighted != h) { pistons[(size_t) i]->highlighted = h; pistons[(size_t) i]->repaint(); }
    }
    auto* set = pistons.back().get();
    if (set->highlighted != setMode) { set->highlighted = setMode; set->repaint(); }
    repaint (lcdArea);
}

void LowreyAudioProcessorEditor::paint (juce::Graphics& g)
{
    using namespace colours;
    auto all = getLocalBounds().toFloat();

    // wooden frame with a little grain
    g.setGradientFill (juce::ColourGradient (wood1, 0, 0, wood3, 0, all.getBottom(), false));
    g.fillAll();
    juce::Random rng (7);
    for (int x = 0; x < getWidth(); x += 7 + rng.nextInt (14))
    {
        g.setColour ((rng.nextBool() ? juce::Colours::black : juce::Colours::white).withAlpha (0.05f));
        g.drawVerticalLine (x, 0.0f, (float) getHeight());
    }

    // brand
    g.setColour (brandInk);
    g.setFont (tabFont (13.0f));
    g.drawText ("L O W R E Y", brandArea.withTrimmedLeft (6).withWidth (130), juce::Justification::centredLeft);

    // panels
    for (auto r : { panelUpper, panelLower })
    {
        g.setColour (panel);
        g.fillRoundedRectangle (r.toFloat(), 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.13f));
        g.drawHorizontalLine (r.getBottom(), (float) r.getX() + 4, (float) r.getRight() - 4);
    }

    auto silkLabel = [&] (const juce::String& text, juce::Rectangle<int> area)
    {
        auto r = area.withHeight (dims::silkH);
        g.setFont (tabFont (9.5f, false).withExtraKerningFactor (0.35f));
        const int tw = (int) std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text)) + 4;
        const int cx = r.getCentreX();
        g.setColour (silkLine);
        g.drawHorizontalLine (r.getCentreY(), (float) r.getX(), (float) (cx - tw / 2 - 8));
        g.drawHorizontalLine (r.getCentreY(), (float) (cx + tw / 2 + 8), (float) r.getRight());
        g.setColour (silk);
        g.drawText (text, r, juce::Justification::centred);
    };

    for (auto* s : { &swell, &effects, &great, &vibGlide, &controls })
    {
        silkLabel (s->silk, s->area);
        for (auto& grp : s->groups)
        {
            g.setColour (silk);
            g.setFont (tabFont (10.0f, false).withExtraKerningFactor (0.1f));
            g.drawText (grp.label, grp.rail.getX() + 3, grp.rail.getY() - dims::footH - 3, grp.rail.getWidth() + 200, dims::footH,
                        juce::Justification::bottomLeft);
            auto rail = grp.rail.toFloat();
            g.setGradientFill (juce::ColourGradient (juce::Colours::black, 0, rail.getY(), juce::Colour (0xff1d1b19), 0, rail.getBottom(), false));
            g.fillRoundedRectangle (rail, 2.0f);
        }
    }

    // presets
    silkLabel ("PRESETS", presetArea);
    g.setColour (juce::Colour (0xff151311));
    g.fillRoundedRectangle (presetBox.toFloat(), 4.0f);
    g.setColour (juce::Colour (0xff24211e));
    g.drawRoundedRectangle (presetBox.toFloat(), 4.0f, 1.0f);

    // display
    g.setColour (lcdBg);
    g.fillRoundedRectangle (lcdArea.toFloat(), 3.0f);
    auto text = lcdArea.reduced (10, 8);
    const int lineH = text.getHeight() / 5;
    g.setFont (juce::Font (juce::FontOptions().withName (juce::Font::getDefaultMonospacedFontName()).withHeight (11.0f)));

    juce::String head = lcdMessage;
    if (head.isEmpty())
    {
        const int cur = proc.getCurrentPreset();
        if (cur > 0)
        {
            head = "MEM " + juce::String (cur);
            if (proc.getPreset (cur).name.isNotEmpty()) head << " . " << proc.getPreset (cur).name;
        }
        else head = "MEM -";
    }
    g.setColour (lcdDim);
    g.drawText (head, text.removeFromTop (lineH), juce::Justification::centredLeft, true);
    static const char* labels[] = { "SWL", "EFX", "GRT", "CTL" };
    for (int i = 0; i < 4; ++i)
    {
        auto row = text.removeFromTop (lineH);
        g.setColour (lcdDim);
        g.drawText (labels[i], row.removeFromLeft (36), juce::Justification::centredLeft);
        g.setColour (lcd);
        g.drawText (lcdLine (i), row, juce::Justification::centredLeft, true);
    }
}
