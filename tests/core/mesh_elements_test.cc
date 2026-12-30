#include "core/geometry/mesh_elements.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "core/geometry/primitives.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

ElementSet SetOf(const MeshElements& elements, ElementKind kind,
                 const std::vector<std::uint32_t>& chosen) {
  ElementSet result = elements.None(kind);
  for (const std::uint32_t element : chosen) {
    result.Set(element, true);
  }
  return result;
}

std::uint32_t EdgeBetween(const MeshElements& elements, const Vec3f& a, const Vec3f& b) {
  for (std::uint32_t i = 0; i < elements.edges().size(); ++i) {
    const Vec3f from = elements.Position(elements.edges()[i][0]);
    const Vec3f to = elements.Position(elements.edges()[i][1]);
    if ((from == a && to == b) || (from == b && to == a)) {
      return i;
    }
  }
  return MeshElements::kNone;
}

TEST(MeshElementsTest, JoinsWhatIsAtTheSamePlace) {
  const Shape box = BoxShape({0, 0, 0}, {10, 20, 30});
  for (const Shape& shape : {box, TakenApart(box)}) {
    const MeshElements elements(shape.ToMesh());
    EXPECT_EQ(elements.CountOf(ElementKind::kVertex), 8U);
    EXPECT_EQ(elements.CountOf(ElementKind::kEdge), 18U);
    EXPECT_EQ(elements.CountOf(ElementKind::kTriangle), 12U);
    EXPECT_EQ(elements.CountOf(ElementKind::kShell), 1U);
    for (std::uint32_t i = 0; i < 18; ++i) {
      EXPECT_EQ(elements.TriangleCountOf(i), 2U);
    }
    EXPECT_EQ(std::ranges::count_if(std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
                                                               12, 13, 14, 15, 16, 17},
                                    [&](std::uint32_t edge) { return elements.IsSharp(edge); }),
              12);
  }
}

TEST(MeshElementsTest, SolidsThatShareAnEdgeAreTwoShells) {
  Shape boxes = BoxShape({0, 0, 0}, {10, 10, 10});
  boxes.Add(BoxShape({10, 10, 0}, {20, 20, 10}));
  const MeshElements elements(boxes.ToMesh());
  EXPECT_EQ(elements.CountOf(ElementKind::kShell), 2U);
  EXPECT_EQ(elements.TriangleCountOf(EdgeBetween(elements, {10, 10, 0}, {10, 10, 10})), 4U);
  EXPECT_NE(elements.ShellOf(0), elements.ShellOf(12));
  EXPECT_EQ(elements.ShellOf(12), elements.ShellOf(23));
}

TEST(MeshElementsTest, ConvertsBetweenKinds) {
  const MeshElements elements(BoxShape({0, 0, 0}, {10, 20, 30}).ToMesh());
  const ElementSet bottom = SetOf(elements, ElementKind::kTriangle, {0, 1});
  const ElementSet corners = elements.Converted(bottom, ElementKind::kVertex);
  EXPECT_EQ(corners.count(), 4U);
  const ElementSet edges = elements.Converted(bottom, ElementKind::kEdge);
  EXPECT_EQ(edges.count(), 5U);
  // And back, since all that belongs to them was taken.
  EXPECT_EQ(elements.Converted(corners, ElementKind::kTriangle), bottom);
  EXPECT_EQ(elements.Converted(edges, ElementKind::kTriangle), bottom);
  EXPECT_EQ(elements.Converted(corners, ElementKind::kEdge), edges);
  EXPECT_EQ(elements.Converted(edges, ElementKind::kVertex), corners);
  // A single corner has no whole triangle, but touches some.
  const ElementSet one = SetOf(elements, ElementKind::kVertex, {0});
  EXPECT_TRUE(elements.Converted(one, ElementKind::kTriangle).empty());
  EXPECT_GE(elements.TrianglesTouching(one).count(), 3U);
  const ElementSet shell = elements.Converted(one, ElementKind::kShell);
  EXPECT_EQ(shell.count(), 1U);
  EXPECT_EQ(elements.Converted(shell, ElementKind::kTriangle).count(), 12U);
  EXPECT_EQ(elements.Converted(shell, ElementKind::kEdge).count(), 18U);
}

