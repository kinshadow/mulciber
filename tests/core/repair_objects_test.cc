#include "core/document/repair_objects.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/carried_surface.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
#include "core/view/colored_surface.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

constexpr ObjectId kBroken{1};
constexpr ObjectId kOther{2};

// Without triangles 2 and 3, which are the top.
Shape OpenBox() {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.erase(shape.triangles.begin() + 2, shape.triangles.begin() + 4);
  return shape;
}

Object MakeObject(ObjectId id, std::vector<MeshPtr> meshes) {
  Object object{id, "Object", {}, {{0, Matrix4()}}};
  for (MeshPtr& mesh : meshes) {
    Part part;
    part.mesh = std::move(mesh);
    object.parts.push_back(std::move(part));
  }
  return object;
}

std::shared_ptr<const RepairScript> Shared(const RepairScript& script) {
  return std::make_shared<const RepairScript>(script);
}

std::variant<ObjectRepair, ObjectRepairError> Repair(const Scene& scene,
                                                     std::vector<ObjectId> objects,
                                                     std::uint64_t limit = MemoryBudget::kNoLimit) {
  RepairProgress progress;
  MemoryBudget memory(limit);
  return RepairObjects(scene, {.objects = std::move(objects), .script = Shared(StandardRepair())},
                       progress, memory);
}

// Needs all operations, and the app can be built without some (MO3).
class RepairObjectsTest : public testing::Test {
 protected:
  void SetUp() override {
    for (const RepairStep& step : StandardRepair()) {
      if (FindOperation(step.operation) == nullptr) {
        GTEST_SKIP() << step.operation << " isn't in this build";
      }
    }
  }
};

TEST_F(RepairObjectsTest, RepairsOnlyWhatIsAskedFor) {
  const MeshPtr broken = OpenBox().ToMesh();
  const MeshPtr good = MakeBox({5, 5, 5});
  Scene scene;
  scene.objects = {MakeObject(kBroken, {broken, good, broken}), MakeObject(kOther, {broken})};
  const auto result = Repair(scene, {kBroken});
  const auto& repair = std::get<ObjectRepair>(result);
  ASSERT_EQ(repair.outcomes.size(), 1U);
  const std::vector<Part>& parts = repair.scene.objects[0].parts;
  EXPECT_TRUE(CheckMesh(*parts[0].mesh).is_solid());
  EXPECT_EQ(parts[1].mesh, good);
  // Parts that shared a mesh still do.
  EXPECT_EQ(parts[2].mesh, parts[0].mesh);
  EXPECT_EQ(repair.scene.objects[1], scene.objects[1]);
}

TEST_F(RepairObjectsTest, ChangesNothingIfThereIsNoFault) {
  Scene scene;
  scene.objects = {MakeObject(kBroken, {MakeBox({5, 5, 5})})};
  const Primitive box = DefaultPrimitive(PrimitiveShape::kBox);
  scene.objects[0].parts[0].primitive = box;
  const auto result = Repair(scene, {kBroken});
  EXPECT_TRUE(std::get<ObjectRepair>(result).outcomes.empty());
  EXPECT_EQ(std::get<ObjectRepair>(result).scene, scene);
}

TEST_F(RepairObjectsTest, ColorsAndPaintingStayOnTheirTriangles) {
  Scene scene;
  scene.objects = {MakeObject(kBroken, {OpenBox().ToMesh()})};
  const Color red{255, 0, 0, 255};
  const Color blue{0, 0, 255, 255};
  SurfaceColors colors;
  colors.corners = {{4, {red, blue, red}}};
  colors.painted = {{0, 1, 0}, {9, 4, 1}};
  colors.paint_text = "84823";
  scene.objects[0].parts[0].surface = std::make_shared<const SurfaceColors>(colors);
  const auto result = Repair(scene, {kBroken});
  const auto& repair = std::get<ObjectRepair>(result);
  const Part& before = scene.objects[0].parts[0];
  const Part& after = repair.scene.objects[0].parts[0];
  ASSERT_TRUE(after.surface);
  const auto corners_of = [](const Part& part, std::uint32_t triangle) {
    std::vector<Vec3f> places;
    for (const std::uint32_t vertex : part.mesh->triangles()[triangle]) {
      places.push_back(part.mesh->vertices()[vertex]);
    }
    return places;
  };
  ASSERT_EQ(after.surface->corners.size(), 1U);
  EXPECT_EQ(after.surface->corners[0].colors, colors.corners[0].colors);
  EXPECT_EQ(corners_of(after, after.surface->corners[0].triangle), corners_of(before, 4));
  ASSERT_EQ(after.surface->painted.size(), 2U);
  EXPECT_EQ(after.surface->TextOf(after.surface->painted[0]), "8");
  EXPECT_EQ(after.surface->TextOf(after.surface->painted[1]), "4823");
  EXPECT_EQ(corners_of(after, after.surface->painted[1].triangle), corners_of(before, 9));
}

