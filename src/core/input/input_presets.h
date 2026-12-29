#ifndef MULCIBER_CORE_INPUT_INPUT_PRESETS_H_
#define MULCIBER_CORE_INPUT_INPUT_PRESETS_H_

#include <optional>
#include <span>
#include <string_view>

#include "core/input/input_map.h"

namespace mulciber {

// Sets of inputs to start from, for people who are used to another program. They follow it only
// where Mulciber has something alike, and never use an input that a system keeps for itself.
enum class InputPreset { kMulciber, k3dBuilder, kBambuStudio, kBlender };

[[nodiscard]] std::span<const InputPreset> AllInputPresets();

// What differs from the defaults.
[[nodiscard]] CustomInputs InputsOf(InputPreset preset);

// The preset in which every input does the same, or nothing.
[[nodiscard]] std::optional<InputPreset> PresetWith(const CustomInputs& custom);

}  // namespace mulciber

#endif  // MULCIBER_CORE_INPUT_INPUT_PRESETS_H_
