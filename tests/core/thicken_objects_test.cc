#include "core/document/thicken_objects.h"

#include <gtest/gtest.h>

#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

constexpr ObjectId kBowl{1};
constexpr ObjectId kOther{2};

// The lower half of a ball, which faces outwards.
MeshPtr MakeBowl() {
  const MeshPtr ball = MakeSphere(20, 40, 20);
  std::vector<Triangle> triangles;
  for (const Triangle& t : ball->triangles()) {
    if (ball->vertices()[t[0]].z < 20.01F && ball->vertices()[t[1]].z < 20.01F &&
        ball->vertices()[t[2]].z < 20.01F) {
      triangles.push_back(t);
    }
  }
  return std::get<MeshPtr>(
      Mesh::Create({ball->vertices().begin(), ball->vertices().end()}, std::move(triangles)));
}

Object MakeObject(ObjectId id, const std::vector<MeshPtr>& meshes) {
  Object object{id, "Object", {}, {{0, Matrix4()}}};
  for (const MeshPtr& mesh : meshes) {
    Part part;
    part.mesh = mesh;
    object.parts.push_back(std::move(part));
  }
  return object;
}

std::variant<ThickenedObjects, ObjectChangeError> Thicken(
    const Scene& scene, const ThickenObjectsRequest& request,
    std::uint64_t limit = MemoryBudget::kNoLimit) {
  SolidProgress progress;
  MemoryBudget memory(limit);
  return ThickenObjects(scene, request, progress, memory);
}

class ThickenObjectsTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("thicken") == nullptr) {
      GTEST_SKIP() << "thicken isn't in this build";
    }
  }
};

TEST_F(ThickenObjectsTest, WhatIsOpenBecomesSolidAndTheRestStays) {
  const MeshPtr bowl = MakeBowl();
  const MeshPtr ball = MakeSphere(5, 20, 10);
  Scene scene;
  scene.objects = {MakeObject(kBowl, {bowl, ball, bowl, bowl}), MakeObject(kOther, {bowl})};
  scene.objects[0].parts[3].role = PartRole::kModifier;
  const auto run = Thicken(scene, {.objects = {kBowl}, .how = {.thickness_mm = 2}});
  const auto& result = std::get<ThickenedObjects>(run);
  EXPECT_TRUE(result.is_changed);
  EXPECT_FALSE(result.is_refused);
  EXPECT_EQ(result.fixed, 2U);
  const std::vector<Part>& parts = result.scene.objects[0].parts;
  EXPECT_TRUE(CheckMesh(*parts[0].mesh).is_solid());
  // Those that were the same still are, so that files stay small.
  EXPECT_EQ(parts[0].mesh, parts[2].mesh);
  EXPECT_EQ(parts[1].mesh, ball);
  EXPECT_EQ(parts[3].mesh, bowl);
  EXPECT_EQ(result.scene.objects[1], scene.objects[1]);
  // To the inside, which is up in the middle of a bowl.
  EXPECT_EQ(parts[0].mesh->bounds().minimum, bowl->bounds().minimum);
  EXPECT_EQ(parts[0].mesh->bounds().size().x, bowl->bounds().size().x);
  ASSERT_EQ(result.sides.size(), 2U);
  EXPECT_GT(result.sides[0].direction.z, 0.5);
}

TEST_F(ThickenObjectsTest, WhatStandsOnThePlateStillDoes) {
  Scene scene;
  scene.objects = {MakeObject(kBowl, {MakeBowl()})};
  const auto run =
      Thicken(scene, {.objects = {kBowl}, .how = {.thickness_mm = 3, .other_side = true}});
  const auto& result = std::get<ThickenedObjects>(run);
  const Object& bowl = result.scene.objects[0];
  const Bounds bounds = ExactBounds(bowl, result.scene.WorldTransform(bowl.instances[0]));
  EXPECT_NEAR(bounds.minimum.z, 0, 1e-4);
  EXPECT_NEAR(bounds.size().x, 46, 0.3);
}

TEST_F(ThickenObjectsTest, TheThicknessIsInMillimetersInAScaledObject) {
  Scene scene;
  scene.objects = {MakeObject(kBowl, {MakeBowl()})};
  scene.objects[0].instances[0].transform = ScalingAround({2, 2, 2}, {});
  const auto run =
      Thicken(scene, {.objects = {kBowl}, .how = {.thickness_mm = 3, .other_side = true}});
  const auto& result = std::get<ThickenedObjects>(run);
  const Object& bowl = result.scene.objects[0];
  const Bounds bounds = ExactBounds(bowl, result.scene.WorldTransform(bowl.instances[0]));
  EXPECT_NEAR(bounds.size().x, 86, 0.3);
}

// A box without a top can't get thicker along its own sides.
TEST_F(ThickenObjectsTest, IfOnePartCannotNothingChanges) {
  const MeshPtr box = MakeBox({10, 20, 30});
  std::vector<Triangle> triangles;
  for (const Triangle& t : box->triangles()) {
    if (box->vertices()[t[0]].z < 29 || box->vertices()[t[1]].z < 29 ||
        box->vertices()[t[2]].z < 29) {
      triangles.push_back(t);
    }
  }
  const MeshPtr open = std::get<MeshPtr>(
      Mesh::Create({box->vertices().begin(), box->vertices().end()}, std::move(triangles)));
  const MeshPtr sheet = std::get<MeshPtr>(
      Mesh::Create({{0, 0, 0}, {10, 0, 0}, {0, 10, 0}}, std::vector<Triangle>{{0, 1, 2}}));
  Scene scene;
  scene.objects = {MakeObject(kBowl, {sheet}), MakeObject(kOther, {open})};
  scene.objects[1].instances[0].transform = Matrix4::Translation({100, 0, 0});
  const auto run = Thicken(scene, {.objects = {kBowl, kOther}, .how = {.way = Vec3d{0, 0, 1}}});
  const auto& result = std::get<ThickenedObjects>(run);
  EXPECT_TRUE(result.is_refused);
  EXPECT_FALSE(result.is_changed);
  EXPECT_EQ(result.scene, scene);
  ASSERT_EQ(result.marked.size(), 8U);
  EXPECT_EQ(result.marked_border.size(), 8U);  // Around the bottom and the top.
  for (const Facet& facet : result.marked) {
    EXPECT_GT(facet[0].x, 90);  // In the world.
  }
}

TEST_F(ThickenObjectsTest, ClosedObjectsAreNotChanged) {
  Scene scene;
  scene.objects = {MakeObject(kBowl, {MakeSphere(5, 20, 10)})};
  const auto run = Thicken(scene, {.objects = {kBowl}, .how = {}});
  const auto& result = std::get<ThickenedObjects>(run);
  EXPECT_FALSE(result.is_changed || result.is_refused);
  EXPECT_TRUE(result.sides.empty());
}

TEST_F(ThickenObjectsTest, CanBeCanceledAndRunOutOfMemory) {
  Scene scene;
  scene.objects = {MakeObject(kBowl, {MakeBowl()})};
  const ThickenObjectsRequest request{.objects = {kBowl}, .how = {}};
  EXPECT_EQ(std::get<ObjectChangeError>(Thicken(scene, request, 1000)),
            ObjectChangeError::kOutOfMemory);
  SolidProgress progress;
  progress.Cancel();
  MemoryBudget memory;
  EXPECT_EQ(std::get<ObjectChangeError>(ThickenObjects(scene, request, progress, memory)),
            ObjectChangeError::kCanceled);
}

}  // namespace
}  // namespace mulciber