TEST(MeshElementsTest, GrowsShrinksAndInverts) {
  const MeshElements elements(MakeSphere(10, 48, 24));
  for (const ElementKind kind :
       {ElementKind::kVertex, ElementKind::kEdge, ElementKind::kTriangle}) {
    const ElementSet one =
        SetOf(elements, kind, {static_cast<std::uint32_t>(elements.CountOf(kind) / 2)});
    const ElementSet grown = elements.Grown(one);
    const ElementSet twice = elements.Grown(grown);
    EXPECT_GT(grown.count(), 5U);
    EXPECT_GT(twice.count(), grown.count());
    for (const std::uint32_t element : grown.Elements()) {
      EXPECT_TRUE(twice.Contains(element));
    }
    const ElementSet back = elements.Shrunk(twice);
    EXPECT_LT(back.count(), twice.count());
    for (const std::uint32_t element : grown.Elements()) {
      EXPECT_TRUE(back.Contains(element));
    }
    EXPECT_EQ(elements.Inverted(one).count(), elements.CountOf(kind) - 1);
    EXPECT_EQ(elements.Inverted(elements.Inverted(grown)), grown);
    EXPECT_TRUE(elements.Shrunk(one).empty());
    // Nothing is around everything.
    const ElementSet all = elements.Inverted(elements.None(kind));
    EXPECT_EQ(elements.Shrunk(all), all);
    EXPECT_EQ(elements.Connected(one), all);
  }
}

TEST(MeshElementsTest, ConnectedStaysInTheShell) {
  Shape boxes = BoxShape({0, 0, 0}, {10, 10, 10});
  boxes.Add(BoxShape({30, 0, 0}, {40, 10, 10}));
  const MeshElements elements(boxes.ToMesh());
  const ElementSet connected = elements.Connected(SetOf(elements, ElementKind::kTriangle, {13}));
  EXPECT_EQ(connected.count(), 12U);
  EXPECT_FALSE(connected.Contains(0));
}

TEST(MeshElementsTest, LoopsGoAroundRimsAndHolesAndEndAtCorners) {
  Primitive shape = DefaultPrimitive(PrimitiveShape::kCylinder);
  shape.sides = 36;
  const MeshElements cylinder(MakePrimitive(shape));
  std::size_t rims = 0;
  for (std::uint32_t i = 0; i < cylinder.edges().size(); ++i) {
    const std::vector<std::uint32_t> loop = cylinder.LoopOf(i);
    EXPECT_TRUE(std::ranges::binary_search(loop, i));
    EXPECT_EQ(loop.size(), cylinder.IsSharp(i) ? 36U : 1U);
    rims += cylinder.IsSharp(i) ? 1U : 0U;
  }
  EXPECT_EQ(rims, 72U);

  Shape box = BoxShape({0, 0, 0}, {10, 20, 30});
  const MeshElements closed(box.ToMesh());
  EXPECT_EQ(closed.LoopOf(EdgeBetween(closed, {0, 0, 0}, {10, 0, 0})).size(), 1U);
  // Without its top, the open edges are a loop, although other sharp edges end there.
  box.triangles.erase(box.triangles.begin() + 2, box.triangles.begin() + 4);
  const MeshElements open(box.ToMesh());
  EXPECT_EQ(open.LoopOf(EdgeBetween(open, {0, 0, 30}, {10, 0, 30})).size(), 4U);
  EXPECT_EQ(open.LoopOf(EdgeBetween(open, {0, 0, 0}, {0, 0, 30})).size(), 1U);
}

TEST(MeshElementsTest, TrianglesWithACornerTwiceDoNoHarm) {
  Shape box = BoxShape({0, 0, 0}, {10, 10, 10});
  box.triangles.push_back({4, 7, 4});
  box.triangles.push_back({3, 3, 3});
  const MeshElements elements(box.ToMesh());
  const ElementSet all = elements.Inverted(elements.None(ElementKind::kTriangle));
  EXPECT_EQ(all.count(), 14U);
  EXPECT_EQ(elements.Converted(all, ElementKind::kEdge).count(), 18U);
  EXPECT_EQ(elements.Converted(all, ElementKind::kVertex).count(), 8U);
  EXPECT_FALSE(elements.Grown(SetOf(elements, ElementKind::kTriangle, {13})).empty());
}

}  // namespace
}  // namespace mulciber
