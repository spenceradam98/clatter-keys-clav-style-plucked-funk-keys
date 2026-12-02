// One clav-style string: a hammer (tangent) strikes a tuned waveguide string, a felt damps it when
// the key lifts, and two pickups read it at different points along its length.
//
// The string is a single delay loop: integer delay + first-order allpass (fine tuning) + a two-tap
// loss filter (brightness / felt). Its total phase delay at the fundamental is solved exactly so the
// string stays in tune at every pitch and every damping setting. Each pickup is a comb (the string
// signal minus itself delayed by the pickup's position times the period), which is what gives a
// near-bridge pickup its thin, nasal tone and a neck pickup its round one.
#pragma once

#include "Dsp.h"
#include "Params.h"

#include <vector>

namespace ck
{
struct VoiceSettings
{
    int pickup = Both;
    float mute = 0.2f, brightness = 0.6f, decayS = 3.5f, hammer = 0.6f, thump = 0.4f, relDampMs = 35;
    float drift = 0.15f, tuneCents = 0, bendSemis = 0;
};

class StringVoice
{
public:
    enum Stage { Idle, Held, Released, Stealing };

    void prepare (double sampleRate, uint32_t seed)
    {
        fs = sampleRate;
        size_t n = 1;
        while (n < (size_t) (fs / 20.0) + 16) n <<= 1;   // lowest string ~20 Hz at any rate
        line.assign (n, 0.0f);
        mask = (int) n - 1;
        rng = Rng (seed * 2654435761u + 12345u);
        staticDrift = rng.bi();
        smCoef = 1.0f - (float) std::exp (-1.0 / (0.0004 * fs));
        envCoef = expCoef (fs, 120.0);
        thumpCoef = expCoef (fs, 32.0);
        clickCoef = expCoef (fs, 4.0);
        driftSm = 1.0f - (float) std::exp (-1.0 / (0.35 * fs));
        fadeLen = std::max (1, (int) (0.003 * fs));
        thumpNoiseLp.setHz (fs, 900.0);
        reset();
    }

    void reset()
    {
        std::fill (line.begin(), line.end(), 0.0f);
        w = 0; apX1 = apY1 = lpX1 = 0; toneLp.z = 0;
        stage = Idle; note = -1; age = 0; sustained = false;
        exPos = exLen = 0; feltPos = feltLen = 0;
        thumpEnv = clickEnv = 0; env = 0; fade = 1;
        driftNow = driftTarget = 0; driftCount = 0;
        pendingNote = -1;
    }

    // ---- control
    void start (int midiNote, float vel, const VoiceSettings& s, uint64_t order)
    {
        if (stage != Idle) clearString();
        note = midiNote; velocity = vel; age = order;
        stage = Held; sustained = false; fade = 1;
        S = sTarget (s); rho = 0.9999f;
        updateCoefs (s);
        rho = rhoT; S = ST;
        strike (vel, s);
    }

    // Same key again while the string still rings: hit the moving string, don't clear it.
    void restrike (float vel, const VoiceSettings& s, uint64_t order)
    {
        velocity = vel; age = order; stage = Held; sustained = false;
        strike (vel, s);
    }

    void release (const VoiceSettings& s)
    {
        if (stage != Held) return;
        stage = Released;
        // the key-up: the felt lands on the string (a soft, damped "plunk") and the key thumps the bed
        const float amt = s.thump * (0.35f + 0.65f * velocity);
        thumpEnv = amt; clickEnv = amt; thumpPhase = 0;
        thumpHz = std::clamp (70.0 + 1.6 * (note - 24), 70.0, 190.0);
        feltLen = std::max (4, (int) (0.004 * fs)); feltPos = 0;
        feltAmp = -0.22f * amt;
    }

    void steal (int newNote, float vel, uint64_t order)
    {
        stage = Stealing; pendingNote = newNote; pendingVel = vel; pendingAge = order;
        fadeStep = fade / (float) fadeLen;
    }
    void fadeOut() { if (stage != Idle && stage != Stealing) steal (-1, 0, 0); }

    Stage getStage() const { return stage; }
    bool active() const { return stage != Idle; }
    bool isHeld() const { return stage == Held; }
    int getNote() const { return stage == Stealing ? pendingNote : note; }
    uint64_t getAge() const { return stage == Stealing ? pendingAge : age; }
    bool sustained = false;   // key is up but the sustain pedal holds it
    float level() const { return env; }
    double loopDelay() const { return (double) nInt + apD + onePoleDelay (S, w0); }

