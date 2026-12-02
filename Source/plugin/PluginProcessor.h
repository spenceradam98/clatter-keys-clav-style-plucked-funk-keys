#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

namespace ck
{
// Clatter Keys: a clav-style struck-string keyboard. The engine is plain C++; this wrapper maps the
// parameter table onto an APVTS, turns MIDI into engine events, and keeps presets and UI settings
// in the session state.
class ClatterKeysProcessor : public juce::AudioProcessor
{
public:
    ClatterKeysProcessor();
    ~ClatterKeysProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentProgram); }
    void setCurrentProgram (int index) override { loadFactoryPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- presets
    void loadFactoryPreset (int index);
    bool loadUserPreset (const juce::File&);
    bool saveUserPreset (const juce::String& name);
    juce::Array<juce::File> userPresets() const;
    static juce::File userPresetFolder();
    juce::String getPresetName() const { return presetName; }
    void stepPreset (int delta);

    // ---- UI state saved with the session
    int themeIndex = 0;
    float uiScale = 1.0f;

    const Engine& getEngine() const { return engine; }
    juce::MidiKeyboardState keyboardState;
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void applyValues (const std::array<float, NumParams>&);

    Engine engine;
    std::array<std::atomic<float>*, NumParams> raw {};
    std::vector<MidiEvent> events;
    int currentProgram = 0;
    juce::String presetName { "Clatter Keys" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClatterKeysProcessor)
};
} // namespace ck
