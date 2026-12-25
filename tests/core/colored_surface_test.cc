#include "core/view/colored_surface.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr Color kBase{1, 1, 1, 255};
const std::vector<Color> kFilaments = {{10, 0, 0, 255}, {20, 0, 0, 255}, {30, 0, 0, 255}};

// Two triangles that share an edge. The first has the area 8.
MeshPtr Square() {
  return std::get<MeshPtr>(
      Mesh::Create({{0, 0, 0}, {4, 0, 0}, {0, 4, 0}, {4, 4, 0}}, {{0, 1, 2}, {1, 3, 2}}));
}

SurfaceColors Painted(std::string_view text) {
  SurfaceColors result;
  result.painted.push_back({0, static_cast<std::uint32_t>(text.size()), 0});
  result.paint_text = text;
  return result;
}

double AreaOf(const ColoredSurface& surface, const Triangle& t) {
  const Vec3d a = ToDouble(surface.vertices[t[0]].position);
  return Cross(ToDouble(surface.vertices[t[1]].position) - a,
               ToDouble(surface.vertices[t[2]].position) - a)
             .z /
         2;
}

// The area in each color, by the red channel, of the first triangle of Square().
std::map<int, double> AreasOf(std::string_view text) {
  const ColoredSurface surface = MakeColoredSurface(*Square(), Painted(text), kFilaments, kBase);
  std::map<int, double> result;
  for (const Triangle& triangle : surface.triangles) {
    result[surface.vertices[triangle[0]].color.red] += AreaOf(surface, triangle);
  }
  result[kBase.red] -= 8;  // The second triangle.
  return result;
}

using Areas = std::map<int, double>;

TEST(ColoredSurfaceTest, WholeTrianglesTakeTheColorOfTheirFilament) {
  EXPECT_EQ(AreasOf("4"), (Areas{{1, 0}, {10, 8}}));
  EXPECT_EQ(AreasOf("8"), (Areas{{1, 0}, {20, 8}}));
  EXPECT_EQ(AreasOf("0C"), (Areas{{1, 0}, {30, 8}}));
  EXPECT_EQ(AreasOf("0"), (Areas{{1, 8}}));
}

TEST(ColoredSurfaceTest, SplitTrianglesKeepTheirAreaAndFacing) {
  // Read from the right: which sides are split, and then the pieces from the last to the first.
  EXPECT_EQ(AreasOf("481"), (Areas{{1, 0}, {10, 4}, {20, 4}}));
  EXPECT_EQ(AreasOf("0482"), (Areas{{1, 2}, {10, 2}, {20, 4}}));
  EXPECT_EQ(AreasOf("44483"), (Areas{{1, 0}, {10, 6}, {20, 2}}));
  // A piece that is itself split.
  EXPECT_EQ(AreasOf("4444833"), (Areas{{1, 8}})) << "is cut off, so nothing is painted";
  EXPECT_EQ(AreasOf("444000833"), (Areas{{1, 1.5}, {10, 6}, {20, 0.5}}));
}

TEST(ColoredSurfaceTest, FirstPieceIsAtTheSpecialCorner) {
  // All sides split, and only the piece that is written last painted. It is the one at corner 0.
  const ColoredSurface surface = MakeColoredSurface(*Square(), Painted("40003"), kFilaments, kBase);
  for (const Triangle& triangle : surface.triangles) {
    if (surface.vertices[triangle[0]].color == kFilaments[0]) {
      EXPECT_EQ(surface.vertices[triangle[0]].position, (Vec3f{0, 0, 0}));
      EXPECT_EQ(surface.vertices[triangle[1]].position, (Vec3f{2, 0, 0}));
      EXPECT_EQ(surface.vertices[triangle[2]].position, (Vec3f{0, 2, 0}));
    }
  }
}

TEST(ColoredSurfaceTest, UnreadablePaintingAndMissingFilamentsGetTheBaseColor) {
  for (const char* text : {"", "x", "3", "F", "C", "FFFFC", "44D1", "5C"}) {
    EXPECT_EQ(AreasOf(text), (Areas{{1, 8}})) << text;
  }
  EXPECT_EQ(AreasOf(std::string(100'000, '3')), (Areas{{1, 8}}));
}

TEST(ColoredSurfaceTest, SharesVerticesExceptWhereColorsMeet) {
  const MeshPtr sphere = MakeSphere(5, 32, 16);
  const ColoredSurface plain = MakeColoredSurface(*sphere, {}, {}, kBase);
  EXPECT_EQ(plain.vertices.size(), sphere->vertices().size());
  EXPECT_EQ(plain.triangles.size(), sphere->triangles().size());

  SurfaceColors corners;
  corners.corners.push_back({1, {kFilaments[0], kFilaments[1], kFilaments[1]}});
  const ColoredSurface square = MakeColoredSurface(*Square(), corners, {}, kBase);
  EXPECT_EQ(square.vertices.size(), 6U);
  EXPECT_EQ(square.vertices[square.triangles[1][0]], (ColoredVertex{{4, 0, 0}, kFilaments[0]}));
}

}  // namespace
}  // namespace mulciber
