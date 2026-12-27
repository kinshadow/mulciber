#include "core/document/plates.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/printers.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

Primitive Sized(PrimitiveShape shape, const Vec3d& size) {
  Primitive result = DefaultPrimitive(shape);
  result.size = size;
  return result;
}

// Adds an object of which `count` copies are all in the corner of the first plate.
ObjectId Add(Scene& scene, const Primitive& primitive, std::size_t count = 1) {
  Object object;
  object.id = ObjectId{scene.objects.size() + 1};
  Part part;
  part.mesh = MakePrimitive(primitive);
  object.parts = {part};
  object.instances = std::vector<Instance>(count);
  scene.objects.push_back(object);
  return object.id;
}

Selection All(const Scene& scene) {
  Selection result;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      result.insert({object.id, i});
    }
  }
  return result;
}

// The boxes of all copies on a plate, from its corner.
std::vector<Bounds> BoxesOn(const Scene& scene, std::size_t plate) {
  std::vector<Bounds> result;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (object.instances[i].plate == plate) {
        const Vec3d origin = scene.PlateOrigin(plate);
        const Bounds bounds = ExactBounds(scene, {{object.id, i}}).value_or(Bounds{});
        result.push_back({bounds.minimum - origin, bounds.maximum - origin});
      }
    }
  }
  return result;
}

double DistanceBetween(const Bounds& a, const Bounds& b) {
  return std::hypot(std::max({a.minimum.x - b.maximum.x, b.minimum.x - a.maximum.x, 0.0}),
                    std::max({a.minimum.y - b.maximum.y, b.minimum.y - a.maximum.y, 0.0}));
}

void ExpectApart(const std::vector<Bounds>& boxes, double gap) {
  for (std::size_t i = 0; i < boxes.size(); ++i) {
    for (std::size_t j = 0; j < i; ++j) {
      EXPECT_GE(DistanceBetween(boxes[i], boxes[j]), gap - 1e-3) << i << " and " << j;
    }
  }
}

Scene Small() {
  Scene scene;
  scene.bed = {.width_mm = 100, .depth_mm = 80, .height_mm = 50};
  return scene;
}

TEST(PlatesTest, FillsThePlateWithoutTouching) {
  Scene scene = Small();
  Add(scene, Sized(PrimitiveShape::kBox, {20.5, 10.2, 10}), 6);
  Add(scene, Sized(PrimitiveShape::kBox, {40, 30, 10}));
  const PlatesFilled result = FillPlates(scene, All(scene), {.margin_mm = 4, .gap_mm = 3}, true);
  EXPECT_TRUE(result.left_out.empty());
  EXPECT_EQ(result.plates_added, 0U);
  const std::vector<Bounds> boxes = BoxesOn(result.scene, 0);
  ASSERT_EQ(boxes.size(), 7U);
  ExpectApart(boxes, 3);
  for (const Bounds& box : boxes) {
    EXPECT_GE(box.minimum.x, 4 - 1e-3);
    EXPECT_GE(box.minimum.y, 4 - 1e-3);
    EXPECT_LE(box.maximum.x, 96 + 1e-3);
    EXPECT_LE(box.maximum.y, 76 + 1e-3);
    EXPECT_NEAR(box.minimum.z, 0, 1e-6);
  }
}

TEST(PlatesTest, PutsASingleObjectInTheMiddle) {
  Scene scene = Small();
  Add(scene, Sized(PrimitiveShape::kBox, {20, 20, 10}));
  const PlatesFilled result = FillPlates(scene, All(scene), {}, true);
  const Vec3d middle = BoxesOn(result.scene, 0).at(0).center();
  EXPECT_NEAR(middle.x, 50, 1);
  EXPECT_NEAR(middle.y, 40, 1);
}

TEST(PlatesTest, AddsPlatesOnlyIfAllowed) {
  Scene scene = Small();
  const ObjectId box = Add(scene, Sized(PrimitiveShape::kBox, {60, 60, 10}), 3);
  const PlatesFilled added = FillPlates(scene, All(scene), {}, true);
  EXPECT_EQ(added.plates_added, 2U);
  ASSERT_EQ(added.scene.plates.size(), 3U);
  for (std::size_t i = 0; i < 3; ++i) {
    EXPECT_EQ(BoxesOn(added.scene, i).size(), 1U);
  }
  const PlatesFilled kept = FillPlates(scene, All(scene), {}, false);
  EXPECT_EQ(kept.scene.plates.size(), 1U);
  EXPECT_EQ(kept.left_out, (Selection{{box, 1}, {box, 2}}));
  ExpectApart(BoxesOn(kept.scene, 0), 5);
}

