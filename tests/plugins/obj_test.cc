#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "plugins/import_fixture.h"

namespace mulciber {
namespace {

class ObjTest : public ImportTest {
 protected:
  ImportedFile ImportObj(std::string_view contents) {
    return FileOf(Import(Write("model.obj", contents)));
  }
};

// The sides of a box as quads, each in a group of its own.
constexpr std::string_view kVertices = R"(# comment
v 0 0 0
v 10 0 0
v 10 10 0
v 0 10 0
v 0 0 10
v 10 0 10
v 10 10 10
v 0 10 10
)";
constexpr std::string_view kSides = R"(g bottom
f 1 4 3 2
g top
f 5//1 6//1 7//1 8//1
g front
f 1/1 2/2 6/3 5/4
g right
f 2/1/1 3/2/1 7/3/1 6/4/1
g back
f -6 -5 -1 -2
g left
f 4 1 5 8
)";

// A triangle away from everything else.
std::string LoneTriangle(int x) {
  const std::string at = std::to_string(x);
  return "v " + at + " 0 0\nv " + at + " 5 0\nv " + at + " 0 5\nf -3 -2 -1\n";
}

double AreaOf(const Mesh& mesh) {
  double area = 0;
  for (const Triangle& triangle : mesh.triangles()) {
    const Vec3d a = ToDouble(mesh.vertices()[triangle[0]]);
    const Vec3d b = ToDouble(mesh.vertices()[triangle[1]]);
    const Vec3d c = ToDouble(mesh.vertices()[triangle[2]]);
    area += Length(Cross(b - a, c - a)) / 2;
  }
  return area;
}

TEST_F(ObjTest, GroupsThatTouchBecomeOneSolid) {
  const ImportedFile file = ImportObj(std::string(kVertices) + std::string(kSides));
  ASSERT_EQ(file.scene.objects.size(), 1U);
  EXPECT_EQ(file.scene.objects[0].name, "model");
  ASSERT_EQ(file.scene.objects[0].parts.size(), 1U);
  const Mesh& mesh = *file.scene.objects[0].parts[0].mesh;
  EXPECT_EQ(mesh.vertices().size(), 8U);
  EXPECT_EQ(mesh.triangles().size(), 12U);
  EXPECT_TRUE(CheckMesh(mesh).is_solid());
  EXPECT_FALSE(file.millimeters_per_unit.has_value());
}

TEST_F(ObjTest, SeparateGroupsAreObjectsOnlyIfTheFileNamesNone) {
  const std::string groups = "g first\n" + LoneTriangle(0) + "g second one\n" + LoneTriangle(50) +
                             "g first\n" + LoneTriangle(0);
  const ImportedFile without = ImportObj(groups);
  ASSERT_EQ(without.scene.objects.size(), 2U);
  EXPECT_EQ(without.scene.objects[0].name, "first");
  EXPECT_EQ(without.scene.objects[0].parts.at(0).mesh->triangles().size(), 2U);
  EXPECT_EQ(without.scene.objects[1].name, "second one");

  const ImportedFile with = ImportObj("o Thing é\n" + groups + "o Other\n" + LoneTriangle(9));
  ASSERT_EQ(with.scene.objects.size(), 2U);
  EXPECT_EQ(with.scene.objects[0].name, "Thing é");
  ASSERT_EQ(with.scene.objects[0].parts.size(), 2U);
  EXPECT_EQ(with.scene.objects[0].parts[1].name, "second one");
  EXPECT_EQ(with.scene.objects[1].name, "Other");
}

