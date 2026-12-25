#include "core/geometry/mesh_edges.h"

#include <gtest/gtest.h>

#include <memory>
#include <variant>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

using Edges = std::vector<std::array<std::uint32_t, 2>>;

TEST(MeshEdgesTest, ListsSharedEdgesOnce) {
  // Two triangles that share an edge, facing the same way, and one that uses it the other way.
  const Mesh::CreateResult mesh = Mesh::Create(
      {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {0, 0, 1}}, {{0, 1, 2}, {2, 3, 0}, {0, 2, 4}});
  ASSERT_TRUE(std::holds_alternative<MeshPtr>(mesh));
  EXPECT_EQ(MeshEdges(*std::get<MeshPtr>(mesh)),
            (Edges{{0, 1}, {0, 2}, {0, 3}, {0, 4}, {1, 2}, {2, 3}, {2, 4}}));
}

TEST(MeshEdgesTest, ASolidHasThreeEdgesForTwoTriangles) {
  const MeshPtr sphere = MakeSphere(10, 24, 12);
  EXPECT_EQ(MeshEdges(*sphere).size(), sphere->triangles().size() * 3 / 2);
}

}  // namespace
}  // namespace mulciber
