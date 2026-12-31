#include "core/geometry/mesh_faults.h"

#include <gtest/gtest.h>

#include <vector>

#include "core/geometry/crossings.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

using Numbers = std::vector<std::uint32_t>;

std::vector<FaultPlace> FaultsOf(const Shape& shape) {
  const MeshElements elements(shape.ToMesh());
  MeshReport report = CheckMesh(*elements.mesh());
  report.crossings = FindCrossings(*elements.mesh());
  return FindFaults(elements, report, FindShellFacts(elements, {}));
}

TEST(MeshFaultsTest, FindsNothingInAClosedBox) {
  EXPECT_TRUE(FaultsOf(BoxShape({0, 0, 0}, {1, 1, 1})).empty());
  EXPECT_TRUE(FaultsOf(TakenApart(BoxShape({0, 0, 0}, {1, 1, 1}))).empty());
}

TEST(MeshFaultsTest, SelectsTheEdgesOfEachHoleTheLongestFirst) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.erase(shape.triangles.begin(), shape.triangles.begin() + 3);
  for (const Shape& open : {shape, TakenApart(shape)}) {
    const auto faults = FaultsOf(open);
    ASSERT_EQ(faults.size(), 2U);
    EXPECT_EQ(faults[0].kind, FaultKind::kHole);
    EXPECT_EQ(faults[0].element_kind, ElementKind::kEdge);
    EXPECT_EQ(faults[0].elements.size(), 4U);
    // The bottom is missing, so it is seen from below.
    EXPECT_LT(faults[0].facing.z, 0);
    EXPECT_NEAR(faults[0].facing.x, 0, 1e-9);
    EXPECT_EQ(faults[1].elements.size(), 3U);
    EXPECT_GT(faults[1].facing.z, 0);
  }
}

TEST(MeshFaultsTest, FindsTrianglesThatFaceTheOtherWay) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  std::swap(shape.triangles[2][0], shape.triangles[2][1]);
  std::swap(shape.triangles[3][0], shape.triangles[3][1]);
  const auto faults = FaultsOf(shape);
  ASSERT_EQ(faults.size(), 1U);
  EXPECT_EQ(faults[0].kind, FaultKind::kFlipped);
  EXPECT_EQ(faults[0].element_kind, ElementKind::kTriangle);
  EXPECT_EQ(faults[0].elements, (Numbers{2, 3}));
  EXPECT_GT(faults[0].facing.z, 0);

  // Then the others are the ones that are wrong, although there are more of them.
  shape.TurnOver();
  const auto turned = FaultsOf(shape);
  ASSERT_EQ(turned.size(), 1U);
  EXPECT_EQ(turned[0].elements.size(), 10U);
}

TEST(MeshFaultsTest, FindsShellsThatAreInsideOut) {
  Shape shape = BoxShape({20, 0, 0}, {21, 1, 1});
  shape.TurnOver();
  shape.Add(BoxShape({0, 0, 0}, {10, 10, 10}));
  const auto faults = FaultsOf(shape);
  ASSERT_EQ(faults.size(), 1U);
  EXPECT_EQ(faults[0].kind, FaultKind::kInsideOut);
  EXPECT_EQ(faults[0].element_kind, ElementKind::kShell);
  EXPECT_EQ(faults[0].elements, (Numbers{0}));
}

TEST(MeshFaultsTest, FindsDoubleAndFlatTriangles) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.push_back(shape.triangles[5]);
  shape.vertices.push_back({5, 0, 0});  // On the edge from 0 to 1.
  shape.triangles.push_back({0, 1, 8});
  const auto faults = FaultsOf(shape);
  const auto of = [&](FaultKind kind) {
    std::vector<Numbers> result;
    for (const FaultPlace& fault : faults) {
      if (fault.kind == kind) {
        result.push_back(fault.elements);
      }
    }
    return result;
  };
  EXPECT_EQ(of(FaultKind::kDuplicate), (std::vector<Numbers>{{12}}));
  EXPECT_EQ(of(FaultKind::kFlat), (std::vector<Numbers>{{13}}));
  // The edges of the double one follow each other.
  EXPECT_EQ(of(FaultKind::kCrowdedEdge).size(), 1U);
}

TEST(MeshFaultsTest, EdgesOfSolidsThatOnlyTouchAreNoFault) {
  Shape shape = BoxShape({0, 0, 0}, {1, 1, 1});
  shape.Add(BoxShape({1, 1, 0}, {2, 2, 1}));
  EXPECT_TRUE(FaultsOf(shape).empty());
}

TEST(MeshFaultsTest, CrossingsThatHangTogetherAreOnePlace) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.Add(BoxShape({4, 4, 5}, {6, 6, 15}));  // Out of the top.
  shape.Add(BoxShape({50, 0, 0}, {60, 10, 10}));
  shape.Add(BoxShape({54, 4, 5}, {56, 6, 15}));
  const auto faults = FaultsOf(shape);
  ASSERT_EQ(faults.size(), 2U);
  for (const FaultPlace& fault : faults) {
    EXPECT_EQ(fault.kind, FaultKind::kCrossing);
    EXPECT_EQ(fault.elements.size(), 10U);  // The top, and the sides of the small one.
  }
}

}  // namespace
}  // namespace mulciber
