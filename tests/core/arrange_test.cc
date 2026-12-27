#include "core/document/arrange.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kFirst{1};
constexpr ObjectId kSecond{2};

void ExpectNear(const Vec3d& actual, const Vec3d& expected, double tolerance = 1e-9) {
  EXPECT_NEAR(actual.x, expected.x, tolerance);
  EXPECT_NEAR(actual.y, expected.y, tolerance);
  EXPECT_NEAR(actual.z, expected.z, tolerance);
}

Object MakeObject(ObjectId id, MeshPtr mesh, const Vec3d& position, std::size_t plate = 0) {
  Part part;
  part.mesh = std::move(mesh);
  return {id, "Object", {std::move(part)}, {{plate, Matrix4::Translation(position)}}};
}

// A box of 10 x 20 x 30 mm at (100, 50), and a cube of 2 mm.
Scene MakeScene() {
  Scene scene;
  scene.objects = {MakeObject(kFirst, MakeBox({10, 20, 30}), {100, 50, 0}),
                   MakeObject(kSecond, MakeBox({2, 2, 2}), {10, 10, 0})};
  return scene;
}

Bounds MustBound(const Scene& scene, const Selection& selection) {
  const auto bounds = ExactBounds(scene, selection);
  EXPECT_TRUE(bounds.has_value());
  return bounds.value_or(Bounds{});
}

Scene MustTransform(const Scene& scene, const Selection& selection, const Matrix4& change) {
  auto result = Transformed(scene, selection, change);
  EXPECT_TRUE(result.has_value());
  return std::move(result).value_or(Scene{});
}

TEST(ArrangeTest, ChangesOnlyWhatIsSelected) {
  const Scene scene = MakeScene();
  const Scene moved = MustTransform(scene, {{kFirst, 0}}, Matrix4::Translation({1, 2, 3}));
  ExpectNear(MustBound(moved, {{kFirst, 0}}).minimum, {96, 42, 3});
  EXPECT_EQ(moved.objects.at(1), scene.objects.at(1));
  // Nothing is copied that didn't change.
  EXPECT_EQ(moved.objects.at(0).parts.at(0).mesh, scene.objects.at(0).parts.at(0).mesh);
}

TEST(ArrangeTest, TurnsCounterclockwiseAroundThePivot) {
  const Vec3d pivot{5, 6, 7};
  ExpectNear(RotationAround(Axis::kZ, 90, pivot).TransformPoint({6, 6, 7}), {5, 7, 7}, 0);
  ExpectNear(RotationAround(Axis::kX, 90, pivot).TransformPoint({5, 7, 7}), {5, 6, 8}, 0);
  ExpectNear(RotationAround(Axis::kY, 90, pivot).TransformPoint({5, 6, 8}), {6, 6, 7}, 0);
  ExpectNear(RotationAround(Axis::kZ, 30, pivot).TransformPoint(pivot), pivot);
  ExpectNear(RotationAround(Axis::kZ, 30, {}).TransformPoint({1, 0, 0}),
             {std::sqrt(3) / 2, 0.5, 0});
}

TEST(ArrangeTest, FourQuarterTurnsGiveBackExactlyTheSame) {
  const Scene scene = MakeScene();
  Scene turned = scene;
  for (int i = 0; i < 4; ++i) {
    turned = MustTransform(turned, {{kFirst, 0}}, RotationAround(Axis::kX, 90, {100, 50, 15}));
  }
  EXPECT_EQ(turned, scene);
}

TEST(ArrangeTest, ScalesAroundThePivot) {
  const Scene scaled =
      MustTransform(MakeScene(), {{kFirst, 0}}, ScalingAround({2, 1, 0.5}, {100, 50, 0}));
  const Bounds bounds = MustBound(scaled, {{kFirst, 0}});
  ExpectNear(bounds.minimum, {90, 40, 0});
  ExpectNear(bounds.maximum, {110, 60, 15});
}

