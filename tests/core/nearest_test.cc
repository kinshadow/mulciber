#include "core/geometry/nearest.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <limits>
#include <random>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

std::vector<Facet> FacetsOf(const Mesh& mesh, const Vec3d& moved) {
  std::vector<Facet> result;
  for (const Triangle& triangle : mesh.triangles()) {
    const auto corner = [&](std::size_t i) {
      return ToDouble(mesh.vertices()[triangle.at(i)]) + moved;
    };
    result.push_back({corner(0), corner(1), corner(2)});
  }
  return result;
}

TEST(NearestTest, MeasuresFromTheInsideOfTrianglesAndFromTheirEdges) {
  const Facet floor = {{{0, 0, 0}, {10, 0, 0}, {0, 10, 0}}};
  const Vec3d above{2, 2, 3};
  const NearestPoints corner = NearestOf(floor, {above, {3, 2, 9}, {2, 3, 9}});
  EXPECT_NEAR(corner.Distance(), 3, 1e-12);
  EXPECT_NEAR(corner.on_first.z, 0, 1e-12);
  EXPECT_NEAR(corner.on_second.z, 3, 1e-12);
  // Two edges that pass each other.
  const NearestPoints edges = NearestOf(floor, {{{5, -5, 4}, {5, 5, 4}, {5, 0, 20}}});
  EXPECT_NEAR(edges.Distance(), 4, 1e-12);
  // Beside it.
  EXPECT_NEAR(NearestOf(floor, {{{-3, -4, 0}, {-9, -4, 0}, {-3, -9, 0}}}).Distance(), 5, 1e-12);
}

TEST(NearestTest, IsZeroWhereTrianglesCrossOrTouch) {
  const Facet floor = {{{0, 0, 0}, {10, 0, 0}, {0, 10, 0}}};
  // Goes through the middle, where no edges are near.
  const NearestPoints crossing = NearestOf(floor, {{{2, 2, -5}, {2, 2, 5}, {2.5, 2.5, 5}}});
  EXPECT_NEAR(crossing.Distance(), 0, 1e-12);
  EXPECT_NEAR(crossing.on_first.x, 2, 0.5);
  EXPECT_NEAR(NearestOf(floor, {{{1, 1, 0}, {2, 1, 0}, {1, 2, 0}}}).Distance(), 0, 1e-12);
  EXPECT_NEAR(NearestOf(floor, floor).Distance(), 0, 1e-12);
}

TEST(NearestTest, AcceptsPointsAndLines) {
  const Vec3d a{1, 1, 1};
  const Vec3d b{4, 5, 1};
  EXPECT_NEAR(NearestOf({a, a, a}, {b, b, b}).Distance(), 5, 1e-12);
  const Facet line = {{{0, 0, 0}, {10, 0, 0}, {10, 0, 0}}};
  EXPECT_NEAR(NearestOf(line, {{{5, 3, 0}, {5, 3, 0}, {5, 3, 0}}}).Distance(), 3, 1e-12);
  EXPECT_NEAR(NearestOf(line, {{{-5, 3, 0}, {20, 3, 0}, {20, 3, 0}}}).Distance(), 3, 1e-12);
}

TEST(NearestTest, FindsTheSameAsLookingAtAllPairs) {
  std::mt19937 random(7);  // NOLINT(cert-msc32-c,cert-msc51-cpp): it must be the same every time.
  std::uniform_real_distribution<double> place(0, 100);
  std::uniform_real_distribution<double> size(-3, 3);
  for (int round = 0; round < 20; ++round) {
    std::array<std::vector<Facet>, 2> sets;
    for (std::vector<Facet>& set : sets) {
      for (int i = 0; i < 40; ++i) {
        const Vec3d start{place(random), place(random), place(random)};
        set.push_back({start, start + Vec3d{size(random), size(random), size(random)},
                       start + Vec3d{size(random), size(random), size(random)}});
      }
    }
    double expected = std::numeric_limits<double>::infinity();
    for (const Facet& a : sets[0]) {
      for (const Facet& b : sets[1]) {
        expected = std::min(expected, NearestOf(a, b).Distance());
      }
    }
    const auto found = NearestOf(sets[0], sets[1]);
    ASSERT_TRUE(found.has_value());
    EXPECT_NEAR(found.value_or(NearestPoints{}).Distance(), expected, 2e-4);
  }
}

TEST(NearestTest, MeasuresBetweenManyParallelAndRoundFacesQuickly) {
  const MeshPtr sphere = MakeSphere(10, 160, 80);
  const auto found = NearestOf(FacetsOf(*sphere, {0, 0, 0}), FacetsOf(*sphere, {30, 0, 0}));
  EXPECT_NEAR(found.value_or(NearestPoints{}).Distance(), 10, 1e-3);
  // A ball inside a larger one has the same distance all around.
  const auto inside =
      NearestOf(FacetsOf(*MakeSphere(12, 160, 80), {0, 0, -2}), FacetsOf(*sphere, {0, 0, 0}));
  EXPECT_NEAR(inside.value_or(NearestPoints{}).Distance(), 2, 1e-3);
}

TEST(NearestTest, CanBeStoppedAndNeedsBoth) {
  const std::vector<Facet> facets = FacetsOf(*MakeBox({1, 1, 1}), {});
  EXPECT_FALSE(NearestOf(facets, facets, [] { return true; }).has_value());
  EXPECT_FALSE(NearestOf(facets, {}).has_value());
}

}  // namespace
}  // namespace mulciber
