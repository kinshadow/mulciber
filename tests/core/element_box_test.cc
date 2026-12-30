#include "core/view/element_box.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "core/geometry/primitives.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

// From above, so that the top of what stands at the origin fills most of the view.
Camera FromAbove(Projection projection) {
  Camera camera;
  camera.projection = projection;
  camera.azimuth_degrees = 0;
  camera.elevation_degrees = 90;
  camera.FitTo({{-20, -20, 0}, {20, 20, 20}}, 1);
  return camera;
}

class ElementBoxTest : public testing::TestWithParam<Projection> {};

TEST_P(ElementBoxTest, TakesWhatIsSeenOrEverything) {
  const MeshElements elements(BoxShape({-10, -10, 0}, {10, 10, 20}).ToMesh());
  const Camera camera = FromAbove(GetParam());
  const auto count = [&](ElementKind kind, const ViewBox& box, bool is_through) {
    return ElementsInside(elements, kind, Matrix4(), camera, 1, box, is_through).count();
  };
  EXPECT_EQ(count(ElementKind::kTriangle, {}, true), 12U);
  EXPECT_EQ(count(ElementKind::kVertex, {}, true), 8U);
  EXPECT_EQ(count(ElementKind::kEdge, {}, true), 18U);
  EXPECT_EQ(count(ElementKind::kShell, {}, true), 1U);
  if (GetParam() == Projection::kPerspective) {
    // The sides are behind the top.
    EXPECT_EQ(count(ElementKind::kTriangle, {}, false), 2U);
    EXPECT_EQ(count(ElementKind::kVertex, {}, false), 4U);
    EXPECT_EQ(count(ElementKind::kEdge, {}, false), 5U);
  }
  EXPECT_EQ(count(ElementKind::kShell, {}, false), 1U);
  // Only whole ones count.
  const ViewBox right{.left = 0.5};
  EXPECT_EQ(count(ElementKind::kTriangle, right, false), 0U);
  EXPECT_EQ(count(ElementKind::kShell, right, true), 0U);
  EXPECT_EQ(count(ElementKind::kVertex, right, true), 4U);
}

TEST_P(ElementBoxTest, NeverTakesTheBackOfABall) {
  const MeshElements elements(MakeSphere(15, 96, 48));
  Matrix4 mirror;
  mirror.at(0, 0) = -1;
  for (const Matrix4& world : {Matrix4(), mirror}) {
    const ElementSet seen = ElementsInside(elements, ElementKind::kTriangle, world,
                                           FromAbove(GetParam()), 1, {}, false);
    std::size_t lower = 0;
    std::size_t top = 0;
    std::size_t top_seen = 0;
    const double middle = elements.mesh()->bounds().center().z;
    for (std::uint32_t i = 0; i < seen.size(); ++i) {
      double height = 0;
      for (const std::uint32_t vertex : elements.triangles()[i]) {
        height += (elements.Position(vertex).z - middle) / 3;
      }
      lower += seen.Contains(i) && height < -1 ? 1U : 0U;
      top += height > 8 ? 1U : 0U;
      top_seen += seen.Contains(i) && height > 8 ? 1U : 0U;
    }
    EXPECT_EQ(lower, 0U);
    EXPECT_GT(top, 500U);
    EXPECT_EQ(top_seen, top);
  }
}

TEST_P(ElementBoxTest, TakesTheInsideOfAnOpenBox) {
  Shape box = BoxShape({-10, -10, 0}, {10, 10, 20});
  box.triangles.erase(box.triangles.begin() + 2, box.triangles.begin() + 4);
  const MeshElements elements(box.ToMesh());
  const ElementSet seen = ElementsInside(elements, ElementKind::kTriangle, Matrix4(),
                                         FromAbove(GetParam()), 1, {}, false);
  EXPECT_TRUE(seen.Contains(0));  // The bottom, from behind.
  EXPECT_TRUE(seen.Contains(1));
}

TEST_P(ElementBoxTest, WhatIsCutAwayIsNotThere) {
  const MeshElements elements(BoxShape({-10, -10, 0}, {10, 10, 20}).ToMesh());
  const auto seen = [&](ElementKind kind, bool is_through) {
    return ElementsInside(elements, kind, Matrix4(), FromAbove(GetParam()), 1, {}, is_through,
                          Cut{.point = {0, 0, 10}, .normal = {0, 0, 1}});
  };
  // Only the bottom is whole, and now it can be seen from inside.
  EXPECT_EQ(seen(ElementKind::kTriangle, true).Elements(), (std::vector<std::uint32_t>{0, 1}));
  EXPECT_EQ(seen(ElementKind::kTriangle, false).Elements(), (std::vector<std::uint32_t>{0, 1}));
  EXPECT_EQ(seen(ElementKind::kVertex, true).count(), 4U);
  EXPECT_EQ(seen(ElementKind::kShell, true).count(), 0U);
}

INSTANTIATE_TEST_SUITE_P(Projections, ElementBoxTest,
                         testing::Values(Projection::kPerspective, Projection::kOrthographic));

}  // namespace
}  // namespace mulciber
