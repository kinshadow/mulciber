#include "core/geometry/level_surface.h"

#include <gtest/gtest.h>

#include "core/geometry/mesh_check.h"
#include "core/geometry/surface_rays.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

TEST(LevelSurfaceTest, SimplifyingLeavesOutWhatHasBecomeFlat) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  const std::size_t count = shape.triangles.size();
  // Two triangles back to back. With one of these, a whole surface once counted as faulty.
  const auto first = static_cast<std::uint32_t>(shape.vertices.size());
  shape.vertices.insert(shape.vertices.end(), {{20, 0, 0}, {21, 0, 0}, {20, 1, 0}});
  shape.triangles.push_back({first, first + 1, first + 2});
  shape.triangles.push_back({first, first + 2, first + 1});
  const MeshPtr mesh = SimplifiedClosed(shape.vertices, shape.triangles, 0);
  ASSERT_TRUE(mesh);
  EXPECT_TRUE(CheckMesh(*mesh).is_solid());
  EXPECT_EQ(mesh->triangles().size(), count);
}

TEST(SurfaceRaysTest, ComingInDoesNotCountAsTheWayOut) {
  const MeshPtr box = BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh();
  const SurfaceFinder finder(*box);
  EXPECT_NEAR(DistanceOut(finder, {3, 4, 9}, {0, 0, -1}, 100), 9, 1e-9);
  // From just outside, it goes through the top first.
  EXPECT_NEAR(DistanceOut(finder, {3, 4, 10.5}, {0, 0, -1}, 100), 10.5, 1e-9);
  EXPECT_EQ(DistanceOut(finder, {3, 4, 10.5}, {0, 0, 1}, 100), 100);
}

}  // namespace
}  // namespace mulciber
