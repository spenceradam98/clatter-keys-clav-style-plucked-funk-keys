#include "Engine.h"

#include <cstring>

namespace ck
{
int paramIndex (const char* id)
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i)
        if (std::strcmp (d[i].id, id) == 0) return i;
    return -1;
}

Engine::Engine()
{
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) values[(size_t) i] = d[i].def;
    for (auto& n : uiNote) n.store (-1);
    for (auto& l : uiLevel) l.store (0.0f);
    for (auto& h : uiHeld) h.store (false);
    settingsFromParams();
}

void Engine::prepare (double sampleRate, int)
{
    fs = sampleRate > 0 ? sampleRate : 48000.0;
    for (int v = 0; v < kMaxVoices; ++v) voices[(size_t) v].prepare (fs, (uint32_t) v + 1);
    smCoef = expCoef (fs, 8.0);
    dcL.setHz (fs, 15.0);
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) v.reset();
    counter = 0; sustainDown = false;
    bendTarget = bendSm = 0; modWheel = 0;
    outSm = dbToGain (values[Output]);
    dcL.z = 0;
    settingsFromParams();
    scope.fill (0.0f);
}

float Engine::shapeVelocity (float v, float curve)
{
    v = std::clamp (v, 0.0f, 1.0f);
    // curve > 0: harder (you have to dig in for full level); curve < 0: softer (easy to hit loud)
    return std::pow (v, std::exp2 (curve * 1.5f));
}

void Engine::settingsFromParams()
{
    vs.pickup = std::clamp ((int) std::lround (values[Pickup]), 0, 3);
    vs.mute = std::clamp (values[Mute] + modWheel * 0.8f, 0.0f, 1.0f);
    vs.brightness = values[Brightness];
    vs.decayS = values[Decay];
    vs.hammer = values[Hammer];
    vs.thump = values[Thump];
    vs.relDampMs = values[RelDamp];
    vs.drift = values[Drift];
    vs.tuneCents = values[Tune];
}

void Engine::noteOn (int note, float vel)
{
    vel = shapeVelocity (vel, values[VelCurve]);
    const int poly = std::clamp ((int) std::lround (values[Polyphony]), 1, kMaxVoices);
    ++counter;

    // the same key while its string still rings: strike that string again
    for (auto& v : voices)
        if (v.active() && v.getStage() != StringVoice::Stealing && v.getNote() == note)
        { v.restrike (vel, vs, counter); return; }

    int activeCount = 0;
    for (auto& v : voices) if (v.active()) ++activeCount;
    if (activeCount < poly)
        for (auto& v : voices)
            if (! v.active()) { v.start (note, vel, vs, counter); return; }

    // steal: the oldest released string first, then the oldest held one
    StringVoice* best = nullptr;
    for (int pass = 0; pass < 2 && best == nullptr; ++pass)
        for (auto& v : voices)
        {
            if (! v.active() || v.getStage() == StringVoice::Stealing) continue;
            if (pass == 0 && v.isHeld()) continue;
            if (best == nullptr || v.getAge() < best->getAge()) best = &v;
        }
    if (best != nullptr) best->steal (note, vel, counter);
    else   // every voice is already fading out for a new note: take the oldest pending one
    {
        for (auto& v : voices) if (best == nullptr || v.getAge() < best->getAge()) best = &v;
        best->steal (note, vel, counter);
    }
}

void Engine::noteOff (int note)
{
    for (auto& v : voices)
        if (v.isHeld() && v.getNote() == note)
        {
            if (sustainDown) v.sustained = true;
            else v.release (vs);
        }
}

void Engine::handle (const MidiEvent& e)
{
    switch (e.type)
    {
        case MidiEvent::NoteOn:
            if (e.value <= 0.0f) noteOff (e.note); else noteOn (e.note, e.value);
            break;
        case MidiEvent::NoteOff: noteOff (e.note); break;
        case MidiEvent::Bend: bendTarget = e.value * values[BendRange]; break;
        case MidiEvent::ModWheel: modWheel = std::clamp (e.value, 0.0f, 1.0f); settingsFromParams(); break;
        case MidiEvent::Sustain:
        {
            const bool down = e.value >= 0.5f;
            if (sustainDown && ! down)
                for (auto& v : voices) if (v.isHeld() && v.sustained) v.release (vs);
            sustainDown = down;
            break;
        }
        case MidiEvent::AllOff:
            sustainDown = false;
            for (auto& v : voices) v.release (vs);
            break;
    }
}

void Engine::process (float* outL, float* outR, int n, const MidiEvent* events, int numEvents)
{
    settingsFromParams();

    // Polyphony turned down while playing: fade the oldest extra strings
    {
        const int poly = std::clamp ((int) std::lround (values[Polyphony]), 1, kMaxVoices);
        int count = 0;
        for (auto& v : voices) if (v.active() && v.getStage() != StringVoice::Stealing) ++count;
        while (count > poly)
        {
            StringVoice* oldest = nullptr;
            for (auto& v : voices)
                if (v.active() && v.getStage() != StringVoice::Stealing && (oldest == nullptr || v.getAge() < oldest->getAge())) oldest = &v;
            if (oldest == nullptr) break;
            oldest->fadeOut(); --count;
        }
    }

    const float outT = dbToGain (values[Output]);
    const float drive = values[Drive];
    const float g = 1.0f + 5.0f * drive;
    const float comp = 1.0f / (0.5f + 0.5f * g);

    int ev = 0, w = scopeWrite.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        while (ev < numEvents && events[ev].offset <= i) handle (events[ev++]);
        bendSm = bendTarget + (bendSm - bendTarget) * smCoef;
        outSm = outT + (outSm - outT) * smCoef;
        vs.bendSemis = bendSm;

        float x = 0;
        for (auto& v : voices)
            if (v.active()) x += v.render (vs);
        x *= 0.6f;
        float y = fastTanh (x * g) * comp;
        y = dcL.hp (y) * outSm;
        outL[i] = y;
        if (outR != nullptr && outR != outL) outR[i] = y;
        scope[(size_t) w] = y; w = (w + 1) & (kScopeSize - 1);
    }
    while (ev < numEvents) handle (events[ev++]);
    scopeWrite.store (w, std::memory_order_release);

    int active = 0;
    for (int v = 0; v < kMaxVoices; ++v)
    {
        const auto& sv = voices[(size_t) v];
        if (sv.active()) ++active;
        uiNote[(size_t) v].store (sv.active() ? sv.getNote() : -1);
        uiLevel[(size_t) v].store (sv.active() ? sv.level() : 0.0f);
        uiHeld[(size_t) v].store (sv.isHeld());
    }
    uiActive.store (active);
}

void Engine::copyScope (float* dest, int count) const
{
    count = std::min (count, kScopeSize);
    const int w = scopeWrite.load (std::memory_order_acquire);
    for (int i = 0; i < count; ++i) dest[i] = scope[(size_t) ((w - count + i + kScopeSize) & (kScopeSize - 1))];
}
} // namespace ck
