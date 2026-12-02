// The parameter table: the single source of truth for the engine, the plugin's
// AudioProcessorValueTreeState, the presets and the editor.
#pragma once

namespace ck
{
enum class Kind { Float, Choice, Bool, Int };

struct ParamDef
{
    const char* id;
    const char* name;
    Kind kind;
    float min, max, def;
    float centre;          // value at 12 o'clock for skewed ranges (0 = linear)
    const char* unit;
    const char* choices;   // '|' separated, for Choice
};

// X(enumName, id, display name, kind, min, max, default, centre, unit, choices)
#define CK_PARAMS(X) \
    X (Pickup,      "pickup",       "Pickup",           Choice, 0, 3, 2, 0, "", "Neck|Bridge|Both|Both Out-of-Phase") \
    X (Mute,        "mute",         "Mute",             Float,  0, 1, 0.2f, 0, "", "") \
    X (Brightness,  "brightness",   "Brightness",       Float,  0, 1, 0.6f, 0, "", "") \
    X (Decay,       "decay",        "String Decay",     Float,  0.3f, 12, 3.5f, 2.5f, "s", "") \
    X (Hammer,      "hammer",       "Hammer Hardness",  Float,  0, 1, 0.6f, 0, "", "") \
    X (VelCurve,    "vel_curve",    "Velocity Curve",   Float, -1, 1, 0, 0, "curve", "") \
    X (Thump,       "thump",        "Key-Up Thump",     Float,  0, 1, 0.4f, 0, "", "") \
    X (RelDamp,     "release_damp", "Release Damping",  Float,  4, 400, 35, 40, "ms", "") \
    X (Polyphony,   "polyphony",    "Polyphony",        Int,    6, 16, 10, 0, "voices", "") \
    X (Drift,       "drift",        "Detune Drift",     Float,  0, 1, 0.15f, 0, "", "") \
    X (Tune,        "tune",         "Tune",             Float, -50, 50, 0, 0, "ct", "") \
    X (BendRange,   "bend_range",   "Bend Range",       Int,    0, 12, 2, 0, "st", "") \
    X (Drive,       "drive",        "Output Drive",     Float,  0, 1, 0.2f, 0, "", "") \
    X (Output,      "output",       "Output",           Float, -24, 12, 0, 0, "dB", "")

enum P : int
{
#define CK_ENUM(e, ...) e,
    CK_PARAMS (CK_ENUM)
#undef CK_ENUM
    NumParams
};

inline const ParamDef* paramDefs()
{
#define CK_DEF(e, id, name, kind, mn, mx, df, ct, unit, ch) ParamDef { id, name, Kind::kind, (float) (mn), (float) (mx), (float) (df), (float) (ct), unit, ch },
    static const ParamDef defs[NumParams] = { CK_PARAMS (CK_DEF) };
#undef CK_DEF
    return defs;
}

int paramIndex (const char* id);   // index for an id string, or -1

enum PickupMode { Neck = 0, Bridge = 1, Both = 2, BothOutOfPhase = 3 };
} // namespace ck
