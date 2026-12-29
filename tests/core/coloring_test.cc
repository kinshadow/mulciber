#include "core/document/coloring.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "core/document/paint_tree.h"
#include "core/geometry/mesh_features.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kId{1};
constexpr Color kRed{255, 0, 0, 255};
constexpr Color kBlue{0, 0, 255, 255};

Scene BoxScene() {
  Scene scene;
  Part box;
  box.mesh = MakeBox({10, 20, 30});
  Part modifier = box;
  modifier.role = PartRole::kModifier;
  scene.objects = {Object{kId, "Box", {box, box, modifier}, {{0, Matrix4()}}}};
  return scene;
}

TEST(ColoringTest, ColorsWhatIsPrintedOfAnObject) {
  const Scene scene = BoxScene();
  const Scene red = WithObjectsColored(scene, {kId}, kRed, true);
  EXPECT_EQ(red.objects[0].parts[0].color, kRed);
  EXPECT_EQ(red.objects[0].parts[1].color, kRed);
  EXPECT_FALSE(red.objects[0].parts[2].color);
  const Scene part = WithPartColored(red, kId, 2, kBlue, true);
  EXPECT_EQ(part.objects[0].parts[2].color, kBlue);
  EXPECT_EQ(part.objects[0].parts[1].color, kRed);
  EXPECT_EQ(WithObjectsColored(red, {kId}, NoColor{}, true), scene);
  // Things that don't exist change nothing.
  EXPECT_EQ(WithObjectsColored(scene, {ObjectId{7}}, kRed, true), scene);
  EXPECT_EQ(WithPartColored(scene, kId, 9, kRed, true), scene);
  EXPECT_EQ(WithTrianglesColored(scene, kId, 9, {}, kRed), scene);
}

TEST(ColoringTest, FilamentsReplaceColorsAndStayWithoutPainting) {
  Scene scene = BoxScene();
  scene.filaments = {kRed, kBlue};
  scene.objects[0].parts[0].color = kRed;
  scene = WithObjectsColored(scene, {kId}, std::size_t{1}, true);
  EXPECT_EQ(scene.objects[0].parts[0].filament, 1U);
  EXPECT_FALSE(scene.objects[0].parts[0].color);
  const std::vector<std::uint32_t> face = {2, 3};
  const Scene painted = WithTrianglesColored(scene, kId, 0, face, std::size_t{0});
  EXPECT_EQ(WithObjectsColored(painted, {kId}, std::size_t{1}, true), painted);
  EXPECT_EQ(WithObjectsColored(painted, {kId}, std::size_t{1}, false), scene);
  EXPECT_EQ(WithObjectsColored(painted, {kId}, NoColor{}, true), scene);
}

// The color of each triangle: a number for each filament, or red for a color, or "-".
std::string Seen(const Part& part) {
  std::string result(part.mesh->triangles().size(), '-');
  if (part.surface) {
    for (const auto& item : part.surface->corners) {
      EXPECT_EQ(item.colors[0], item.colors[2]);
      result[item.triangle] = item.colors[0] == kRed ? 'r' : 'b';
    }
    for (const auto& item : part.surface->painted) {
      std::vector<PaintPiece> pieces;
      EXPECT_TRUE(ReadPaint(part.surface->TextOf(item), {}, pieces));
      EXPECT_EQ(result[item.triangle], '-');
      result[item.triangle] = static_cast<char>('0' + pieces.at(0).state);
    }
    EXPECT_TRUE(
        std::ranges::is_sorted(part.surface->corners, {}, &SurfaceColors::Corners::triangle));
    EXPECT_TRUE(
        std::ranges::is_sorted(part.surface->painted, {}, &SurfaceColors::Painted::triangle));
  }
  return result;
}

Scene WithFace(const Scene& scene, const std::vector<std::uint32_t>& face,
               const ColorChoice& choice) {
  return WithTrianglesColored(scene, kId, 0, face, choice);
}

TEST(ColoringTest, FacesReplaceWhatWasOnThem) {
  Scene scene = BoxScene();
  scene = WithFace(scene, {4, 5, 9}, std::size_t{1});
  EXPECT_EQ(Seen(scene.objects[0].parts[0]), "----22---2--");
  scene = WithFace(scene, {0, 5, 11}, std::size_t{3});
  EXPECT_EQ(Seen(scene.objects[0].parts[0]), "4---24---2-4");
  scene = WithFace(scene, {1, 4}, kRed);
  EXPECT_EQ(Seen(scene.objects[0].parts[0]), "4r--r4---2-4");
  scene = WithFace(scene, {0, 2}, kBlue);
  EXPECT_EQ(Seen(scene.objects[0].parts[0]), "brb-r4---2-4");
  EXPECT_EQ(WithFace(scene, {0, 2}, kBlue), scene);
  scene = WithFace(scene, {1, 5}, NoColor{});
  EXPECT_EQ(Seen(scene.objects[0].parts[0]), "b-b-r----2-4");
  EXPECT_FALSE(IsAllPainted(scene.objects[0].parts[0]));
  scene = WithFace(scene, {1, 3, 5, 6, 7, 8, 10}, std::size_t{12});
  EXPECT_TRUE(IsAllPainted(scene.objects[0].parts[0]));
  scene = WithFace(scene, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, NoColor{});
  EXPECT_FALSE(scene.objects[0].parts[0].surface);
}

