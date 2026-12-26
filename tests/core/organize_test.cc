#include "core/document/organize.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kFirst{1};
constexpr ObjectId kSecond{2};
constexpr ObjectId kThird{3};

Part MakePart(const std::string& name, const Vec3d& offset, PartRole role = PartRole::kNormal) {
  Part part;
  part.name = name;
  part.role = role;
  part.mesh = MakeBox({10, 10, 10});
  part.transform = Matrix4::Translation(offset);
  return part;
}

Object MakeObject(ObjectId id, const std::string& name, const Matrix4& transform) {
  return {id, name, {MakePart(name, {})}, {{0, transform}}};
}

Scene ThreeBoxes() {
  Scene scene;
  scene.objects = {MakeObject(kFirst, "first", Matrix4::Translation({20, 20, 0})),
                   MakeObject(kSecond, "second", Matrix4::Translation({60, 20, 0})),
                   MakeObject(kThird, "third", Matrix4::Translation({100, 20, 0}))};
  return scene;
}

class Ids {
 public:
  ObjectId operator()() { return ObjectId{next_++}; }

 private:
  std::uint64_t next_ = 100;
};

std::vector<std::string> Names(const Scene& scene) {
  std::vector<std::string> result;
  result.reserve(scene.objects.size());
  for (const Object& object : scene.objects) {
    result.push_back(object.name);
  }
  return result;
}

Vec3d CenterOf(const Scene& scene, std::size_t object, std::size_t instance = 0) {
  const Object& found = scene.objects.at(object);
  return scene.WorldBounds(found, found.instances.at(instance)).center();
}

void ExpectNear(const Vec3d& a, const Vec3d& b) {
  EXPECT_NEAR(a.x, b.x, 1e-9);
  EXPECT_NEAR(a.y, b.y, 1e-9);
  EXPECT_NEAR(a.z, b.z, 1e-9);
}

// Fails the test if there is no result.
Regrouped Required(std::optional<Regrouped> result) {
  EXPECT_TRUE(result);
  return std::move(result).value_or(Regrouped{});
}

TEST(OrganizeTest, GroupingAndUngroupingKeepsEverythingInItsPlace) {
  Scene scene = ThreeBoxes();
  scene.plates.resize(2);
  scene.objects[0].instances[0].transform =
      Matrix4::Translation({30, 30, 5}) * RotationAround(Axis::kX, 30, {});
  scene.objects[2].instances[0].plate = 1;
  const auto grouped = Required(Grouped(scene, {{kFirst, 0}, {kThird, 0}}, "both", ObjectId{9}));
  EXPECT_EQ(Names(grouped.scene), (std::vector<std::string>{"both", "second"}));
  EXPECT_EQ(grouped.changed, (Selection{{ObjectId{9}, 0}}));
  const Object& group = grouped.scene.objects.at(0);
  EXPECT_TRUE(IsGroup(group));
  EXPECT_EQ(group.parts.at(1).name, "third");
  EXPECT_FALSE(IsGroup(scene.objects.at(0)));

  Ids ids;
  const auto ungrouped = Required(Ungrouped(grouped.scene, grouped.changed, std::ref(ids)));
  EXPECT_EQ(Names(ungrouped.scene), (std::vector<std::string>{"first", "third", "second"}));
  EXPECT_EQ(ungrouped.changed.size(), 2U);
  ExpectNear(CenterOf(ungrouped.scene, 0), CenterOf(scene, 0));
  ExpectNear(CenterOf(ungrouped.scene, 1), CenterOf(scene, 2));
  EXPECT_FALSE(Ungrouped(scene, {{kFirst, 0}}, std::ref(ids)));
}

TEST(OrganizeTest, GroupingOneOfSeveralCopiesLeavesTheOthers) {
  Scene scene = ThreeBoxes();
  scene.objects[0].instances.push_back({0, Matrix4::Translation({20, 80, 0})});
  EXPECT_FALSE(Grouped(scene, {{kFirst, 0}}, "both", ObjectId{9}));
  EXPECT_FALSE(Grouped(scene, {{kFirst, 0}, {kFirst, 0}}, "both", ObjectId{9}));
  const auto grouped = Required(Grouped(scene, {{kFirst, 0}, {kSecond, 0}}, "both", ObjectId{9}));
  EXPECT_EQ(Names(grouped.scene), (std::vector<std::string>{"first", "both", "third"}));
  ExpectNear(CenterOf(grouped.scene, 0), CenterOf(scene, 0, 1));
}

