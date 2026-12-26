#include "core/input/input_map.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace mulciber {
namespace {

struct DefaultInput {
  std::string_view action;
  std::string_view input;
};
constexpr std::array kDefaults = {
    DefaultInput{action::kOrbit, "Right+Drag"}, DefaultInput{action::kOrbit, "Left+Drag"},
    DefaultInput{action::kOrbit, "TwoFingers"}, DefaultInput{action::kPan, "Middle+Drag"},
    DefaultInput{action::kPan, "Shift+Right+Drag"}, DefaultInput{action::kPan, "Shift+TwoFingers"},
    DefaultInput{action::kZoom, "Wheel"}, DefaultInput{action::kZoom, "Pinch"},
    // What Windows makes of pinching.
    DefaultInput{action::kZoom, "Ctrl+TwoFingers"}, DefaultInput{action::kZoom, "Ctrl+Wheel"},
    DefaultInput{action::kOrbitLeft, "Ctrl+Left"}, DefaultInput{action::kOrbitRight, "Ctrl+Right"},
    DefaultInput{action::kOrbitUp, "Ctrl+Up"}, DefaultInput{action::kOrbitDown, "Ctrl+Down"},
    DefaultInput{action::kPanLeft, "Ctrl+Shift+Left"},
    DefaultInput{action::kPanRight, "Ctrl+Shift+Right"},
    DefaultInput{action::kPanUp, "Ctrl+Shift+Up"},
    DefaultInput{action::kPanDown, "Ctrl+Shift+Down"}, DefaultInput{action::kZoomIn, "+"},
    DefaultInput{action::kZoomIn, "="},  // The same key as + on many keyboards.
    DefaultInput{action::kZoomOut, "-"}, DefaultInput{action::kZoomToFit, "Shift+Z"},
    DefaultInput{action::kZoomToSelection, "Z"}, DefaultInput{action::kSelect, "Left+Click"},
    DefaultInput{action::kToggleSelected, "Ctrl+Left+Click"},
    DefaultInput{action::kSelectBox, "Shift+Left+Drag"}, DefaultInput{action::kSelectAll, "Ctrl+A"},
    DefaultInput{action::kClearSelection, "Escape"}, DefaultInput{action::kFront, "1"},
    DefaultInput{action::kBack, "Shift+1"}, DefaultInput{action::kRight, "2"},
    DefaultInput{action::kLeft, "Shift+2"}, DefaultInput{action::kTop, "3"},
    DefaultInput{action::kBottom, "Shift+3"}, DefaultInput{action::kIsometric, "4"},
    DefaultInput{action::kSwitchProjection, "5"}, DefaultInput{action::kMoveTool, "W"},
    DefaultInput{action::kRotateTool, "E"}, DefaultInput{action::kScaleTool, "R"},
    DefaultInput{action::kSettle, "S"}, DefaultInput{action::kLayFace, "F"},
    DefaultInput{action::kSwitchAxes, "X"}, DefaultInput{action::kNudgeLeft, "Left"},
    DefaultInput{action::kNudgeRight, "Right"}, DefaultInput{action::kNudgeBack, "Up"},
    DefaultInput{action::kNudgeFront, "Down"}, DefaultInput{action::kNudgeUp, "PgUp"},
    DefaultInput{action::kNudgeDown, "PgDown"}, DefaultInput{action::kNudgeLeftSmall, "Shift+Left"},
    DefaultInput{action::kNudgeRightSmall, "Shift+Right"},
    DefaultInput{action::kNudgeBackSmall, "Shift+Up"},
    DefaultInput{action::kNudgeFrontSmall, "Shift+Down"},
    DefaultInput{action::kNudgeUpSmall, "Shift+PgUp"},
    DefaultInput{action::kNudgeDownSmall, "Shift+PgDown"},
    DefaultInput{action::kWithoutSnapping, "Alt"}, DefaultInput{action::kCut, "Ctrl+X"},
    DefaultInput{action::kCopy, "Ctrl+C"}, DefaultInput{action::kPaste, "Ctrl+V"},
    DefaultInput{action::kDuplicate, "Ctrl+D"}, DefaultInput{action::kMerge, "Ctrl+Shift+M"},
    DefaultInput{action::kSubtract, "Ctrl+Shift+B"},
    DefaultInput{action::kIntersect, "Ctrl+Shift+I"}, DefaultInput{action::kDelete, "Delete"},
    DefaultInput{action::kDelete, "Backspace"},  // The key with this name on a Mac.
};

// Only in menus, until the user gives them inputs.
constexpr std::array kWithoutDefaults = {action::kShaded,
                                         action::kEdges,
                                         action::kWireframe,
                                         action::kXray,
                                         action::kMirrorX,
                                         action::kMirrorY,
                                         action::kMirrorZ,
                                         action::kPlacePivot,
                                         action::kSplit,
                                         action::kInsertBox,
                                         action::kInsertCylinder,
                                         action::kInsertCone,
                                         action::kInsertPyramid,
                                         action::kInsertSphere,
                                         action::kInsertWedge,
                                         action::kInsertPrism,
                                         action::kInsertTetrahedron,
                                         action::kInsertTorus,
                                         action::kInsertTube};

bool IsAction(std::string_view action) {
  return std::ranges::find(kDefaults, action, &DefaultInput::action) != kDefaults.end() ||
         std::ranges::find(kWithoutDefaults, action) != kWithoutDefaults.end();
}

constexpr std::array<std::string_view, 3> kHeldKeys = {"Ctrl", "Shift", "Alt"};
constexpr std::array<std::string_view, 5> kButtons = {"Left", "Right", "Middle", "Back", "Forward"};
constexpr std::array<std::string_view, 3> kGestures = {"Wheel", "TwoFingers", "Pinch"};
constexpr std::array<std::string_view, 2> kButtonUses = {"Click", "Drag"};

char ToLower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

bool SameWord(std::string_view a, std::string_view b) {
  return std::ranges::equal(a, b, {}, ToLower, ToLower);
}

// The word in `words` that is the same except for capitals, or an empty one.
std::string_view Find(std::span<const std::string_view> words, std::string_view word) {
  const auto found =
      std::ranges::find_if(words, [word](std::string_view other) { return SameWord(word, other); });
  return found != words.end() ? *found : std::string_view();
}

std::string_view Trimmed(std::string_view text) {
  constexpr std::string_view kSpaces = " \t\r\n";
  const std::size_t start = text.find_first_not_of(kSpaces);
  return start == std::string_view::npos
             ? std::string_view()
             : text.substr(start, text.find_last_not_of(kSpaces) - start + 1);
}

// Splits at each "+", except one at the end, which is the key itself.
std::vector<std::string_view> SplitWords(std::string_view text) {
  std::vector<std::string_view> result;
  text = Trimmed(text);
  while (true) {
    const std::size_t plus = text.find('+');
    if (plus == std::string_view::npos || plus + 1 == text.size()) {
      result.push_back(text);
      return result;
    }
    result.push_back(Trimmed(text.substr(0, plus)));
    text = Trimmed(text.substr(plus + 1));
  }
}

}  // namespace

