#include "core/document/simplify_objects.h"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/carried_surface.h"
#include "core/document/paint_tree.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

constexpr ObjectId kBall{1};
constexpr ObjectId kOther{2};

Object MakeObject(ObjectId id, const std::vector<MeshPtr>& meshes) {
  Object object{id, "Object", {}, {{0, Matrix4()}}};
  for (const MeshPtr& mesh : meshes) {
    Part part;
    part.mesh = mesh;
    object.parts.push_back(std::move(part));
  }
  return object;
}

std::variant<SimplifiedObjects, ObjectChangeError> Simplify(
    const Scene& scene, const SimplifyRequest& request,
    std::uint64_t limit = MemoryBudget::kNoLimit) {
  SolidProgress progress;
  MemoryBudget memory(limit);
  return SimplifyObjects(scene, request, progress, memory);
}

Vec3d CenterOf(const Mesh& mesh, std::uint32_t triangle) {
  Vec3d sum;
  for (const std::uint32_t corner : mesh.triangles()[triangle]) {
    sum = sum + ToDouble(mesh.vertices()[corner]);
  }
  return sum * (1.0 / 3);
}

double AreaOf(const Mesh& mesh, std::uint32_t triangle) {
  const Triangle& t = mesh.triangles()[triangle];
  const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
  return Length(Cross(ToDouble(mesh.vertices()[t[1]]) - a, ToDouble(mesh.vertices()[t[2]]) - a)) /
         2;
}

// By what each triangle is painted with.
std::map<std::string, double> PaintedAreas(const Part& part) {
  std::map<std::string, double> result;
  for (const SurfaceColors::Painted& painted : part.surface->painted) {
    result[std::string(part.surface->TextOf(painted))] += AreaOf(*part.mesh, painted.triangle);
  }
  return result;
}

class SimplifyObjectsTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("simplify") == nullptr) {
      GTEST_SKIP() << "simplify isn't in this build";
    }
  }
};

TEST_F(SimplifyObjectsTest, SharesTheCountBetweenPartsAndKeepsCopies) {
  const MeshPtr large = MakeSphere(20, 100, 60);
  const MeshPtr small = MakeSphere(5, 40, 20);
  Scene scene;
  scene.objects = {MakeObject(kBall, {large, small, large}), MakeObject(kOther, {large})};
  const std::size_t all = 2 * large->triangles().size() + small->triangles().size();
  EXPECT_EQ(CountTriangles(scene, {kBall}), all);
  const auto run = Simplify(scene, {.objects = {kBall}, .triangles = all / 4});
  const auto& result = std::get<SimplifiedObjects>(run);
  EXPECT_EQ(result.before, all);
  EXPECT_LE(result.after, all / 4);
  EXPECT_GE(result.after, all / 4 - 6);
  EXPECT_EQ(result.after, CountTriangles(result.scene, {kBall}));
  const std::vector<Part>& parts = result.scene.objects[0].parts;
  // Those that were the same still are, so that files stay small.
  EXPECT_EQ(parts[0].mesh, parts[2].mesh);
  EXPECT_LE(parts[1].mesh->triangles().size(), small->triangles().size() / 4);
  EXPECT_EQ(result.scene.objects[1].parts[0].mesh, large);
}

TEST_F(SimplifyObjectsTest, MeasuresTheChangeInTheWorld) {
  Scene scene;
  scene.objects = {MakeObject(kBall, {MakeSphere(20, 100, 60)})};
  const auto plain = Simplify(scene, {.objects = {kBall}, .most_mm = 0.1});
  EXPECT_LE(std::get<SimplifiedObjects>(plain).change_mm, 0.1);
  // The second copy is ten times as large.
  scene.objects[0].instances.push_back({1, ScalingAround({10, 10, 10}, {})});
  const auto large = Simplify(scene, {.objects = {kBall}, .most_mm = 0.1});
  EXPECT_LE(std::get<SimplifiedObjects>(large).change_mm, 0.1);
  EXPECT_GT(std::get<SimplifiedObjects>(large).after, 2 * std::get<SimplifiedObjects>(plain).after);
  const auto same = Simplify(scene, {.objects = {kBall}, .most_mm = 1});
  EXPECT_NEAR(static_cast<double>(std::get<SimplifiedObjects>(same).after),
              static_cast<double>(std::get<SimplifiedObjects>(plain).after), 10);
}

TEST_F(SimplifyObjectsTest, WhatStandsOnThePlateStillDoes) {
  const MeshPtr mesh = MakeSphere(20, 100, 60);
  const double low = mesh->bounds().minimum.z;
  Scene scene;
  scene.objects = {MakeObject(kBall, {mesh})};
  scene.objects[0].instances = {{0, Matrix4::Translation({0, 0, -low})},
                                {1, Matrix4::Translation({50, 0, -low + 7})}};
  const auto run = Simplify(scene, {.objects = {kBall}, .most_mm = 0.2});
  const Object& now = std::get<SimplifiedObjects>(run).scene.objects[0];
  // Its lowest corner is gone.
  ASSERT_GT(now.parts[0].mesh->bounds().minimum.z, low + 0.01);
  EXPECT_NEAR(scene.WorldBounds(now, now.instances[0]).minimum.z, 0, 1e-5);
  // The other one was in the air.
  EXPECT_EQ(now.instances[1].transform, scene.objects[0].instances[1].transform);
}