TEST_F(ObjTest, DividesPolygonsWithNotches) {
  // An L, an arrow, and a polygon that crosses itself. In every plane and both directions.
  const std::vector<std::vector<std::array<int, 2>>> shapes = {
      {{0, 0}, {10, 0}, {10, 2}, {2, 2}, {2, 10}, {0, 10}},
      {{0, 0}, {5, 3}, {10, 0}, {5, 10}},
      {{2, 2}, {2, 10}, {0, 10}, {0, 0}, {10, 0}, {10, 2}}};
  const std::vector<double> areas = {36, 35, 36};
  for (std::size_t shape = 0; shape < shapes.size(); ++shape) {
    for (std::size_t axis = 0; axis < 3; ++axis) {
      for (const bool is_reversed : {false, true}) {
        std::vector<std::array<int, 2>> corners = shapes[shape];
        if (is_reversed) {
          std::ranges::reverse(corners);
        }
        std::string text;
        std::string face = "f";
        for (std::size_t i = 0; i < corners.size(); ++i) {
          std::array<int, 3> position{};
          position.at((axis + 1) % 3) = corners[i][0];
          position.at((axis + 2) % 3) = corners[i][1];
          text += "v " + std::to_string(position[0]) + ' ' + std::to_string(position[1]) + ' ' +
                  std::to_string(position[2]) + '\n';
          face += ' ' + std::to_string(i + 1);
        }
        const ImportedFile file = ImportObj(text + face + '\n');
        const Mesh& mesh = *file.scene.objects.at(0).parts.at(0).mesh;
        EXPECT_EQ(mesh.triangles().size(), corners.size() - 2);
        EXPECT_NEAR(AreaOf(mesh), areas[shape], 1e-4);
        // All turn the same way as the polygon.
        for (const Triangle& triangle : mesh.triangles()) {
          const Vec3d a = ToDouble(mesh.vertices()[triangle[0]]);
          const Vec3d b = ToDouble(mesh.vertices()[triangle[1]]);
          const Vec3d c = ToDouble(mesh.vertices()[triangle[2]]);
          const Vec3d normal = Cross(b - a, c - a);
          EXPECT_EQ(normal.x + normal.y + normal.z > 0, !is_reversed);
        }
      }
    }
  }
}

TEST_F(ObjTest, ReadsTheColorsOfMaterialsAndVertices) {
  Write("my colors.mtl", "newmtl red\nKd 1 0 0\nnewmtl blue\nKd 0 0 0.5\n");
  const std::string start = "mtllib my\\ colors.mtl\n" + std::string(kVertices);
  const ImportedFile one = ImportObj(start + "usemtl red\n" + std::string(kSides));
  EXPECT_EQ(one.scene.objects.at(0).parts.at(0).color, (Color{255, 0, 0, 255}));
  EXPECT_EQ(one.scene.objects.at(0).parts.at(0).surface, nullptr);
  EXPECT_TRUE(one.warnings.empty());

  const ImportedFile several =
      ImportObj(start + "f 1 2 3\nusemtl blue\nf 5 6 7\nusemtl unknown\nf 1 3 4\n" +
                "v 0 0 20 0 1 0\nv 1 0 20 0 1 0\nv 0 1 20 1 1 1\nusemtl red\nf 9 10 11\n");
  // Not joined by a material.
  ASSERT_EQ(several.scene.objects.size(), 1U);
  const Part& part = several.scene.objects[0].parts.at(0);
  EXPECT_FALSE(part.color.has_value());
  ASSERT_NE(part.surface, nullptr);
  ASSERT_EQ(part.surface->corners.size(), 2U);
  EXPECT_EQ(part.surface->corners[0].triangle, 1U);
  EXPECT_EQ(part.surface->corners[0].colors[0], (Color{0, 0, 128, 255}));
  // The colors of vertices win.
  EXPECT_EQ(part.surface->corners[1].triangle, 3U);
  EXPECT_EQ(part.surface->corners[1].colors[0], (Color{0, 255, 0, 255}));
  EXPECT_EQ(part.surface->corners[1].colors[2], (Color{255, 255, 255, 255}));
}

TEST_F(ObjTest, SaysWhatIsMissing) {
  const ImportedFile file = ImportObj("mtllib ../secret.mtl\n" + LoneTriangle(0) + "l 1 2\n");
  ASSERT_EQ(file.warnings.size(), 2U);
  EXPECT_NE(file.warnings[0].find("../secret.mtl"), std::string::npos);
}

TEST_F(ObjTest, DamagedFilesGiveAnError) {
  EXPECT_EQ(ErrorOf(Import(Write("a.obj", "v 0 0 0\nf 1 2 3\n"))), Kind::kImportFailed);
  EXPECT_EQ(ErrorOf(Import(Write("a.obj", "v 0 0 0\nf 1 0 1\n"))), Kind::kImportFailed);
  EXPECT_EQ(ErrorOf(Import(Write("a.obj", "v 0 0 0\nf 1 -9 1\n"))), Kind::kImportFailed);
  for (const char* empty : {"", "v 0 0 0\n", "v 0 0 0\nf 1 1\n", "g\no\nf\nusemtl\nmtllib\n"}) {
    EXPECT_EQ(ErrorOf(Import(Write("a.obj", empty))), Kind::kNothingToShow) << empty;
  }
  // Without the extension, it is known by its lines.
  EXPECT_EQ(FileOf(Import(Write("a.txt", LoneTriangle(0)))).scene.objects.size(), 1U);
}

}  // namespace
}  // namespace mulciber