TEST(OrganizeTest, UngroupingSomeCopiesKeepsThemTogether) {
  Scene scene = ThreeBoxes();
  scene.objects[0].parts.push_back(MakePart("lid", {0, 0, 10}));
  scene.objects[0].instances.push_back({0, Matrix4::Translation({20, 80, 0})});
  scene.objects[0].instances.push_back({0, Matrix4::Translation({20, 120, 0})});
  Ids ids;
  const auto result =
      Required(Ungrouped(scene, {{kFirst, 1}, {kFirst, 2}, {kSecond, 0}}, std::ref(ids)));
  EXPECT_EQ(Names(result.scene),
            (std::vector<std::string>{"first", "first", "lid", "second", "third"}));
  EXPECT_EQ(result.scene.objects.at(0).instances.size(), 1U);
  EXPECT_EQ(result.scene.objects.at(2).instances.size(), 2U);
  // Two parts with two copies each, and what was no group.
  EXPECT_EQ(result.changed.size(), 5U);
  ExpectNear(CenterOf(result.scene, 2, 1), {20, 120, 15});
}

TEST(OrganizeTest, HolesAndModifiersGoWithWhatTheyTouch) {
  Scene scene = ThreeBoxes();
  std::vector<Part>& parts = scene.objects[0].parts;
  parts.push_back(MakePart("far", {40, 0, 0}));
  parts.push_back(MakePart("hole", {3, 0, 0}, PartRole::kNegative));
  parts.push_back(MakePart("everywhere", {20, 0, 0}, PartRole::kModifier));
  parts.back().transform = parts.back().transform * ScalingAround({6, 1, 1}, {});
  Ids ids;
  const auto result = Required(Ungrouped(scene, {{kFirst, 0}}, std::ref(ids)));
  const std::vector<Part>& first = result.scene.objects.at(0).parts;
  ASSERT_EQ(first.size(), 3U);
  EXPECT_EQ(first[1].name, "hole");
  const std::vector<Part>& far = result.scene.objects.at(1).parts;
  ASSERT_EQ(far.size(), 2U);
  EXPECT_EQ(far[1].name, "everywhere");
  EXPECT_NEAR(far[1].transform.at(0, 3), -20, 1e-9);
}

TEST(OrganizeTest, AGroupRemembersWhatTheFileSaidAboutItsObjects) {
  Scene scene = ThreeBoxes();
  const auto data = std::make_shared<const ObjectFileData>();
  const auto other = std::make_shared<const ObjectFileData>();
  scene.objects[0].file_data = data;
  // Only one of them has any, so the group takes it.
  auto grouped = Required(Grouped(scene, {{kFirst, 0}, {kSecond, 0}}, "both", ObjectId{9}));
  EXPECT_EQ(grouped.scene.objects.at(0).file_data, data);

  scene.objects[1].file_data = other;
  grouped = Required(Grouped(scene, {{kFirst, 0}, {kSecond, 0}}, "both", ObjectId{9}));
  EXPECT_EQ(grouped.scene.objects.at(0).file_data, nullptr);
  Ids ids;
  const auto ungrouped = Required(Ungrouped(grouped.scene, grouped.changed, std::ref(ids)));
  EXPECT_EQ(ungrouped.scene.objects.at(0).file_data, data);
  EXPECT_EQ(ungrouped.scene.objects.at(1).file_data, other);
}

// A box, and another one 30 mm to the right of it.
MeshPtr TwoBoxesInOne() {
  const MeshPtr box = MakeBox({10, 10, 10});
  std::vector<Vec3f> vertices(box->vertices().begin(), box->vertices().end());
  std::vector<Triangle> triangles(box->triangles().begin(), box->triangles().end());
  const auto count = static_cast<std::uint32_t>(vertices.size());
  for (std::uint32_t i = 0; i < count; ++i) {
    vertices.push_back({vertices[i].x + 30, vertices[i].y, vertices[i].z});
  }
  for (const Triangle& triangle : box->triangles()) {
    triangles.push_back({triangle[0] + count, triangle[1] + count, triangle[2] + count});
  }
  return std::get<MeshPtr>(Mesh::Create(std::move(vertices), std::move(triangles)));
}

