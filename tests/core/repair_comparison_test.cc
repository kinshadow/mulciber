// The original and the result of a repair together (AR12).
#include "core/document/repair_comparison.h"

#include <gtest/gtest.h>

#include <map>
#include <memory>
#include <utility>

#include "core/document/arrange.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

// A box whose top came down by 1 mm, in an object that is twice as large.
class RepairComparisonTest : public testing::Test {
 protected:
  RepairComparisonTest() {
    RepairOutcome outcome;
    outcome.mesh = after_;
    outcome.after = CheckMesh(*after_);
    outcome.sources.assign(after_->triangles().size(), {.triangle = TriangleSource::kNew});
    outcomes_.emplace(before_, std::move(outcome));
    Object object{ObjectId{1}, "Object", {}, {{0, ScalingAround({2, 2, 2}, {0, 0, 0})}}};
    Part part;
    part.mesh = after_;
    object.parts.push_back(std::move(part));
    scene_.objects = {std::move(object)};
  }

  MeshPtr before_ = BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh();
  MeshPtr after_ = BoxShape({0, 0, 0}, {10, 10, 9}).ToMesh();
  std::map<MeshPtr, RepairOutcome> outcomes_;
  Scene scene_;
};

TEST_F(RepairComparisonTest, MeasuresInTheWorld) {
  const auto comparison = CompareRepair(scene_, outcomes_, {});
  ASSERT_TRUE(comparison);
  EXPECT_NEAR(comparison->largest_mm, 2, 1e-6);
  const auto& place = comparison->place;
  ASSERT_TRUE(place);
  EXPECT_NEAR(Length((*place)[1] - (*place)[0]), 2, 1e-6);
}

TEST_F(RepairComparisonTest, ShowsWhatIsGoneBesideTheResult) {
  const auto comparison = CompareRepair(scene_, outcomes_, {});
  ASSERT_TRUE(comparison);
  const Object& object = comparison->scene->objects[0];
  ASSERT_EQ(object.parts.size(), 2U);
  EXPECT_EQ(object.parts[0], scene_.objects[0].parts[0]);
  EXPECT_EQ(object.parts[1].role, PartRole::kNegative);
  EXPECT_EQ(object.parts[1].mesh->bounds().maximum.z, 10);
  EXPECT_EQ(scene_.objects[0].parts.size(), 1U);
}

TEST_F(RepairComparisonTest, CanBeStopped) {
  EXPECT_FALSE(CompareRepair(scene_, outcomes_, [] { return true; }));
}

}  // namespace
}  // namespace mulciber
