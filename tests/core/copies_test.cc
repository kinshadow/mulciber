#include "core/document/copies.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kBox{1};
constexpr ObjectId kOther{2};

void ExpectNear(const Vec3d& actual, const Vec3d& expected) {
  EXPECT_NEAR(actual.x, expected.x, 1e-9);
  EXPECT_NEAR(actual.y, expected.y, 1e-9);
  EXPECT_NEAR(actual.z, expected.z, 1e-9);
}

Object MakeObject(ObjectId id, const Vec3d& size, const Vec3d& position) {
  Part part;
  part.mesh = MakeBox(size);
  return {id, "Object", {std::move(part)}, {{0, Matrix4::Translation(position)}}};
}

// A box of 10 x 20 x 30 mm at (100, 50), and a cube of 2 mm.
Scene MakeScene() {
  Scene scene;
  scene.objects = {MakeObject(kBox, {10, 20, 30}, {100, 50, 0}),
                   MakeObject(kOther, {2, 2, 2}, {10, 10, 0})};
  return scene;
}

std::optional<Added> Copied(const Scene& scene, const Selection& selection,
                            const std::vector<Matrix4>& changes,
                            std::optional<std::size_t> part = {}) {
  std::uint32_t next = 10;
  return WithChangedCopies(scene, selection, part, changes, [&] { return ObjectId{next++}; });
}

TEST(CopiesTest, RowsHaveTheGapsBetweenThem) {
  const auto changes = ChangesFor(GridCopies{{3, 2, 2}, {5, 1, 0}}, {10, 20, 30});
  ASSERT_EQ(changes.size(), 11U);
  ExpectNear(changes.at(0).TransformPoint({}), {15, 0, 0});
  ExpectNear(changes.at(1).TransformPoint({}), {30, 0, 0});
  ExpectNear(changes.at(2).TransformPoint({}), {0, 21, 0});
  ExpectNear(changes.at(10).TransformPoint({}), {30, 21, 30});
}

TEST(CopiesTest, ThereIsALimit) {
  constexpr int kHuge = std::numeric_limits<int>::max();
  EXPECT_EQ(ChangesFor(GridCopies{{10, 10, 10}, {}}, {1, 1, 1}).size(), 999U);
  EXPECT_TRUE(ChangesFor(GridCopies{{10, 10, 11}, {}}, {1, 1, 1}).empty());
  EXPECT_TRUE(ChangesFor(GridCopies{{kHuge, kHuge, kHuge}, {}}, {1, 1, 1}).empty());
  EXPECT_TRUE(ChangesFor(GridCopies{{0, 1, 1}, {}}, {1, 1, 1}).empty());
  EXPECT_TRUE(ChangesFor(CircleCopies{.count = kHuge, .center = {}}, {}).empty());
  EXPECT_TRUE(ChangesFor(CircleCopies{.count = 1, .center = {}}, {}).empty());
}

TEST(CopiesTest, AWholeCircleIsDividedEvenly) {
  const auto changes = ChangesFor(CircleCopies{.count = 4, .center = {5, 5, 0}}, {});
  ASSERT_EQ(changes.size(), 3U);
  ExpectNear(changes.at(0).TransformPoint({15, 5, 1}), {5, 15, 1});
  ExpectNear(changes.at(1).TransformPoint({15, 5, 1}), {-5, 5, 1});
  ExpectNear(changes.at(2).TransformPoint({15, 5, 1}), {5, -5, 1});
}

TEST(CopiesTest, APartOfACircleEndsAtTheAngle) {
  const auto changes = ChangesFor(CircleCopies{.count = 3, .center = {}, .sweep_degrees = -90}, {});
  ASSERT_EQ(changes.size(), 2U);
  const double diagonal = std::sqrt(0.5);
  ExpectNear(changes.at(0).TransformPoint({1, 0, 0}), {diagonal, -diagonal, 0});
  ExpectNear(changes.at(1).TransformPoint({1, 0, 0}), {0, -1, 0});
}

TEST(CopiesTest, ACircleCanLeaveTheDirectionAsItIs) {
  const auto changes = ChangesFor(
      CircleCopies{.count = 2, .center = {}, .axis = {1, 0, 0}, .turns_along = false}, {7, 10, 0});
  ASSERT_EQ(changes.size(), 1U);
  ExpectNear(changes.at(0).TransformPoint({7, 10, 0}), {7, -10, 0});
  ExpectNear(changes.at(0).TransformVector({0, 1, 0}), {0, 1, 0});
}