TEST(PlatesTest, NamesWhatFitsOnNoPlate) {
  Scene scene = Small();
  const ObjectId wide = Add(scene, Sized(PrimitiveShape::kBox, {95, 10, 10}));
  const ObjectId high = Add(scene, Sized(PrimitiveShape::kBox, {10, 10, 51}));
  Add(scene, Sized(PrimitiveShape::kBox, {10, 10, 50}));
  const PlatesFilled result = FillPlates(scene, All(scene), {}, true);
  EXPECT_EQ(result.left_out, (Selection{{wide, 0}, {high, 0}}));
  EXPECT_EQ(result.plates_added, 0U);
  EXPECT_EQ(result.scene.objects[0], scene.objects[0]);
  ExpectApart({BoxesOn(result.scene, 0).at(0), BoxesOn(result.scene, 0).at(2)}, 5);
}

TEST(PlatesTest, LeavesLockedAndOtherObjectsWhereTheyAre) {
  Scene scene = Small();
  Add(scene, Sized(PrimitiveShape::kBox, {20, 20, 10}), 2);
  Add(scene, Sized(PrimitiveShape::kBox, {20, 20, 10}));
  scene.objects[0].instances[0].is_locked = true;
  scene.objects[0].instances[0].transform = Matrix4::Translation({40, 30, 0});
  scene.objects[1].instances[0].transform = Matrix4::Translation({70, 30, 0});
  const PlatesFilled result = FillPlates(scene, {{ObjectId{1}, 0}, {ObjectId{1}, 1}}, {}, true);
  EXPECT_EQ(result.scene.objects[0].instances[0], scene.objects[0].instances[0]);
  EXPECT_EQ(result.scene.objects[1], scene.objects[1]);
  EXPECT_TRUE(result.left_out.empty());
  ExpectApart(BoxesOn(result.scene, 0), 5);
}

TEST(PlatesTest, KeepsAwayFromBlockedAreasAndRoundEdges) {
  Scene scene = Small();
  scene.bed.depth_mm = 100;
  scene.bed.is_round = true;
  scene.bed.blocked = {{{0, 0, 0}, {45, 100, 0}}};
  Add(scene, Sized(PrimitiveShape::kBox, {15, 15, 10}), 4);
  const PlatesFilled result = FillPlates(scene, All(scene), {.margin_mm = 1, .gap_mm = 1}, true);
  EXPECT_TRUE(result.left_out.empty());
  ExpectApart(BoxesOn(result.scene, 0), 1);
  for (const Object& object : result.scene.objects) {
    for (const Instance& instance : object.instances) {
      EXPECT_EQ(FaultOf(result.scene, object, instance), PlateFault::kNone);
    }
  }
}

// A ring's bounds would keep others far away, but what is inside it can't be taken out.
TEST(PlatesTest, UsesTheRealShapeAndNotItsBox) {
  Scene scene = Small();
  scene.bed.width_mm = 80;
  const ObjectId large = Add(scene, Sized(PrimitiveShape::kCylinder, {70, 70, 10}));
  Add(scene, Sized(PrimitiveShape::kBox, {6, 6, 10}), 4);
  const PlatesFilled result = FillPlates(scene, All(scene), {.margin_mm = 0, .gap_mm = 1}, true);
  EXPECT_EQ(result.plates_added, 0U);
  EXPECT_FALSE(result.left_out.contains({large, 0}));
  EXPECT_EQ(BoxesOn(result.scene, 0).size(), 5U);
}

TEST(PlatesTest, SaysWhyACopyCanNotBePrinted) {
  Scene scene = Small();
  Add(scene, Sized(PrimitiveShape::kBox, {20, 20, 10}));
  scene.bed.blocked = {{{0, 0, 0}, {18, 28, 0}}};
  const Object& object = scene.objects[0];
  const Bounds bounds = object.parts[0].mesh->bounds();
  const auto fault_at = [&](const Vec3d& corner) {
    return FaultOf(scene, object, {0, Matrix4::Translation(corner - bounds.minimum)});
  };
  EXPECT_EQ(fault_at({18, 0, 0}), PlateFault::kNone);
  EXPECT_EQ(fault_at({17, 0, 0}), PlateFault::kBlockedArea);
  EXPECT_EQ(fault_at({81, 0, 0}), PlateFault::kOutside);
  EXPECT_EQ(fault_at({18, 0, 40}), PlateFault::kNone);
  EXPECT_EQ(fault_at({18, 0, 41}), PlateFault::kTooHigh);
  // What reaches above the plate is printed.
  EXPECT_EQ(fault_at({18, 0, -9}), PlateFault::kNone);
  EXPECT_EQ(fault_at({18, 0, -10}), PlateFault::kBelow);
  EXPECT_EQ(fault_at({18, 0, -50}), PlateFault::kBelow);
}

TEST(PlatesTest, AddingAPlateMovesNothingOnItsPlate) {
  Scene scene = Small();
  Add(scene, Sized(PrimitiveShape::kBox, {20, 20, 10}));
  const auto added = WithPlateAdded(scene);
  ASSERT_TRUE(added);
  EXPECT_EQ(added->plates.size(), 2U);
  EXPECT_EQ(added->objects, scene.objects);
  scene.plates.resize(kMostPlates);
  EXPECT_FALSE(WithPlateAdded(scene));
}

