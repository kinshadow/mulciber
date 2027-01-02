#include "core/document/thread_place.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <variant>

#include "core/geometry/boolean.h"
#include "core/geometry/mesh_features.h"
#include "core/geometry/primitives.h"
#include "core/geometry/surface_finder.h"

namespace mulciber {
namespace {

constexpr InstanceId kCopy{ObjectId{1}, 0};

MeshPtr Rod(double width, double height) {
  return MakePrimitive(
      {.shape = PrimitiveShape::kCylinder, .size = {width, width, height}, .sides = 64});
}

MeshPtr Joined(const MeshPtr& a, const MeshPtr& b, BooleanOperation operation) {
  return std::get<BooleanResult>(Combine(*a, *b, operation)).mesh;
}

// The round wall at a place, clicked there.
std::optional<RoundWall> WallAt(const MeshPtr& mesh, const Vec3d& place,
                                const Matrix4& world = {}) {
  Part part;
  part.mesh = mesh;
  Scene scene;
  scene.objects = {{kCopy.object, "Object", {part}, {{0, world}}}};
  const std::size_t triangle = SurfaceFinder(*mesh).NearestTo(place).facet;
  const Vec3d clicked = world.TransformPoint(place);
  return FindRoundWall(scene, kCopy, MeshFeatures(mesh).At(triangle, clicked, world, 0), clicked);
}

TEST(ThreadPlaceTest, AThroughHoleStartsAtTheNearerEnd) {
  const MeshPtr plate = Joined(MakeBox({40, 40, 10}), Rod(8, 10), BooleanOperation::kSubtract);
  const auto low = WallAt(plate, {3.99, 0.1, 2});
  ASSERT_TRUE(low);
  EXPECT_TRUE(low->is_hole && low->is_open_at_start && low->is_open_at_end);
  EXPECT_NEAR(low->width, 8, 0.05);
  EXPECT_NEAR(low->length, 10, 1e-4);
  EXPECT_NEAR(low->start.point.z, 0, 1e-4);
  EXPECT_NEAR(low->start.outward.z, -1, 1e-6);
  const auto high = WallAt(plate, {3.99, 0.1, 8}, Matrix4::Translation({5, 0, 3}));
  ASSERT_TRUE(high);
  EXPECT_NEAR(high->start.point.x, 5, 1e-3);
  EXPECT_NEAR(high->start.point.z, 13, 1e-4);
  EXPECT_NEAR(high->start.outward.z, 1, 1e-6);
}

TEST(ThreadPlaceTest, APinStartsAtItsFreeEnd) {
  const MeshPtr both = Joined(MakeBox({40, 40, 10}), Rod(8, 25), BooleanOperation::kMerge);
  // Nearer to where it stands.
  const auto pin = WallAt(both, {3.99, 0.1, 11});
  ASSERT_TRUE(pin);
  EXPECT_FALSE(pin->is_hole);
  EXPECT_TRUE(pin->is_open_at_start);
  EXPECT_FALSE(pin->is_open_at_end);
  EXPECT_NEAR(pin->start.point.z, 25, 1e-4);
  EXPECT_NEAR(pin->length, 15, 1e-4);
  // A flat face isn't round.
  EXPECT_FALSE(WallAt(both, {15, 1, 10}));
}

}  // namespace
}  // namespace mulciber
