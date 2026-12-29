#include "core/input/input_presets.h"

#include <algorithm>
#include <array>

namespace mulciber {
namespace {

constexpr std::array kPresets = {InputPreset::kMulciber, InputPreset::k3dBuilder,
                                 InputPreset::kBambuStudio, InputPreset::kBlender};

CustomInputs Of3dBuilder() {
  return {
      {std::string(action::kOrbit), {"Left+Drag", "TwoFingers"}},
      {std::string(action::kPan),
       {"Middle+Drag", "Right+Drag", "Shift+Right+Drag", "Shift+TwoFingers"}},
      {std::string(action::kToggleSelected), {"Ctrl+Left+Click", "Shift+Left+Click"}},
      {std::string(action::kZoomToSelection), {"Left+DoubleClick", "Z"}},
  };
}

// Not what would surprise: Ctrl+D deletes everything there.
CustomInputs OfBambuStudio() {
  return {
      {std::string(action::kOrbit), {"Left+Drag", "TwoFingers"}},
      {std::string(action::kPan),
       {"Middle+Drag", "Right+Drag", "Shift+Right+Drag", "Shift+TwoFingers"}},
      {std::string(action::kZoomIn), {"+", "=", "I"}},
      {std::string(action::kZoomOut), {"-", "O"}},
      {std::string(action::kIsometric), {"4", "Ctrl+0"}},
      {std::string(action::kTop), {"3", "Ctrl+1"}},
      {std::string(action::kBottom), {"Ctrl+2", "Shift+3"}},
      {std::string(action::kFront), {"1", "Ctrl+3"}},
      {std::string(action::kBack), {"Ctrl+4", "Shift+1"}},
      {std::string(action::kLeft), {"Ctrl+5", "Shift+2"}},
      {std::string(action::kRight), {"2", "Ctrl+6"}},
      {std::string(action::kMoveTool), {"M"}},
      {std::string(action::kRotateTool), {"R"}},
      {std::string(action::kScaleTool), {"S"}},
      {std::string(action::kSplit), {"C"}},
      {std::string(action::kMeasure), {"U"}},
      {std::string(action::kColor), {"N"}},
      {std::string(action::kInsertText), {"T"}},
      {std::string(action::kPlaceAgainst), {"Y"}},
      {std::string(action::kMakeCopies), {"Ctrl+K"}},
      {std::string(action::kAddFiles), {"Ctrl+I"}},
      {std::string(action::kOpenInSlicer), {"Ctrl+R"}},
      {std::string(action::kSettings), {"Ctrl+,", "Ctrl+P"}},
  };
}

// The keys of the number pad count as those above the letters. Alt+H and Alt+A open menus here.
CustomInputs OfBlender() {
  return {
      // The right button too, for those who have no middle one.
      {std::string(action::kOrbit), {"Middle+Drag", "Right+Drag", "TwoFingers"}},
      {std::string(action::kPan), {"Shift+Middle+Drag", "Shift+Right+Drag", "Shift+TwoFingers"}},
      {std::string(action::kZoom),
       {"Ctrl+Middle+Drag", "Ctrl+TwoFingers", "Ctrl+Wheel", "Pinch", "Wheel"}},
      {std::string(action::kSelectBox), {"Left+Drag"}},
      {std::string(action::kToggleSelected), {"Shift+Left+Click"}},
      {std::string(action::kSelectAll), {"A", "Ctrl+A"}},
      {std::string(action::kBack), {"Ctrl+1"}},
      {std::string(action::kRight), {"3"}},
      {std::string(action::kLeft), {"Ctrl+3"}},
      {std::string(action::kTop), {"7"}},
      {std::string(action::kBottom), {"Ctrl+7"}},
      {std::string(action::kIsometric), {}},
      {std::string(action::kOrbitLeft), {"4", "Ctrl+Left"}},
      {std::string(action::kOrbitRight), {"6", "Ctrl+Right"}},
      {std::string(action::kOrbitUp), {"8", "Ctrl+Up"}},
      {std::string(action::kOrbitDown), {"2", "Ctrl+Down"}},
      {std::string(action::kPanLeft), {"Ctrl+4", "Ctrl+Shift+Left"}},
      {std::string(action::kPanRight), {"Ctrl+6", "Ctrl+Shift+Right"}},
      {std::string(action::kPanUp), {"Ctrl+8", "Ctrl+Shift+Up"}},
      {std::string(action::kPanDown), {"Ctrl+2", "Ctrl+Shift+Down"}},
      {std::string(action::kZoomToFit), {"Home"}},
      {std::string(action::kZoomToSelection), {"."}},
      {std::string(action::kWireframe), {"Shift+Z"}},
      {std::string(action::kMoveTool), {"G"}},
      {std::string(action::kRotateTool), {"R"}},
      {std::string(action::kScaleTool), {"S"}},
      {std::string(action::kDuplicate), {"Shift+D"}},
      {std::string(action::kDelete), {"Backspace", "Delete", "X"}},
      {std::string(action::kJoin), {"Ctrl+J"}},
      {std::string(action::kIsolate), {"/", "Shift+H"}},
      {std::string(action::kShowAll), {"Ctrl+Shift+H"}},
  };
}

}  // namespace

std::span<const InputPreset> AllInputPresets() { return kPresets; }

CustomInputs InputsOf(InputPreset preset) {
  switch (preset) {
    case InputPreset::kMulciber:
      break;
    case InputPreset::k3dBuilder:
      return Of3dBuilder();
    case InputPreset::kBambuStudio:
      return OfBambuStudio();
    case InputPreset::kBlender:
      return OfBlender();
  }
  return {};
}

std::optional<InputPreset> PresetWith(const CustomInputs& custom) {
  const InputMap map(custom);
  for (const InputPreset preset : kPresets) {
    if (InputMap(InputsOf(preset)) == map) {
      return preset;
    }
  }
  return std::nullopt;
}

}  // namespace mulciber
