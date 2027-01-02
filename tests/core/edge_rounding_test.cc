#include "core/document/edge_rounding.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <numeric>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/surface_colors.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kBox{1};
constexpr ObjectId kOther{2};

Scene MakeScene(const MeshPtr& mesh) {
  Part part;
  part.mesh = mesh;
  Scene scene;
  scene.objects = {{kBox, "Box", {part}, {{0, Matrix4()}, {0, Matrix4::Translation({50, 0, 0})}}},
                   {kOther, "Other", {part}, {{0, Matrix4()}}}};
  return scene;
}

EdgeRoundingRequest AllOf(const SharpEdges& edges, double size_mm) {
  EdgeRoundingRequest request{
      .object = kBox, .part = 0, .edges = {}, .shape = {.is_bevel = false, .size_mm = size_mm}};
  request.edges.resize(edges.edges().size());
  std::iota(request.edges.begin(), request.edges.end(), 0U);
  return request;
}

TEST(EdgeRoundingTest, ChangesOneObjectAndKeepsColorsOnTheOldSurfaces) {
  const MeshPtr box = MakeBox({10, 10, 10});
  Scene scene = MakeScene(box);
  // One triangle is painted.
  SurfaceColors colors;
  colors.painted = {{4, 1, 0}};
  colors.paint_text = "4";
  Part& part = scene.objects[0].parts[0];
  part.surface = std::make_shared<const SurfaceColors>(colors);
  MemoryBudget memory;
  SolidProgress progress;
  const auto edges = SharpEdges::Find(box, {}, memory);
  ASSERT_TRUE(edges);
  const auto run = WithEdgesRounded(scene, *edges, AllOf(*edges, 2), memory, progress);
  ASSERT_TRUE(std::holds_alternative<Scene>(run));
  const Scene& result = std::get<Scene>(run);
  EXPECT_NE(result.objects[0].parts[0].mesh, box);
  EXPECT_EQ(result.objects[0].instances, scene.objects[0].instances);
  EXPECT_EQ(result.objects[1], scene.objects[1]);
  const Part& now = result.objects[0].parts[0];
  ASSERT_TRUE(now.surface);
  ASSERT_FALSE(now.surface->painted.empty());
  const auto normal = [](const Mesh& mesh, const Triangle& t) {
    const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
    return Normalized(
        Cross(ToDouble(mesh.vertices()[t[1]]) - a, ToDouble(mesh.vertices()[t[2]]) - a));
  };
  for (const auto& painted : now.surface->painted) {
    EXPECT_GT(Dot(normal(*now.mesh, now.mesh->triangles()[painted.triangle]),
                  normal(*box, box->triangles()[4])),
              0.99);
  }
}

TEST(EdgeRoundingTest, SaysWhyNot) {
  const MeshPtr box = MakeBox({10, 10, 10});
  const Scene scene = MakeScene(box);
  MemoryBudget memory;
  SolidProgress progress;
  const auto edges = SharpEdges::Find(box, {}, memory);
  ASSERT_TRUE(edges);
  const auto large = WithEdgesRounded(scene, *edges, AllOf(*edges, 6), memory, progress);
  ASSERT_TRUE(std::holds_alternative<RoundEdgesError>(large));
  EXPECT_EQ(std::get<RoundEdgesError>(large).kind, RoundEdgesError::Kind::kTooLarge);
  // The object has changed since the edges were found.
  const Scene other = MakeScene(MakeBox({10, 10, 10}));
  EXPECT_TRUE(std::holds_alternative<RoundEdgesError>(
      WithEdgesRounded(other, *edges, AllOf(*edges, 1), memory, progress)));
  progress.Cancel();
  const auto canceled = WithEdgesRounded(scene, *edges, AllOf(*edges, 1), memory, progress);
  ASSERT_TRUE(std::holds_alternative<RoundEdgesError>(canceled));
  EXPECT_EQ(std::get<RoundEdgesError>(canceled).kind, RoundEdgesError::Kind::kCanceled);
}

}  // namespace
}  // namespace mulciber