    float render (const VoiceSettings& s)
    {
        if (stage == Idle) return 0.0f;

        if (--coefCount <= 0) { updateCoefs (s); coefCount = 8; }
        rho += (rhoT - rho) * smCoef;
        S += (ST - S) * smCoef;

        // ---- excitation: hammer pulse (raised cosine, plus grit for hard hammers) and felt pulse
        float ex = 0;
        if (exPos < exLen)
        {
            const float win = 0.5f - 0.5f * (float) std::cos (kTwoPi * (exPos + 0.5) / exLen);
            ex += win * (exAmp + exGrit * rng.bi());
            ++exPos;
        }
        if (feltPos < feltLen)
        {
            ex += feltAmp * (0.5f - 0.5f * (float) std::cos (kTwoPi * (feltPos + 0.5) / feltLen));
            ++feltPos;
        }

        // ---- the string loop
        const float rd = line[(size_t) ((w - nInt) & mask)];
        const float ap = apA * rd + apX1 - apA * apY1;
        apX1 = rd; apY1 = ap;
        const float lp = (1.0f - S) * ap + S * lpX1;   // one-pole loss filter, unity at DC
        lpX1 = lp;
        const float y = rho * lp + ex;
        line[(size_t) (w & mask)] = y;

        // ---- pickups
        float pick;
        {
            // Both combs are centred on the same delay (half the neck spacing), so their harmonics line
            // up in phase: summing them is a fat "both", and the level-matched difference cancels the
            // fundamental exactly, which is the hollow, nasal out-of-phase sound.
            const float ln = pNeck * period, lb = pBridge * period, dd = 0.5f * (ln - lb);
            const float neck = (y - tap (ln)) * gNeck;
            const float bridge = (tap (dd) - tap (dd + lb)) * gBridge;
            switch (s.pickup)
            {
                case Neck:   pick = neck * 1.3f; break;
                case Bridge: pick = bridge * 0.9f; break;
                case BothOutOfPhase: pick = (bridge - neck) * 0.75f; break;
                default:     pick = (neck + bridge) * 0.6f; break;
            }
        }
        ++w;
        pick = toneLp.lp (pick);

        // ---- key-up thump: a low knock from the key bed plus a tiny felt click
        float th = 0;
        if (thumpEnv > 1.0e-5f || clickEnv > 1.0e-5f)
        {
            thumpPhase += thumpHz * (1.0 + 0.8 * thumpEnv) / fs;
            if (thumpPhase >= 1.0) thumpPhase -= 1.0;
            th = (float) std::sin (kTwoPi * thumpPhase) * thumpEnv * 0.55f + thumpNoiseLp.lp (rng.bi()) * clickEnv * 0.9f;
            thumpEnv *= thumpCoef; clickEnv *= clickCoef;
        }

        float out = pick + th;
        env = std::max (std::abs (y) + std::abs (th), env * envCoef);

        if (stage == Stealing)
        {
            fade -= fadeStep;
            out *= std::max (0.0f, fade);
            if (fade <= 0.0f)
            {
                const int pn = pendingNote; const float pv = pendingVel; const uint64_t pa = pendingAge;
                clearString();
                if (pn >= 0) start (pn, pv, s, pa);
            }
        }
        else if (stage == Released && env < 2.0e-5f && exPos >= exLen && feltPos >= feltLen)
            clearString();
        return out;
    }

private:
    // Pole of the loss filter: near 0 is a bright, ringing string, larger is darker.
    float sTarget (const VoiceSettings& s) const
    {
        const float sb = 0.02f + 0.7f * std::pow (1.0f - s.brightness, 1.5f);
        float st = sb + (0.88f - sb) * s.mute * 0.6f;
        if (stage == Released) st = std::max (st, 0.8f);
        return st;
    }

