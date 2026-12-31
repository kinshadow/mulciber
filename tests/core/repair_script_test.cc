#include "core/mesh_ops/runner/repair_script.h"

#include <gtest/gtest.h>

#include <algorithm>

#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

TEST(RepairScriptTest, IncludedOnesHaveOnlyStepsThatAreAllowed) {
  for (const std::string_view name : kIncludedRepairs) {
    const RepairScript* const script = FindIncludedRepair(name);
    ASSERT_NE(script, nullptr) << name;
    EXPECT_FALSE(script->empty());
    for (const RepairStep& step : *script) {
      const MeshOperation* const operation = FindOperation(step.operation);
      // The app can be built without some (MO3).
      EXPECT_TRUE(operation == nullptr || CanBeRepairStep(operation->info())) << step.operation;
    }
  }
  EXPECT_EQ(FindIncludedRepair("Standard"), nullptr);
}

TEST(RepairScriptTest, OperationsForASelectionCannotBeSteps) {
  if (const MeshOperation* const operation = FindOperation("delete")) {
    EXPECT_FALSE(CanBeRepairStep(operation->info()));
  }
}

TEST(RepairScriptTest, ScalesOnlyLengths) {
  if (FindOperation("fill_holes") == nullptr) {
    GTEST_SKIP() << "fill_holes isn't in this build";
  }
  const RepairScript script = {{"fill_holes", {{"largest", 30}, {"is_curved", 1}}, 1},
                               {"fill_holes"},
                               {"made_up", {{"size", 4}}}};
  RepairScript expected = script;
  expected[0].settings["largest"] = 15;
  EXPECT_EQ(ForScale(script, 2), expected);
  EXPECT_EQ(ForScale(script, 1), script);
  EXPECT_EQ(ForScale(script, 0), script);
}

}  // namespace
}  // namespace mulciber
