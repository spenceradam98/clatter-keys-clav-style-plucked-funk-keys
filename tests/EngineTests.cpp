// Engine tests: parameter table, string tuning at every pitch and sample rate, key-up damping, the
// Mute slider, pickup tone (bridge thinner and brighter than neck, out-of-phase thinnest), hammer
// hardness, the key-up thump, polyphony limits and stealing, re-striking a ringing string, sustain
// pedal, velocity curve, pitch bend, mod wheel, block-size independence, voices going idle, every
// preset stable at every common sample rate, and CPU headroom.
#include "Engine.h"
#include "Presets.h"

#include <chrono>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace ck;

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL %s:%d: ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Ev { double t; MidiEvent::Type type; int note; float value; };

static std::vector<float> render (Engine& e, double fs, double seconds, const std::vector<Ev>& evs, int block = 256, int* maxActive = nullptr)
{
    const int total = (int) (seconds * fs);
    std::vector<float> out ((size_t) total, 0.0f);
    std::vector<MidiEvent> blockEv;
    size_t next = 0;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = std::min (block, total - pos);
        blockEv.clear();
        while (next < evs.size() && (int) (evs[next].t * fs) < pos + n)
        {
            MidiEvent m; m.offset = std::max (0, (int) (evs[next].t * fs) - pos); m.type = evs[next].type; m.note = evs[next].note; m.value = evs[next].value;
            blockEv.push_back (m); ++next;
        }
        e.process (out.data() + pos, nullptr, n, blockEv.data(), (int) blockEv.size());
        if (maxActive) *maxActive = std::max (*maxActive, e.activeVoices());
    }
    return out;
}

static double rms (const std::vector<float>& x, double fs, double t0, double t1)
{
    double s = 0; size_t a = (size_t) (t0 * fs), b = std::min (x.size(), (size_t) (t1 * fs));
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / std::max<size_t> (1, b - a));
}
// brightness: RMS of the first difference (a crude high-pass) relative to the RMS
static double brightness (const std::vector<float>& x, double fs, double t0, double t1)
{
    double s = 0; size_t a = (size_t) (t0 * fs) + 1, b = std::min (x.size(), (size_t) (t1 * fs));
    for (size_t i = a; i < b; ++i) { const double d = x[i] - x[i - 1]; s += d * d; }
    return std::sqrt (s / std::max<size_t> (1, b - a)) / std::max (1.0e-12, rms (x, fs, t0, t1));
}
static bool finite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }
static float peak (const std::vector<float>& x) { float p = 0; for (float v : x) p = std::max (p, std::abs (v)); return p; }

// Fundamental by normalised autocorrelation around the expected period, with parabolic refinement.
static double measureHz (const std::vector<float>& x, double fs, double t0, double t1, double expectHz)
{
    const size_t a = (size_t) (t0 * fs), b = std::min (x.size(), (size_t) (t1 * fs));
    const double P = fs / expectHz;
    const int lo = (int) (P * 0.85), hi = (int) (P * 1.18) + 2;
    std::vector<double> r ((size_t) hi + 2, 0.0);
    for (int lag = lo - 1; lag <= hi + 1; ++lag)
    {
        double s = 0, e0 = 0, e1 = 0;
        for (size_t i = a; i + (size_t) lag < b; ++i) { s += (double) x[i] * x[i + (size_t) lag]; e0 += (double) x[i] * x[i]; e1 += (double) x[i + (size_t) lag] * x[i + (size_t) lag]; }
        r[(size_t) lag] = s / std::sqrt (std::max (1.0e-20, e0 * e1));
    }
    int best = lo;
    for (int lag = lo; lag <= hi; ++lag) if (r[(size_t) lag] > r[(size_t) best]) best = lag;
    const double y0 = r[(size_t) best - 1], y1 = r[(size_t) best], y2 = r[(size_t) best + 1];
    const double den = y0 - 2 * y1 + y2;
    const double off = std::abs (den) > 1.0e-12 ? 0.5 * (y0 - y2) / den : 0.0;
    return fs / (best + off);
}
static double cents (double hz, double ref) { return 1200.0 * std::log2 (hz / ref); }