    void updateCoefs (const VoiceSettings& s)
    {
        // slow detune drift: a fixed offset per string plus a smoothed random wander
        if (--driftCount <= 0) { driftTarget = rng.bi(); driftCount = (int) (0.15 * fs) / 8; }
        driftNow += (driftTarget - driftNow) * std::min (1.0f, driftSm * 8.0f);
        const double cents = s.tuneCents + s.drift * (4.0 * staticDrift + 9.0 * driftNow);

        const double pitch = note + s.bendSemis + cents / 100.0;
        const double f = std::min (noteHz (pitch), fs / 6.0);
        const double D = fs / f;
        w0 = kTwoPi * f / fs;
        period = (float) D;

        // tuning: integer delay + allpass + loss-filter delay = one period (exact at the fundamental)
        const double R = D - onePoleDelay (S, w0);
        int ni = (int) std::floor (R - 0.5);
        ni = std::clamp (ni, 1, mask - 2);
        double d = R - ni;
        double a = (1.0 - d) / (1.0 + d);
        const double err = allpassDelay (a, w0) - d;
        d = std::clamp (d - err, 0.1, 2.5);
        a = (1.0 - d) / (1.0 + d);
        nInt = ni; apA = (float) a; apD = allpassDelay (a, w0);

        // loss: hit the decay time (-60 dB) at the fundamental; higher strings ring shorter
        ST = sTarget (s);
        double T60;
        if (stage == Released) T60 = s.relDampMs * 0.001;
        else
        {
            T60 = s.decayS * std::pow (f / 130.8, -0.45);
            T60 *= std::pow (0.02, (double) s.mute);
        }
        T60 = std::max (0.002, T60);
        const double hMag = (1.0 - ST) / std::sqrt (1.0 - 2.0 * ST * std::cos (w0) + ST * ST);
        rhoT = (float) std::min (0.99995, std::pow (10.0, -3.0 * D / (T60 * fs)) / std::max (0.1, hMag));

        const double toneHz = (900.0 + 12000.0 * std::pow (s.brightness, 1.5)) * (s.pickup == Neck ? 0.5 : s.pickup == Bridge ? 1.25 : 1.0);
        toneLp.setHz (fs, toneHz);
    }

    void strike (float vel, const VoiceSettings& s)
    {
        const float hard = std::clamp (s.hammer * 0.8f + vel * 0.35f - 0.1f, 0.0f, 1.0f);
        exLen = std::max (2, (int) (fs * (0.00006 + 0.0012 * (1.0 - hard) * (1.0 - hard))));
        exPos = 0;
        const float len0 = (float) (0.0002 * fs);
        exAmp = 0.8f * vel * std::pow (len0 / (float) exLen, 0.5f);
        exGrit = exAmp * 0.35f * hard * hard;
        coefCount = 0;
    }

    void clearString()
    {
        std::fill (line.begin(), line.end(), 0.0f);
        apX1 = apY1 = lpX1 = 0; toneLp.z = 0; thumpNoiseLp.z = 0;
        exPos = exLen = 0; feltPos = feltLen = 0; thumpEnv = clickEnv = 0;
        env = 0; fade = 1; stage = Idle; sustained = false; pendingNote = -1;
    }

    float tap (float delay) const
    {
        const float pos = (float) w - delay;
        const float fl = std::floor (pos);
        const int i = (int) fl;
        const float fr = pos - fl;
        return line[(size_t) (i & mask)] * (1.0f - fr) + line[(size_t) ((i + 1) & mask)] * fr;
    }

    static constexpr float pNeck = 0.27f, pBridge = 0.075f;
    // level-match the two pickups at the fundamental (a comb at position p has gain 2 sin(pi p) there)
    static constexpr float gNeck = 0.6623f, gBridge = 2.1450f;

    double fs = 48000;
    std::vector<float> line;
    int mask = 0, w = 0, nInt = 100, coefCount = 0;
    float apA = 0, apX1 = 0, apY1 = 0, lpX1 = 0;
    double apD = 1, w0 = 0.01;
    float S = 0.2f, ST = 0.2f, rho = 0.999f, rhoT = 0.999f, smCoef = 0.01f, period = 100;
    OnePole toneLp, thumpNoiseLp;
    Rng rng;

    Stage stage = Idle;
    int note = -1;
    float velocity = 1;
    uint64_t age = 0;

    int exPos = 0, exLen = 0, feltPos = 0, feltLen = 0;
    float exAmp = 0, exGrit = 0, feltAmp = 0;
    float thumpEnv = 0, clickEnv = 0, thumpCoef = 0, clickCoef = 0;
    double thumpPhase = 0, thumpHz = 100;
    float env = 0, envCoef = 0;

    float staticDrift = 0, driftNow = 0, driftTarget = 0, driftSm = 0;
    int driftCount = 0;

    int pendingNote = -1, fadeLen = 100;
    float pendingVel = 0, fade = 1, fadeStep = 0.01f;
    uint64_t pendingAge = 0;
};
} // namespace ck