TEST_F(RepairObjectsTest, CutTrianglesBlendColorsAndKeepTheirPainting) {
  const Shape old_shape{{{0, 0, 0}, {10, 0, 0}, {0, 10, 0}}, {{0, 1, 2}}};
  const Shape cut{{{0, 0, 0}, {5, 0, 0}, {0, 10, 0}, {10, 0, 0}}, {{0, 1, 2}, {1, 3, 2}}};
  const Color black{0, 0, 0, 255};
  const Color white{200, 200, 200, 255};
  Part before;
  before.mesh = old_shape.ToMesh();
  SurfaceColors colors;
  colors.corners = {{0, {black, white, black}}};
  colors.painted = {{0, 5, 0}};
  colors.paint_text = "48483";  // The four quarters, in filaments 1 and 2.
  before.surface = std::make_shared<const SurfaceColors>(colors);
  Part after = before;
  after.mesh = cut.ToMesh();
  const std::vector<SolidTriangle> origins = {{0, 0}, {0, 0}};
  const std::vector<SurfaceSource> sources = {{.part = &before, .transform = {}}};
  CarrySurface(after, origins, sources, 0.1);
  ASSERT_TRUE(after.surface);
  ASSERT_EQ(after.surface->corners.size(), 2U);
  EXPECT_EQ(after.surface->corners[0].colors[1], (Color{100, 100, 100, 255}));
  EXPECT_EQ(after.surface->corners[1].colors[1], white);
  const std::vector<Color> filaments = {black, white};
  const auto white_area = [&](const Part& part) {
    const ColoredSurface surface =
        MakeColoredSurface(*part.mesh, *part.surface, filaments, {9, 9, 9, 255});
    double area = 0;
    for (const Triangle& t : surface.triangles) {
      const Vec3d a = ToDouble(surface.vertices[t[0]].position);
      area += surface.vertices[t[0]].color == white
                  ? Length(Cross(ToDouble(surface.vertices[t[1]].position) - a,
                                 ToDouble(surface.vertices[t[2]].position) - a)) /
                        2
                  : 0;
    }
    return area;
  };
  EXPECT_NEAR(white_area(before), 25, 1e-4);
  EXPECT_NEAR(white_area(after), 25, 0.5);
}

TEST_F(RepairObjectsTest, LengthsOfAScriptAreThoseOfTheObject) {
  // 0.02 mm apart, in an object that is shown ten times as large.
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  const auto corner = static_cast<std::uint32_t>(shape.vertices.size());
  shape.vertices.push_back({10.02F, 10, 10});
  shape.triangles[2][2] = corner;
  shape.triangles[3][1] = corner;
  for (const double scale : {1.0, 10.0}) {
    Scene scene;
    scene.objects = {MakeObject(kBroken, {shape.ToMesh()})};
    scene.objects[0].instances[0].transform = ScalingAround({scale, scale, scale}, {});
    RepairProgress progress;
    MemoryBudget memory;
    const auto result = RepairObjects(
        scene, {.objects = {kBroken}, .script = Shared({{"stitch", {{"distance", 0.1}}}})},
        progress, memory);
    const auto& outcomes = std::get<ObjectRepair>(result).outcomes;
    ASSERT_EQ(outcomes.size(), 1U);
    EXPECT_EQ(outcomes.begin()->second.after.is_solid(), scale == 1);
  }
}

TEST_F(RepairObjectsTest, StoppingLeavesTheOtherObjects) {
  Scene scene;
  scene.objects = {MakeObject(kBroken, {OpenBox().ToMesh()}),
                   MakeObject(kOther, {OpenBox().ToMesh()})};
  RepairProgress progress;
  progress.StopHere();
  MemoryBudget memory;
  const auto result = RepairObjects(
      scene, {.objects = {kBroken, kOther}, .script = Shared(StandardRepair())}, progress, memory);
  const auto& repair = std::get<ObjectRepair>(result);
  EXPECT_TRUE(repair.was_stopped);
  EXPECT_EQ(repair.scene.objects, scene.objects);
}

TEST_F(RepairObjectsTest, SaysWhichLengthIsReallyUsed) {
  if (FindOperation("wrap") == nullptr) {
    GTEST_SKIP() << "wrap isn't in this build";
  }
  Scene scene;
  scene.objects = {MakeObject(kBroken, {MakeBox({5, 5, 5})})};
  const auto used = [&scene](double precision, std::string_view id = "precision") {
    return UsedLength(scene,
                      {.objects = {kBroken},
                       .script = Shared({{"wrap", {{"precision", precision}, {"gap", 1}}}})},
                      id);
  };
  const double usual = used(0);
  EXPECT_GT(usual, 0);
  EXPECT_NEAR(used(3), 3, 1e-9);
  EXPECT_GT(used(1e-6), 1e-6);
  EXPECT_NEAR(used(3, "gap"), 1, 1e-9);
  EXPECT_EQ(used(3, "something_else"), 0);
  // These are lengths that the user sees.
  scene.objects[0].instances[0].transform = ScalingAround({10, 10, 10}, {});
  EXPECT_NEAR(used(0), 10 * usual, 1e-6);
  EXPECT_NEAR(used(3), 3, 1e-9);
}

TEST_F(RepairObjectsTest, NamesTheObjectThatNeedsTooMuch) {
  Scene scene;
  scene.objects = {MakeObject(kOther, {MakeBox({5, 5, 5})}),
                   MakeObject(kBroken, {OpenBox().ToMesh()})};
  EXPECT_GT(EstimateMemory(scene, {.objects = {kBroken}, .script = Shared(StandardRepair())}),
            100U);
  const auto result = Repair(scene, {kBroken}, 100);
  const auto& error = std::get<ObjectRepairError>(result);
  EXPECT_EQ(error.error.kind, RepairError::Kind::kOutOfMemory);
  EXPECT_EQ(error.object, kBroken);
}

}  // namespace
}  // namespace mulciber
