#include "core/document/part_edit.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <utility>

#include "core/document/arrange.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kObject{1};
constexpr InstanceId kFirst{kObject, 0};
constexpr InstanceId kSecond{kObject, 1};

// Two copies of a 40 x 30 x 10 mm box. The second is turned, twice as large and on another plate.
Scene TwoCopies() {
  Scene scene;
  scene.plates.resize(2);
  Object object;
  object.id = kObject;
  Part body;
  body.name = "body";
  body.mesh = MakeBox({40, 30, 10});
  object.parts = {body};
  object.instances = {{0, Matrix4::Translation({50, 60, 0})},
                      {1, Matrix4::Translation({70, 80, 5}) * RotationAround(Axis::kZ, 30, {}) *
                              ScalingAround({2, 2, 2}, {})}};
  scene.objects = {object};
  return scene;
}

template <typename T>
T Required(std::optional<T> value) {
  EXPECT_TRUE(value);
  return value ? *std::move(value) : T();
}

Bounds PartBounds(const Scene& scene, const InstanceId& copy, std::size_t part) {
  const Scene alone = Required(WithOnlyPart(scene, copy, part));
  return ExactBounds(alone, {copy}).value_or(Bounds{});
}

void ExpectNear(const Vec3d& a, const Vec3d& b) {
  EXPECT_NEAR(a.x, b.x, 1e-4);
  EXPECT_NEAR(a.y, b.y, 1e-4);
  EXPECT_NEAR(a.z, b.z, 1e-4);
}

TEST(WithHoleTest, GoesThroughTheObjectOrSitsInItsTop) {
  for (const InstanceId& copy : {kFirst, kSecond}) {
    const Scene scene = TwoCopies();
    const Bounds body = ExactBounds(scene, {copy}).value_or(Bounds{});
    const AddedHole through =
        Required(WithHole(scene, copy, PrimitiveShape::kCylinder, "Cylinder"));
    ASSERT_EQ(through.part, 1U);
    const Part& part = through.scene.objects.at(0).parts.at(1);
    EXPECT_EQ(part.role, PartRole::kNegative);
    EXPECT_EQ(part.name, "Cylinder");
    EXPECT_TRUE(part.primitive);
    // Upright and in the middle, also in a copy that is turned and scaled.
    const Bounds hole = PartBounds(through.scene, copy, 1);
    ExpectNear(hole.center(), body.center());
    EXPECT_NEAR(hole.size().z, body.size().z + 2, 1e-4);
    EXPECT_LE(hole.size().x, body.size().y / 2 + 1e-4);

    const AddedHole dent = Required(WithHole(scene, copy, PrimitiveShape::kSphere, "Sphere"));
    EXPECT_NEAR(PartBounds(dent.scene, copy, 1).center().z, body.maximum.z, 1e-3);
  }
  EXPECT_FALSE(WithHole(TwoCopies(), {kObject, 2}, PrimitiveShape::kBox, "Box"));
}

TEST(PartEditTest, ArrangesOnePartInTheWorld) {
  const Scene scene = Required(WithHole(TwoCopies(), kSecond, PrimitiveShape::kBox, "Box")).scene;
  const Bounds before = PartBounds(scene, kSecond, 1);
  const Scene alone = Required(WithOnlyPart(scene, kSecond, 1));
  const Scene moved = Required(Transformed(alone, {kSecond}, Matrix4::Translation({3, 4, 5})));
  const Scene result = Required(WithPartArranged(scene, kSecond, 1, moved));
  ExpectNear(PartBounds(result, kSecond, 1).center(), before.center() + Vec3d{3, 4, 5});
  EXPECT_EQ(result.objects[0].parts[0], scene.objects[0].parts[0]);
  EXPECT_EQ(result.objects[0].instances, scene.objects[0].instances);
  // Doing nothing changes nothing, not even the last digit.
  EXPECT_EQ(Required(WithPartArranged(scene, kSecond, 1, alone)), scene);
}

TEST(PartEditTest, TheSamePartGoesBesideTheFirst) {
  const Scene scene = Required(WithHole(TwoCopies(), kFirst, PrimitiveShape::kBox, "Box")).scene;
  const Object& object = scene.objects[0];
  const Matrix4 world = scene.WorldTransform(object.instances[0]) * object.parts[1].transform;
  const Scene two = Required(WithPartAdded(scene, kFirst, object.parts[1], world));
  const Scene three = Required(WithPartAdded(two, kFirst, object.parts[1], world));
  const Bounds first = PartBounds(three, kFirst, 1);
  ExpectNear(PartBounds(three, kFirst, 2).minimum, first.minimum + Vec3d{first.size().x, 0, 0});
  ExpectNear(PartBounds(three, kFirst, 3).minimum, first.minimum + Vec3d{2 * first.size().x, 0, 0});
}

TEST(PartEditTest, RemovingTheLastPrintedPartRemovesTheObject) {
  const Scene before = TwoCopies();
  const Scene scene = Required(WithHole(before, kFirst, PrimitiveShape::kBox, "Box")).scene;
  EXPECT_FALSE(HasHoles(before.objects[0]));
  EXPECT_TRUE(HasHoles(scene.objects[0]));
  EXPECT_EQ(WithoutPart(scene, kObject, 1), before);
  EXPECT_TRUE(WithoutPart(scene, kObject, 0).objects.empty());
  EXPECT_EQ(WithoutPart(scene, kObject, 9), scene);
}

TEST(PartEditTest, ALockedCopyKeepsThePartsAsTheyAre) {
  Scene scene = TwoCopies();
  EXPECT_TRUE(CanEditParts(scene.objects[0]));
  scene.objects[0].instances[1].is_locked = true;
  EXPECT_FALSE(CanEditParts(scene.objects[0]));
}

}  // namespace
}  // namespace mulciber
