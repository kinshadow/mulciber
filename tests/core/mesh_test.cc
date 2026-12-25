#include "core/geometry/mesh.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <utility>
#include <variant>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

MeshError ErrorOf(const Mesh::CreateResult& result) { return std::get<MeshError>(result); }

// Every edge must be used once in each direction.
bool IsClosed(const Mesh& mesh) {
  std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
  for (const Triangle& t : mesh.triangles()) {
    for (std::size_t i = 0; i < 3; ++i) {
      ++edges[{t[i], t[(i + 1) % 3]}];
    }
  }
  for (const auto& [edge, count] : edges) {
    const auto opposite = edges.find({edge.second, edge.first});
    if (count != 1 || opposite == edges.end()) {
      return false;
    }
  }
  return true;
}

double SignedVolume(const Mesh& mesh) {
  double sum = 0;
  for (const Triangle& t : mesh.triangles()) {
    const auto v = mesh.vertices();
    sum += Dot(ToDouble(v[t[0]]), Cross(ToDouble(v[t[1]]), ToDouble(v[t[2]]))) / 6;
  }
  return sum;
}

TEST(MeshTest, ReportsItsBounds) {
  const auto result = Mesh::Create({{1, 2, 3}, {-1, 5, 0}, {0, 0, 4}}, {{0, 1, 2}});
  const Mesh& mesh = *std::get<MeshPtr>(result);
  EXPECT_EQ(mesh.bounds(), (Bounds{{-1, 0, 0}, {1, 5, 4}}));
}

TEST(MeshTest, RefusesTrianglesThatReferToMissingVertices) {
  EXPECT_EQ(ErrorOf(Mesh::Create({{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}, {{0, 1, 3}})),
            MeshError::kIndexOutOfRange);
}

TEST(MeshTest, RefusesPositionsThatAreNotFinite) {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float infinity = std::numeric_limits<float>::infinity();
  EXPECT_EQ(ErrorOf(Mesh::Create({{0, 0, 0}, {1, nan, 0}, {0, 1, 0}}, {{0, 1, 2}})),
            MeshError::kNotFinite);
  EXPECT_EQ(ErrorOf(Mesh::Create({{0, 0, 0}, {1, 0, 0}, {0, 1, -infinity}}, {{0, 1, 2}})),
            MeshError::kNotFinite);
}

TEST(MeshTest, RefusesAMeshWithoutTriangles) {
  EXPECT_EQ(ErrorOf(Mesh::Create({{0, 0, 0}}, {})), MeshError::kEmpty);
  EXPECT_EQ(ErrorOf(Mesh::Create({}, {{0, 0, 0}})), MeshError::kEmpty);
}

TEST(BoundsTest, GrowsToHoldARotatedBox) {
  Matrix4 quarter_turn;  // Around z: x becomes y.
  quarter_turn.at(0, 0) = 0;
  quarter_turn.at(0, 1) = -1;
  quarter_turn.at(1, 0) = 1;
  quarter_turn.at(1, 1) = 0;
  EXPECT_EQ((Bounds{{0, 0, 0}, {4, 2, 1}}).Transformed(quarter_turn),
            (Bounds{{-2, 0, 0}, {0, 4, 1}}));
}

TEST(PrimitivesTest, BoxStandsOnThePlateAndFacesOutward) {
  const MeshPtr box = MakeBox({10, 20, 30});
  EXPECT_EQ(box->bounds(), (Bounds{{-5, -10, 0}, {5, 10, 30}}));
  EXPECT_TRUE(IsClosed(*box));
  EXPECT_NEAR(SignedVolume(*box), 6000, 1e-6);
}

TEST(PrimitivesTest, SphereIsClosedAndFacesOutward) {
  const MeshPtr sphere = MakeSphere(10, 64, 32);
  EXPECT_EQ(sphere->triangles().size(), 2U * 64 * 31);
  EXPECT_NEAR(sphere->bounds().minimum.z, 0, 1e-5);
  EXPECT_NEAR(sphere->bounds().maximum.z, 20, 1e-5);
  EXPECT_TRUE(IsClosed(*sphere));
  // A little less than the exact 4189, since the flat triangles cut the curve.
  EXPECT_GT(SignedVolume(*sphere), 4100);
  EXPECT_LT(SignedVolume(*sphere), 4189);
}

TEST(PrimitivesTest, SmallestSphereIsClosed) { EXPECT_TRUE(IsClosed(*MakeSphere(1, 3, 2))); }

}  // namespace
}  // namespace mulciber