InputMap::InputMap(const CustomInputs& custom) {
  // emplace() keeps what is there, so what is added first wins.
  for (const auto& [action, inputs] : custom) {
    if (IsAction(action)) {
      for (const std::string& input : inputs) {
        actions_by_input_.emplace(input, action);
      }
    }
  }
  for (const DefaultInput& entry : kDefaults) {
    if (!custom.contains(entry.action)) {
      actions_by_input_.emplace(entry.input, entry.action);
    }
  }
}

std::optional<std::string> NormalizeInput(std::string_view text) {
  std::vector<std::string_view> words = SplitWords(text);
  if (words.size() == 1) {
    if (const std::string_view key = Find(kHeldKeys, words.front()); !key.empty()) {
      return std::string(key);
    }
  }
  std::array<bool, kHeldKeys.size()> held{};
  std::string rest;
  const std::string_view last = words.back();
  words.pop_back();
  const std::string_view use = Find(kButtonUses, last);
  if (!use.empty()) {
    const std::string_view button = words.empty() ? "" : Find(kButtons, words.back());
    if (button.empty()) {
      return std::nullopt;
    }
    words.pop_back();
    rest = std::string(button) + "+" + std::string(use);
  } else if (last.empty() ||
             (last != "+" && last.find_first_of("+ \t\r\n") != std::string_view::npos) ||
             !Find(kHeldKeys, last).empty()) {
    return std::nullopt;
  } else if (const std::string_view gesture = Find(kGestures, last); !gesture.empty()) {
    rest = gesture;
  } else {
    // Keys are written like "Escape" and "A".
    rest = last;
    if (rest[0] >= 'a' && rest[0] <= 'z') {
      rest[0] = static_cast<char>(rest[0] - 'a' + 'A');
    }
  }
  for (const std::string_view word : words) {
    const std::string_view key = Find(kHeldKeys, word);
    if (key.empty()) {
      return std::nullopt;
    }
    for (std::size_t i = 0; i < kHeldKeys.size(); ++i) {
      held[i] = held[i] || kHeldKeys[i] == key;
    }
  }
  std::string result;
  for (std::size_t i = 0; i < kHeldKeys.size(); ++i) {
    if (held[i]) {
      result.append(kHeldKeys[i]).append("+");
    }
  }
  return result + rest;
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
