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
  EXPECT_EQ(map.InputsFor(action::kZoom), (std::vector<std::string>{"Pinch", "Wheel"}));
  EXPECT_TRUE(map.InputsFor("unknown").empty());
}

}  // namespace
}  // namespace mulciber
