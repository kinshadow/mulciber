#include "core/document/combine.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"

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