TEST(CopiesTest, MirrorsAtAnyPlane) {
  const Vec3d normal = Normalized({1, 1, 0});
  const Matrix4 mirror = MirroringAt({1, 0, 0}, normal);
  ExpectNear(mirror.TransformPoint({1, 0, 0}), {1, 0, 0});
  ExpectNear(mirror.TransformPoint({0, 0, 5}), {1, 1, 5});
  ExpectNear((mirror * mirror).TransformPoint({3, 4, 5}), {3, 4, 5});
}

TEST(CopiesTest, CopiesAreObjectsOfTheirOwn) {
  Scene scene = MakeScene();
  scene.objects[0].instances.push_back({0, Matrix4::Translation({200, 50, 0})});
  // Only one of the two copies is selected, together with the cube.
  const auto result = Copied(scene, {{kBox, 1}, {kOther, 0}},
                             {Matrix4::Translation({0, 30, 0}), Matrix4::Translation({0, 60, 0})});
  ASSERT_TRUE(result);
  ASSERT_EQ(result->scene.objects.size(), 6U);
  EXPECT_EQ(result->added.size(), 4U);
  EXPECT_EQ(result->scene.objects.at(0), scene.objects.at(0));
  EXPECT_EQ(result->scene.objects.at(1), scene.objects.at(1));
  const Object& copy = result->scene.objects.at(4);
  EXPECT_EQ(copy.instances.size(), 1U);
  EXPECT_EQ(copy.parts.at(0).mesh, scene.objects.at(0).parts.at(0).mesh);
  ExpectNear(result->scene.WorldBounds(copy, copy.instances.at(0)).center(), {200, 110, 15});
}

TEST(CopiesTest, CopiesBelongToThePlateThatTheyAreOn) {
  Scene scene = MakeScene();
  scene.plates.resize(2);
  const Vec3d other_plate = scene.PlateOrigin(1);
  const auto result = Copied(scene, {{kBox, 0}}, {Matrix4::Translation(other_plate)});
  ASSERT_TRUE(result);
  const Object& copy = result->scene.objects.at(2);
  EXPECT_EQ(copy.instances.at(0).plate, 1U);
  ExpectNear(result->scene.WorldBounds(copy, copy.instances.at(0)).center(),
             Vec3d{100, 50, 15} + other_plate);
}

TEST(CopiesTest, CopiesOfAPartStayInItsObject) {
  Scene scene = MakeScene();
  Object& object = scene.objects[0];
  // Turned and mirrored, so that the world and the object differ.
  object.instances[0].transform = Matrix4::Translation({100, 50, 0}) *
                                  RotationAround(Axis::kZ, 90, {}) * ScalingAround({-1, 1, 1}, {});
  Part hole;
  hole.mesh = MakeBox({2, 2, 40});
  hole.role = PartRole::kNegative;
  hole.transform = Matrix4::Translation({3, 0, 0});
  object.parts.push_back(hole);
  const Matrix4 world = scene.WorldTransform(object.instances[0]);
  const Vec3d before = (world * hole.transform).TransformPoint({});

  const auto result = Copied(scene, {{kBox, 0}}, {Matrix4::Translation({0, -6, 0})}, 1);
  ASSERT_TRUE(result);
  EXPECT_TRUE(result->added.empty());
  ASSERT_EQ(result->scene.objects.size(), 2U);
  const Object& changed = result->scene.objects.at(0);
  ASSERT_EQ(changed.parts.size(), 3U);
  EXPECT_EQ(changed.parts.at(2).role, PartRole::kNegative);
  EXPECT_EQ(changed.parts.at(1), object.parts.at(1));
  ExpectNear((world * changed.parts.at(2).transform).TransformPoint({}), before + Vec3d{0, -6, 0});

  EXPECT_FALSE(Copied(scene, {{kBox, 0}}, {Matrix4()}, 2));
  scene.objects[0].instances[0].is_locked = true;
  EXPECT_FALSE(Copied(scene, {{kBox, 0}}, {Matrix4()}, 1));
}

TEST(CopiesTest, NothingGoesTooFarAway) {
  EXPECT_FALSE(Copied(MakeScene(), {{kBox, 0}}, {Matrix4::Translation({1e7, 0, 0})}));
}

}  // namespace
}  // namespace mulciber
