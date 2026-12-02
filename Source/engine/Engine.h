// Clatter Keys engine: plain C++, no JUCE. Up to 16 struck-string voices (the Polyphony knob sets
// how many may sound), oldest-first stealing with a 3 ms fade, re-striking a ringing string when
// the same key is played again, sustain pedal, pitch bend, and the mod wheel adding felt Mute.
#pragma once

#include "Voice.h"

#include <array>
#include <atomic>
#include <cstdint>

namespace ck
{
struct MidiEvent
{
    enum Type { NoteOn, NoteOff, Bend, ModWheel, Sustain, AllOff };
    int offset = 0;        // sample position inside the block
    Type type = NoteOn;
    int note = 0;
    float value = 0;       // velocity 0..1, bend -1..1, mod / sustain 0..1
};

constexpr int kMaxVoices = 16;
constexpr int kScopeSize = 2048;

class Engine
{
public:
    Engine();
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void setParam (int index, float value) { if (index >= 0 && index < NumParams) values[(size_t) index] = value; }
    float param (int index) const { return values[(size_t) index]; }

    // Renders n samples (mono source; outR may be null or equal to outL). Events sorted by offset.
    void process (float* outL, float* outR, int n, const MidiEvent* events, int numEvents);

    // ---- read by the UI
    int activeVoices() const { return uiActive.load(); }
    int voiceNote (int v) const { return uiNote[(size_t) v].load(); }       // -1 when idle
    float voiceLevel (int v) const { return uiLevel[(size_t) v].load(); }
    bool voiceHeld (int v) const { return uiHeld[(size_t) v].load(); }
    void copyScope (float* dest, int count) const;                          // newest `count` samples

    // ---- used by tests
    const StringVoice& voice (int v) const { return voices[(size_t) v]; }
    static float shapeVelocity (float v, float curve);

private:
    void handle (const MidiEvent&);
    void settingsFromParams();
    void noteOn (int note, float vel);
    void noteOff (int note);

    double fs = 48000.0;
    std::array<float, NumParams> values {};
    VoiceSettings vs;
    std::array<StringVoice, kMaxVoices> voices;
    uint64_t counter = 0;
    bool sustainDown = false;
    float bendTarget = 0, bendSm = 0, modWheel = 0, outSm = 1, smCoef = 0;
    OnePole dcL;

    std::array<float, kScopeSize> scope {};
    std::atomic<int> scopeWrite { 0 }, uiActive { 0 };
    std::array<std::atomic<int>, kMaxVoices> uiNote {};
    std::array<std::atomic<float>, kMaxVoices> uiLevel {};
    std::array<std::atomic<bool>, kMaxVoices> uiHeld {};
};
} // namespace ck