static void setup (Engine& e, double fs, std::initializer_list<std::pair<P, float>> set = {})
{
    for (const auto& s : set) e.setParam (s.first, s.second);
    e.prepare (fs, 512);
}

int main()
{
    const double fs = 48000.0;
    using T = MidiEvent::Type;

    // ---- parameter table
    {
        std::set<std::string> ids;
        const auto* d = paramDefs();
        for (int i = 0; i < NumParams; ++i)
        {
            CHECK (ids.insert (d[i].id).second, "duplicate id %s", d[i].id);
            CHECK (d[i].def >= d[i].min && d[i].def <= d[i].max, "default out of range for %s", d[i].id);
            CHECK (paramIndex (d[i].id) == i, "paramIndex for %s", d[i].id);
        }
        CHECK (paramIndex ("nope") == -1, "unknown id");
    }

    // ---- silence without notes
    {
        Engine e; setup (e, fs);
        auto y = render (e, fs, 0.3, {});
        CHECK (peak (y) == 0.0f, "silent with no notes (peak %g)", peak (y));
    }

    // ---- tuning: every string in tune (drift off), across the range and at several sample rates
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int note : { 28, 36, 48, 60, 72, 84, 93 })
        {
            Engine e; setup (e, rate, { { Drift, 0.0f }, { Mute, 0.0f }, { Decay, 10.0f }, { Pickup, (float) Both }, { Drive, 0.0f } });
            auto y = render (e, rate, 0.7, { { 0.0, T::NoteOn, note, 0.8f } });
            const double expect = noteHz (note);
            const double hz = measureHz (y, rate, 0.15, 0.65, expect);
            CHECK (std::abs (cents (hz, expect)) < 3.0, "note %d at %g Hz: %.2f Hz vs %.2f (%.2f ct)", note, rate, hz, expect, cents (hz, expect));
        }

    // ---- tuning holds with heavy mute (loss filter delay is compensated)
    {
        Engine e; setup (e, fs, { { Drift, 0.0f }, { Mute, 0.7f }, { Brightness, 0.2f }, { Decay, 10.0f } });
        auto y = render (e, fs, 0.25, { { 0.0, T::NoteOn, 57, 0.9f } });
        const double hz = measureHz (y, fs, 0.03, 0.2, 220.0);
        CHECK (std::abs (cents (hz, 220.0)) < 4.0, "muted A3: %.2f Hz (%.2f ct)", hz, cents (hz, 220.0));
    }

    // ---- Tune knob
    {
        Engine e; setup (e, fs, { { Drift, 0.0f }, { Tune, 50.0f }, { Mute, 0.0f } });
        auto y = render (e, fs, 0.6, { { 0.0, T::NoteOn, 69, 0.8f } });
        const double c = cents (measureHz (y, fs, 0.1, 0.55, 440.0), 440.0);
        CHECK (std::abs (c - 50.0) < 3.0, "tune +50 ct gives %.2f ct", c);
    }

    // ---- key-up: the felt damps the string fast
    {
        Engine held; setup (held, fs, { { Thump, 0.0f } });
        Engine rel; setup (rel, fs, { { Thump, 0.0f } });
        auto a = render (held, fs, 0.5, { { 0.0, T::NoteOn, 48, 0.8f } });
        auto b = render (rel, fs, 0.5, { { 0.0, T::NoteOn, 48, 0.8f }, { 0.2, T::NoteOff, 48, 0 } });
        const double ra = rms (a, fs, 0.3, 0.4), rb = rms (b, fs, 0.3, 0.4);
        CHECK (rb < ra * 0.01, "release damps (held %g, released %g)", ra, rb);
        CHECK (rms (b, fs, 0.1, 0.2) > 0.01, "sounds before release (%g)", rms (b, fs, 0.1, 0.2));
    }

    // ---- Release Damping: longer time, longer tail
    {
        Engine fast; setup (fast, fs, { { Thump, 0.0f }, { RelDamp, 10.0f } });
        Engine slow; setup (slow, fs, { { Thump, 0.0f }, { RelDamp, 300.0f } });
        auto a = render (fast, fs, 0.5, { { 0.0, T::NoteOn, 55, 0.8f }, { 0.2, T::NoteOff, 55, 0 } });
        auto b = render (slow, fs, 0.5, { { 0.0, T::NoteOn, 55, 0.8f }, { 0.2, T::NoteOff, 55, 0 } });
        CHECK (rms (b, fs, 0.25, 0.35) > 10.0 * rms (a, fs, 0.25, 0.35), "release damping time (fast %g slow %g)",
               rms (a, fs, 0.25, 0.35), rms (b, fs, 0.25, 0.35));
    }

    // ---- Mute shortens the held note; mod wheel adds mute
    {
        Engine open; setup (open, fs, { { Mute, 0.0f } });
        Engine muted; setup (muted, fs, { { Mute, 0.8f } });
        Engine wheel; setup (wheel, fs, { { Mute, 0.0f } });
        auto a = render (open, fs, 0.8, { { 0.0, T::NoteOn, 52, 0.8f } });
        auto b = render (muted, fs, 0.8, { { 0.0, T::NoteOn, 52, 0.8f } });
        auto c = render (wheel, fs, 0.8, { { 0.0, T::ModWheel, 0, 1.0f }, { 0.0, T::NoteOn, 52, 0.8f } });
        const double ra = rms (a, fs, 0.5, 0.7), rb = rms (b, fs, 0.5, 0.7), rc = rms (c, fs, 0.5, 0.7);
        CHECK (rb < ra * 0.1, "mute shortens decay (open %g, muted %g)", ra, rb);
        CHECK (rc < ra * 0.1, "mod wheel mutes (open %g, wheel %g)", ra, rc);
        CHECK (brightness (b, fs, 0.02, 0.1) < brightness (a, fs, 0.02, 0.1), "mute darkens the tone");
    }

    // ---- pickups: bridge brighter and thinner than neck; out-of-phase the thinnest
    {
        double br[4] {}, low[4] {};
        for (int pu = 0; pu < 4; ++pu)
        {
            Engine e; setup (e, fs, { { Pickup, (float) pu }, { Drift, 0.0f }, { Brightness, 0.6f } });
            auto y = render (e, fs, 0.4, { { 0.0, T::NoteOn, 45, 0.8f } });
            br[pu] = brightness (y, fs, 0.05, 0.3);
            // fundamental share: correlation with a 110 Hz sinusoid pair
            double c = 0, s = 0;
            const size_t a = (size_t) (0.05 * fs), b = (size_t) (0.3 * fs);
            for (size_t i = a; i < b; ++i) { const double ph = kTwoPi * 110.0 * i / fs; c += y[i] * std::cos (ph); s += y[i] * std::sin (ph); }
            low[pu] = std::sqrt (c * c + s * s) * 2.0 / (double) (b - a) / std::max (1.0e-12, rms (y, fs, 0.05, 0.3));
            CHECK (finite (y) && rms (y, fs, 0.05, 0.3) > 0.01, "pickup %d sounds", pu);
        }
        CHECK (br[Bridge] > br[Neck] * 1.05, "bridge brighter than neck (%g vs %g)", br[Bridge], br[Neck]);
        CHECK (low[Neck] > low[Bridge], "neck has more fundamental than bridge (%g vs %g)", low[Neck], low[Bridge]);
        CHECK (low[BothOutOfPhase] < low[Both], "out-of-phase thinner than both (%g vs %g)", low[BothOutOfPhase], low[Both]);
    }

    // ---- hammer hardness and the Brightness knob
    {
        Engine soft; setup (soft, fs, { { Hammer, 0.0f }, { Drift, 0.0f } });
        Engine hard; setup (hard, fs, { { Hammer, 1.0f }, { Drift, 0.0f } });
        auto a = render (soft, fs, 0.2, { { 0.0, T::NoteOn, 50, 0.7f } });
        auto b = render (hard, fs, 0.2, { { 0.0, T::NoteOn, 50, 0.7f } });
        CHECK (brightness (b, fs, 0.0, 0.05) > brightness (a, fs, 0.0, 0.05) * 1.2, "hard hammer brighter (%g vs %g)",
               brightness (b, fs, 0.0, 0.05), brightness (a, fs, 0.0, 0.05));

        Engine dark; setup (dark, fs, { { Brightness, 0.0f }, { Drift, 0.0f } });
        Engine bright; setup (bright, fs, { { Brightness, 1.0f }, { Drift, 0.0f } });
        auto c = render (dark, fs, 0.3, { { 0.0, T::NoteOn, 50, 0.7f } });
        auto d = render (bright, fs, 0.3, { { 0.0, T::NoteOn, 50, 0.7f } });
        CHECK (brightness (d, fs, 0.05, 0.25) > brightness (c, fs, 0.05, 0.25) * 1.5, "brightness knob (%g vs %g)",
               brightness (d, fs, 0.05, 0.25), brightness (c, fs, 0.05, 0.25));
    }

    // ---- key-up thump adds a knock when the key lifts
    {
        Engine off; setup (off, fs, { { Thump, 0.0f }, { RelDamp, 8.0f } });
        Engine on; setup (on, fs, { { Thump, 1.0f }, { RelDamp, 8.0f } });
        auto a = render (off, fs, 0.4, { { 0.0, T::NoteOn, 48, 0.8f }, { 0.2, T::NoteOff, 48, 0 } });
        auto b = render (on, fs, 0.4, { { 0.0, T::NoteOn, 48, 0.8f }, { 0.2, T::NoteOff, 48, 0 } });
        CHECK (rms (b, fs, 0.205, 0.24) > 2.0 * rms (a, fs, 0.205, 0.24), "thump on key-up (%g vs %g)", rms (b, fs, 0.205, 0.24), rms (a, fs, 0.205, 0.24));
        CHECK (std::abs (rms (b, fs, 0.05, 0.15) - rms (a, fs, 0.05, 0.15)) < 1.0e-6, "thump doesn't change the held note");
    }

    // ---- polyphony limit, stealing without blowing up, and no stuck voices
    {
        Engine e; setup (e, fs, { { Polyphony, 6.0f } });
        std::vector<Ev> evs;
        for (int i = 0; i < 10; ++i) evs.push_back ({ 0.01 * i, T::NoteOn, 48 + i * 2, 0.8f });
        int maxActive = 0;
        auto y = render (e, fs, 0.4, evs, 64, &maxActive);
        CHECK (maxActive <= 6, "polyphony 6 respected (max %d)", maxActive);
        CHECK (e.activeVoices() == 6, "6 voices sounding (%d)", e.activeVoices());
        CHECK (finite (y) && peak (y) < 1.5f, "stealing stays bounded (peak %g)", peak (y));
        int held = 0;
        for (int v = 0; v < kMaxVoices; ++v) if (e.voiceHeld (v)) ++held;
        CHECK (held == 6, "the 6 newest notes are held (%d)", held);
        bool newest = false;
        for (int v = 0; v < kMaxVoices; ++v) if (e.voiceNote (v) == 48 + 18) newest = true;
        CHECK (newest, "the newest note got a voice");
    }

    // ---- polyphony turned down while playing
    {
        Engine e; setup (e, fs, { { Polyphony, 16.0f } });
        std::vector<Ev> evs;
        for (int i = 0; i < 12; ++i) evs.push_back ({ 0.0, T::NoteOn, 40 + i * 3, 0.6f });
        render (e, fs, 0.1, evs);
        CHECK (e.activeVoices() == 12, "12 voices (%d)", e.activeVoices());
        e.setParam (Polyphony, 6.0f);
        auto y = render (e, fs, 0.1, {});
        CHECK (e.activeVoices() == 6, "turned down to 6 (%d)", e.activeVoices());
        CHECK (finite (y), "finite");
    }

    // ---- same key again re-strikes its string instead of taking another voice
    {
        Engine e; setup (e, fs);
        render (e, fs, 0.3, { { 0.0, T::NoteOn, 60, 0.8f }, { 0.1, T::NoteOn, 60, 0.8f }, { 0.2, T::NoteOn, 60, 0.8f } });
        CHECK (e.activeVoices() == 1, "re-strike uses one string (%d)", e.activeVoices());
    }

    // ---- sustain pedal holds, pedal up damps, and voices go idle afterwards
    {
        Engine e; setup (e, fs, { { Thump, 0.0f } });
        auto y = render (e, fs, 1.2, { { 0.0, T::Sustain, 0, 1.0f }, { 0.0, T::NoteOn, 48, 0.8f }, { 0.1, T::NoteOff, 48, 0 },
                                       { 0.5, T::Sustain, 0, 0.0f } });
        CHECK (rms (y, fs, 0.3, 0.45) > 0.01, "pedal holds the string (%g)", rms (y, fs, 0.3, 0.45));
        CHECK (rms (y, fs, 0.7, 0.8) < rms (y, fs, 0.3, 0.45) * 0.01, "pedal up damps");
        CHECK (e.activeVoices() == 0, "voice idle after release (%d)", e.activeVoices());
    }

    // ---- velocity and the velocity curve
    {
        CHECK (Engine::shapeVelocity (0.5f, 1.0f) < 0.5f && Engine::shapeVelocity (0.5f, -1.0f) > 0.5f, "curve shapes");
        CHECK (std::abs (Engine::shapeVelocity (0.5f, 0.0f) - 0.5f) < 1e-6f, "linear at 0");
        Engine e1; setup (e1, fs, { { Drive, 0.0f } });
        Engine e2; setup (e2, fs, { { Drive, 0.0f } });
        auto a = render (e1, fs, 0.2, { { 0.0, T::NoteOn, 55, 0.3f } });
        auto b = render (e2, fs, 0.2, { { 0.0, T::NoteOn, 55, 1.0f } });
        CHECK (rms (b, fs, 0.0, 0.1) > 2.0 * rms (a, fs, 0.0, 0.1), "velocity (%g vs %g)", rms (b, fs, 0.0, 0.1), rms (a, fs, 0.0, 0.1));
    }

    // ---- pitch bend
    {
        Engine e; setup (e, fs, { { Drift, 0.0f }, { Mute, 0.0f }, { BendRange, 2.0f } });
        auto y = render (e, fs, 0.6, { { 0.0, T::Bend, 0, 1.0f }, { 0.0, T::NoteOn, 57, 0.8f } });
        const double expect = noteHz (59);
        const double c = cents (measureHz (y, fs, 0.15, 0.55, expect), expect);
        CHECK (std::abs (c) < 4.0, "bend +2 st (%.2f ct off)", c);
    }

    // ---- detune drift moves pitch a little, never a lot
    {
        Engine e; setup (e, fs, { { Drift, 1.0f }, { Mute, 0.0f }, { Decay, 10.0f } });
        auto y = render (e, fs, 1.5, { { 0.0, T::NoteOn, 69, 0.8f } });
        const double c1 = cents (measureHz (y, fs, 0.1, 0.4, 440.0), 440.0);
        const double c2 = cents (measureHz (y, fs, 1.1, 1.4, 440.0), 440.0);
        CHECK (std::abs (c1) < 15.0 && std::abs (c2) < 15.0, "drift stays within 15 ct (%.2f, %.2f)", c1, c2);
        CHECK (std::abs (c1) > 0.3 || std::abs (c2) > 0.3 || std::abs (c1 - c2) > 0.3, "drift detunes (%.2f, %.2f)", c1, c2);
    }

    // ---- block size independence
    {
        std::vector<Ev> evs = { { 0.0, T::NoteOn, 48, 0.8f }, { 0.013, T::NoteOn, 55, 0.6f }, { 0.05, T::ModWheel, 0, 0.4f },
                                { 0.1, T::NoteOff, 48, 0 }, { 0.12, T::Bend, 0, -0.5f }, { 0.2, T::NoteOff, 55, 0 } };
        Engine a; setup (a, fs, { { Drift, 0.5f } });
        Engine b; setup (b, fs, { { Drift, 0.5f } });
        auto x = render (a, fs, 0.4, evs, 32);
        auto y = render (b, fs, 0.4, evs, 512);
        float diff = 0;
        for (size_t i = 0; i < x.size(); ++i) diff = std::max (diff, std::abs (x[i] - y[i]));
        CHECK (diff < 1.0e-6f, "block size independent (max diff %g)", diff);
    }

    // ---- every preset: sounds, finite, bounded, at every common rate
    {
        std::set<std::string> names;
        for (const auto& p : factoryPresets())
        {
            CHECK (names.insert (p.name).second, "duplicate preset %s", p.name.c_str());
            for (int i = 0; i < NumParams; ++i)
                CHECK (p.values[(size_t) i] >= paramDefs()[i].min && p.values[(size_t) i] <= paramDefs()[i].max, "%s: %s out of range", p.name.c_str(), paramDefs()[i].id);
            for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
            {
                Engine e;
                for (int i = 0; i < NumParams; ++i) e.setParam (i, p.values[(size_t) i]);
                e.prepare (rate, 512);
                std::vector<Ev> evs;
                const int chord[] = { 36, 48, 55, 60, 63, 67, 70, 84 };
                for (int k = 0; k < 8; ++k) { evs.push_back ({ 0.02 * k, T::NoteOn, chord[k], 1.0f }); evs.push_back ({ 0.3 + 0.01 * k, T::NoteOff, chord[k], 0 }); }
                evs.push_back ({ 0.5, T::NoteOn, 24, 0.5f }); evs.push_back ({ 0.6, T::NoteOn, 108, 1.0f });
                evs.push_back ({ 0.7, T::NoteOff, 24, 0 }); evs.push_back ({ 0.7, T::NoteOff, 108, 0 });
                auto y = render (e, rate, 1.5, evs);
                const float pk = peak (y);
                CHECK (finite (y) && pk < 1.6f && pk > 0.05f, "%s at %g Hz: peak %g", p.name.c_str(), rate, pk);
                CHECK (rms (y, rate, 1.4, 1.5) < 0.002 || p.values[RelDamp] > 100, "%s at %g Hz: tail %g", p.name.c_str(), rate, rms (y, rate, 1.4, 1.5));
            }
        }
        CHECK (factoryPresets().size() >= 12, "preset count");
    }

    // ---- CPU: 16 strings ringing for 10 s of audio
    {
        Engine e; setup (e, fs, { { Polyphony, 16.0f }, { Mute, 0.0f }, { Decay, 12.0f } });
        std::vector<Ev> evs;
        for (int i = 0; i < 16; ++i) evs.push_back ({ 0.0, T::NoteOn, 36 + i * 3, 0.8f });
        const auto t0 = std::chrono::steady_clock::now();
        auto y = render (e, fs, 10.0, evs, 256);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("CPU: 16 voices, 10 s of audio in %.3f s (%.1f%% of real time)\n", secs, secs * 10.0);
        CHECK (secs < 2.5, "16 voices under 25%% of real time (%.3f s for 10 s)", secs);
        CHECK (finite (y), "finite");
    }

    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
