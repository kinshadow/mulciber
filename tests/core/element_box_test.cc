#include "core/view/element_box.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

#include "core/geometry/primitives.h"
#include "core/view/view_outline.h"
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

// Squares of 1 mm from 0 to 20, each of two triangles.
MeshPtr Sheet() {
  constexpr std::uint32_t kCount = 20;
  Shape shape;
  for (std::uint32_t y = 0; y <= kCount; ++y) {
    for (std::uint32_t x = 0; x <= kCount; ++x) {
      shape.vertices.push_back({static_cast<float>(x), static_cast<float>(y), 0});
    }
  }
  for (std::uint32_t y = 0; y < kCount; ++y) {
    for (std::uint32_t x = 0; x < kCount; ++x) {
      const std::uint32_t corner = (y * (kCount + 1)) + x;
      const std::uint32_t above = corner + kCount + 1;
      shape.triangles.push_back({corner, corner + 1, above + 1});
      shape.triangles.push_back({corner, above + 1, above});
    }
  }
  return shape.ToMesh();
}

// Places on the plate, as they are seen in a view that is as wide as it is high.
std::vector<ViewSpot> Seen(const Camera& camera, const std::vector<Vec3d>& places) {
  std::vector<ViewSpot> result;
  for (const Vec3d& place : places) {
    const auto seen = camera.Seen(camera.ViewMatrix().TransformPoint(place), 1);
    result.push_back({.x = seen->x, .y = seen->y});
  }
  return result;
}

TEST_P(ElementBoxTest, AFreeLineTakesOnlyWhatIsCompletelyInside) {
  const MeshElements elements(Sheet());
  const Camera camera = FromAbove(GetParam());
  // A U whose legs go from 0.5 to 2.4 and from 3.6 to 5.5, and are connected below 2.5.
  const std::vector<ViewSpot> outline = Seen(camera, {{0.5, 0.5, 0},
                                                      {5.5, 0.5, 0},
                                                      {5.5, 9.5, 0},
                                                      {3.6, 9.5, 0},
                                                      {3.6, 2.5, 0},
                                                      {2.4, 2.5, 0},
                                                      {2.4, 9.5, 0},
                                                      {0.5, 9.5, 0}});
  for (const bool is_through : {false, true}) {
    const auto found = [&](ElementKind kind) {
      return ElementsWithin(elements, kind, Matrix4(), camera, 1, outline, is_through);
    };
    // 5 in each of the two rows below, and 2 in each leg for 7 rows more.
    EXPECT_EQ(found(ElementKind::kVertex).count(), 10U + 28U);
    // 4 squares below, and one for each of the 7 rows in each leg. Beside a
    // leg there is none, though one there has all corners inside.
    EXPECT_EQ(found(ElementKind::kTriangle).count(), 2U * (4U + 14U));
    // 8 along, 5 across and 4 from corner to corner below, and 4 for each row in a leg.
    EXPECT_EQ(found(ElementKind::kEdge).count(), 17U + 14U * 4U);
    EXPECT_EQ(found(ElementKind::kShell).count(), 0U);
  }
}

TEST_P(ElementBoxTest, AFreeLineMayCrossItselfAndBeTiny) {
  const MeshElements elements(Sheet());
  const Camera camera = FromAbove(GetParam());
  const auto count = [&](const std::vector<Vec3d>& places) {
    return ElementsWithin(elements, ElementKind::kVertex, Matrix4(), camera, 1,
                          Seen(camera, places), true)
        .count();
  };
  const std::vector<Vec3d> square = {{0.5, 0.5, 0}, {4.5, 0.5, 0}, {4.5, 4.5, 0}, {0.5, 4.5, 0}};
  EXPECT_EQ(count(square), 16U);
  std::vector<Vec3d> twice = square;
  twice.insert(twice.end(), square.begin(), square.end());
  EXPECT_EQ(count(twice), 16U);
  std::vector<Vec3d> backward(square.rbegin(), square.rend());
  EXPECT_EQ(count(backward), 16U);
  EXPECT_EQ(count({{0.5, 0.5, 0}, {4.5, 0.5, 0}}), 0U);
  EXPECT_EQ(count({{2, 2, 0}, {2, 2, 0}, {2, 2, 0}}), 0U);
  EXPECT_EQ(count({}), 0U);
}

// The same as ViewOutline finds with its grid, calculated from all sides.
int TurnsAround(const std::vector<ViewSpot>& line, const ViewSpot& spot) {
  double angle = 0;
  for (std::size_t i = 0; i < line.size(); ++i) {
    const ViewSpot& from = line[i];
    const ViewSpot& to = line[(i + 1) % line.size()];
    const double a = std::atan2(from.y - spot.y, from.x - spot.x);
    const double b = std::atan2(to.y - spot.y, to.x - spot.x);
    angle += std::remainder(b - a, 2 * std::numbers::pi);
  }
  return static_cast<int>(std::lround(angle / (2 * std::numbers::pi)));
}

TEST(ViewOutlineTest, FindsTheSameAsLookingAtEverySide) {
  // A line with loops, long and short sides, and level and upright ones.
  std::vector<ViewSpot> line;
  for (int i = 0; i < 300; ++i) {
    const double angle = i * 2 * std::numbers::pi / 300;
    const double radius = 100 + (90 * std::sin(5 * angle));
    line.push_back({.x = radius * std::cos(2 * angle), .y = radius * std::sin(2 * angle)});
  }
  line.push_back({.x = 250, .y = 0});
  line.push_back({.x = 250, .y = 180});
  line.push_back({.x = -40, .y = 180});
  const ViewOutline outline(line);
  std::size_t inside = 0;
  std::vector<ViewSpot> spots;
  for (int i = 0; i < 4'000; ++i) {
    spots.push_back({.x = std::fmod(i * 61.803, 500) - 220, .y = std::fmod(i * 37.17, 400) - 200});
    EXPECT_EQ(outline.Contains(spots.back()), TurnsAround(line, spots.back()) != 0);
    inside += outline.Contains(spots.back()) ? 1U : 0U;
  }
  EXPECT_GT(inside, 400U);
  EXPECT_LT(inside, 3'600U);
  // Short ways and long ones.
  std::size_t crossed = 0;
  for (std::size_t i = 1; i < spots.size(); ++i) {
    const ViewSpot& from = spots[i];
    const double length = i % 2 == 0 ? 0.01 : 1;
    const ViewSpot to = {.x = from.x + (length * (spots[i - 1].x - from.x)),
                         .y = from.y + (length * (spots[i - 1].y - from.y))};
    bool crosses = false;
    for (std::size_t k = 0; k < line.size(); ++k) {
      const ViewSpot& a = line[k];
      const ViewSpot& b = line[(k + 1) % line.size()];
      const auto side = [](const ViewSpot& p, const ViewSpot& q, const ViewSpot& r) {
        return ((q.x - p.x) * (r.y - p.y)) - ((r.x - p.x) * (q.y - p.y)) > 0;
      };
      crosses =
          crosses || (side(a, b, from) != side(a, b, to) && side(from, to, a) != side(from, to, b));
    }
    EXPECT_EQ(outline.Crosses(from, to), crosses);
    crossed += crosses ? 1U : 0U;
  }
  EXPECT_GT(crossed, 1'000U);
  EXPECT_LT(crossed, 3'500U);
}

INSTANTIATE_TEST_SUITE_P(Projections, ElementBoxTest,
                         testing::Values(Projection::kPerspective, Projection::kOrthographic));

}  // namespace
}  // namespace mulciber
