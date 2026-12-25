#include "core/input/input_map.h"

namespace mulciber {

InputMap::InputMap() {
  const auto add = [this](std::string_view action, std::string_view input) {
    actions_by_input_.emplace(input, action);
  };
  add(action::kOrbit, "Right+Drag");
  add(action::kOrbit, "Left+Drag");
  add(action::kOrbit, "TwoFingers");
  add(action::kPan, "Middle+Drag");
  add(action::kPan, "Shift+Right+Drag");
  add(action::kPan, "Shift+TwoFingers");
  add(action::kZoom, "Wheel");
  add(action::kZoom, "Pinch");
  add(action::kOrbitLeft, "Ctrl+Left");
  add(action::kOrbitRight, "Ctrl+Right");
  add(action::kOrbitUp, "Ctrl+Up");
  add(action::kOrbitDown, "Ctrl+Down");
  add(action::kPanLeft, "Ctrl+Shift+Left");
  add(action::kPanRight, "Ctrl+Shift+Right");
  add(action::kPanUp, "Ctrl+Shift+Up");
  add(action::kPanDown, "Ctrl+Shift+Down");
  add(action::kZoomIn, "+");
  add(action::kZoomIn, "=");  // The same key as + on many keyboards.
  add(action::kZoomOut, "-");
  add(action::kZoomToFit, "Shift+Z");
  add(action::kZoomToSelection, "Z");
  add(action::kSelect, "Left+Click");
  add(action::kToggleSelected, "Ctrl+Left+Click");
  add(action::kSelectBox, "Shift+Left+Drag");
  add(action::kSelectAll, "Ctrl+A");
  add(action::kClearSelection, "Escape");
  add(action::kFront, "1");
  add(action::kBack, "Shift+1");
  add(action::kRight, "2");
  add(action::kLeft, "Shift+2");
  add(action::kTop, "3");
  add(action::kBottom, "Shift+3");
  add(action::kIsometric, "4");
}

std::optional<std::string_view> InputMap::ActionFor(std::string_view input) const {
  const auto found = actions_by_input_.find(input);
  return found != actions_by_input_.end() ? std::optional<std::string_view>(found->second)
                                          : std::nullopt;
}

std::vector<std::string> InputMap::InputsFor(std::string_view action) const {
  std::vector<std::string> result;
  for (const auto& [input, mapped_action] : actions_by_input_) {
    if (mapped_action == action) {
      result.push_back(input);
    }
  }
  return result;
}

}  // namespace mulciber