TEST(SurfaceAreaTest, EndsAtSharpEdges) {
  const MeshPtr box = MakeBox({10, 20, 30});
  const MeshFeatures features(box);
  // Also if it is mirrored and squeezed.
  Matrix4 world;
  world.at(0, 0) = -0.1;
  for (const double degrees : {0.0, 30.0, 89.0}) {
    const SurfaceArea area = features.AreaAt(0, world, degrees);
    EXPECT_EQ(area.triangles.size(), 2U);
    EXPECT_EQ(area.outline.size(), 4U);
  }
  EXPECT_EQ(features.AreaAt(0, world, 90).triangles.size(), 12U);
  EXPECT_TRUE(features.AreaAt(0, world, 90).outline.empty());
  EXPECT_TRUE(features.AreaAt(12, world, 90).triangles.empty());
}

TEST(SurfaceAreaTest, GoesAroundWhatIsRound) {
  const MeshPtr cylinder =
      MakePrimitive({.shape = PrimitiveShape::kCylinder, .size = {20, 20, 20}, .sides = 36});
  const MeshFeatures features(cylinder);
  std::size_t wall = 0;
  while (std::abs(cylinder->vertices()[cylinder->triangles()[wall][0]].z -
                  cylinder->vertices()[cylinder->triangles()[wall][1]].z) < 1 &&
         std::abs(cylinder->vertices()[cylinder->triangles()[wall][0]].z -
                  cylinder->vertices()[cylinder->triangles()[wall][2]].z) < 1) {
    ++wall;
  }
  const SurfaceArea around = features.AreaAt(wall, {}, 30);
  EXPECT_EQ(around.triangles.size(), 72U);
  EXPECT_EQ(around.outline.size(), 72U);
  EXPECT_EQ(features.AreaAt(wall, {}, 0).triangles.size(), 2U);
}

TEST(ColoringTest, FindsTheColorOfAPlace) {
  Scene scene = BoxScene();
  scene.objects[0].instances[0].transform = Matrix4::Translation({100, 50, 0});
  const InstanceId copy{kId, 0};
  const auto middle_of = [&](std::uint32_t triangle) {
    const Mesh& mesh = *scene.objects[0].parts[0].mesh;
    Vec3d sum;
    for (const std::uint32_t corner : mesh.triangles()[triangle]) {
      sum = sum + ToDouble(mesh.vertices()[corner]) * (1.0 / 3);
    }
    return scene.WorldTransform(scene.objects[0].instances[0]).TransformPoint(sum);
  };
  const auto at = [&](std::uint32_t triangle) {
    return ColorAt(scene, copy, 0, triangle, middle_of(triangle));
  };
  EXPECT_EQ(at(2), ColorChoice(NoColor{}));
  scene = WithObjectsColored(scene, {kId}, kRed, true);
  EXPECT_EQ(at(2), ColorChoice(kRed));
  const std::vector<std::uint32_t> face = {2, 3};
  scene = WithTrianglesColored(scene, kId, 0, face, kBlue);
  EXPECT_EQ(at(2), ColorChoice(kBlue));
  EXPECT_EQ(at(4), ColorChoice(kRed));
  scene.filaments = {kRed, kBlue};
  scene = WithObjectsColored(scene, {kId}, std::size_t{1}, false);
  scene = WithTrianglesColored(scene, kId, 0, face, std::size_t{0});
  EXPECT_EQ(at(3), ColorChoice(std::size_t{0}));
  EXPECT_EQ(at(4), ColorChoice(std::size_t{1}));
  // Things that don't exist have none.
  EXPECT_EQ(ColorAt(scene, {ObjectId{7}, 0}, 0, 0, {}), ColorChoice(NoColor{}));
  EXPECT_EQ(ColorAt(scene, copy, 9, 0, {}), ColorChoice(NoColor{}));
  EXPECT_EQ(ColorAt(scene, copy, 0, 999, {}), ColorChoice(NoColor{}));
}

TEST(ColoringTest, FindsTheColorOfAPlaceOnAPartlyPaintedTriangle) {
  Scene scene = BoxScene();
  scene.filaments = {kRed, kBlue, kRed};
  // As painted with a brush: the triangle is split into four with different filaments.
  const std::string text = "48483";
  std::vector<PaintPiece> pieces;
  auto surface = std::make_shared<SurfaceColors>();
  const Mesh& mesh = *scene.objects[0].parts[0].mesh;
  const auto& triangle = mesh.triangles()[5];
  const std::array<Vec3f, 3> corners = {mesh.vertices()[triangle[0]], mesh.vertices()[triangle[1]],
                                        mesh.vertices()[triangle[2]]};
  if (!ReadPaint(text, corners, pieces) || pieces.size() < 2) {
    FAIL() << "The text of the test isn't painting, " << pieces.size();
  }
  surface->paint_text = text;
  surface->painted.push_back({5, static_cast<std::uint32_t>(text.size()), 0});
  scene.objects[0].parts[0].surface = surface;
  for (const PaintPiece& piece : pieces) {
    const Vec3d middle =
        (ToDouble(piece.corners[0]) + ToDouble(piece.corners[1]) + ToDouble(piece.corners[2])) *
        (1.0 / 3);
    const ColorChoice expected =
        piece.state == 0 ? ColorChoice(NoColor{}) : ColorChoice(std::size_t{piece.state} - 1);
    EXPECT_EQ(ColorAt(scene, {kId, 0}, 0, 5, middle), expected);
  }
}

}  // namespace
}  // namespace mulciber