TEST(PlatesTest, RemovesAPlateWithWhatIsOnIt) {
  Scene scene = Small();
  scene.plates = {{"a"}, {"b"}, {"c"}};
  Add(scene, Sized(PrimitiveShape::kBox, {20, 20, 10}), 3);
  Add(scene, Sized(PrimitiveShape::kBox, {20, 20, 10}));
  scene.objects[0].instances[1].plate = 1;
  scene.objects[0].instances[2].plate = 2;
  scene.objects[1].instances[0].plate = 1;
  const auto result = WithoutPlate(scene, 1);
  ASSERT_TRUE(result);
  EXPECT_EQ(result->plates, (std::vector<Plate>{{"a"}, {"c"}}));
  ASSERT_EQ(result->objects.size(), 1U);
  ASSERT_EQ(result->objects[0].instances.size(), 2U);
  EXPECT_EQ(result->objects[0].instances[1].plate, 1U);

  scene.objects[1].instances[0].is_locked = true;
  EXPECT_FALSE(WithoutPlate(scene, 1));
  EXPECT_FALSE(WithoutPlate(scene, 3));
  EXPECT_FALSE(WithoutPlate(Small(), 0));
}

TEST(PlatesTest, AnotherSizeKeepsTheMiddleOrTheCorner) {
  Scene scene = Small();
  Add(scene, Sized(PrimitiveShape::kBox, {20, 20, 10}));
  scene.objects[0].instances[0].transform = Matrix4::Translation({50, 40, 0});
  const Bed bed{200, 200, 200};
  const Scene moved = WithBed(scene, bed, true);
  EXPECT_EQ(moved.bed, bed);
  EXPECT_EQ(moved.objects[0].instances[0].transform, Matrix4::Translation({100, 100, 0}));
  EXPECT_EQ(WithBed(scene, bed, false).objects, scene.objects);
}

TEST(PlatesTest, AnObjectThatIsNowhereUsesNothing) {
  Scene scene = Small();
  Add(scene, Sized(PrimitiveShape::kBox, {40, 40, 10}));
  scene.objects[0].instances[0].transform =
      Matrix4::Translation({std::numeric_limits<double>::quiet_NaN(), 0, 0});
  EXPECT_EQ(PlateUsage().Of(scene), std::vector<double>{0});
}

TEST(PlatesTest, TellsHowMuchOfAPlateIsUsed) {
  Scene scene = Small();
  scene.plates.resize(3);
  Add(scene, Sized(PrimitiveShape::kBox, {40, 40, 10}), 2);
  Add(scene, Sized(PrimitiveShape::kTorus, {40, 40, 10}));
  scene.objects[0].instances[1].transform = Matrix4::Translation({50, 3, 0});
  scene.objects[1].instances[0].plate = 1;
  PlateUsage usage;
  const std::vector<double> used = usage.Of(scene);
  ASSERT_EQ(used.size(), 3U);
  EXPECT_NEAR(used[0], 0.4, 0.004);
  EXPECT_GT(used[1], 0.05);
  EXPECT_LT(used[1], 0.157);  // The hole in it is free.
  EXPECT_EQ(used[2], 0);
  EXPECT_EQ(usage.Of(scene), used);
  scene.objects[0].instances[1].transform = Matrix4::Translation({500, 3, 0});
  EXPECT_NEAR(usage.Of(scene)[0], 0.2, 0.002);
}

TEST(PlatesTest, NoTwoCommonPlatesAreAlike) {
  const std::vector<NamedBed>& beds = CommonBeds();
  EXPECT_EQ(beds.front().bed, Bed{});
  for (std::size_t i = 0; i < beds.size(); ++i) {
    EXPECT_TRUE(IsUsable(beds[i].bed));
    for (std::size_t j = 0; j < i; ++j) {
      EXPECT_NE(beds[i].bed, beds[j].bed) << beds[i].name << " and " << beds[j].name;
    }
  }
}

TEST(PlatesTest, CopiesBelongToThePlateUnderThem) {
  Scene scene = Small();
  scene.plates.resize(2);
  Add(scene, Sized(PrimitiveShape::kBox, {20, 20, 10}));
  scene.objects[0].instances[0].transform = Matrix4::Translation({150, 40, 0});
  const Scene result = WithPlatesUnder(scene, All(scene));
  EXPECT_EQ(result.objects[0].instances[0].plate, 1U);
  EXPECT_EQ(result.WorldBounds(), scene.WorldBounds());
  const auto back = OnOtherPlate(result, All(result), 0);
  ASSERT_TRUE(back);
  EXPECT_EQ(back->objects[0].instances[0].plate, 0U);
  EXPECT_FALSE(OnOtherPlate(*back, All(*back), 0));
  EXPECT_FALSE(OnOtherPlate(*back, All(*back), 2));
}

}  // namespace
}  // namespace mulciber