TEST_F(SimplifyObjectsTest, LinesBetweenColorsStay) {
  const MeshPtr mesh = MakeSphere(20, 120, 80);
  Scene scene;
  scene.objects = {MakeObject(kBall, {mesh})};
  const Vec3d middle = mesh->bounds().center();
  SurfaceColors colors;
  const std::string first = WholePaint(2);
  const std::string second = WholePaint(3);
  colors.paint_text = first + second;
  const auto first_length = static_cast<std::uint32_t>(first.size());
  const auto second_length = static_cast<std::uint32_t>(second.size());
  const Color red{255, 0, 0, 255};
  const Color blue{0, 0, 255, 255};
  for (std::uint32_t i = 0; i < mesh->triangles().size(); ++i) {
    const Vec3d center = CenterOf(*mesh, i) - middle;
    if (center.x > 0) {
      colors.painted.push_back({.triangle = i,
                                .length = center.y > 0 ? first_length : second_length,
                                .start = center.y > 0 ? 0 : first.size()});
    }
    const Color color = center.z > 0 ? red : blue;
    colors.corners.push_back({i, {color, color, color}});
  }
  Part& part = scene.objects[0].parts[0];
  part.surface = std::make_shared<const SurfaceColors>(colors);
  const std::map<std::string, double> before = PaintedAreas(part);
  const auto run = Simplify(scene, {.objects = {kBall}, .most_mm = 0.2});
  const auto& result = std::get<SimplifiedObjects>(run);
  EXPECT_LT(result.after, result.before / 2);
  EXPECT_GT(result.kept_for_colors, 0U);
  const Part& now = result.scene.objects[0].parts[0];
  EXPECT_TRUE(CheckMesh(*now.mesh).is_solid());
  ASSERT_TRUE(now.surface);
  const std::map<std::string, double> after = PaintedAreas(now);
  ASSERT_EQ(after.size(), before.size());
  for (const auto& [text, area] : before) {
    // Flatter by a little than the ball.
    EXPECT_NEAR(after.at(text), area, area * 0.02) << text;
  }
  // Each is still where it was, and of one color.
  for (const SurfaceColors::Painted& painted : now.surface->painted) {
    const Vec3d center = CenterOf(*now.mesh, painted.triangle) - middle;
    EXPECT_GT(center.x, 0);
    EXPECT_EQ(now.surface->TextOf(painted), center.y > 0 ? first : second);
  }
  ASSERT_EQ(now.surface->corners.size(), now.mesh->triangles().size());
  for (const SurfaceColors::Corners& corners : now.surface->corners) {
    const Color color = CenterOf(*now.mesh, corners.triangle).z > middle.z ? red : blue;
    EXPECT_EQ(corners.colors, (std::array<Color, 3>{color, color, color}));
  }
}

TEST_F(SimplifyObjectsTest, SmoothColorsStayAtTheirCorners) {
  const MeshPtr mesh = MakeSphere(20, 100, 60);
  const auto color_at = [&](std::uint32_t vertex) {
    const Vec3d way = ToDouble(mesh->vertices()[vertex]) - mesh->bounds().center();
    const auto part = [](double x) {
      return static_cast<std::uint8_t>(std::lround((x + 20.5) * 6));
    };
    return Color{part(way.x), part(way.y), part(way.z), 255};
  };
  SurfaceColors colors;
  std::map<std::tuple<float, float, float>, Color> expected;
  for (std::uint32_t i = 0; i < mesh->triangles().size(); ++i) {
    const Triangle& t = mesh->triangles()[i];
    colors.corners.push_back({i, {color_at(t[0]), color_at(t[1]), color_at(t[2])}});
  }
  for (std::uint32_t i = 0; i < mesh->vertices().size(); ++i) {
    const Vec3f& p = mesh->vertices()[i];
    expected[{p.x, p.y, p.z}] = color_at(i);
  }
  Scene scene;
  scene.objects = {MakeObject(kBall, {mesh})};
  scene.objects[0].parts[0].surface = std::make_shared<const SurfaceColors>(colors);
  const auto run = Simplify(scene, {.objects = {kBall}, .most_mm = 0.2});
  const auto& result = std::get<SimplifiedObjects>(run);
  EXPECT_EQ(result.kept_for_colors, 0U);
  EXPECT_LT(result.after, result.before / 2);
  const Part& now = result.scene.objects[0].parts[0];
  ASSERT_TRUE(now.surface);
  ASSERT_EQ(now.surface->corners.size(), now.mesh->triangles().size());
  for (const SurfaceColors::Corners& corners : now.surface->corners) {
    for (std::size_t k = 0; k < 3; ++k) {
      const Vec3f& p = now.mesh->vertices()[now.mesh->triangles()[corners.triangle].at(k)];
      EXPECT_EQ(corners.colors.at(k), (expected.at({p.x, p.y, p.z})));
    }
  }
}

TEST_F(SimplifyObjectsTest, SaysWhyItEnded) {
  Scene scene;
  scene.objects = {MakeObject(kBall, {MakeSphere(20, 100, 60)})};
  const SimplifyRequest request{.objects = {kBall}, .most_mm = 0.1};
  EXPECT_EQ(std::get<ObjectChangeError>(Simplify(scene, request, 1000)),
            ObjectChangeError::kOutOfMemory);
  SolidProgress progress;
  progress.Cancel();
  MemoryBudget memory;
  EXPECT_EQ(std::get<ObjectChangeError>(SimplifyObjects(scene, request, progress, memory)),
            ObjectChangeError::kCanceled);
  // Nothing to do is no error.
  scene.objects = {MakeObject(kBall, {MakeBox({10, 10, 10})})};
  const auto same = Simplify(scene, request);
  EXPECT_EQ(std::get<SimplifiedObjects>(same).after, 12U);
  EXPECT_EQ(std::get<SimplifiedObjects>(same).scene.objects[0].parts[0].mesh,
            scene.objects[0].parts[0].mesh);
}

}  // namespace
}  // namespace mulciber
