// Factory presets: each one is the defaults plus a few overrides.
#pragma once

#include "Params.h"

#include <array>
#include <string>
#include <vector>

namespace ck
{
struct Preset
{
    std::string name;
    std::array<float, NumParams> values;
};

const std::vector<Preset>& factoryPresets();
std::array<float, NumParams> defaultValues();
} // namespace ck
