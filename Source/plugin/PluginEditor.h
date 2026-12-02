#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Themes.h"

namespace ck
{
class ClatterKeysContent;

// The pickup rockers: a drawing of the string with its two pickups (lit when in use, with the
// polarity shown for out-of-phase) above four segment buttons.
class PickupSelector : public juce::Component, public juce::SettableTooltipClient
{
public:
    PickupSelector (ClatterKeysProcessor&, ClatterKeysContent&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int mode() const;

private:
    juce::Rectangle<float> segment (int i) const;
    ClatterKeysProcessor& proc;
    ClatterKeysContent& owner;
    std::unique_ptr<juce::ParameterAttachment> attach;
    int shown = 2;
};

// One line per voice: a string that shakes with its level, coloured while the key is down.
class StringView : public juce::Component
{
public:
    StringView (ClatterKeysProcessor& p, ClatterKeysContent& o) : proc (p), owner (o) {}
    void paint (juce::Graphics&) override;
    int frame = 0;
private:
    ClatterKeysProcessor& proc;
    ClatterKeysContent& owner;
};

// Output waveform, stabilised on a rising zero crossing.
class Scope : public juce::Component
{
public:
    Scope (ClatterKeysProcessor& p, ClatterKeysContent& o) : proc (p), owner (o) {}
    void paint (juce::Graphics&) override;
private:
    ClatterKeysProcessor& proc;
    ClatterKeysContent& owner;
    std::array<float, 2048> buf {};
};

class ClatterKeysContent : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1000, H = 584;

    explicit ClatterKeysContent (ClatterKeysProcessor&);
    ~ClatterKeysContent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    const Theme& theme() const { return lnf.theme(); }
    void refreshNow() { timerCallback(); }
    std::function<void (float)> onScaleChange;

private:
    struct Knob
    {
        juce::String label;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };
    struct Panel { juce::String title; juce::Rectangle<int> bounds; };

    Knob& addKnob (const juce::String& label, const char* paramId, const juce::String& tip);
    void placeKnobs (const std::vector<Knob*>&, juce::Rectangle<int> area);
    void applyTheme (int index);
    void showPresetMenu();
    void savePresetDialog();
    void timerCallback() override;
    Knob* knob (const juce::String& label);

    ClatterKeysProcessor& proc;
    ClavLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<Panel> panels;
    PickupSelector pickups;
    StringView strings;
    Scope scope;
    juce::MidiKeyboardComponent keyboard;

    juce::ComboBox themeBox, scaleBox;
    juce::TextButton presetButton, prevButton { "<" }, nextButton { ">" }, saveButton { "SAVE" };
    juce::Label voiceLabel;

    juce::Image background;
    juce::String shownPreset;
    std::unique_ptr<juce::AlertWindow> saveWindow;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClatterKeysContent)
};

class ClatterKeysEditor : public juce::AudioProcessorEditor
{
public:
    explicit ClatterKeysEditor (ClatterKeysProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    ClatterKeysContent& getContent() { return content; }
    void setScale (float s);

private:
    ClatterKeysProcessor& proc;
    ClatterKeysContent content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClatterKeysEditor)
};
} // namespace ck