TEST(ArrangeTest, RefusesWhatCannotBeUndoneOrIsTooFarAway) {
  const Scene scene = MakeScene();
  EXPECT_FALSE(Transformed(scene, {{kFirst, 0}}, ScalingAround({1, 1, 0}, {})).has_value());
  EXPECT_FALSE(Transformed(scene, {{kFirst, 0}}, Matrix4::Translation({1e7, 0, 0})).has_value());
  EXPECT_FALSE(
      Transformed(scene, {{kFirst, 0}}, Matrix4::Translation({std::nan(""), 0, 0})).has_value());
}

TEST(ArrangeTest, WorksOnEveryPlate) {
  Scene scene = MakeScene();
  scene.plates = {{}, {}};
  scene.objects = {MakeObject(kFirst, MakeBox({2, 2, 2}), {50, 50, 0}, 1)};
  const Selection all = {{kFirst, 0}};
  const Vec3d middle = MustBound(scene, all).center();
  ExpectNear(middle, scene.PlateOrigin(1) + Vec3d{50, 50, 1});
  const Scene turned = MustTransform(scene, all, RotationAround(Axis::kZ, 45, middle));
  ExpectNear(MustBound(turned, all).center(), middle);
}

TEST(ArrangeTest, BoundsOfATurnedSphereStayAsLargeAsTheSphere) {
  Scene scene;
  scene.objects = {MakeObject(kFirst, MakeSphere(10, 64, 32), {128, 128, 0})};
  const Selection all = {{kFirst, 0}};
  const Scene turned = MustTransform(scene, all, RotationAround(Axis::kX, 45, {128, 128, 10}));
  ExpectNear(MustBound(turned, all).size(), {20, 20, 20}, 0.1);
  // The box around it would be 28 mm wide.
  EXPECT_GT(turned.WorldBounds().value_or(Bounds{}).size().y, 28);
}

TEST(ArrangeTest, ATurnedPartIsOutsideThePlateOnlyIfItReallyIs) {
  Scene scene;
  scene.objects = {MakeObject(kFirst, MakeSphere(10, 64, 32), {10.5, 128, 0})};
  const Scene turned =
      MustTransform(scene, {{kFirst, 0}}, RotationAround(Axis::kZ, 45, {10.5, 128, 0}));
  const Object& object = turned.objects.at(0);
  EXPECT_FALSE(turned.IsOutsidePlate(object, object.instances.at(0)));
}

TEST(ArrangeTest, PlacesEachObjectOnThePlate) {
  Scene scene = MakeScene();
  const Selection all = {{kFirst, 0}, {kSecond, 0}};
  scene = MustTransform(scene, {{kFirst, 0}}, RotationAround(Axis::kY, 30, {100, 50, 0}));
  scene = MustTransform(scene, {{kSecond, 0}}, Matrix4::Translation({0, 0, 40}));
  const Scene placed = PlacedOnPlate(scene, all);
  EXPECT_NEAR(MustBound(placed, {{kFirst, 0}}).minimum.z, 0, 1e-9);
  EXPECT_NEAR(MustBound(placed, {{kSecond, 0}}).minimum.z, 0, 1e-9);
}

TEST(ArrangeTest, PlacesByWhatIsPrintedAndNotByModifiers) {
  Scene scene = MakeScene();
  Part modifier;
  modifier.role = PartRole::kModifier;
  modifier.mesh = MakeBox({50, 50, 50});
  modifier.transform = Matrix4::Translation({0, 0, -20});
  scene.objects.at(0).parts.push_back(std::move(modifier));
  EXPECT_EQ(PlacedOnPlate(scene, {{kFirst, 0}}), scene);
  ExpectNear(MustBound(scene, {{kFirst, 0}}).size(), {10, 20, 30});
}

TEST(ArrangeTest, RemovesCopiesAndThenTheObject) {
  Scene scene = MakeScene();
  Object& object = scene.objects.at(0);
  object.instances.push_back({0, Matrix4::Translation({200, 200, 0})});
  const Scene fewer = Without(scene, {{kFirst, 0}});
  ASSERT_EQ(fewer.objects.size(), 2U);
  EXPECT_EQ(fewer.objects.at(0).instances, (std::vector{object.instances.at(1)}));
  EXPECT_EQ(Without(scene, {{kFirst, 0}, {kFirst, 1}}).objects.size(), 1U);
}

