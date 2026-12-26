#include "core/input/input_map.h"

#include <gtest/gtest.h>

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

TEST(InputMapTest, EveryDefaultIsWrittenInTheUsualForm) {
  const InputMap map;
  for (const std::string_view action :
       {action::kOrbit, action::kPan, action::kZoomIn, action::kZoomOut, action::kZoom,
        action::kSelectBox, action::kToggleSelected, action::kPanLeft}) {
    for (const std::string& input : map.InputsFor(action)) {
      EXPECT_EQ(NormalizeInput(input), input);
    }
  }
}

TEST(InputMapTest, UnderstandsInputsThatPeopleWrite) {
  EXPECT_EQ(NormalizeInput(" shift + CTRL+left+drag\n"), "Ctrl+Shift+Left+Drag");
  EXPECT_EQ(NormalizeInput("ctrl++"), "Ctrl++");
  EXPECT_EQ(NormalizeInput("+"), "+");
  EXPECT_EQ(NormalizeInput("alt+twofingers"), "Alt+TwoFingers");
  EXPECT_EQ(NormalizeInput("a"), "A");
  EXPECT_EQ(NormalizeInput("alt"), "Alt");
  EXPECT_EQ(NormalizeInput("Ctrl+Left"), "Ctrl+Left");
  for (const std::string_view wrong :
       {"", "  ", "Drag", "Ctrl+", "Ctrl+Alt", "Space+Left+Drag", "A+B", "++", "+A", "Ctrl+Drag",
        "Left+Right+Click", "two words"}) {
    EXPECT_FALSE(NormalizeInput(wrong).has_value()) << wrong;
  }
}

}  // namespace
}  // namespace mulciber
