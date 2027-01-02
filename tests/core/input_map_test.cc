#include "core/input/input_map.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <set>
#include <string>

#include "core/input/input_presets.h"

namespace mulciber {
namespace {

TEST(InputMapTest, FindsTheActionOfAnInput) {
  const InputMap map;
  EXPECT_EQ(map.ActionFor("Middle+Drag"), action::kPan);
  EXPECT_EQ(map.ActionFor("Shift+Right+Drag"), action::kPan);
  EXPECT_EQ(map.ActionFor("Right+Drag"), action::kOrbit);
  EXPECT_FALSE(map.ActionFor("Alt+Right+Drag").has_value());
}

TEST(InputMapTest, ListsAllInputsOfAnAction) {
  const InputMap map;
  EXPECT_EQ(map.InputsFor(action::kZoom),
            (std::vector<std::string>{"Ctrl+TwoFingers", "Ctrl+Wheel", "Pinch", "Wheel"}));
  EXPECT_TRUE(map.InputsFor("unknown").empty());
}

TEST(InputMapTest, CustomInputsReplaceTheDefaults) {
  const InputMap map({{"camera.pan", {"Right+Drag", "Alt+Left+Drag"}},
                      {"view.front", {}},
                      {"view.back", {"Alt+Left+Drag"}},
                      {"view.xray", {"X"}},
                      {"from.a.newer.version", {"Z"}}});
  EXPECT_EQ(map.ActionFor("X"), action::kXray);
  EXPECT_EQ(map.InputsFor(action::kPan), (std::vector<std::string>{"Alt+Left+Drag", "Right+Drag"}));
  EXPECT_FALSE(map.ActionFor("Middle+Drag").has_value());
  // Taken from orbiting, which keeps its others.
  EXPECT_EQ(map.InputsFor(action::kOrbit), (std::vector<std::string>{"Left+Drag", "TwoFingers"}));
  EXPECT_TRUE(map.InputsFor(action::kFront).empty());
  EXPECT_TRUE(map.InputsFor(action::kBack).empty());
  EXPECT_EQ(map.ActionFor("Z"), action::kZoomToSelection);
}

TEST(InputMapTest, EveryDefaultIsInTheUsualFormAndFitsItsAction) {
  const InputMap map;
  for (const ActionInfo& action : AllActions()) {
    // No default is used twice.
    EXPECT_EQ(map.InputsFor(action.id), DefaultInputsFor(action.id)) << action.id;
    for (const std::string& input : DefaultInputsFor(action.id)) {
      EXPECT_EQ(NormalizeInput(input), input);
      EXPECT_TRUE(CanStart(input, action.kind)) << input;
      for (const System system : {System::kWindows, System::kMacOs, System::kLinux}) {
        EXPECT_FALSE(WhyReserved(input, system).has_value()) << input;
      }
    }
  }
}

TEST(InputMapTest, KnowsWhatCanStartAnAction) {
  EXPECT_TRUE(CanStart("Ctrl+Left", ActionKind::kOnce));
  EXPECT_TRUE(CanStart("Back+Click", ActionKind::kOnce));
  EXPECT_TRUE(CanStart("Shift+Left+DoubleClick", ActionKind::kOnce));
  EXPECT_TRUE(CanStart("+", ActionKind::kOnce));
  EXPECT_FALSE(CanStart("Left+Drag", ActionKind::kOnce));
  EXPECT_FALSE(CanStart("Ctrl+Wheel", ActionKind::kOnce));
  EXPECT_FALSE(CanStart("Alt", ActionKind::kOnce));
  EXPECT_TRUE(CanStart("Alt+TwoFingers", ActionKind::kMoveView));
  EXPECT_FALSE(CanStart("Pinch", ActionKind::kMoveView));
  EXPECT_TRUE(CanStart("Pinch", ActionKind::kZoom));
  EXPECT_FALSE(CanStart("A", ActionKind::kZoom));
  EXPECT_FALSE(CanStart("Wheel", ActionKind::kBox));
  EXPECT_TRUE(CanStart("Shift+Wheel", ActionKind::kScroll));
  EXPECT_FALSE(CanStart("Left+Drag", ActionKind::kScroll));
  EXPECT_TRUE(CanStart("Alt+Left+Click", ActionKind::kPoint));
  EXPECT_FALSE(CanStart("Left+DoubleClick", ActionKind::kPoint));
  EXPECT_TRUE(CanStart("Shift", ActionKind::kWhileHeld));
  EXPECT_FALSE(CanStart("Shift+A", ActionKind::kWhileHeld));
}

TEST(InputMapTest, KnowsWhatTheSystemKeepsForItself) {
  EXPECT_EQ(WhyReserved("Alt+F4", System::kWindows), Reserved::kBySystem);
  EXPECT_EQ(WhyReserved("Alt+F4", System::kMacOs), std::nullopt);
  EXPECT_EQ(WhyReserved("Ctrl+Space", System::kMacOs), Reserved::kBySystem);
  EXPECT_EQ(WhyReserved("Ctrl+Space", System::kWindows), std::nullopt);
  EXPECT_EQ(WhyReserved("Ctrl+Alt+F2", System::kLinux), Reserved::kBySystem);
  EXPECT_EQ(WhyReserved("Ctrl+Alt+F", System::kLinux), std::nullopt);
  EXPECT_EQ(WhyReserved("Alt+F", System::kLinux), Reserved::kForMenus);
  EXPECT_EQ(WhyReserved("Alt+F", System::kMacOs), std::nullopt);
  EXPECT_EQ(WhyReserved("Tab", System::kMacOs), Reserved::kForFocus);
}

TEST(InputMapTest, AnInputIsTakenFromTheActionThatHasIt) {
  // From one with defaults, which gets it back when it is free again.
  CustomInputs custom = WithInput({}, action::kPan, "Right+Drag");
  EXPECT_EQ(custom.size(), 1U);
  EXPECT_EQ(InputMap(custom).ActionFor("Right+Drag"), action::kPan);
  EXPECT_EQ(InputMap(custom).InputsFor(action::kPan).size(), 4U);
  custom = WithoutInput(custom, action::kPan, "Right+Drag");
  EXPECT_EQ(custom, CustomInputs());
  EXPECT_EQ(InputMap(custom).ActionFor("Right+Drag"), action::kOrbit);

  // From one that was changed too.
  custom = WithInput({}, action::kXray, "Q");
  custom = WithInput(custom, action::kEdges, "Q");
  EXPECT_EQ(InputMap(custom).ActionFor("Q"), action::kEdges);
  EXPECT_TRUE(InputMap(custom).InputsFor(action::kXray).empty());
}

TEST(InputMapTest, RemovingTheLastInputLeavesNone) {
  const CustomInputs custom = WithoutInput({}, action::kFront, "1");
  EXPECT_EQ(custom, (CustomInputs{{"view.front", {}}}));
  EXPECT_EQ(WithInput(custom, action::kFront, "1"), CustomInputs());
}

TEST(InputMapTest, ResettingLeavesOtherActionsAsTheyAre) {
  CustomInputs custom = WithInput({{"from.a.newer.version", {"F9"}}}, action::kPan, "1");
  custom = WithoutInput(custom, action::kFront, "1");
  const std::array actions = {action::kFront};
  custom = WithDefaults(custom, actions);
  EXPECT_FALSE(custom.contains(action::kFront));
  EXPECT_TRUE(custom.contains("from.a.newer.version"));
  // The user gave it to panning.
  EXPECT_EQ(InputMap(custom).ActionFor("1"), action::kPan);
}

TEST(InputMapTest, ToolsOfPluginsAreActionsWithoutDefaults) {
  const std::string tool = "plugin:a.b:drill";
  EXPECT_EQ(KindOf(tool), ActionKind::kOnce);
  EXPECT_EQ(KindOf("unknown"), std::nullopt);
  EXPECT_TRUE(InputMap().InputsFor(tool).empty());
  // Takes a key from an action of the app, and gives it back.
  const std::vector<std::string> undo = InputMap().InputsFor(action::kUndo);
  ASSERT_FALSE(undo.empty());
  const CustomInputs custom = WithInput({}, tool, undo[0]);
  EXPECT_EQ(InputMap(custom).ActionFor(undo[0]), tool);
  const CustomInputs without = WithoutInput(custom, tool, undo[0]);
  EXPECT_FALSE(without.contains(tool));
}

TEST(InputMapTest, MeshEditingHasInputsOfItsOwn) {
  const InputMap map;
  EXPECT_EQ(map.ActionFor("1"), action::kFront);
  EXPECT_EQ(map.ActionFor("1", true), action::kMeshVertices);
  EXPECT_FALSE(map.ActionFor("Ctrl+Return").has_value());
  EXPECT_EQ(map.ActionFor("Ctrl+Z", true), action::kUndo);  // The others still work.
  EXPECT_EQ(map.OwnerBeside(action::kMeshGrow, "1"), action::kMeshVertices);
  EXPECT_EQ(map.OwnerBeside(action::kPan, "1"), action::kFront);

  // Giving an input to one of them takes nothing from the others, and the other way round.
  const CustomInputs grow = WithInput({}, action::kMeshGrow, "2");
  EXPECT_EQ(InputMap(grow).ActionFor("2"), action::kRight);
  EXPECT_EQ(InputMap(grow).ActionFor("2", true), action::kMeshGrow);
  EXPECT_TRUE(InputMap(grow).InputsFor(action::kMeshEdges).empty());
  const CustomInputs pan = WithInput({}, action::kXray, "3");
  EXPECT_EQ(InputMap(pan).ActionFor("3"), action::kXray);
  EXPECT_EQ(InputMap(pan).ActionFor("3", true), action::kMeshTriangles);
}

TEST(InputMapTest, UnderstandsInputsThatPeopleWrite) {
  EXPECT_EQ(NormalizeInput(" shift + CTRL+left+drag\n"), "Ctrl+Shift+Left+Drag");
  EXPECT_EQ(NormalizeInput("ctrl++"), "Ctrl++");
  EXPECT_EQ(NormalizeInput("+"), "+");
  EXPECT_EQ(NormalizeInput("alt+twofingers"), "Alt+TwoFingers");
  EXPECT_EQ(NormalizeInput("a"), "A");
  EXPECT_EQ(NormalizeInput("alt"), "Alt");
  // Qt's name for it.
  EXPECT_EQ(NormalizeInput("Shift+Del"), "Shift+Delete");
  EXPECT_EQ(NormalizeInput("Ctrl+Left"), "Ctrl+Left");
  for (const std::string_view wrong :
       {"", "  ", "Drag", "Ctrl+", "Ctrl+Alt", "Space+Left+Drag", "A+B", "++", "+A", "Ctrl+Drag",
        "Left+Right+Click", "two words"}) {
    EXPECT_FALSE(NormalizeInput(wrong).has_value()) << wrong;
  }
}

TEST(InputPresetTest, EveryInputWorksOnEverySystemAndIsGivenOnce) {
  for (const InputPreset preset : AllInputPresets()) {
    std::set<std::string> used;
    const InputMap map(InputsOf(preset));
    for (const auto& [id, inputs] : InputsOf(preset)) {
      const auto action = std::ranges::find(AllActions(), std::string_view(id), &ActionInfo::id);
      ASSERT_NE(action, AllActions().end()) << id;
      // Else it would only repeat the default.
      EXPECT_NE(inputs, DefaultInputsFor(id)) << id;
      EXPECT_EQ(map.InputsFor(id), inputs) << id;
      for (const std::string& input : inputs) {
        EXPECT_TRUE(used.insert(input).second) << input;
        EXPECT_EQ(NormalizeInput(input), input);
        EXPECT_TRUE(CanStart(input, action->kind)) << input;
        for (const System system : {System::kWindows, System::kMacOs, System::kLinux}) {
          EXPECT_FALSE(WhyReserved(input, system).has_value()) << input;
        }
      }
    }
  }
}

TEST(InputPresetTest, TheViewCanAlwaysBeMovedAndObjectsSelected) {
  for (const InputPreset preset : AllInputPresets()) {
    const InputMap map(InputsOf(preset));
    for (const std::string_view id :
         {action::kOrbit, action::kPan, action::kZoom, action::kSelect, action::kToggleSelected,
          action::kSelectBox, action::kZoomToFit, action::kMoveTool, action::kRotateTool,
          action::kScaleTool, action::kUndo, action::kSave, action::kDelete}) {
      EXPECT_FALSE(map.InputsFor(id).empty()) << id;
    }
    // With a trackpad too.
    EXPECT_EQ(map.ActionFor("TwoFingers"), action::kOrbit);
    EXPECT_EQ(map.ActionFor("Shift+TwoFingers"), action::kPan);
    EXPECT_EQ(map.ActionFor("Pinch"), action::kZoom);
  }
}

TEST(InputPresetTest, KnowsWhichIsInUse) {
  for (const InputPreset preset : AllInputPresets()) {
    EXPECT_EQ(PresetWith(InputsOf(preset)), preset);
    const CustomInputs changed = WithInput(InputsOf(preset), action::kXray, "F9");
    EXPECT_FALSE(PresetWith(changed).has_value());
    EXPECT_EQ(PresetWith(WithoutInput(changed, action::kXray, "F9")), preset);
  }
}

}  // namespace
}  // namespace mulciber