TEST(ArrangeTest, DuplicatesStandBesideTheOriginals) {
  const Scene scene = MakeScene();
  std::uint64_t next = 10;
  const Added result =
      WithCopies(scene, scene, {{kFirst, 0}}, [&next] { return ObjectId{next++}; });
  ASSERT_EQ(result.scene.objects.size(), 3U);
  EXPECT_EQ(result.added, (Selection{{ObjectId{10}, 0}}));
  const Bounds before = MustBound(scene, {{kFirst, 0}});
  const Bounds added = MustBound(result.scene, result.added);
  ExpectNear(added.size(), before.size());
  EXPECT_GT(added.minimum.x, before.maximum.x);
  EXPECT_EQ(result.scene.objects.at(2).parts, scene.objects.at(0).parts);
}

TEST(ArrangeTest, CopiesGoToTheSamePlaceIfItIsFree) {
  const Scene scene = MakeScene();
  std::uint64_t next = 10;
  const auto new_id = [&next] { return ObjectId{next++}; };
  const Scene without = Without(scene, {{kFirst, 0}});
  const Added pasted = WithCopies(without, scene, {{kFirst, 0}}, new_id);
  EXPECT_EQ(MustBound(pasted.scene, pasted.added), MustBound(scene, {{kFirst, 0}}));
  // The next one is beside it, and the one after that is beside both.
  const Added second = WithCopies(pasted.scene, scene, {{kFirst, 0}}, new_id);
  const Added third = WithCopies(second.scene, scene, {{kFirst, 0}}, new_id);
  EXPECT_NEAR(MustBound(second.scene, second.added).minimum.x, 110, 1e-9);
  EXPECT_NEAR(MustBound(third.scene, third.added).minimum.x, 125, 1e-9);
}

TEST(ArrangeTest, CopiesFromAnotherDocumentBringTheirFilaments) {
  Scene source = MakeScene();
  source.plates = {{}, {}};
  source.filaments = {{1, 1, 1, 255}, {2, 2, 2, 255}};
  source.objects.at(0).parts.at(0).filament = 1;
  source.objects.at(0).instances.at(0).plate = 1;
  Scene target;
  target.filaments = {{9, 9, 9, 255}};
  const auto new_id = [] { return ObjectId{5}; };
  const Added result = WithCopies(target, source, {{kFirst, 0}}, new_id);
  EXPECT_EQ(result.scene.filaments, (std::vector<Color>{{9, 9, 9, 255}, {2, 2, 2, 255}}));
  // There is only one plate.
  EXPECT_EQ(result.scene.objects.at(0).instances.at(0).plate, 0U);
  EXPECT_EQ(WithCopies(target, source, {{kSecond, 0}}, new_id).scene.filaments, target.filaments);
}

TEST(ArrangeTest, TurnsAroundTheChosenPivot) {
  const Scene scene = MakeScene();
  const Selection all = {{kFirst, 0}, {kSecond, 0}};
  const Matrix4 half_turn = RotationAround(Axis::kZ, 180, {});
  const auto centers = [&](const ArrangeOptions& options) {
    const Scene turned =
        TransformedIn(scene, MakeFrames(scene, all, options), half_turn).value_or(Scene{});
    return std::pair(MustBound(turned, {{kFirst, 0}}).center(),
                     MustBound(turned, {{kSecond, 0}}).center());
  };
  // The selection goes from (9, 9) to (105, 60).
  const auto [first, second] = centers({});
  ExpectNear(first, {14, 19, 15});
  ExpectNear(second, {104, 59, 1});
  const auto [own_first, own_second] = centers({.pivot = Pivot::kEachObject});
  ExpectNear(own_first, {100, 50, 15});
  ExpectNear(own_second, {10, 10, 1});
  const auto [around_first, around_second] =
      centers({.pivot = Pivot::kPoint, .point = {10, 10, 0}});
  ExpectNear(around_first, {-80, -30, 15});
  ExpectNear(around_second, {10, 10, 1});
}

