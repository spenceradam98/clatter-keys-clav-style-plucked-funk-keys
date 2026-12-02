// UI themes. Each one changes the backdrop texture and the knob drawing, not only the colours.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

namespace ck
{
struct Theme
{
    juce::String name;
    juce::Colour bgTop, bgBottom, panel, panelEdge, text, textDim, accent, accent2, knobFace, knobRim, track;
    juce::Colour scopeBg, scope, stringOff, stringOn;
    int knobStyle = 0;   // 0 cream cap, 1 neon ring, 2 chrome knurl, 3 chicken-head
    int texture = 0;     // 1 red tolex, 2 neon grid, 3 brushed metal, 4 walnut
    float corner = 6.0f;
};

const std::vector<Theme>& themes();

class ClavLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ClavLookAndFeel();
    void setTheme (const Theme&);
    const Theme& theme() const { return t; }

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getLabelFont (juce::Label&) override;
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip, const juce::Rectangle<float>& body) override;
    juce::Font getSliderPopupFont (juce::Slider&) override;

    void paintBackdrop (juce::Graphics&, int w, int h) const;

private:
    Theme t;
};
} // namespace ck
