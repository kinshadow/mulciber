#include "core/document/repair_objects.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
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

std::variant<ObjectRepair, ObjectRepairError> Repair(const Scene& scene,
                                                     std::vector<ObjectId> objects,
                                                     std::uint64_t limit = MemoryBudget::kNoLimit) {
  RepairProgress progress;
  MemoryBudget memory(limit);
  return RepairObjects(scene, {.objects = std::move(objects), .script = &StandardRepair()},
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
  EXPECT_EQ(repair.lost_painting, 0U);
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

TEST_F(RepairObjectsTest, CutTrianglesBlendColorsAndLoseDividedPainting) {
  const Shape old_shape{{{0, 0, 0}, {10, 0, 0}, {0, 10, 0}}, {{0, 1, 2}}};
  const Shape cut{{{0, 0, 0}, {5, 0, 0}, {0, 10, 0}, {10, 0, 0}}, {{0, 1, 2}, {1, 3, 2}}};
  const Color black{0, 0, 0, 255};
  const Color white{200, 200, 200, 255};
  SurfaceColors colors;
  colors.corners = {{0, {black, white, black}}};
  colors.painted = {{0, 4, 0}};
  colors.paint_text = "4823";
  const std::vector<TriangleSource> sources = {{0, true}, {0, true}};
  std::size_t lost = 0;
  const SurfaceColorsPtr carried =
      CarriedColors(colors, *old_shape.ToMesh(), *cut.ToMesh(), sources, lost);
  EXPECT_EQ(lost, 2U);
  ASSERT_TRUE(carried);
  ASSERT_EQ(carried->corners.size(), 2U);
  EXPECT_EQ(carried->corners[0].colors[1], (Color{100, 100, 100, 255}));
  EXPECT_EQ(carried->corners[1].colors[1], white);
  // Painted in one piece, so both halves are.
  colors.paint_text = "8";
  colors.painted = {{0, 1, 0}};
  lost = 0;
  EXPECT_EQ(
      CarriedColors(colors, *old_shape.ToMesh(), *cut.ToMesh(), sources, lost)->painted.size(), 2U);
  EXPECT_EQ(lost, 0U);
}

TEST_F(RepairObjectsTest, NamesTheObjectThatNeedsTooMuch) {
  Scene scene;
  scene.objects = {MakeObject(kOther, {MakeBox({5, 5, 5})}),
                   MakeObject(kBroken, {OpenBox().ToMesh()})};
  EXPECT_GT(EstimateMemory(scene, {.objects = {kBroken}, .script = &StandardRepair()}), 100U);
  const auto result = Repair(scene, {kBroken}, 100);
  const auto& error = std::get<ObjectRepairError>(result);
  EXPECT_EQ(error.error.kind, RepairError::Kind::kOutOfMemory);
  EXPECT_EQ(error.object, kBroken);
}

}  // namespace
}  // namespace mulciber