TEST(ArrangeTest, ScalesAlongTheAxesOfATurnedObject) {
  const Selection first = {{kFirst, 0}};
  const Scene scene = MustTransform(MakeScene(), first, RotationAround(Axis::kZ, 30, {100, 50, 0}));
  const Frames frames = MakeFrames(scene, first, {.uses_object_axes = true});
  const Matrix4& frame = frames.at({kFirst, 0});
  ExpectNear(SizeIn(scene, first, frame).value_or(Vec3d{}), {10, 20, 30});
  const Scene scaled = TransformedIn(scene, frames, ScalingAround({3, 1, 1}, {})).value_or(Scene{});
  ExpectNear(SizeIn(scaled, first, frame).value_or(Vec3d{}), {30, 20, 30});
  ExpectNear(MustBound(scaled, first).center(), MustBound(scene, first).center());
}

TEST(ArrangeTest, LaysAnyFaceOnThePlate) {
  const Selection first = {{kFirst, 0}};
  const Scene scene = MustTransform(
      MakeScene(), first,
      RotationAround(Axis::kX, 20, {100, 50, 0}) * RotationAround(Axis::kY, 50, {100, 50, 0}));
  const Matrix4 world = scene.WorldTransform(scene.objects.at(0).instances.at(0));
  for (const auto& [face, height] :
       {std::pair(Vec3d{1, 0, 0}, 10.0), std::pair(Vec3d{-1, 0, 0}, 10.0),
        std::pair(Vec3d{0, 1, 0}, 20.0), std::pair(Vec3d{0, -1, 0}, 20.0),
        std::pair(Vec3d{0, 0, 1}, 30.0), std::pair(Vec3d{0, 0, -1}, 30.0)}) {
    const Scene laid =
        LaidOnFace(scene, {kFirst, 0}, world.TransformVector(face)).value_or(Scene{});
    const Bounds bounds = MustBound(laid, first);
    EXPECT_NEAR(bounds.minimum.z, 0, 1e-9);
    EXPECT_NEAR(bounds.size().z, height, 1e-6);
    const Vec3d down =
        laid.WorldTransform(laid.objects.at(0).instances.at(0)).TransformVector(face);
    ExpectNear(down, {0, 0, -1});
  }
  EXPECT_FALSE(LaidOnFace(scene, {kFirst, 3}, {0, 0, 1}).has_value());
}

TEST(ArrangeTest, TurningOverAnUprightObjectIsExact) {
  const Scene scene = MakeScene();
  // Already on this face.
  EXPECT_EQ(LaidOnFace(scene, {kFirst, 0}, {0, 0, -1}), scene);
  const Scene over = LaidOnFace(scene, {kFirst, 0}, {0, 0, 1}).value_or(Scene{});
  EXPECT_EQ(MustBound(over, {{kFirst, 0}}), MustBound(scene, {{kFirst, 0}}));
}

Vec3d PlaceOf(const Scene& scene, const Bounds& bounds, const Vec3d& target) {
  const Instance place = FreePlace(scene, bounds, target);
  return bounds.Transformed(scene.WorldTransform(place)).center();
}

TEST(FreePlaceTest, IsWhereTheUserLooksIfThatIsFree) {
  const Bounds cube{{-10, -10, -3}, {10, 10, 17}};
  ExpectNear(PlaceOf({}, cube, {100, 60, 0}), {100, 60, 10});
  // On the plate, even if the user looks past its edge.
  ExpectNear(PlaceOf({}, cube, {-500, 250, 0}), {10, 246, 10});
}

TEST(FreePlaceTest, WithoutPlatesIsAnywhereOnTheGround) {
  const Scene scene;
  const Bounds bounds{{-5, -5, -2}, {5, 5, 8}};
  const Instance place =
      FreePlace(scene, bounds, {-300, 700, 0}, {.stays_on_plate = false, .ground_mm = 12});
  const Vec3d middle = scene.WorldTransform(place).TransformPoint({0, 0, -2});
  EXPECT_NEAR(middle.x, -300, 1e-9);
  EXPECT_NEAR(middle.y, 700, 1e-9);
  EXPECT_NEAR(middle.z, 12, 1e-9);
}