TEST(OrganizeTest, SeparatedPiecesKeepTheirPaintingAndPlace) {
  Scene scene = ThreeBoxes();
  Part& part = scene.objects[0].parts[0];
  part.mesh = TwoBoxesInOne();
  SurfaceColors surface;
  surface.corners = {{13, {}}};
  surface.painted = {{2, 1, 0}, {12, 2, 1}, {23, 1, 3}};
  surface.paint_text = "80C4";
  part.surface = std::make_shared<const SurfaceColors>(surface);
  const TriangleAttributes attributes = {{"paint_seam", {{14, 1, 0}}, "8"}};
  part.file_data = std::make_shared<const PartFileData>(PartFileData{
      part.mesh, part.surface, std::make_shared<const TriangleAttributes>(attributes), "<part/>"});

  const Selection selection = {{kFirst, 0}, {kSecond, 0}};
  const PartPieces pieces = FindPieces(scene, selection);
  Ids ids;
  const auto result = Required(Separated(scene, selection, pieces, std::ref(ids)));
  EXPECT_EQ(Names(result.scene), (std::vector<std::string>{"first", "first", "second", "third"}));
  EXPECT_EQ(result.changed.size(), 3U);
  const Part& left = result.scene.objects.at(0).parts.at(0);
  const Part& right = result.scene.objects.at(1).parts.at(0);
  ASSERT_TRUE(left.surface && right.surface && left.file_data && right.file_data);
  ASSERT_EQ(left.surface->painted.size(), 1U);
  EXPECT_EQ(left.surface->painted[0].triangle, 2U);
  EXPECT_TRUE(left.surface->corners.empty());
  EXPECT_EQ(left.file_data->attributes, nullptr);
  ASSERT_EQ(right.surface->painted.size(), 2U);
  EXPECT_EQ(right.surface->painted[0].triangle, 0U);
  EXPECT_EQ(right.surface->TextOf(right.surface->painted[0]), "0C");
  EXPECT_EQ(right.surface->TextOf(right.surface->painted[1]), "4");
  EXPECT_EQ(right.surface->corners.at(0).triangle, 1U);
  ASSERT_TRUE(right.file_data->attributes);
  EXPECT_EQ(right.file_data->attributes->at(0).values.at(0).triangle, 2U);
  EXPECT_EQ(right.file_data->mesh, right.mesh);
  EXPECT_TRUE(right.file_data->is_piece);
  ExpectNear(CenterOf(result.scene, 1), CenterOf(scene, 0) + Vec3d{15, 0, 0});

  EXPECT_FALSE(Separated(scene, {{kSecond, 0}}, FindPieces(scene, {{kSecond, 0}}), std::ref(ids)));
}

TEST(OrganizeTest, RenamesObjectsAndParts) {
  Scene scene = Renamed(ThreeBoxes(), kSecond, std::nullopt, "new");
  EXPECT_EQ(scene.objects[1].name, "new");
  EXPECT_EQ(scene.objects[1].parts[0].name, "new");
  scene.objects[1].parts.push_back(MakePart("lid", {}));
  scene = Renamed(scene, kSecond, 1, "cover");
  EXPECT_EQ(scene.objects[1].name, "new");
  EXPECT_EQ(scene.objects[1].parts[1].name, "cover");
  scene = Renamed(scene, kSecond, std::nullopt, "box");
  EXPECT_EQ(scene.objects[1].name, "box");
  EXPECT_EQ(scene.objects[1].parts[0].name, "new");
  EXPECT_EQ(Renamed(scene, ObjectId{50}, 0, "x"), scene);
  EXPECT_EQ(Renamed(scene, kSecond, 5, "x"), scene);
}

TEST(OrganizeTest, MovesInTheList) {
  const Scene scene = ThreeBoxes();
  EXPECT_EQ(Names(MovedInList(scene, kFirst, kThird)),
            (std::vector<std::string>{"second", "third", "first"}));
  EXPECT_EQ(Names(MovedInList(scene, kThird, kFirst)),
            (std::vector<std::string>{"third", "first", "second"}));
  EXPECT_EQ(MovedInList(scene, kFirst, kFirst), scene);
  EXPECT_EQ(MovedInList(scene, kFirst, ObjectId{50}), scene);
}

// The numbers of the copies change when others are deleted or come back.
TEST(OrganizeTest, FindsTheSameCopiesInAnotherVersionOfTheScene) {
  Scene scene = ThreeBoxes();
  scene.objects[0].instances.push_back({0, Matrix4::Translation({20, 80, 0})});
  scene.objects[0].instances.push_back({0, Matrix4::Translation({20, 80, 0})});
  const Selection copies = {{kFirst, 1}, {kFirst, 2}, {kSecond, 0}};
  const Scene fewer = Without(scene, {{kFirst, 0}, {kThird, 0}});
  const Selection found = {{kFirst, 0}, {kFirst, 1}, {kSecond, 0}};
  EXPECT_EQ(SameCopies(scene, copies, fewer), found);
  EXPECT_EQ(SameCopies(fewer, found, scene), copies);
  EXPECT_EQ(SameCopies(scene, copies, Without(scene, copies)), Selection());
  EXPECT_EQ(SameCopies(scene, copies, scene), copies);
}

TEST(OrganizeTest, HidingAndLockingDoNotCountAsChangesToTheFile) {
  const Scene scene = ThreeBoxes();
  const Scene hidden = WithHidden(scene, {{kFirst, 0}}, true);
  EXPECT_TRUE(hidden.objects[0].instances[0].is_hidden);
  EXPECT_FALSE(hidden.objects[1].instances[0].is_hidden);
  EXPECT_NE(hidden, scene);
  const Scene both = WithLocked(hidden, AllCopies(scene), true);
  EXPECT_TRUE(both.objects[2].instances[0].is_locked);
  EXPECT_TRUE(SameWhenSaved(both, scene));
  EXPECT_FALSE(SameWhenSaved(Renamed(both, kFirst, std::nullopt, "x"), scene));
}

}  // namespace
}  // namespace mulciber
