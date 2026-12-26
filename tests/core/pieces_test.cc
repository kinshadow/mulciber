#include "core/geometry/pieces.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

struct Placed {
  MeshPtr mesh;
  Vec3f offset;
  bool is_inside_out = false;
};

// One mesh with all of them.
MeshPtr Together(const std::vector<Placed>& meshes) {
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  for (const Placed& placed : meshes) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (const Vec3f& vertex : placed.mesh->vertices()) {
      vertices.push_back(
          {vertex.x + placed.offset.x, vertex.y + placed.offset.y, vertex.z + placed.offset.z});
    }
    for (Triangle triangle : placed.mesh->triangles()) {
      if (placed.is_inside_out) {
        std::swap(triangle[0], triangle[1]);
      }
      triangles.push_back({triangle[0] + first, triangle[1] + first, triangle[2] + first});
    }
  }
  return std::get<MeshPtr>(Mesh::Create(std::move(vertices), std::move(triangles)));
}

std::vector<std::size_t> Sizes(const std::vector<MeshPiece>& pieces) {
  std::vector<std::size_t> result;
  result.reserve(pieces.size());
  for (const MeshPiece& piece : pieces) {
    EXPECT_EQ(piece.mesh->triangles().size(), piece.triangles.size());
    result.push_back(piece.triangles.size());
  }
  return result;
}

TEST(PiecesTest, AMeshInOnePieceStaysTheSame) {
  const MeshPtr box = MakeBox({10, 10, 10});
  const std::vector<MeshPiece> pieces = SeparatePieces(box);
  ASSERT_EQ(pieces.size(), 1U);
  EXPECT_EQ(pieces[0].mesh, box);
  EXPECT_EQ(pieces[0].triangles.size(), 12U);
}

TEST(PiecesTest, FindsPiecesThatDoNotTouch) {
  const MeshPtr box = MakeBox({10, 10, 10});
  const std::vector<MeshPiece> pieces =
      SeparatePieces(Together({{box, {0, 0, 0}}, {box, {20, 0, 0}}}));
  EXPECT_EQ(Sizes(pieces), (std::vector<std::size_t>{12, 12}));
  EXPECT_DOUBLE_EQ(pieces.at(0).mesh->bounds().maximum.x, box->bounds().maximum.x);
  EXPECT_DOUBLE_EQ(pieces.at(1).mesh->bounds().maximum.x, box->bounds().maximum.x + 20);
  EXPECT_EQ(pieces.at(1).triangles.front(), 12U);
  EXPECT_EQ(pieces.at(1).mesh->vertices().size(), box->vertices().size());
}

// They have corners in the same place, though not the same vertices.
TEST(PiecesTest, PiecesThatShareAPlaceStayTogether) {
  const MeshPtr box = MakeBox({10, 10, 10});
  EXPECT_EQ(SeparatePieces(Together({{box, {0, 0, 0}}, {box, {10, 0, 0}}})).size(), 1U);
}

TEST(PiecesTest, ACavityStaysWithWhatIsAroundIt) {
  const MeshPtr box = MakeBox({10, 10, 10});
  const MeshPtr small = MakeBox({2, 2, 2});
  // The first box and its cavity, a loose piece inside the cavity's place in the second, and one
  // that is inside out but in nothing.
  const std::vector<MeshPiece> pieces = SeparatePieces(Together({{small, {0, 0, 4}, true},
                                                                 {box, {0, 0, 0}},
                                                                 {box, {30, 0, 0}},
                                                                 {small, {30, 0, 4}},
                                                                 {small, {60, 0, 0}, true}}));
  EXPECT_EQ(Sizes(pieces), (std::vector<std::size_t>{24, 12, 12, 12}));
}

// The bounds of a torus contain what is in its hole.
TEST(PiecesTest, ACavityIsNotGivenToSomethingThatOnlyGoesAroundIt) {
  const MeshPtr torus = MakePrimitive({PrimitiveShape::kTorus, {40, 40, 10}, 0, 32});
  const MeshPtr small = MakeBox({2, 2, 2});
  const auto triangles = torus->triangles().size();
  EXPECT_EQ(Sizes(SeparatePieces(Together({{torus, {0, 0, 0}}, {small, {0, 0, 4}, true}}))),
            (std::vector<std::size_t>{triangles, 12}));
  EXPECT_EQ(Sizes(SeparatePieces(Together({{torus, {0, 0, 0}}, {small, {15, 0, 4}, true}}))),
            (std::vector<std::size_t>{triangles + 12}));
}

}  // namespace
}  // namespace mulciber
