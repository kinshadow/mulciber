#include "core/input/input_map.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <span>
#include <utility>

namespace mulciber {
namespace {

struct DefaultInput {
  std::string_view action;
  std::string_view input;
};
constexpr std::array kDefaults = {
    DefaultInput{action::kNew, "Ctrl+N"},
    DefaultInput{action::kNewWindow, "Ctrl+Shift+N"},
    DefaultInput{action::kOpenInNewWindow, "Ctrl+Shift+O"},
    DefaultInput{action::kCloseWindow, "Ctrl+W"},
    DefaultInput{action::kOpen, "Ctrl+O"},
    DefaultInput{action::kSave, "Ctrl+S"},
    DefaultInput{action::kSaveAs, "Ctrl+Shift+S"},
    DefaultInput{action::kQuit, "Ctrl+Q"},
    DefaultInput{action::kExport, "Ctrl+E"},
    DefaultInput{action::kExportSelection, "Ctrl+Shift+E"},
    DefaultInput{action::kOpenInSlicer, "Ctrl+P"},
    DefaultInput{action::kUndo, "Ctrl+Z"},
    // Systems differ, and no other action needs the other one.
    DefaultInput{action::kRedo, "Ctrl+Shift+Z"},
    DefaultInput{action::kRedo, "Ctrl+Y"},
    DefaultInput{action::kSettings, "Ctrl+,"},
    DefaultInput{action::kOrbit, "Right+Drag"},
    DefaultInput{action::kOrbit, "Left+Drag"},
    DefaultInput{action::kOrbit, "TwoFingers"},
    DefaultInput{action::kPan, "Middle+Drag"},
    DefaultInput{action::kPan, "Shift+Right+Drag"},
    DefaultInput{action::kPan, "Shift+TwoFingers"},
    DefaultInput{action::kZoom, "Wheel"},
    DefaultInput{action::kZoom, "Pinch"},
    // What Windows makes of pinching.
    DefaultInput{action::kZoom, "Ctrl+TwoFingers"},
    DefaultInput{action::kZoom, "Ctrl+Wheel"},
    DefaultInput{action::kOrbitLeft, "Ctrl+Left"},
    DefaultInput{action::kOrbitRight, "Ctrl+Right"},
    DefaultInput{action::kOrbitUp, "Ctrl+Up"},
    DefaultInput{action::kOrbitDown, "Ctrl+Down"},
    DefaultInput{action::kPanLeft, "Ctrl+Shift+Left"},
    DefaultInput{action::kPanRight, "Ctrl+Shift+Right"},
    DefaultInput{action::kPanUp, "Ctrl+Shift+Up"},
    DefaultInput{action::kPanDown, "Ctrl+Shift+Down"},
    DefaultInput{action::kZoomIn, "+"},
    DefaultInput{action::kZoomIn, "="},  // The same key as + on many keyboards.
    DefaultInput{action::kZoomOut, "-"},
    DefaultInput{action::kZoomToFit, "Shift+Z"},
    DefaultInput{action::kZoomToSelection, "Z"},
    DefaultInput{action::kSelect, "Left+Click"},
    DefaultInput{action::kToggleSelected, "Ctrl+Left+Click"},
    DefaultInput{action::kSelectBox, "Shift+Left+Drag"},
    DefaultInput{action::kSelectAll, "Ctrl+A"},
    DefaultInput{action::kInvertSelection, "Ctrl+I"},
    DefaultInput{action::kClearSelection, "Escape"},
    DefaultInput{action::kMeshVertices, "1"},
    DefaultInput{action::kMeshEdges, "2"},
    DefaultInput{action::kMeshTriangles, "3"},
    DefaultInput{action::kMeshShells, "4"},
    DefaultInput{action::kMeshBrush, "B"},
    DefaultInput{action::kMeshBrushBigger, "]"},
    DefaultInput{action::kMeshBrushSmaller, "["},
    DefaultInput{action::kMeshBrushAdd, "Left+Drag"},
    DefaultInput{action::kMeshBrushRemove, "Ctrl+Left+Drag"},
    DefaultInput{action::kMeshBrushSize, "Shift+Wheel"},
    DefaultInput{action::kMeshGrow, "Ctrl++"},
    DefaultInput{action::kMeshGrow, "Ctrl+="},  // As for zooming.
    DefaultInput{action::kMeshShrink, "Ctrl+-"},
    DefaultInput{action::kMeshConnected, "L"},
    DefaultInput{action::kMeshExtract, "X"},
    DefaultInput{action::kMeshExtrude, "T"},
    DefaultInput{action::kMeshMerge, "M"},
    DefaultInput{action::kMeshAddFaces, "F"},
    DefaultInput{action::kMeshNextFault, "N"},
    DefaultInput{action::kMeshPreviousFault, "Shift+N"},
    DefaultInput{action::kMeshLeave, "Ctrl+Return"},
    DefaultInput{action::kMeshLeave, "Ctrl+Enter"},  // On the number pad.
    DefaultInput{action::kFront, "1"},
    DefaultInput{action::kBack, "Shift+1"},
    DefaultInput{action::kRight, "2"},
    DefaultInput{action::kLeft, "Shift+2"},
    DefaultInput{action::kTop, "3"},
    DefaultInput{action::kBottom, "Shift+3"},
    DefaultInput{action::kIsometric, "4"},
    DefaultInput{action::kSwitchProjection, "5"},
    DefaultInput{action::kSwitchMode, "G"},
    DefaultInput{action::kNextPainting, "P"},
    DefaultInput{action::kSection, "C"},
    DefaultInput{action::kMeasure, "M"},
    DefaultInput{action::kMoveTool, "W"},
    DefaultInput{action::kRotateTool, "E"},
    DefaultInput{action::kScaleTool, "R"},
    DefaultInput{action::kSettle, "S"},
    DefaultInput{action::kLayFace, "F"},
    DefaultInput{action::kPlaceAgainst, "T"},
    DefaultInput{action::kArrange, "A"},
    DefaultInput{action::kSwitchAxes, "X"},
    DefaultInput{action::kNudgeLeft, "Left"},
    DefaultInput{action::kNudgeRight, "Right"},
    DefaultInput{action::kNudgeBack, "Up"},
    DefaultInput{action::kNudgeFront, "Down"},
    DefaultInput{action::kNudgeUp, "PgUp"},
    DefaultInput{action::kNudgeDown, "PgDown"},
    DefaultInput{action::kNudgeLeftSmall, "Shift+Left"},
    DefaultInput{action::kNudgeRightSmall, "Shift+Right"},
    DefaultInput{action::kNudgeBackSmall, "Shift+Up"},
    DefaultInput{action::kNudgeFrontSmall, "Shift+Down"},
    DefaultInput{action::kNudgeUpSmall, "Shift+PgUp"},
    DefaultInput{action::kNudgeDownSmall, "Shift+PgDown"},
    DefaultInput{action::kWithoutSnapping, "Alt"},
    DefaultInput{action::kCut, "Ctrl+X"},
    DefaultInput{action::kCopy, "Ctrl+C"},
    DefaultInput{action::kPaste, "Ctrl+V"},
    DefaultInput{action::kDuplicate, "Ctrl+D"},
    DefaultInput{action::kRepair, "Ctrl+Shift+R"},
    DefaultInput{action::kMerge, "Ctrl+Shift+M"},
    DefaultInput{action::kSubtract, "Ctrl+Shift+B"},
    DefaultInput{action::kIntersect, "Ctrl+Shift+I"},
    DefaultInput{action::kDelete, "Delete"},
    DefaultInput{action::kDelete, "Backspace"},  // The key with this name on a Mac.
    DefaultInput{action::kGroup, "Ctrl+G"},
    DefaultInput{action::kUngroup, "Ctrl+Shift+G"},
    DefaultInput{action::kRename, "F2"},
    DefaultInput{action::kMoveUp, "Alt+Up"},
    DefaultInput{action::kMoveDown, "Alt+Down"},
    DefaultInput{action::kLock, "L"},
    DefaultInput{action::kUnlockAll, "Shift+L"},
    DefaultInput{action::kHide, "H"},
    DefaultInput{action::kShowAll, "Shift+H"},
    DefaultInput{action::kIsolate, "I"},
};

// Those without a default are only in menus, until the user gives them inputs.
constexpr std::array kActions = {
    ActionInfo{action::kNew, ActionKind::kOnce},
    ActionInfo{action::kNewWindow, ActionKind::kOnce},
    ActionInfo{action::kOpenInNewWindow, ActionKind::kOnce},
    ActionInfo{action::kCloseWindow, ActionKind::kOnce},
    ActionInfo{action::kOpen, ActionKind::kOnce},
    ActionInfo{action::kOpenAgain, ActionKind::kOnce},
    ActionInfo{action::kAddFiles, ActionKind::kOnce},
    ActionInfo{action::kSave, ActionKind::kOnce},
    ActionInfo{action::kSaveAs, ActionKind::kOnce},
    ActionInfo{action::kExport, ActionKind::kOnce},
    ActionInfo{action::kExportSelection, ActionKind::kOnce},
    ActionInfo{action::kOpenInSlicer, ActionKind::kOnce},
    ActionInfo{action::kQuit, ActionKind::kOnce},
    ActionInfo{action::kUndo, ActionKind::kOnce},
    ActionInfo{action::kRedo, ActionKind::kOnce},
    ActionInfo{action::kCut, ActionKind::kOnce},
    ActionInfo{action::kCopy, ActionKind::kOnce},
    ActionInfo{action::kPaste, ActionKind::kOnce},
    ActionInfo{action::kDuplicate, ActionKind::kOnce},
    ActionInfo{action::kMakeCopies, ActionKind::kOnce},
    ActionInfo{action::kDelete, ActionKind::kOnce},
    ActionInfo{action::kRename, ActionKind::kOnce},
    ActionInfo{action::kGroup, ActionKind::kOnce},
    ActionInfo{action::kUngroup, ActionKind::kOnce},
    ActionInfo{action::kSeparate, ActionKind::kOnce},
    ActionInfo{action::kLock, ActionKind::kOnce},
    ActionInfo{action::kUnlockAll, ActionKind::kOnce},
    ActionInfo{action::kMoveUp, ActionKind::kOnce},
    ActionInfo{action::kMoveDown, ActionKind::kOnce},
    ActionInfo{action::kSettings, ActionKind::kOnce},
    ActionInfo{action::kCustomizeControls, ActionKind::kOnce},
    ActionInfo{action::kPlugins, ActionKind::kOnce},
    ActionInfo{action::kCheckForUpdates, ActionKind::kOnce},
    ActionInfo{action::kShowLog, ActionKind::kOnce},
    ActionInfo{action::kAbout, ActionKind::kOnce},
    ActionInfo{action::kSelect, ActionKind::kPoint},
    ActionInfo{action::kToggleSelected, ActionKind::kPoint},
    ActionInfo{action::kSelectBox, ActionKind::kBox},
    ActionInfo{action::kSelectAll, ActionKind::kOnce},
    ActionInfo{action::kInvertSelection, ActionKind::kOnce},
    ActionInfo{action::kSelectFaces, ActionKind::kOnce},
    ActionInfo{action::kClearSelection, ActionKind::kOnce},
    ActionInfo{action::kEditMesh, ActionKind::kOnce},
    ActionInfo{action::kMeshVertices, ActionKind::kOnce},
    ActionInfo{action::kMeshEdges, ActionKind::kOnce},
    ActionInfo{action::kMeshTriangles, ActionKind::kOnce},
    ActionInfo{action::kMeshShells, ActionKind::kOnce},
    ActionInfo{action::kMeshBrush, ActionKind::kOnce},
    ActionInfo{action::kMeshBrushAdd, ActionKind::kBox},
    ActionInfo{action::kMeshBrushRemove, ActionKind::kBox},
    ActionInfo{action::kMeshBrushSize, ActionKind::kScroll},
    ActionInfo{action::kMeshBrushBigger, ActionKind::kOnce},
    ActionInfo{action::kMeshBrushSmaller, ActionKind::kOnce},
    ActionInfo{action::kMeshGrow, ActionKind::kOnce},
    ActionInfo{action::kMeshShrink, ActionKind::kOnce},
    ActionInfo{action::kMeshConnected, ActionKind::kOnce},
    ActionInfo{action::kMeshLasso, ActionKind::kOnce},
    ActionInfo{action::kMeshSaveSelection, ActionKind::kOnce},
    ActionInfo{action::kMeshExtract, ActionKind::kOnce},
    ActionInfo{action::kMeshExtrude, ActionKind::kOnce},
    ActionInfo{action::kMeshLineUp, ActionKind::kOnce},
    ActionInfo{action::kMeshMerge, ActionKind::kOnce},
    ActionInfo{action::kMeshAddFaces, ActionKind::kOnce},
    ActionInfo{action::kMeshDivide, ActionKind::kOnce},
    ActionInfo{action::kMeshRemesh, ActionKind::kOnce},
    ActionInfo{action::kMeshSimplify, ActionKind::kOnce},
    ActionInfo{action::kMeshSmooth, ActionKind::kOnce},
    ActionInfo{action::kMeshNextFault, ActionKind::kOnce},
    ActionInfo{action::kMeshPreviousFault, ActionKind::kOnce},
    ActionInfo{action::kMeshAllFaults, ActionKind::kOnce},
    ActionInfo{action::kMeshStitch, ActionKind::kOnce},
    ActionInfo{action::kMeshFillHoles, ActionKind::kOnce},
    ActionInfo{action::kMeshTurnFaces, ActionKind::kOnce},
    ActionInfo{action::kMeshRemoveFaulty, ActionKind::kOnce},
    ActionInfo{action::kMeshSplitShared, ActionKind::kOnce},
    ActionInfo{action::kMeshResolve, ActionKind::kOnce},
    ActionInfo{action::kMeshWrap, ActionKind::kOnce},
    ActionInfo{action::kMeshThicken, ActionKind::kOnce},
    ActionInfo{action::kMeshLeave, ActionKind::kOnce},
    ActionInfo{action::kOrbit, ActionKind::kMoveView},
    ActionInfo{action::kPan, ActionKind::kMoveView},
    ActionInfo{action::kZoom, ActionKind::kZoom},
    ActionInfo{action::kOrbitLeft, ActionKind::kOnce},
    ActionInfo{action::kOrbitRight, ActionKind::kOnce},
    ActionInfo{action::kOrbitUp, ActionKind::kOnce},
    ActionInfo{action::kOrbitDown, ActionKind::kOnce},
    ActionInfo{action::kPanLeft, ActionKind::kOnce},
    ActionInfo{action::kPanRight, ActionKind::kOnce},
    ActionInfo{action::kPanUp, ActionKind::kOnce},
    ActionInfo{action::kPanDown, ActionKind::kOnce},
    ActionInfo{action::kZoomIn, ActionKind::kOnce},
    ActionInfo{action::kZoomOut, ActionKind::kOnce},
    ActionInfo{action::kZoomToFit, ActionKind::kOnce},
    ActionInfo{action::kZoomToSelection, ActionKind::kOnce},
    ActionInfo{action::kFront, ActionKind::kOnce},
    ActionInfo{action::kBack, ActionKind::kOnce},
    ActionInfo{action::kLeft, ActionKind::kOnce},
    ActionInfo{action::kRight, ActionKind::kOnce},
    ActionInfo{action::kTop, ActionKind::kOnce},
    ActionInfo{action::kBottom, ActionKind::kOnce},
    ActionInfo{action::kIsometric, ActionKind::kOnce},
    ActionInfo{action::kSwitchProjection, ActionKind::kOnce},
    ActionInfo{action::kShaded, ActionKind::kOnce},
    ActionInfo{action::kEdges, ActionKind::kOnce},
    ActionInfo{action::kWireframe, ActionKind::kOnce},
    ActionInfo{action::kXray, ActionKind::kOnce},
    ActionInfo{action::kSmoothShading, ActionKind::kOnce},
    ActionInfo{action::kSection, ActionKind::kOnce},
    ActionInfo{action::kMeasure, ActionKind::kOnce},
    ActionInfo{action::kDimensions, ActionKind::kOnce},
    ActionInfo{action::kWorkPlane, ActionKind::kOnce},
    ActionInfo{action::kCheckFit, ActionKind::kOnce},
    ActionInfo{action::kBalance, ActionKind::kOnce},
    ActionInfo{action::kOverhangs, ActionKind::kOnce},
    ActionInfo{action::kThinWalls, ActionKind::kOnce},
    ActionInfo{action::kSwitchMode, ActionKind::kOnce},
    ActionInfo{action::kNextPainting, ActionKind::kOnce},
    ActionInfo{action::kPlaceOrigin, ActionKind::kOnce},
    ActionInfo{action::kGroundSettings, ActionKind::kOnce},
    ActionInfo{action::kSnapToObjects, ActionKind::kOnce},
    ActionInfo{action::kSnapToGrid, ActionKind::kOnce},
    ActionInfo{action::kShowToolNames, ActionKind::kOnce},
    ActionInfo{action::kShowTooltips, ActionKind::kOnce},
    ActionInfo{action::kShowCube, ActionKind::kOnce},
    ActionInfo{action::kDarkForNow, ActionKind::kOnce},
    ActionInfo{action::kShowObjectList, ActionKind::kOnce},
    ActionInfo{action::kShowFaults, ActionKind::kOnce},
    ActionInfo{action::kHide, ActionKind::kOnce},
    ActionInfo{action::kShowAll, ActionKind::kOnce},
    ActionInfo{action::kIsolate, ActionKind::kOnce},
    ActionInfo{action::kMoveTool, ActionKind::kOnce},
    ActionInfo{action::kRotateTool, ActionKind::kOnce},
    ActionInfo{action::kScaleTool, ActionKind::kOnce},
    ActionInfo{action::kSwitchAxes, ActionKind::kOnce},
    ActionInfo{action::kPlacePivot, ActionKind::kOnce},
    ActionInfo{action::kWithoutSnapping, ActionKind::kWhileHeld},
    ActionInfo{action::kSettle, ActionKind::kOnce},
    ActionInfo{action::kLayFace, ActionKind::kOnce},
    ActionInfo{action::kPlaceAgainst, ActionKind::kOnce},
    ActionInfo{action::kArrange, ActionKind::kOnce},
    ActionInfo{action::kAddPlate, ActionKind::kOnce},
    ActionInfo{action::kPlateSettings, ActionKind::kOnce},
    ActionInfo{action::kAlignLeft, ActionKind::kOnce},
    ActionInfo{action::kAlignMiddleX, ActionKind::kOnce},
    ActionInfo{action::kAlignRight, ActionKind::kOnce},
    ActionInfo{action::kAlignFront, ActionKind::kOnce},
    ActionInfo{action::kAlignMiddleY, ActionKind::kOnce},
    ActionInfo{action::kAlignBack, ActionKind::kOnce},
    ActionInfo{action::kAlignBottom, ActionKind::kOnce},
    ActionInfo{action::kAlignMiddleZ, ActionKind::kOnce},
    ActionInfo{action::kAlignTop, ActionKind::kOnce},
    ActionInfo{action::kEqualGapsX, ActionKind::kOnce},
    ActionInfo{action::kEqualGapsY, ActionKind::kOnce},
    ActionInfo{action::kEqualGapsZ, ActionKind::kOnce},
    ActionInfo{action::kPushLeft, ActionKind::kOnce},
    ActionInfo{action::kPushRight, ActionKind::kOnce},
    ActionInfo{action::kPushFront, ActionKind::kOnce},
    ActionInfo{action::kPushBack, ActionKind::kOnce},
    ActionInfo{action::kPushDown, ActionKind::kOnce},
    ActionInfo{action::kPushUp, ActionKind::kOnce},
    ActionInfo{action::kMirrorX, ActionKind::kOnce},
    ActionInfo{action::kMirrorY, ActionKind::kOnce},
    ActionInfo{action::kMirrorZ, ActionKind::kOnce},
    ActionInfo{action::kNudgeLeft, ActionKind::kOnce},
    ActionInfo{action::kNudgeRight, ActionKind::kOnce},
    ActionInfo{action::kNudgeBack, ActionKind::kOnce},
    ActionInfo{action::kNudgeFront, ActionKind::kOnce},
    ActionInfo{action::kNudgeUp, ActionKind::kOnce},
    ActionInfo{action::kNudgeDown, ActionKind::kOnce},
    ActionInfo{action::kNudgeLeftSmall, ActionKind::kOnce},
    ActionInfo{action::kNudgeRightSmall, ActionKind::kOnce},
    ActionInfo{action::kNudgeBackSmall, ActionKind::kOnce},
    ActionInfo{action::kNudgeFrontSmall, ActionKind::kOnce},
    ActionInfo{action::kNudgeUpSmall, ActionKind::kOnce},
    ActionInfo{action::kNudgeDownSmall, ActionKind::kOnce},
    ActionInfo{action::kInsertBox, ActionKind::kOnce},
    ActionInfo{action::kInsertCylinder, ActionKind::kOnce},
    ActionInfo{action::kInsertCone, ActionKind::kOnce},
    ActionInfo{action::kInsertPyramid, ActionKind::kOnce},
    ActionInfo{action::kInsertSphere, ActionKind::kOnce},
    ActionInfo{action::kInsertWedge, ActionKind::kOnce},
    ActionInfo{action::kInsertPrism, ActionKind::kOnce},
    ActionInfo{action::kInsertTetrahedron, ActionKind::kOnce},
    ActionInfo{action::kInsertTorus, ActionKind::kOnce},
    ActionInfo{action::kInsertTube, ActionKind::kOnce},
    ActionInfo{action::kHoleBox, ActionKind::kOnce},
    ActionInfo{action::kHoleCylinder, ActionKind::kOnce},
    ActionInfo{action::kHoleCone, ActionKind::kOnce},
    ActionInfo{action::kHolePyramid, ActionKind::kOnce},
    ActionInfo{action::kHoleSphere, ActionKind::kOnce},
    ActionInfo{action::kHoleWedge, ActionKind::kOnce},
    ActionInfo{action::kHolePrism, ActionKind::kOnce},
    ActionInfo{action::kHoleTetrahedron, ActionKind::kOnce},
    ActionInfo{action::kHoleTorus, ActionKind::kOnce},
    ActionInfo{action::kInsertText, ActionKind::kOnce},
    ActionInfo{action::kTextOnFace, ActionKind::kOnce},
    ActionInfo{action::kOutline, ActionKind::kOnce},
    ActionInfo{action::kScrewHole, ActionKind::kOnce},
    ActionInfo{action::kHoleTube, ActionKind::kOnce},
    ActionInfo{action::kRepair, ActionKind::kOnce},
    ActionInfo{action::kRepairScripts, ActionKind::kOnce},
    ActionInfo{action::kMerge, ActionKind::kOnce},
    ActionInfo{action::kJoin, ActionKind::kOnce},
    ActionInfo{action::kSubtract, ActionKind::kOnce},
    ActionInfo{action::kSubtractFromAll, ActionKind::kOnce},
    ActionInfo{action::kIntersect, ActionKind::kOnce},
    ActionInfo{action::kSplit, ActionKind::kOnce},
    ActionInfo{action::kMoveFace, ActionKind::kOnce},
    ActionInfo{action::kColor, ActionKind::kOnce},
    ActionInfo{action::kPaintBrush, ActionKind::kOnce},
    ActionInfo{action::kHollow, ActionKind::kOnce},
    ActionInfo{action::kThicken, ActionKind::kOnce},
    ActionInfo{action::kSimplify, ActionKind::kOnce},
    ActionInfo{action::kSmooth, ActionKind::kOnce},
    ActionInfo{action::kOffset, ActionKind::kOnce},
    ActionInfo{action::kRoundEdges, ActionKind::kOnce},
    ActionInfo{action::kThread, ActionKind::kOnce},
    ActionInfo{action::kExtrudeDown, ActionKind::kOnce},
    ActionInfo{action::kCutHoles, ActionKind::kOnce},
};

constexpr std::array<std::string_view, 3> kHeldKeys = {"Ctrl", "Shift", "Alt"};
constexpr std::array<std::string_view, 5> kButtons = {"Left", "Right", "Middle", "Back", "Forward"};
constexpr std::array<std::string_view, 3> kGestures = {"Wheel", "TwoFingers", "Pinch"};
constexpr std::array<std::pair<std::string_view, std::string_view>, 5> kOtherNames = {
    {{"Del", "Delete"},
     {"Esc", "Escape"},
     {"Ins", "Insert"},
     {"PageUp", "PgUp"},
     {"PageDown", "PgDown"}}};
constexpr std::array<std::string_view, 3> kButtonUses = {"Click", "DoubleClick", "Drag"};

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
    if (KindOf(action)) {
      for (const std::string& input : inputs) {
        ListOf(action).emplace(input, action);
      }
    }
  }
  for (const DefaultInput& entry : kDefaults) {
    if (!custom.contains(entry.action)) {
      ListOf(entry.action).emplace(entry.input, entry.action);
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
    // Keys are written like "Escape" and "A". Some have two names, and only one is used here.
    rest = last;
    for (const auto& [other, name] : kOtherNames) {
      if (SameWord(last, other)) {
        rest = name;
      }
    }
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

std::span<const ActionInfo> AllActions() { return kActions; }

std::optional<ActionKind> KindOf(std::string_view action) {
  if (IsPluginTool(action)) {
    return ActionKind::kOnce;
  }
  const auto found = std::ranges::find(kActions, action, &ActionInfo::id);
  return found != kActions.end() ? std::optional(found->kind) : std::nullopt;
}

bool IsForMesh(std::string_view action) { return action.starts_with("mesh."); }

bool CanStart(std::string_view input, ActionKind kind) {
  const bool is_held_key = std::ranges::find(kHeldKeys, input) != kHeldKeys.end();
  const auto is = [input](std::string_view end) {
    return input == end || (input.ends_with(end) && input.size() > end.size() &&
                            input[input.size() - end.size() - 1] == '+');
  };
  const bool scrolls = is("Wheel") || is("TwoFingers");
  switch (kind) {
    case ActionKind::kWhileHeld:
      return is_held_key;
    case ActionKind::kZoom:
      return is("Drag") || scrolls || is("Pinch");
    case ActionKind::kMoveView:
      return is("Drag") || scrolls;
    case ActionKind::kBox:
      return is("Drag");
    case ActionKind::kScroll:
      return scrolls;
    case ActionKind::kPoint:
      return is("Click");
    case ActionKind::kOnce:
      break;
  }
  return !is_held_key && !scrolls && !is("Drag") && !is("Pinch");
}

std::optional<Reserved> WhyReserved(std::string_view input, System system) {
  using List = std::initializer_list<std::string_view>;
  const auto is_one_of = [input](List list) {
    return std::ranges::find(list, input) != list.end();
  };
  if (is_one_of({"Tab", "Shift+Tab", "Shift+Backtab", "Backtab"})) {
    return Reserved::kForFocus;
  }
  if (system == System::kMacOs) {
    // Ctrl is Command there.
    if (is_one_of({"Ctrl+Tab", "Ctrl+Shift+Tab", "Ctrl+Space", "Ctrl+Alt+Space", "Ctrl+H",
                   "Ctrl+Alt+H", "Ctrl+M", "Ctrl+Alt+Escape", "Ctrl+Shift+3", "Ctrl+Shift+4",
                   "Ctrl+Shift+5", "Ctrl+Shift+Q", "Ctrl+Alt+D"})) {
      return Reserved::kBySystem;
    }
    return std::nullopt;
  }
  if (is_one_of({"Alt+Tab", "Alt+Shift+Tab", "Alt+Shift+Backtab", "Alt+F4", "Alt+Space",
                 "Alt+Escape", "Ctrl+Alt+Delete"})) {
    return Reserved::kBySystem;
  }
  if (system == System::kWindows &&
      is_one_of({"Ctrl+Escape", "Ctrl+Shift+Escape", "Ctrl+Alt+Tab", "Print", "Alt+Print"})) {
    return Reserved::kBySystem;
  }
  if (system == System::kLinux && input.starts_with("Ctrl+Alt+F") && input.size() > 10) {
    return Reserved::kBySystem;  // Changes to another screen.
  }
  constexpr std::string_view kAlt = "Alt+";
  if (input.starts_with(kAlt) && input.size() == kAlt.size() + 1 && input.back() >= 'A' &&
      input.back() <= 'Z') {
    return Reserved::kForMenus;
  }
  return std::nullopt;
}

namespace {

// Leaves out what is the same without it.
CustomInputs Simplified(const CustomInputs& custom, std::string_view action) {
  const std::vector<std::string> inputs = InputMap(custom).InputsFor(action);
  CustomInputs without = custom;
  without.erase(std::string(action));
  return InputMap(without).InputsFor(action) == inputs && DefaultInputsFor(action) == inputs
             ? without
             : custom;
}

}  // namespace

CustomInputs WithInput(const CustomInputs& custom, std::string_view action,
                       const std::string& input) {
  const InputMap map(custom);
  std::vector<std::string> inputs = map.InputsFor(action);
  if (std::ranges::find(inputs, input) != inputs.end()) {
    return custom;
  }
  inputs.push_back(input);
  std::ranges::sort(inputs);
  CustomInputs result = custom;
  result[std::string(action)] = std::move(inputs);
  // An action that only has its defaults loses it by itself, and gets it back by itself.
  if (const auto owner = map.OwnerBeside(action, input)) {
    if (const auto found = result.find(*owner); found != result.end()) {
      std::erase(found->second, input);
      result = Simplified(result, *owner);
    }
  }
  return Simplified(result, action);
}

CustomInputs WithoutInput(const CustomInputs& custom, std::string_view action,
                          std::string_view input) {
  std::vector<std::string> inputs = InputMap(custom).InputsFor(action);
  std::erase(inputs, input);
  CustomInputs result = custom;
  result[std::string(action)] = std::move(inputs);
  return Simplified(result, action);
}

CustomInputs WithDefaults(CustomInputs custom, std::span<const std::string_view> actions) {
  for (const std::string_view action : actions) {
    custom.erase(std::string(action));
  }
  return custom;
}

std::vector<std::string> DefaultInputsFor(std::string_view action) {
  std::vector<std::string> result;
  for (const DefaultInput& entry : kDefaults) {
    if (entry.action == action) {
      result.emplace_back(entry.input);
    }
  }
  std::ranges::sort(result);
  return result;
}

std::optional<std::string_view> InputMap::ActionFor(std::string_view input,
                                                    bool is_editing_mesh) const {
  if (is_editing_mesh) {
    if (const auto found = for_mesh_.find(input); found != for_mesh_.end()) {
      return found->second;
    }
  }
  const auto found = usual_.find(input);
  return found != usual_.end() ? std::optional<std::string_view>(found->second) : std::nullopt;
}

std::optional<std::string_view> InputMap::OwnerBeside(std::string_view action,
                                                      std::string_view input) const {
  const Actions& list = ListOf(action);
  const auto found = list.find(input);
  return found != list.end() ? std::optional<std::string_view>(found->second) : std::nullopt;
}

std::vector<std::string> InputMap::InputsFor(std::string_view action) const {
  std::vector<std::string> result;
  for (const auto& [input, mapped_action] : ListOf(action)) {
    if (mapped_action == action) {
      result.push_back(input);
    }
  }
  return result;
}

}  // namespace mulciber