TEST(FreePlaceTest, IsBesideWhatIsThere) {
  const Bounds cube{{-10, -10, 0}, {10, 10, 20}};
  Scene scene;
  std::vector<Bounds> placed;
  for (std::uint64_t i = 0; i < 12; ++i) {
    const Instance place = FreePlace(scene, cube, {128, 128, 0});
    const Bounds bounds = cube.Transformed(place.transform);
    for (const Bounds& other : placed) {
      EXPECT_TRUE(bounds.minimum.x >= other.maximum.x + 5 - 1e-9 ||
                  bounds.maximum.x <= other.minimum.x - 5 + 1e-9 ||
                  bounds.minimum.y >= other.maximum.y + 5 - 1e-9 ||
                  bounds.maximum.y <= other.minimum.y - 5 + 1e-9);
    }
    // They stay together.
    EXPECT_LT(Length(bounds.center() - Vec3d{128, 128, 10}), 80);
    placed.push_back(bounds);
    Part part;
    part.mesh = MakeBox({20, 20, 20});
    scene.objects.push_back({ObjectId{i + 1}, "", {part}, {place}});
  }
  EXPECT_NEAR(placed.at(1).center().x, 153, 1e-9);
}

TEST(FreePlaceTest, IsBesideEverythingIfThePlateIsFull) {
  Scene scene;
  Part part;
  part.mesh = MakeBox({250, 250, 5});
  scene.objects.push_back({ObjectId{1}, "", {part}, {{0, Matrix4::Translation({128, 128, 0})}}});
  const Bounds cube{{-10, -10, 0}, {10, 10, 20}};
  ExpectNear(PlaceOf(scene, cube, {100, 100, 0}), {128 + 125 + 5 + 10, 100, 10});
}

TEST(FreePlaceTest, IsOnThePlateThatTheUserLooksAt) {
  Scene scene;
  scene.plates = {{}, {}};
  const Vec3d target = scene.PlateOrigin(1) + Vec3d{30, 40, 0};
  const Bounds cube{{-10, -10, 0}, {10, 10, 20}};
  EXPECT_EQ(FreePlace(scene, cube, target).plate, 1U);
  ExpectNear(PlaceOf(scene, cube, target), target + Vec3d{0, 0, 10});
}

std::function<ObjectId()> IdsFrom(std::uint64_t first) {
  return [next = first]() mutable { return ObjectId{next++}; };
}

// Two cubes of 10 mm, 30 mm apart, somewhere on the plate.
Scene TwoCubes() {
  Scene scene;
  scene.objects = {MakeObject(ObjectId{}, MakeBox({10, 10, 10}), {20, 20, 8}),
                   MakeObject(ObjectId{}, MakeBox({10, 10, 10}), {50, 20, 8})};
  return scene;
}

TEST(WithModelsTest, KeepsTheObjectsOfOneBlockAsTheyAre) {
  const Scene scene = MakeScene();
  const Added result = WithModels(scene, {{TwoCubes(), {200, 200, 0}}}, IdsFrom(10));
  ASSERT_EQ(result.scene.objects.size(), 4U);
  EXPECT_EQ(result.added, (Selection{{ObjectId{10}, 0}, {ObjectId{11}, 0}}));
  const Vec3d first = MustBound(result.scene, {{ObjectId{10}, 0}}).center();
  const Vec3d second = MustBound(result.scene, {{ObjectId{11}, 0}}).center();
  ExpectNear(second - first, {30, 0, 0});
  ExpectNear((first + second) * 0.5, {200, 200, 5});
}

TEST(WithModelsTest, PutsModelsBesideEachOther) {
  Scene scene;
  scene.plates = {{}, {}};
  const Vec3d target = scene.PlateOrigin(1) + Vec3d{60, 60, 0};
  const Added result = WithModels(
      scene, {{TwoCubes(), target}, {TwoCubes(), target}, {Scene(), target}}, IdsFrom(1));
  ASSERT_EQ(result.added.size(), 4U);
  std::vector<Bounds> all;
  for (const InstanceId& id : result.added) {
    const Bounds bounds = MustBound(result.scene, {id});
    EXPECT_NEAR(bounds.minimum.z, 0, 1e-9);
    EXPECT_LT(Length(bounds.center() - target), 60);
    for (const Bounds& other : all) {
      EXPECT_TRUE(bounds.minimum.x >= other.maximum.x || bounds.maximum.x <= other.minimum.x ||
                  bounds.minimum.y >= other.maximum.y || bounds.maximum.y <= other.minimum.y);
    }
    all.push_back(bounds);
  }
  for (const Object& object : result.scene.objects) {
    EXPECT_EQ(object.instances.at(0).plate, 1U);
  }
}

