#include "Presets.h"

#include <utility>

namespace ck
{
std::array<float, NumParams> defaultValues()
{
    std::array<float, NumParams> v {};
    const auto* d = paramDefs();
    for (int i = 0; i < NumParams; ++i) v[(size_t) i] = d[i].def;
    return v;
}

namespace
{
Preset make (const char* name, std::initializer_list<std::pair<P, float>> overrides)
{
    Preset p { name, defaultValues() };
    for (const auto& o : overrides) p.values[(size_t) o.first] = o.second;
    return p;
}
} // namespace

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> list = {
        make ("Clatter Keys",     {}),
        make ("Strut Clack",      { { Pickup, Bridge }, { Mute, 0.55f }, { Brightness, 0.75f }, { Hammer, 0.8f }, { Thump, 0.55f },
                                    { RelDamp, 18 }, { Drive, 0.3f } }),
        make ("Neck Plunk",       { { Pickup, Neck }, { Mute, 0.45f }, { Brightness, 0.4f }, { Hammer, 0.45f }, { Thump, 0.6f },
                                    { RelDamp, 30 }, { Decay, 2.0f } }),
        make ("Wah Food",         { { Pickup, Both }, { Mute, 0.1f }, { Brightness, 0.85f }, { Hammer, 0.75f }, { Thump, 0.3f },
                                    { RelDamp, 25 }, { Drive, 0.15f } }),
        make ("Phase Quack",      { { Pickup, BothOutOfPhase }, { Mute, 0.25f }, { Brightness, 0.7f }, { Hammer, 0.7f }, { Thump, 0.4f },
                                    { RelDamp, 22 }, { Output, 2 } }),
        make ("Felt Down",        { { Pickup, Bridge }, { Mute, 0.9f }, { Brightness, 0.55f }, { Hammer, 0.85f }, { Thump, 0.7f },
                                    { RelDamp, 12 }, { Output, 3 } }),
        make ("Open Strings",     { { Pickup, Both }, { Mute, 0.0f }, { Brightness, 0.65f }, { Decay, 7.0f }, { Hammer, 0.5f },
                                    { Thump, 0.2f }, { RelDamp, 160 }, { Drift, 0.25f } }),
        make ("Robot Soul",       { { Pickup, BothOutOfPhase }, { Mute, 0.6f }, { Brightness, 0.9f }, { Hammer, 1.0f }, { Thump, 0.25f },
                                    { RelDamp, 10 }, { VelCurve, -0.5f }, { Drift, 0.0f }, { Drive, 0.35f } }),
        make ("Breakin' Stab",    { { Pickup, Bridge }, { Mute, 0.35f }, { Brightness, 0.8f }, { Hammer, 0.9f }, { Thump, 0.5f },
                                    { RelDamp, 14 }, { Drive, 0.55f }, { Output, -2 } }),
        make ("Dusty Clav",       { { Pickup, Neck }, { Mute, 0.3f }, { Brightness, 0.3f }, { Hammer, 0.35f }, { Thump, 0.5f },
                                    { RelDamp, 45 }, { Drift, 0.45f }, { Drive, 0.25f } }),
        make ("Grit Box",         { { Pickup, Both }, { Mute, 0.4f }, { Brightness, 0.7f }, { Hammer, 0.8f }, { Thump, 0.45f },
                                    { RelDamp, 20 }, { Drive, 0.85f }, { Output, -4 } }),
        make ("Soft Touch",       { { Pickup, Neck }, { Mute, 0.15f }, { Brightness, 0.45f }, { Hammer, 0.3f }, { Thump, 0.3f },
                                    { RelDamp, 60 }, { VelCurve, 0.5f }, { Decay, 4.5f } }),
        make ("Mono Line",        { { Pickup, Bridge }, { Mute, 0.5f }, { Brightness, 0.65f }, { Hammer, 0.7f }, { Thump, 0.5f },
                                    { RelDamp, 16 }, { Polyphony, 6 }, { BendRange, 12 } }),
        make ("Wide Detune",      { { Pickup, Both }, { Mute, 0.2f }, { Brightness, 0.6f }, { Drift, 1.0f }, { Hammer, 0.55f },
                                    { RelDamp, 40 }, { Polyphony, 16 } }),
    };
    return list;
}
} // namespace ck
