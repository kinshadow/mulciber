#include "core/document/combine.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/face_move.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/view/colored_surface.h"

namespace mulciber {
namespace {

using Kind = CombineError::Kind;

constexpr InstanceId kBase{ObjectId{1}, 0};
constexpr InstanceId kOther{ObjectId{2}, 0};
constexpr ObjectId kNew{100};

Part MakePart(MeshPtr mesh, const Vec3d& offset = {}, PartRole role = PartRole::kNormal) {
  Part part;
  part.name = "Part";
  part.role = role;
  part.mesh = std::move(mesh);
  part.transform = Matrix4::Translation(offset);
  return part;
}

Object MakeObject(std::uint64_t id, std::vector<Part> parts, const Matrix4& transform) {
  return {ObjectId{id}, "Object " + std::to_string(id), std::move(parts), {{0, transform}}};
}

// Two cubes of 10 mm that share half of their volume.
Scene TwoCubes() {
  Scene scene;
  scene.objects = {
      MakeObject(1, {MakePart(MakeBox({10, 10, 10}))}, Matrix4()),
      MakeObject(2, {MakePart(MakeBox({10, 10, 10}))}, Matrix4::Translation({5, 0, 0}))};
  return scene;
}

// Of a mesh after a transform.
double VolumeOf(const Part& part, const Matrix4& world) {
  const Matrix4 transform = world * part.transform;
  const Vec3d x = transform.TransformVector({1, 0, 0});
  const Vec3d y = transform.TransformVector({0, 1, 0});
  const Vec3d z = transform.TransformVector({0, 0, 1});
  return SolidVolume(*part.mesh).value_or(-1e9) * std::abs(Dot(x, Cross(y, z)));
}

// Of everything that will be printed, with negative parts ignored.
double VolumeOf(const Scene& scene) {
  double result = 0;
  for (const Object& object : scene.objects) {
    for (const Instance& instance : object.instances) {
      for (const Part& part : object.parts) {
        result +=
            part.role == PartRole::kNormal ? VolumeOf(part, scene.WorldTransform(instance)) : 0;
      }
    }
  }
  return result;
}

CombineResult MustSucceed(std::variant<CombineResult, CombineError> result) {
  if (const auto* error = std::get_if<CombineError>(&result)) {
    ADD_FAILURE() << "error " << static_cast<int>(error->kind);
    return {};
  }
  return std::get<CombineResult>(std::move(result));
}

std::variant<CombineResult, CombineError> Try(const Scene& scene, BooleanOperation operation,
                                              bool keeps_others = false) {
  SolidProgress progress;
  return CombineObjects(scene, {operation, kBase, {kOther}, keeps_others, kNew}, progress);
}

std::optional<CombineError> ErrorOf(const std::variant<CombineResult, CombineError>& result) {
  const auto* error = std::get_if<CombineError>(&result);
  return error != nullptr ? std::optional(*error) : std::nullopt;
}

TEST(CombineObjectsTest, GivesOneObjectInPlaceOfTheOthers) {
  for (const auto& [operation, volume] :
       {std::pair(BooleanOperation::kMerge, 1500.0), std::pair(BooleanOperation::kSubtract, 500.0),
        std::pair(BooleanOperation::kIntersect, 500.0)}) {
    const CombineResult result = MustSucceed(Try(TwoCubes(), operation));
    ASSERT_EQ(result.scene.objects.size(), 1U);
    EXPECT_EQ(result.scene.objects[0].id, kNew);
    EXPECT_EQ(result.scene.objects[0].name, "Object 1");
    EXPECT_EQ(result.changed, (Selection{{kNew, 0}}));
    EXPECT_NEAR(VolumeOf(result.scene), volume, 0.01);
  }
}

TEST(CombineObjectsTest, CanKeepTheCutters) {
  const Scene scene = TwoCubes();
  const CombineResult result = MustSucceed(Try(scene, BooleanOperation::kSubtract, true));
  ASSERT_EQ(result.scene.objects.size(), 2U);
  EXPECT_EQ(result.scene.objects[1], scene.objects[1]);
}

TEST(CombineObjectsTest, FollowsTurnedScaledAndMirroredObjects) {
  Scene scene = TwoCubes();
  // The base is mirrored and stretched, and stands on another plate than the front left corner.
  scene.objects[0].instances[0].transform = Matrix4::Translation({3, 4, 0}) *
                                            ScalingAround({-2, 1, 1}, {}) *
                                            RotationAround(Axis::kZ, 90, {});
  // A drill through its middle, which is mirrored too.
  scene.objects[1].parts[0].mesh = MakePrimitive({PrimitiveShape::kCylinder, {4, 4, 30}, 0, 256});
  scene.objects[1].instances[0].transform =
      Matrix4::Translation({3, 4, -5}) * ScalingAround({1, -1, 1}, {});
  const CombineResult result = MustSucceed(Try(scene, BooleanOperation::kSubtract));
  EXPECT_NEAR(VolumeOf(result.scene), 2000 - 4 * std::numbers::pi * 10, 0.1);
  const Bounds bounds = result.scene.WorldBounds().value_or(Bounds{});
  EXPECT_NEAR(bounds.minimum.x, -7, 1e-5);
  EXPECT_NEAR(bounds.maximum.x, 13, 1e-5);
}

TEST(CombineObjectsTest, KeepsPartsAndColorsWhenCutting) {
  Scene scene = TwoCubes();
  Part colored = MakePart(MakeBox({10, 10, 10}), {0, 0, 10});
  colored.filament = 3;
  Part away = MakePart(MakeBox({1, 1, 1}), {-100, 0, 0});
  away.primitive = Primitive{PrimitiveShape::kBox, {1, 1, 1}, 0, 0};
  const Part modifier = MakePart(MakeBox({50, 50, 50}), {}, PartRole::kModifier);
  scene.objects[0].parts.insert(scene.objects[0].parts.end(), {colored, away, modifier});
  scene.objects[0].parts[0].primitive = Primitive{PrimitiveShape::kBox, {10, 10, 10}, 0, 0};
  scene.objects[1].parts[0].mesh = MakeBox({10, 10, 30});

  const CombineResult result = MustSucceed(Try(scene, BooleanOperation::kSubtract));
  const std::vector<Part>& parts = result.scene.objects.at(0).parts;
  ASSERT_EQ(parts.size(), 4U);
  EXPECT_FALSE(parts[0].primitive);
  EXPECT_EQ(parts[1].filament, 3U);
  EXPECT_NEAR(VolumeOf(parts[1], Matrix4()), 500, 0.01);
  // What wasn't touched is the same as before.
  EXPECT_EQ(parts[2], away);
  EXPECT_EQ(parts[3], modifier);
}

TEST(CombineObjectsTest, HolesInTheOthersCount) {
  Scene scene = TwoCubes();
  scene.objects[1].parts.push_back(MakePart(MakeBox({4, 4, 10}), {}, PartRole::kNegative));
  // The hole reaches from x = 3 to x = 7, so 2 mm of it are in the base.
  EXPECT_NEAR(VolumeOf(MustSucceed(Try(scene, BooleanOperation::kSubtract)).scene), 500 + 80, 0.01);
  const CombineResult merged = MustSucceed(Try(scene, BooleanOperation::kMerge));
  EXPECT_EQ(merged.scene.objects.at(0).parts.size(), 1U);
  EXPECT_NEAR(VolumeOf(merged.scene), 1500 - 80, 0.01);
}

// A bolt of 100 mm² through a stack of three plates, and one plate beside it that has a second copy
// in the stack.
Scene Stack() {
  Scene scene;
  scene.objects = {
      MakeObject(1, {MakePart(MakeBox({10, 10, 100}))}, Matrix4::Translation({0, 0, -20})),
      MakeObject(2, {MakePart(MakeBox({40, 40, 5}))}, Matrix4()),
      MakeObject(3, {MakePart(MakeBox({40, 40, 5}))}, Matrix4::Translation({100, 0, 5}))};
  scene.objects[2].instances.push_back({0, Matrix4::Translation({0, 0, 5})});
  scene.objects[2].instances.push_back({0, Matrix4::Translation({0, 0, 10})});
  return scene;
}

std::variant<CombineResult, CombineError> TryAll(const Scene& scene, bool keeps_cutters = false,
                                                 std::vector<InstanceId> cutters = {kBase}) {
  SolidProgress progress;
  SubtractFromAllRequest request{
      .cutters = std::move(cutters), .keeps_cutters = keeps_cutters, .new_ids = {}, .painting = {}};
  for (std::uint64_t id = 100; id < 110; ++id) {
    request.new_ids.push_back(ObjectId{id});
  }
  return SubtractFromAll(scene, request, progress);
}

TEST(SubtractFromAllTest, CutsEveryCopyThatItOverlaps) {
  const Scene scene = Stack();
  const CombineResult result = MustSucceed(TryAll(scene));
  EXPECT_EQ(result.cut,
            (std::vector<InstanceId>{{ObjectId{2}, 0}, {ObjectId{3}, 1}, {ObjectId{3}, 2}}));
  EXPECT_TRUE(result.left_alone.empty());
  EXPECT_EQ(result.changed.size(), 3U);
  // One that was cut, the one beside, and its two copies.
  ASSERT_EQ(result.scene.objects.size(), 4U);
  EXPECT_EQ(result.scene.objects[0].name, "Object 2");
  EXPECT_EQ(result.scene.objects[1].instances.size(), 1U);
  EXPECT_EQ(result.scene.objects[1].parts, scene.objects[2].parts);
  EXPECT_NEAR(VolumeOf(result.scene), 8000 + 3 * 7500, 0.1);
  for (const Object& object : result.scene.objects) {
    EXPECT_NEAR(VolumeOf(object.parts[0], Matrix4()), object.id == ObjectId{3} ? 8000 : 7500, 0.1);
  }
  const CombineResult kept = MustSucceed(TryAll(scene, true));
  ASSERT_EQ(kept.scene.objects.size(), 5U);
  EXPECT_EQ(kept.scene.objects[0], scene.objects[0]);
}

TEST(SubtractFromAllTest, SeveralCuttersAndCopiesOfOneObject) {
  // One copy of an object cuts the other.
  Scene scene = TwoCubes();
  scene.objects[0].instances.push_back({0, Matrix4::Translation({0, 5, 0})});
  const CombineResult result = MustSucceed(TryAll(scene, false, {{ObjectId{1}, 1}, kOther}));
  EXPECT_EQ(result.cut, (std::vector<InstanceId>{kBase}));
  ASSERT_EQ(result.scene.objects.size(), 1U);
  EXPECT_NEAR(VolumeOf(result.scene), 250, 0.01);
}

TEST(SubtractFromAllTest, TouchingIsNotOverlapping) {
  Scene scene = TwoCubes();
  // Beside, on top, and turned beside.
  std::vector<Instance>& copies = scene.objects[1].instances;
  copies[0].transform = Matrix4::Translation({10, 0, 0});
  copies.push_back({0, Matrix4::Translation({0.3, 0.7, 10})});
  copies.push_back(
      {0, RotationAround(Axis::kX, 36, {-10, 3, 2}) * Matrix4::Translation({-10, 3, 2})});
  auto error = ErrorOf(TryAll(scene));
  ASSERT_TRUE(error);
  EXPECT_EQ(error->kind, Kind::kNoContact);
  scene.objects[1].instances.push_back({0, Matrix4::Translation({9.9, 0, 0})});
  const CombineResult result = MustSucceed(TryAll(scene));
  EXPECT_EQ(result.cut, (std::vector<InstanceId>{{ObjectId{2}, 3}}));
}

TEST(SubtractFromAllTest, LeavesHiddenAndLockedCopiesAloneAndNamesThem) {
  Scene scene = Stack();
  scene.objects[1].instances[0].is_locked = true;
  scene.objects[2].instances[0].is_hidden = true;  // Isn't in the way.
  scene.objects[2].instances[1].is_hidden = true;
  const CombineResult result = MustSucceed(TryAll(scene, true));
  EXPECT_EQ(result.cut, (std::vector<InstanceId>{{ObjectId{3}, 2}}));
  EXPECT_EQ(result.left_alone, (std::vector<InstanceId>{{ObjectId{2}, 0}, {ObjectId{3}, 1}}));
  EXPECT_EQ(result.scene.objects[1], scene.objects[1]);
  scene.objects[2].instances[2].is_locked = true;
  const auto error = ErrorOf(TryAll(scene));
  ASSERT_TRUE(error);
  EXPECT_EQ(error->kind, Kind::kNoContact);
  EXPECT_EQ(error->left_alone.size(), 3U);
}

TEST(SubtractFromAllTest, SaysWhichObjectStopsIt) {
  Scene scene = Stack();
  scene.objects.push_back(
      MakeObject(4, {MakePart(MakeBox({2, 2, 2}))}, Matrix4::Translation({0, 0, 50})));
  auto error = ErrorOf(TryAll(scene));
  ASSERT_TRUE(error);
  EXPECT_EQ(error->kind, Kind::kNothingLeft);
  EXPECT_EQ(error->object, ObjectId{4});

  const Mesh& box = *scene.objects[3].parts[0].mesh;
  const MeshPtr open =
      std::get<MeshPtr>(Mesh::Create({box.vertices().begin(), box.vertices().end()},
                                     {box.triangles().begin(), box.triangles().end() - 1}));
  scene.objects[3].parts[0].mesh = open;
  error = ErrorOf(TryAll(scene));
  ASSERT_TRUE(error);
  EXPECT_EQ(error->kind, Kind::kNotSolid);
  EXPECT_EQ(error->object, ObjectId{4});
  // Out of the way, it doesn't matter.
  scene.objects[3].instances[0].transform = Matrix4::Translation({0, 300, 0});
  EXPECT_EQ(MustSucceed(TryAll(scene)).cut.size(), 3U);
  // The cutter itself, the second of two that are near.
  scene.objects[3].instances[0].transform = Matrix4();
  error = ErrorOf(TryAll(scene, false, {kBase, {ObjectId{4}, 0}}));
  ASSERT_TRUE(error);
  EXPECT_EQ(error->kind, Kind::kNotSolid);
  EXPECT_EQ(error->object, ObjectId{4});
}

TEST(CombineObjectsTest, CanLeaveTheCuttingToTheSlicer) {
  Scene scene = TwoCubes();
  scene.objects[0].instances[0].transform = RotationAround(Axis::kZ, 90, {});
  const CombineRequest request{.operation = BooleanOperation::kSubtract,
                               .base = kBase,
                               .others = {kOther},
                               .new_id = kNew,
                               .makes_holes = true};
  SolidProgress progress;
  const CombineResult result = MustSucceed(CombineObjects(scene, request, progress));
  ASSERT_EQ(result.scene.objects.size(), 1U);
  const Object& object = result.scene.objects[0];
  EXPECT_EQ(object.id, kNew);
  ASSERT_EQ(object.parts.size(), 2U);
  EXPECT_EQ(object.parts[0], scene.objects[0].parts[0]);
  EXPECT_EQ(object.parts[1].role, PartRole::kNegative);
  // It is where the other object was.
  const Vec3d middle =
      (result.scene.WorldTransform(object.instances[0]) * object.parts[1].transform)
          .TransformPoint({});
  EXPECT_NEAR(Length(middle - Vec3d{5, 0, 0}), 0, 1e-9);
  const CombineResult cut = MustSucceed(CutHoles(result.scene, {{kNew}}, progress));
  EXPECT_NEAR(VolumeOf(cut.scene), 500, 0.01);

  scene.objects[1].parts.push_back(MakePart(MakeBox({4, 4, 10}), {}, PartRole::kNegative));
  const auto error = ErrorOf(CombineObjects(scene, request, progress)).value_or(CombineError{});
  EXPECT_EQ(error.kind, Kind::kCutterHasHoles);
  EXPECT_EQ(error.object, kOther.object);
}

std::variant<CombineResult, CombineError> TryJoin(const Scene& scene, double largest_gap = 0.5,
                                                  double largest_move = 0) {
  SolidProgress progress;
  return JoinObjects(scene,
                     {.base = kBase,
                      .others = {kOther},
                      .largest_gap = largest_gap,
                      .largest_move = largest_move,
                      .new_id = kNew},
                     progress);
}

// A box of 10 mm that is open on the side of the largest x.
MeshPtr MakeOpenBox() {
  const MeshPtr box = MakeBox({10, 10, 10});
  const float side = static_cast<float>(box->bounds().maximum.x);
  std::vector<Triangle> triangles;
  for (const Triangle& triangle : box->triangles()) {
    if (std::ranges::any_of(
            triangle, [&](std::uint32_t corner) { return box->vertices()[corner].x < side; })) {
      triangles.push_back(triangle);
    }
  }
  return std::get<MeshPtr>(
      Mesh::Create({box->vertices().begin(), box->vertices().end()}, std::move(triangles)));
}

// Turned over from left to right.
Matrix4 Mirrored(double x) {
  Matrix4 result = Matrix4::Translation({x, 0, 0});
  result.at(0, 0) = -1;
  return result;
}

TEST(JoinObjectsTest, SolidsBecomeOneWithoutAGap) {
  Scene scene;
  // The base is twice as large as its mesh, and the gap is still measured in the world.
  Matrix4 twice;
  for (std::size_t i = 0; i < 3; ++i) {
    twice.at(i, i) = 2;
  }
  scene.objects = {
      MakeObject(1, {MakePart(MakeBox({10, 10, 10}))}, twice),
      MakeObject(2, {MakePart(MakeBox({10, 10, 10}))}, Matrix4::Translation({15.4, 0, 0}))};
  const CombineResult result = MustSucceed(TryJoin(scene));
  ASSERT_EQ(result.scene.objects.size(), 1U);
  EXPECT_EQ(result.scene.objects[0].name, "Object 1");
  EXPECT_EQ(result.scene.objects[0].id, kNew);
  EXPECT_EQ(result.join.joined_faces, 1U);
  EXPECT_NEAR(VolumeOf(result.scene), 9000 + 0.4 * 100, 0.1);
  EXPECT_TRUE(CheckMesh(*result.scene.objects[0].parts.at(0).mesh).is_solid());

  const auto too_far = TryJoin(scene, 0.3);
  ASSERT_TRUE(std::holds_alternative<CombineError>(too_far));
  EXPECT_EQ(std::get<CombineError>(too_far).kind, Kind::kNoPartner);
}

TEST(JoinObjectsTest, HolesThatAreStillPartsGoThroughTheGap) {
  Scene scene;
  // It goes through both, and belongs to the first.
  scene.objects = {
      MakeObject(1,
                 {MakePart(MakeBox({10, 10, 10})),
                  MakePart(MakeBox({30, 2, 2}), {5, 0, 0}, PartRole::kNegative)},
                 Matrix4()),
      MakeObject(2, {MakePart(MakeBox({10, 10, 10}))}, Matrix4::Translation({10.5, 0, 0}))};
  const CombineResult result = MustSucceed(TryJoin(scene));
  ASSERT_EQ(result.scene.objects.at(0).parts.size(), 1U);
  // As when merging, the hole of one object doesn't cut the other.
  EXPECT_NEAR(VolumeOf(result.scene), 960 + 1000 + 0.5 * 96, 0.1);
}

TEST(JoinObjectsTest, OpenSurfacesAreJoinedAtTheirOpenings) {
  Scene scene;
  scene.objects = {MakeObject(1, {MakePart(MakeOpenBox())}, Matrix4()),
                   MakeObject(2, {MakePart(MakeOpenBox())}, Mirrored(10.2))};
  scene.objects[0].parts[0].color = Color{255, 0, 0, 255};
  scene.objects[1].parts[0].color = Color{0, 0, 255, 255};
  for (const double largest_move : {0.0, 0.1}) {
    const CombineResult result = MustSucceed(TryJoin(scene, 0.5, largest_move));
    ASSERT_EQ(result.scene.objects.size(), 1U);
    ASSERT_EQ(result.join.edges.list.size(), 2U);
    EXPECT_TRUE(result.join.edges.are_openings);
    EXPECT_EQ(result.join.edges.list[0].partner, 1U);
    EXPECT_EQ(result.join.edges.list[1].object, kOther);
    EXPECT_EQ(result.join.added.empty(), largest_move > 0);
    EXPECT_EQ(result.join.moved.empty(), largest_move == 0);
    const Part& part = result.scene.objects[0].parts.at(0);
    EXPECT_TRUE(CheckMesh(*part.mesh).is_solid());
    EXPECT_NEAR(VolumeOf(result.scene), 2020, 0.1);
    // The second one keeps its color.
    EXPECT_TRUE(part.surface);
  }
}

TEST(JoinObjectsTest, HolesCanBeLinedUp) {
  Scene scene;
  const auto with_hole = [](double y) {
    const Object whole = MakeObject(1,
                                    {MakePart(MakeBox({10, 10, 10})),
                                     MakePart(MakeBox({12, 2, 2}), {0, y, 4}, PartRole::kNegative)},
                                    Matrix4());
    Scene single;
    single.objects = {whole};
    SolidProgress progress;
    return MustSucceed(CutHoles(single, {.objects = {ObjectId{1}}}, progress)).scene.objects[0];
  };
  scene.objects = {with_hole(0), with_hole(0.7)};
  scene.objects[1].id = kOther.object;
  scene.objects[1].instances[0].transform = Matrix4::Translation({10.2, 0, 0});
  const CombineResult as_is = MustSucceed(TryJoin(scene));
  EXPECT_NEAR(as_is.join.largest_shift_mm, 0.7, 1e-4);
  EXPECT_FALSE(as_is.join.sizes_differ);
  EXPECT_EQ(as_is.join.edges.list.size(), 2U);
  EXPECT_FALSE(as_is.join.edges.are_openings);
  EXPECT_FALSE(as_is.join.added.empty());

  SolidProgress progress;
  const CombineResult lined_up = MustSucceed(JoinObjects(
      scene, {.base = kBase, .others = {kOther}, .new_id = kNew, .lines_up_holes = true},
      progress));
  EXPECT_NEAR(lined_up.join.largest_shift_mm, 0, 1e-4);
  const auto bounds = lined_up.scene.WorldBounds(lined_up.changed);
  ASSERT_TRUE(bounds);
  // Only the second one has moved, along the face.
  EXPECT_NEAR(bounds->size().y, 10.7, 1e-4);
  EXPECT_NEAR(bounds->size().x, 20.2, 1e-4);
  EXPECT_NEAR(VolumeOf(lined_up.scene), 2 * 960 + 0.2 * (9.3 * 10 - 4), 0.1);
}

TEST(JoinObjectsTest, NewTrianglesGetAColorInThePreview) {
  Scene scene;
  scene.objects = {MakeObject(1, {MakePart(MakeOpenBox())}, Matrix4()),
                   MakeObject(2, {MakePart(MakeOpenBox())}, Mirrored(10.2))};
  const CombineResult result = MustSucceed(TryJoin(scene));
  const Color green{0, 255, 0, 255};
  const Scene shown = WithJoinColors(result, green, {});
  EXPECT_FALSE(result.scene.objects[0].parts[0].surface);
  const SurfaceColorsPtr surface = shown.objects.at(0).parts.at(0).surface;
  ASSERT_TRUE(surface);
  ASSERT_EQ(surface->corners.size(), result.join.added.size());
  EXPECT_EQ(surface->corners.size(), 8U);
  EXPECT_EQ(surface->corners[0].triangle, result.join.added[0]);
  EXPECT_EQ(surface->corners[0].colors[0], green);
}

TEST(JoinObjectsTest, SaysWhichObjectHasNoPartner) {
  Scene scene;
  scene.objects = {
      MakeObject(1, {MakePart(MakeOpenBox())}, Matrix4()),
      MakeObject(2, {MakePart(MakeBox({10, 10, 10}))}, Matrix4::Translation({10.2, 0, 0}))};
  const auto result = TryJoin(scene);
  ASSERT_TRUE(std::holds_alternative<CombineError>(result));
  const auto& error = std::get<CombineError>(result);
  EXPECT_EQ(error.kind, Kind::kNoPartner);
  EXPECT_EQ(error.object, ObjectId{1});
  ASSERT_EQ(error.edges.list.size(), 1U);
  EXPECT_FALSE(error.edges.list[0].partner);
}

TEST(FaceMoveTest, MovesItInTheWorldAndKeepsColors) {
  Matrix4 twice;
  for (std::size_t i = 0; i < 3; ++i) {
    twice.at(i, i) = 2;
  }
  Scene scene;
  scene.objects = {MakeObject(1, {MakePart(MakeBox({10, 10, 10}))}, twice)};
  Part& part = scene.objects[0].parts[0];
  const Color red{255, 0, 0, 255};
  part.surface = std::make_shared<const SurfaceColors>(
      SurfaceColors{.corners = {{0, {red, red, red}}}, .painted = {}, .paint_text = {}});
  part.primitive = Primitive{.shape = PrimitiveShape::kBox, .size = {10, 10, 10}};
  // The first two triangles are the bottom, and the next two the top.
  SolidProgress progress;
  FaceMoveRequest request{.copy = kBase, .part = 0, .triangle = 2, .distance_mm = 4};
  const auto longer = WithFaceMoved(scene, request, progress);
  ASSERT_TRUE(std::holds_alternative<Scene>(longer));
  EXPECT_NEAR(VolumeOf(std::get<Scene>(longer)), 20 * 20 * 24, 0.01);
  const Part& moved = std::get<Scene>(longer).objects[0].parts[0];
  EXPECT_EQ(moved.surface, part.surface);
  EXPECT_FALSE(moved.primitive);

  // Where something has to be cut away, the old surfaces keep theirs too.
  Scene hollow;
  SolidProgress cutting;
  scene.objects[0].parts.push_back(MakePart(MakeBox({4, 4, 2}), {0, 0, 6}, PartRole::kNegative));
  hollow = MustSucceed(CutHoles(scene, {.objects = {ObjectId{1}}}, cutting)).scene;
  const auto triangles = hollow.objects[0].parts[0].mesh->triangles();
  const auto vertices = hollow.objects[0].parts[0].mesh->vertices();
  for (std::size_t i = 0; i < triangles.size(); ++i) {
    if (std::ranges::all_of(triangles[i],
                            [&](std::uint32_t corner) { return vertices[corner].z == 10; })) {
      request.triangle = i;
    }
  }
  request.distance_mm = -10;
  const auto shorter = WithFaceMoved(hollow, request, progress);
  ASSERT_TRUE(std::holds_alternative<Scene>(shorter));
  EXPECT_NEAR(VolumeOf(std::get<Scene>(shorter)), 20 * 20 * 10, 0.5);
  const SurfaceColorsPtr surface = std::get<Scene>(shorter).objects[0].parts[0].surface;
  ASSERT_TRUE(surface);
  EXPECT_EQ(surface->corners.size(), 1U);

  request.part = 7;
  EXPECT_EQ(std::get<MoveFaceError>(WithFaceMoved(hollow, request, progress)),
            MoveFaceError::kFailed);
}

TEST(CutHolesTest, CutsEveryPartInAllCopies) {
  Scene scene;
  // Two parts beside each other, and a hole through both. One more hole goes only through the
  // first.
  const Part far = MakePart(MakeBox({1, 1, 1}), {50, 0, 0});
  scene.objects = {
      MakeObject(1,
                 {MakePart(MakeBox({10, 10, 10})), MakePart(MakeBox({10, 10, 10}), {10, 0, 0}), far,
                  MakePart(MakeBox({30, 2, 2}), {5, 0, 4}, PartRole::kNegative),
                  MakePart(MakeBox({2, 2, 30}), {-3, 3, -5}, PartRole::kNegative)},
                 Matrix4())};
  scene.objects[0].instances.push_back({0, Matrix4::Translation({0, 50, 0})});
  SolidProgress progress;
  const CombineResult one = MustSucceed(CutHoles(scene, {{ObjectId{1}}, 3}, progress));
  ASSERT_EQ(one.scene.objects[0].parts.size(), 4U);
  EXPECT_EQ(one.scene.objects[0].parts[3], scene.objects[0].parts[4]);
  EXPECT_NEAR(VolumeOf(one.scene), 2 * (2001 - 2 * 40), 0.01);

  const CombineResult all = MustSucceed(CutHoles(scene, {{ObjectId{1}}}, progress));
  ASSERT_EQ(all.scene.objects.size(), 1U);
  EXPECT_EQ(all.scene.objects[0].id, ObjectId{1});
  EXPECT_EQ(all.scene.objects[0].instances, scene.objects[0].instances);
  ASSERT_EQ(all.scene.objects[0].parts.size(), 3U);
  EXPECT_EQ(all.scene.objects[0].parts[2], far);
  EXPECT_EQ(all.changed.size(), 2U);
  EXPECT_NEAR(VolumeOf(all.scene), 2 * (2001 - 2 * 40 - 40), 0.01);
}

TEST(CutHolesTest, SaysWhyThereIsNoResult) {
  Scene scene = TwoCubes();
  SolidProgress progress;
  const auto kind = [&] {
    return ErrorOf(CutHoles(scene, {{ObjectId{1}}}, progress)).value_or(CombineError{}).kind;
  };
  EXPECT_EQ(kind(), Kind::kNoContact);
  scene.objects[0].parts.push_back(MakePart(MakeBox({4, 4, 4}), {50, 0, 0}, PartRole::kNegative));
  EXPECT_EQ(kind(), Kind::kNoContact);
  scene.objects[0].parts[1] = MakePart(MakeBox({20, 20, 20}), {0, 0, -5}, PartRole::kNegative);
  EXPECT_EQ(kind(), Kind::kNothingLeft);
}

TEST(CombineObjectsTest, OnlyTheChosenCopiesAreUsed) {
  Scene scene = TwoCubes();
  // Three copies of one object, of which the first is cut by the second.
  scene.objects[0].instances = {
      {0, Matrix4()}, {0, Matrix4::Translation({5, 0, 0})}, {0, Matrix4::Translation({50, 0, 0})}};
  SolidProgress progress;
  const CombineResult result = MustSucceed(CombineObjects(
      scene, {BooleanOperation::kSubtract, kBase, {{kBase.object, 1}}, false, kNew}, progress));
  ASSERT_EQ(result.scene.objects.size(), 3U);
  ASSERT_EQ(result.scene.objects[0].instances.size(), 1U);
  EXPECT_EQ(result.scene.objects[0].instances[0], scene.objects[0].instances[2]);
  EXPECT_NEAR(VolumeOf(result.scene), 1000 + 500 + 1000, 0.01);
}

TEST(CombineObjectsTest, SaysWhyThereIsNoResult) {
  Scene scene = TwoCubes();
  scene.objects[1].instances[0].transform = Matrix4::Translation({50, 0, 0});
  EXPECT_EQ(ErrorOf(Try(scene, BooleanOperation::kSubtract)).value_or(CombineError{}).kind,
            Kind::kNoContact);
  EXPECT_EQ(ErrorOf(Try(scene, BooleanOperation::kIntersect)).value_or(CombineError{}).kind,
            Kind::kNothingLeft);
  EXPECT_FALSE(ErrorOf(Try(scene, BooleanOperation::kMerge)));

  scene.objects[1].instances[0].transform = Matrix4();
  EXPECT_EQ(ErrorOf(Try(scene, BooleanOperation::kSubtract)).value_or(CombineError{}).kind,
            Kind::kNothingLeft);

  const MeshPtr box = MakeBox({10, 10, 10});
  std::vector<Triangle> triangles(box->triangles().begin(), box->triangles().end());
  // One that is inside out, and one with a hole.
  std::vector<Triangle> reversed = triangles;
  for (Triangle& triangle : reversed) {
    std::swap(triangle[0], triangle[1]);
  }
  triangles.pop_back();
  for (const std::vector<Triangle>& wrong : {triangles, reversed}) {
    scene.objects[1].parts[0].mesh =
        std::get<MeshPtr>(Mesh::Create({box->vertices().begin(), box->vertices().end()}, wrong));
    const auto error = ErrorOf(Try(scene, BooleanOperation::kSubtract)).value_or(CombineError{});
    EXPECT_EQ(error.kind, Kind::kNotSolid);
    EXPECT_EQ(error.object, kOther.object);
  }
}

// As some files have them.
TEST(CombineObjectsTest, AcceptsTrianglesWithCornersOfTheirOwn) {
  Scene scene = TwoCubes();
  const MeshPtr box = MakeBox({10, 10, 10});
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  for (const Triangle& triangle : box->triangles()) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (const std::uint32_t vertex : triangle) {
      vertices.push_back(box->vertices()[vertex]);
    }
    triangles.push_back({first, first + 1, first + 2});
  }
  scene.objects[0].parts[0].mesh = std::get<MeshPtr>(Mesh::Create(vertices, triangles));
  EXPECT_NEAR(VolumeOf(MustSucceed(Try(scene, BooleanOperation::kSubtract)).scene), 500, 0.01);
}

TEST(CombineObjectsTest, CanBeCanceledAndLeavesTheSceneAlone) {
  Scene scene = TwoCubes();
  SolidProgress progress;
  progress.Cancel();
  const auto result =
      CombineObjects(scene, {BooleanOperation::kMerge, kBase, {kOther}, false, kNew}, progress);
  EXPECT_EQ(ErrorOf(result).value_or(CombineError{}).kind, Kind::kCanceled);

  // While it runs.
  scene.objects[0].parts[0].mesh = MakeSphere(5, 1200, 600);
  scene.objects[1].parts[0].mesh = MakeSphere(5, 1200, 600);
  SolidProgress second;
  double last = 0;
  std::variant<CombineResult, CombineError> canceled;
  std::thread worker([&] {
    canceled =
        CombineObjects(scene, {BooleanOperation::kMerge, kBase, {kOther}, false, kNew}, second);
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  last = second.fraction();
  second.Cancel();
  worker.join();
  EXPECT_GE(last, 0);
  EXPECT_LE(last, 1);
  EXPECT_EQ(ErrorOf(canceled).value_or(CombineError{}).kind, Kind::kCanceled);
}

// The rules that hold for all solids (BO2).
TEST(CombineObjectsTest, RandomSolidsGiveSolids) {
  std::mt19937 random(7);  // Always the same, so that a failure can be repeated.
  const auto between = [&random](double low, double high) {
    return low + (high - low) * static_cast<double>(random()) / 4294967295.0;
  };
  const auto any_object = [&](std::uint64_t id) {
    // Whole numbers make many faces and edges lie on each other.
    const bool is_aligned = random() % 2 == 0;
    const auto number = [&](double low, double high) {
      const double value = between(low, high);
      return is_aligned ? std::round(value) : value;
    };
    const Primitive primitive =
        Corrected({static_cast<PrimitiveShape>(random() % kPrimitiveShapeCount),
                   {number(5, 20), number(5, 20), number(5, 20)},
                   2,
                   static_cast<int>(3 + random() % 30)});
    const Matrix4 turn =
        RotationAround(static_cast<Axis>(random() % 3),
                       is_aligned ? 90.0 * static_cast<int>(random() % 4) : between(0, 360), {});
    const Matrix4 place = Matrix4::Translation({number(-8, 8), number(-8, 8), number(-8, 8)}) *
                          ScalingAround({random() % 2 == 0 ? 1.0 : -1.0, 1, 1}, {}) * turn;
    return MakeObject(id, {MakePart(MakePrimitive(primitive))}, place);
  };
  for (int i = 0; i < 150; ++i) {
    Scene scene;
    scene.objects = {any_object(1), any_object(2)};
    std::array<double, 3> volumes{};
    for (std::size_t operation = 0; operation < 3; ++operation) {
      const auto result = Try(scene, static_cast<BooleanOperation>(operation));
      if (const auto error = ErrorOf(result)) {
        ASSERT_TRUE(error->kind == Kind::kNothingLeft || error->kind == Kind::kNoContact) << i;
        volumes.at(operation) =
            error->kind == Kind::kNoContact ? VolumeOf(scene.objects[0].parts[0], Matrix4()) : 0;
        continue;
      }
      const Scene& combined = std::get<CombineResult>(result).scene;
      ASSERT_TRUE(SolidVolume(*combined.objects.at(0).parts.at(0).mesh).has_value()) << i;
      volumes.at(operation) = VolumeOf(combined);
    }
    const double first =
        VolumeOf(scene.objects[0].parts[0], scene.objects[0].instances[0].transform);
    const double second =
        VolumeOf(scene.objects[1].parts[0], scene.objects[1].instances[0].transform);
    const double tolerance = (first + second) * 1e-4;
    EXPECT_NEAR(volumes[0], first + second - volumes[2], tolerance) << i;
    EXPECT_NEAR(volumes[1], first - volumes[2], tolerance) << i;
  }
}

SplitRequest MakeSplit(Selection objects, const Vec3d& point, const Vec3d& normal,
                       KeptSide kept = KeptSide::kBoth) {
  SplitRequest request{std::move(objects), point, normal, kept, {}};
  for (std::uint64_t i = 0; i < 2 * request.objects.size(); ++i) {
    request.new_ids.push_back(ObjectId{100 + i});
  }
  return request;
}

CombineResult MustSplit(const Scene& scene, const SplitRequest& request) {
  SolidProgress progress;
  return MustSucceed(SplitObjects(scene, request, progress));
}

// Painting, seen as the area in each filament. 0 is what is in the filament of the part.
class KeptPaintingTest : public testing::Test {
 protected:
  // Two cubes that share half of their volume. The first is of filament 1, the second of filament
  // 2. All of the triangles of the first are divided into quarters: one is in filament 3.
  KeptPaintingTest() : scene_(TwoCubes()) {
    scene_.filaments = {{10, 0, 0, 255}, {20, 0, 0, 255}, {30, 0, 0, 255}, {40, 0, 0, 255}};
    scene_.objects[0].parts[0].filament = 0;
    scene_.objects[1].parts[0].filament = 1;
    PaintQuarters(scene_.objects[0].parts[0]);
  }

  static void PaintQuarters(Part& part) {
    SurfaceColors colors;
    TriangleAttribute supports{"paint_supports", {}, {}};
    for (std::uint32_t i = 0; i < part.mesh->triangles().size(); ++i) {
      colors.painted.push_back({i, 6, i * std::size_t{6}});
      colors.paint_text += "0C0003";  // The quarter at the first corner.
      supports.values.push_back({i, 1, i});
      supports.text += "4";
    }
    part.surface = std::make_shared<const SurfaceColors>(colors);
    part.file_data = std::make_shared<const PartFileData>(PartFileData{
        part.mesh, part.surface,
        std::make_shared<const TriangleAttributes>(TriangleAttributes{supports}), "<part/>"});
  }

  std::map<int, double> AreasOf(const Part& part) const {
    const ColoredSurface surface =
        MakeColoredSurface(*part.mesh, part.surface ? *part.surface : SurfaceColors(),
                           scene_.filaments, Color{0, 0, 0, 255});
    std::map<int, double> result;
    for (const Triangle& t : surface.triangles) {
      const Vec3d a = ToDouble(surface.vertices[t[0]].position);
      result[surface.vertices[t[0]].color.red / 10] +=
          Length(Cross(ToDouble(surface.vertices[t[1]].position) - a,
                       ToDouble(surface.vertices[t[2]].position) - a)) /
          2;
    }
    return result;
  }

  std::map<int, double> AreasAfter(BooleanOperation operation, PaintingChoice painting) {
    SolidProgress progress;
    const CombineResult result = MustSucceed(CombineObjects(
        scene_, {operation, kBase, {kOther}, false, kNew, false, painting}, progress));
    if (result.scene.objects.empty()) {
      return {};
    }
    part_ = result.scene.objects[0].parts.at(0);
    return AreasOf(part_);
  }

  Scene scene_;
  Part part_;  // Of the last result.
};

using NewSurfaces = PaintingChoice::NewSurfaces;

TEST_F(KeptPaintingTest, StaysOnWhatIsLeftAfterCutting) {
  EXPECT_NEAR(AreasOf(scene_.objects[0].parts[0])[3], 150, 1e-3);
  const double middle = scene_.objects[0].parts[0].mesh->bounds().center().x;
  // How much of the painting is on the half that stays.
  double expected = 0;
  const ColoredSurface before =
      MakeColoredSurface(*scene_.objects[0].parts[0].mesh, *scene_.objects[0].parts[0].surface,
                         scene_.filaments, Color{0, 0, 0, 255});
  for (const Triangle& t : before.triangles) {
    const Vec3d a = ToDouble(before.vertices[t[0]].position);
    const Vec3d b = ToDouble(before.vertices[t[1]].position);
    const Vec3d c = ToDouble(before.vertices[t[2]].position);
    // The cut goes through the middle, and so do the quarters: none is cut.
    if (before.vertices[t[0]].color.red == 30 && (a.x + b.x + c.x) / 3 < middle) {
      expected += Length(Cross(b - a, c - a)) / 2;
    }
  }
  std::map<int, double> areas = AreasAfter(BooleanOperation::kSubtract, {});
  EXPECT_NEAR(areas[3], expected, 0.5);
  EXPECT_NEAR(areas[0] + areas[3], 400, 1e-3);
  EXPECT_EQ(areas.size(), 2U);
  // Painting for supports isn't about the new surface.
  ASSERT_TRUE(part_.file_data && part_.file_data->attributes);
  EXPECT_EQ(part_.file_data->mesh, part_.mesh);
  EXPECT_EQ(part_.file_data->settings, "<part/>");
  const TriangleAttribute& supports = part_.file_data->attributes->at(0);
  EXPECT_EQ(supports.name, "paint_supports");
  EXPECT_LT(supports.values.size(), part_.mesh->triangles().size());
  EXPECT_GT(supports.values.size(), 10U);
}

TEST_F(KeptPaintingTest, TrianglesThatWereNotCutKeepTheirText) {
  AreasAfter(BooleanOperation::kSubtract, {});
  std::size_t same = 0;
  for (const SurfaceColors::Painted& item : part_.surface->painted) {
    const std::string_view text = part_.surface->TextOf(item);
    same += text.size() == 6 && std::string_view("37B").find(text.back()) != std::string_view::npos
                ? 1U
                : 0U;
  }
  EXPECT_GE(same, 2U);  // The side at x = 0.
}

TEST_F(KeptPaintingTest, NewSurfacesGetTheChosenColor) {
  std::map<int, double> areas =
      AreasAfter(BooleanOperation::kSubtract, {.new_surfaces = NewSurfaces::kCutter});
  EXPECT_NEAR(areas[2], 100, 1e-3);
  areas = AreasAfter(BooleanOperation::kSubtract,
                     {.new_surfaces = NewSurfaces::kFilament, .filament = 3});
  EXPECT_NEAR(areas[4], 100, 1e-3);
  // That of the part, or none of the project, needs no painting.
  for (const std::size_t filament : {0U, 99U}) {
    areas = AreasAfter(BooleanOperation::kSubtract,
                       {.new_surfaces = NewSurfaces::kFilament, .filament = filament});
    EXPECT_EQ(areas.size(), 2U);
  }
  // Painting of the cutter comes along.
  PaintQuarters(scene_.objects[1].parts[0]);
  scene_.objects[0].parts[0].surface = nullptr;
  areas = AreasAfter(BooleanOperation::kSubtract, {.new_surfaces = NewSurfaces::kCutter});
  EXPECT_NEAR(areas[2], 75, 0.5);
  EXPECT_NEAR(areas[3], 25, 0.5);
}

TEST_F(KeptPaintingTest, MergedObjectsKeepTheirColors) {
  std::map<int, double> areas = AreasAfter(BooleanOperation::kMerge, {});
  // The second one, without the side inside the first one.
  EXPECT_NEAR(areas[2], 100 + 4 * 50, 100.5);
  EXPECT_NEAR(areas[0] + areas[2] + areas[3], 2 * 100 + 4 * 150, 1e-3);
  EXPECT_GT(areas[3], 50);
  const double painted = areas[3];
  // Mirrored, so that the corners of the triangles go the other way around.
  Matrix4 mirror;
  mirror.at(0, 0) = -1;
  for (Object& object : scene_.objects) {
    object.instances[0].transform = mirror * object.instances[0].transform;
  }
  areas = AreasAfter(BooleanOperation::kMerge, {});
  EXPECT_NEAR(areas[3], painted, 1);
  // As the second one, its painting goes through the mirror.
  std::swap(scene_.objects[0], scene_.objects[1]);
  scene_.objects[0].id = kBase.object;
  scene_.objects[1].id = kOther.object;
  scene_.objects[0].instances[0].transform =
      Matrix4::Translation({-5, 0, 0});  // Where it was, not mirrored.
  areas = AreasAfter(BooleanOperation::kMerge, {});
  EXPECT_GT(areas[3], 50);
  EXPECT_LT(areas[3], 150);
  EXPECT_GT(areas[1], 100);
}

TEST_F(KeptPaintingTest, GoesIfThatIsWanted) {
  for (const auto operation : {BooleanOperation::kMerge, BooleanOperation::kSubtract}) {
    AreasAfter(operation,
               {.is_kept = false, .new_surfaces = NewSurfaces::kFilament, .filament = 3});
    EXPECT_EQ(part_.surface, nullptr);
  }
}

TEST_F(KeptPaintingTest, ColorsWithoutFilamentsStayToo) {
  scene_.filaments.clear();
  const Color red{200, 0, 0, 255};
  const Color blue{0, 0, 200, 255};
  for (Object& object : scene_.objects) {
    object.parts[0].filament.reset();
    object.parts[0].surface = nullptr;
  }
  scene_.objects[0].parts[0].color = red;
  scene_.objects[1].parts[0].color = blue;
  AreasAfter(BooleanOperation::kMerge, {});
  EXPECT_EQ(part_.color, red);
  ASSERT_TRUE(part_.surface);
  EXPECT_GE(part_.surface->corners.size(), 8U);
  EXPECT_EQ(part_.surface->corners[0].colors[2], blue);
}

TEST_F(KeptPaintingTest, HolesAndPlanesCutPaintingAsWell) {
  SolidProgress progress;
  Scene holes = scene_;
  Part hole = holes.objects[1].parts[0];
  hole.role = PartRole::kNegative;
  hole.transform = Matrix4::Translation({5, 0, 0});
  holes.objects[0].parts.push_back(hole);
  CombineResult result = MustSucceed(
      CutHoles(holes, {{kBase.object}, {}, {.new_surfaces = NewSurfaces::kCutter}}, progress));
  std::map<int, double> areas = AreasOf(result.scene.objects[0].parts[0]);
  EXPECT_NEAR(areas[2], 100, 1e-3);
  EXPECT_GT(areas[3], 50);

  const SplitRequest request{{kBase},
                             scene_.objects[0].parts[0].mesh->bounds().center(),
                             {1, 0, 0},
                             KeptSide::kBoth,
                             {kNew, ObjectId{101}},
                             {.new_surfaces = NewSurfaces::kFilament, .filament = 3}};
  result = MustSucceed(SplitObjects(scene_, request, progress));
  double painted = 0;
  for (std::size_t i = 0; i < 2; ++i) {
    areas = AreasOf(result.scene.objects.at(i).parts[0]);
    EXPECT_NEAR(areas[4], 100, 1e-3);
    painted += areas[3];
  }
  EXPECT_NEAR(painted, 150, 1);
}

TEST(SplitObjectsTest, ClosesBothHalves) {
  const CombineResult both = MustSplit(TwoCubes(), MakeSplit({kBase}, {0, 0, 3}, {0, 0, 1}));
  ASSERT_EQ(both.scene.objects.size(), 3U);
  EXPECT_EQ(both.changed.size(), 2U);
  for (std::size_t i = 0; i < 2; ++i) {
    const Part& part = both.scene.objects[i].parts.at(0);
    EXPECT_TRUE(CheckMesh(*part.mesh).is_solid());
    EXPECT_NEAR(VolumeOf(part, Matrix4()), i == 0 ? 700 : 300, 0.01);
  }
  const CombineResult above =
      MustSplit(TwoCubes(), MakeSplit({kBase}, {0, 0, 3}, {0, 0, 1}, KeptSide::kAbove));
  ASSERT_EQ(above.scene.objects.size(), 2U);
  EXPECT_NEAR(VolumeOf(above.scene), 1700, 0.01);
  const CombineResult below =
      MustSplit(TwoCubes(), MakeSplit({kBase}, {0, 0, 3}, {0, 0, 1}, KeptSide::kBelow));
  EXPECT_NEAR(VolumeOf(below.scene), 1300, 0.01);
}

TEST(SplitObjectsTest, FollowsThePlaneInTheWorld) {
  Scene scene = TwoCubes();
  scene.objects[0].instances[0].transform =
      ScalingAround({-3, 1, 1}, {}) * RotationAround(Axis::kY, 30, {});
  const Vec3d normal = Normalized({1, 2, 0.5});
  const Vec3d point{1, 1, 4};
  const CombineResult result = MustSplit(scene, MakeSplit({kBase}, point, normal));
  ASSERT_EQ(result.scene.objects.size(), 3U);
  for (std::size_t i = 0; i < 2; ++i) {
    const Object& half = result.scene.objects[i];
    const Matrix4 world = result.scene.WorldTransform(half.instances.at(0));
    for (const Vec3f& vertex : half.parts.at(0).mesh->vertices()) {
      const double distance = Dot(world.TransformPoint(ToDouble(vertex)) - point, normal);
      EXPECT_TRUE(i == 0 ? distance > -1e-4 : distance < 1e-4) << distance;
    }
  }
  EXPECT_NEAR(VolumeOf(result.scene), 3000 + 1000, 0.1);
}

TEST(SplitObjectsTest, LeavesWhatThePlaneMisses) {
  Scene scene = TwoCubes();
  scene.objects[1].instances[0].transform = Matrix4::Translation({0, 0, -50});
  const CombineResult result =
      MustSplit(scene, MakeSplit({kBase, kOther}, {0, 0, 5}, {0, 0, 1}, KeptSide::kAbove));
  ASSERT_EQ(result.scene.objects.size(), 2U);
  EXPECT_EQ(result.scene.objects[1], scene.objects[1]);
  EXPECT_TRUE(result.changed.contains(kOther));

  // Through a face, nothing is cut off.
  SolidProgress progress;
  EXPECT_EQ(ErrorOf(SplitObjects(scene, MakeSplit({kBase}, {0, 0, 10}, {0, 0, 1}), progress))
                .value_or(CombineError{})
                .kind,
            Kind::kNoContact);
}

TEST(SplitObjectsTest, SplitsSeveralCopiesOfOneObject) {
  Scene scene = TwoCubes();
  scene.objects[0].instances = {
      {0, Matrix4()}, {0, Matrix4::Translation({20, 0, 0})}, {0, Matrix4::Translation({40, 0, 0})}};
  const CombineResult result =
      MustSplit(scene, MakeSplit({{kBase.object, 0}, {kBase.object, 2}}, {0, 0, 4}, {0, 0, 1}));
  EXPECT_EQ(result.changed.size(), 4U);
  ASSERT_EQ(result.scene.objects.size(), 6U);
  EXPECT_EQ(result.scene.objects[0].instances,
            (std::vector<Instance>{scene.objects[0].instances[1]}));
  EXPECT_NEAR(VolumeOf(result.scene), 4000, 0.01);
}

TEST(SplitObjectsTest, PartsOnOneSideStayWhole) {
  Scene scene = TwoCubes();
  const Part high = MakePart(MakeBox({2, 2, 2}), {0, 0, 20});
  scene.objects[0].parts.push_back(high);
  const CombineResult result = MustSplit(scene, MakeSplit({kBase}, {0, 0, 5}, {0, 0, 1}));
  ASSERT_EQ(result.scene.objects.at(0).parts.size(), 2U);
  EXPECT_EQ(result.scene.objects[0].parts[1], high);
  EXPECT_EQ(result.scene.objects.at(1).parts.size(), 1U);
}

TEST(SplitObjectsTest, TellsWhereACopyThatWasMissedIsNow) {
  Scene scene = TwoCubes();
  scene.objects[0].instances = {{0, Matrix4()}, {0, Matrix4::Translation({0, 0, 50})}};
  const CombineResult result =
      MustSplit(scene, MakeSplit({{kBase.object, 0}, {kBase.object, 1}}, {0, 0, 5}, {0, 0, 1}));
  EXPECT_EQ(result.changed.size(), 3U);
  // It was the second copy, and is the first now.
  EXPECT_TRUE(result.changed.contains({kBase.object, 0}));
}

}  // namespace
}  // namespace mulciber