// Two plates, with one cube on the first and two copies of another on the second. One of those is
// above the other.
Scene TwoPlates() {
  Scene scene = TwoCubes();
  scene.plates = {{}, {}};
  scene.objects[1].instances = {{1, Matrix4::Translation({50, 20, 8})},
                                {1, Matrix4::Translation({50, 20, 30})}};
  return scene;
}

std::vector<Vec3d> MiddlesOf(const Scene& scene, std::size_t first_object) {
  std::vector<Vec3d> result;
  for (std::size_t i = first_object; i < scene.objects.size(); ++i) {
    for (const Instance& instance : scene.objects[i].instances) {
      result.push_back(scene.WorldBounds(scene.objects[i], instance).center());
    }
  }
  return result;
}

TEST(WithModelsTest, KeepsSeveralPlatesAsTheyAreToEachOther) {
  const Scene model = TwoPlates();
  const std::vector<Vec3d> before = MiddlesOf(model, 0);
  const auto expect_same = [&before](const std::vector<Vec3d>& after) {
    ASSERT_EQ(after.size(), before.size());
    for (std::size_t i = 1; i < before.size(); ++i) {
      ExpectNear(after[i] - after[0], before[i] - before[0]);
    }
  };
  Scene scene;
  scene.plates = {{}, {}};
  const Added added = WithModels(scene, {{model, {100, 100, 0}}}, IdsFrom(1));
  expect_same(MiddlesOf(added.scene, 0));
  // The first plate decides the place, and the others end up on those of the document.
  ExpectNear(MiddlesOf(added.scene, 0).at(0), {100, 100, 5});
  EXPECT_EQ(added.scene.objects.at(0).instances.at(0).plate, 0U);
  EXPECT_EQ(added.scene.objects.at(1).instances.at(1).plate, 1U);

  // Something is where the second plate would go.
  scene.objects = {MakeObject(kFirst, MakeBox({250, 250, 5}), {128, 128, 0}, 1)};
  const Scene moved = WithModels(scene, {{model, {100, 100, 0}}}, IdsFrom(10)).scene;
  expect_same(MiddlesOf(moved, 1));
  const double farthest = MustBound(scene, {{kFirst, 0}}).maximum.x;
  EXPECT_NEAR(MiddlesOf(moved, 1).at(0).x, farthest + 5 + 5, 1e-6);
}

TEST(WithModelsTest, AddsOnlyTheFilamentsThatAreMissing) {
  Scene scene;
  scene.filaments = {{1, 0, 0, 255}};
  Scene colored = TwoCubes();
  colored.filaments = {{2, 0, 0, 255}, {3, 0, 0, 255}};
  EXPECT_EQ(WithModels(scene, {{colored, {}}}, IdsFrom(1)).scene.filaments, scene.filaments);
  colored.objects[0].parts[0].filament = 1;
  const Scene result = WithModels(scene, {{colored, {}}}, IdsFrom(1)).scene;
  ASSERT_EQ(result.filaments.size(), 2U);
  EXPECT_EQ(result.filaments[0], scene.filaments[0]);
  EXPECT_EQ(result.filaments[1], colored.filaments[1]);
}

