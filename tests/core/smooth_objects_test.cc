#include "core/document/smooth_objects.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <random>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

constexpr ObjectId kBall{1};
constexpr ObjectId kOther{2};

MeshPtr RoughBall() {
  const MeshPtr ball = MakeSphere(20, 80, 40);
  std::vector<Vec3f> vertices(ball->vertices().begin(), ball->vertices().end());
  const Vec3d middle = ball->bounds().center();
  std::mt19937 random(3);
  for (Vec3f& vertex : vertices) {
    const double part = static_cast<double>(random()) / static_cast<double>(std::mt19937::max());
    vertex = ToFloat(middle + (ToDouble(vertex) - middle) * (1 + part * 0.02));
  }
  return std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {ball->triangles().begin(), ball->triangles().end()}));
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

std::variant<ChangedObjects, ObjectChangeError> Smooth(
    const Scene& scene, const SmoothRequest& request,
    std::uint64_t limit = MemoryBudget::kNoLimit) {
  SolidProgress progress;
  MemoryBudget memory(limit);
  return SmoothObjects(scene, request, progress, memory);
}

class SmoothObjectsTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("smooth") == nullptr) {
      GTEST_SKIP() << "smooth isn't in this build";
    }
  }
};

TEST_F(SmoothObjectsTest, ChangesWhatIsPrintedInTheChosenObjects) {
  const MeshPtr ball = RoughBall();
  Scene scene;
  scene.objects = {MakeObject(kBall, {ball, ball, ball}), MakeObject(kOther, {ball})};
  scene.objects[0].parts[2].role = PartRole::kNegative;
  const auto run = Smooth(scene, {.objects = {kBall}, .strength = 0.3});
  const auto& result = std::get<ChangedObjects>(run);
  EXPECT_TRUE(result.is_changed);
  const std::vector<Part>& parts = result.scene.objects[0].parts;
  EXPECT_NE(parts[0].mesh, ball);
  EXPECT_TRUE(CheckMesh(*parts[0].mesh).is_solid());
  // Those that were the same still are, so that files stay small.
  EXPECT_EQ(parts[0].mesh, parts[1].mesh);
  // A hole stays as it was made.
  EXPECT_EQ(parts[2].mesh, ball);
  EXPECT_EQ(result.scene.objects[1], scene.objects[1]);
}

TEST_F(SmoothObjectsTest, MeasuresTheChangeInTheWorld) {
  Scene scene;
  scene.objects = {MakeObject(kBall, {RoughBall()})};
  const auto plain = Smooth(scene, {.objects = {kBall}});
  scene.objects[0].instances.push_back({1, ScalingAround({10, 10, 10}, {})});
  const auto large = Smooth(scene, {.objects = {kBall}});
  const double change = std::get<ChangedObjects>(plain).change_mm;
  EXPECT_GT(change, 0.05);
  EXPECT_NEAR(std::get<ChangedObjects>(large).change_mm, 10 * change, 1e-6);
}

TEST_F(SmoothObjectsTest, KeepsColorsAndPainting) {
  Scene scene;
  scene.objects = {MakeObject(kBall, {RoughBall()})};
  Part& part = scene.objects[0].parts[0];
  part.primitive = Primitive{};
  SurfaceColors colors;
  colors.painted = {{4, 1, 0}, {70, 1, 1}};
  colors.paint_text = "48";
  part.surface = std::make_shared<const SurfaceColors>(colors);
  auto attributes = std::make_shared<TriangleAttributes>();
  attributes->push_back({"paint_supports", {{9, 1, 0}}, "4"});
  part.file_data = std::make_shared<const PartFileData>(PartFileData{
      .mesh = part.mesh, .surface = part.surface, .attributes = attributes, .settings = "<part/>"});
  const auto run = Smooth(scene, {.objects = {kBall}});
  const Part& now = std::get<ChangedObjects>(run).scene.objects[0].parts[0];
  ASSERT_NE(now.mesh, part.mesh);
  EXPECT_FALSE(now.primitive);
  EXPECT_TRUE(std::ranges::equal(now.mesh->triangles(), part.mesh->triangles()));
  EXPECT_EQ(now.surface, part.surface);
  ASSERT_TRUE(now.file_data);
  EXPECT_EQ(now.file_data->mesh, now.mesh);
  EXPECT_EQ(now.file_data->attributes, attributes);
  EXPECT_EQ(now.file_data->settings, "<part/>");
  // What the file says about the old shape isn't written again.
  EXPECT_TRUE(now.file_data->is_piece);
}

TEST_F(SmoothObjectsTest, WhatStandsOnThePlateStillDoes) {
  const MeshPtr mesh = RoughBall();
  const double low = mesh->bounds().minimum.z;
  Scene scene;
  scene.objects = {MakeObject(kBall, {mesh})};
  scene.objects[0].instances = {{0, Matrix4::Translation({0, 0, 3 - low})},
                                {1, Matrix4::Translation({50, 0, 10 - low})}};
  const auto run = Smooth(scene, {.objects = {kBall}, .strength = 0.5, .ground_mm = 3});
  const Object& now = std::get<ChangedObjects>(run).scene.objects[0];
  ASSERT_GT(std::abs(now.parts[0].mesh->bounds().minimum.z - low), 0.01);
  EXPECT_NEAR(scene.WorldBounds(now, now.instances[0]).minimum.z, 3, 1e-5);
  EXPECT_EQ(now.instances[1].transform, scene.objects[0].instances[1].transform);
}

TEST_F(SmoothObjectsTest, SaysWhyItEnded) {
  Scene scene;
  scene.objects = {MakeObject(kBall, {RoughBall()})};
  const auto small = Smooth(scene, {.objects = {kBall}}, 1000);
  EXPECT_EQ(std::get<ObjectChangeError>(small), ObjectChangeError::kOutOfMemory);
  SolidProgress progress;
  progress.Cancel();
  MemoryBudget memory;
  const auto canceled = SmoothObjects(scene, {.objects = {kBall}}, progress, memory);
  EXPECT_EQ(std::get<ObjectChangeError>(canceled), ObjectChangeError::kCanceled);
  const auto none = Smooth(scene, {.objects = {kBall}, .strength = 0});
  EXPECT_FALSE(std::get<ChangedObjects>(none).is_changed);
  EXPECT_EQ(std::get<ChangedObjects>(none).scene, scene);
}

}  // namespace
}  // namespace mulciber