TEST(AlignTest, LinesUpEachSideWithTheOneThatStays) {
  const Scene scene = MakeScene();
  const Selection both = {{kFirst, 0}, {kSecond, 0}};
  for (const Axis axis : {Axis::kX, Axis::kY, Axis::kZ}) {
    for (const AlignSide side : {AlignSide::kLow, AlignSide::kMiddle, AlignSide::kHigh}) {
      const Scene aligned = Aligned(scene, both, {kFirst, 0}, axis, side);
      EXPECT_EQ(aligned.objects.at(0), scene.objects.at(0));
      const Bounds fixed = MustBound(aligned, {{kFirst, 0}});
      const Bounds moved = MustBound(aligned, {{kSecond, 0}});
      const Bounds before = MustBound(scene, {{kSecond, 0}});
      const auto place = [&](const Bounds& bounds) {
        return side == AlignSide::kLow    ? bounds.minimum
               : side == AlignSide::kHigh ? bounds.maximum
                                          : bounds.center();
      };
      const Vec3d along = Direction(axis);
      EXPECT_NEAR(Dot(along, place(moved)), Dot(along, place(fixed)), 1e-9);
      // Nothing changes along the other axes.
      const Vec3d change = moved.center() - before.center();
      ExpectNear(change, along * Dot(along, change));
    }
  }
  // Again, there is nothing to do.
  const Scene aligned = Aligned(scene, both, {kFirst, 0}, Axis::kX, AlignSide::kMiddle);
  EXPECT_EQ(Aligned(aligned, both, {kFirst, 0}, Axis::kX, AlignSide::kMiddle), aligned);
}

TEST(AlignTest, UsesTheRealShapeOfTurnedObjects) {
  Scene scene = MakeScene();
  scene = MustTransform(scene, {{kFirst, 0}}, RotationAround(Axis::kY, 30, {}));
  const Scene aligned =
      Aligned(scene, {{kFirst, 0}, {kSecond, 0}}, {kSecond, 0}, Axis::kZ, AlignSide::kLow);
  EXPECT_NEAR(MustBound(aligned, {{kFirst, 0}}).minimum.z, 0, 1e-6);
}

TEST(EqualGapsTest, MovesOnlyWhatIsBetweenTheOutermost) {
  Scene scene;
  // Not in their order. The middle ones are 20 and 4 mm wide.
  scene.objects = {MakeObject(ObjectId{1}, MakeBox({10, 10, 10}), {100, 0, 0}),
                   MakeObject(ObjectId{2}, MakeBox({4, 10, 10}), {70, 5, 0}),
                   MakeObject(ObjectId{3}, MakeBox({10, 10, 10}), {0, 0, 0}),
                   MakeObject(ObjectId{4}, MakeBox({20, 10, 10}), {20, 0, 3})};
  const Selection all = {{ObjectId{1}, 0}, {ObjectId{2}, 0}, {ObjectId{3}, 0}, {ObjectId{4}, 0}};
  const Scene spaced = WithEqualGaps(scene, all, Axis::kX);
  EXPECT_EQ(spaced.objects.at(0), scene.objects.at(0));
  EXPECT_EQ(spaced.objects.at(2), scene.objects.at(2));
  const auto bounds = [&](std::uint64_t id) { return MustBound(spaced, {{ObjectId{id}, 0}}); };
  // 90 mm between the outer ones, of which 24 are filled.
  EXPECT_NEAR(bounds(4).minimum.x - bounds(3).maximum.x, 22, 1e-9);
  EXPECT_NEAR(bounds(2).minimum.x - bounds(4).maximum.x, 22, 1e-9);
  EXPECT_NEAR(bounds(1).minimum.x - bounds(2).maximum.x, 22, 1e-9);
  EXPECT_NEAR(bounds(4).minimum.z, 3, 1e-9);
  EXPECT_EQ(WithEqualGaps(spaced, all, Axis::kX), spaced);
}

TEST(EqualGapsTest, OverlapsEvenlyIfThereIsTooLittleSpace) {
  Scene scene;
  scene.objects = {MakeObject(ObjectId{1}, MakeBox({10, 10, 10}), {0, 0, 0}),
                   MakeObject(ObjectId{2}, MakeBox({10, 10, 10}), {1, 0, 0}),
                   MakeObject(ObjectId{3}, MakeBox({10, 10, 10}), {12, 0, 0})};
  const Scene spaced =
      WithEqualGaps(scene, {{ObjectId{1}, 0}, {ObjectId{2}, 0}, {ObjectId{3}, 0}}, Axis::kX);
  EXPECT_NEAR(MustBound(spaced, {{ObjectId{2}, 0}}).center().x, 6, 1e-9);
  // Two have only one gap.
  const Selection two = {{ObjectId{1}, 0}, {ObjectId{3}, 0}};
  EXPECT_EQ(WithEqualGaps(scene, two, Axis::kX), scene);
}

}  // namespace
}  // namespace mulciber
