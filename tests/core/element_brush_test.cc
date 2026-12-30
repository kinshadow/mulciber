#include "core/view/element_brush.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "core/geometry/primitives.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

constexpr ViewSize kView = {.width = 600, .height = 400};
constexpr ViewSpot kMiddle = {.x = 300, .y = 200};

// The top of what stands at the origin is in the middle of the view.
Camera FromAbove(Projection projection) {
  Camera camera;
  camera.projection = projection;
  camera.azimuth_degrees = 0;
  camera.elevation_degrees = 90;
  camera.FitTo({{-20, -20, 0}, {20, 20, 20}}, kView.aspect_ratio());
  return camera;
}

ViewSpot SpotOf(const Camera& camera, const Vec3d& place) {
  const auto seen = camera.Seen(camera.ViewMatrix().TransformPoint(place), kView.aspect_ratio());
  return seen ? ViewSpot{.x = seen->x * kView.width, .y = seen->y * kView.height} : ViewSpot{};
}

class ElementBrushTest : public testing::TestWithParam<Projection> {
 protected:
  ElementBrush BrushFor(const std::shared_ptr<const MeshElements>& elements, ElementKind kind,
                        bool is_through = false, const std::optional<Cut>& cut = {}) const {
    return {elements, kind, Matrix4(), camera_, kView, is_through, cut};
  }
  static ElementSet Swept(const MeshElements& elements, ElementKind kind, const ElementBrush& brush,
                          const ViewSpot& from, const ViewSpot& to, double radius) {
    ElementSet result = elements.None(kind);
    for (const std::uint32_t element : brush.Sweep(from, to, radius)) {
      result.Set(element, true);
    }
    return result;
  }

  const Camera camera_ = FromAbove(GetParam());
  const std::shared_ptr<const MeshElements> box_ =
      std::make_shared<const MeshElements>(BoxShape({-10, -10, 0}, {10, 10, 20}).ToMesh());
};

TEST_P(ElementBrushTest, TakesATriangleThatIsMuchLargerThanTheBrush) {
  const ElementBrush brush = BrushFor(box_, ElementKind::kTriangle);
  const ViewSpot inside = SpotOf(camera_, {7, 2, 20});
  EXPECT_EQ(Swept(*box_, ElementKind::kTriangle, brush, inside, inside, 1).count(), 1U);
  EXPECT_EQ(Swept(*box_, ElementKind::kTriangle, brush, kMiddle, kMiddle, 5).count(), 2U);
  EXPECT_TRUE(brush.Sweep({3, 3}, {3, 3}, 5).empty());
}

TEST_P(ElementBrushTest, TakesWhatIsBehindOnlyIfAsked) {
  for (const ElementKind kind : {ElementKind::kTriangle, ElementKind::kEdge}) {
    const std::size_t seen = Swept(*box_, kind, BrushFor(box_, kind), kMiddle, kMiddle, 5).count();
    const std::size_t all =
        Swept(*box_, kind, BrushFor(box_, kind, true), kMiddle, kMiddle, 5).count();
    EXPECT_EQ(seen, kind == ElementKind::kEdge ? 1U : 2U);
    EXPECT_EQ(all, 2 * seen);
  }
  const ViewSpot corner = SpotOf(camera_, {10, 10, 20});
  const ElementBrush seen = BrushFor(box_, ElementKind::kVertex);
  EXPECT_EQ(Swept(*box_, ElementKind::kVertex, seen, corner, corner, 3).count(), 1U);
  const ElementBrush all = BrushFor(box_, ElementKind::kVertex, true);
  EXPECT_EQ(Swept(*box_, ElementKind::kVertex, all, {0, 0}, {600, 400}, 500).count(), 8U);
}

TEST_P(ElementBrushTest, LeavesNoGapsBetweenTwoPlaces) {
  const auto ball = std::make_shared<const MeshElements>(MakeSphere(15, 96, 48));
  for (const ElementKind kind :
       {ElementKind::kVertex, ElementKind::kEdge, ElementKind::kTriangle}) {
    const ElementBrush brush = BrushFor(ball, kind);
    const ViewSpot from = {.x = 220, .y = 180};
    const ViewSpot to = {.x = 380, .y = 230};
    ElementSet slowly = ball->None(kind);
    ViewSpot last = from;
    for (int i = 1; i <= 160; ++i) {
      const ViewSpot next = {.x = from.x + ((to.x - from.x) * i / 160),
                             .y = from.y + ((to.y - from.y) * i / 160)};
      for (const std::uint32_t element : brush.Sweep(last, next, 10)) {
        slowly.Set(element, true);
      }
      last = next;
    }
    const ElementSet quickly = Swept(*ball, kind, brush, from, to, 10);
    EXPECT_GT(quickly.count(), 20U);
    // Rounding can decide about a few at the rim.
    EXPECT_NEAR(static_cast<double>(slowly.count()), static_cast<double>(quickly.count()), 3);
  }
}

TEST_P(ElementBrushTest, NeverTakesTheBackOfABall) {
  const auto ball = std::make_shared<const MeshElements>(MakeSphere(15, 96, 48));
  const double middle = ball->mesh()->bounds().center().z;
  Matrix4 mirror;
  mirror.at(0, 0) = -1;
  for (const Matrix4& world : {Matrix4(), mirror}) {
    const ElementBrush brush(ball, ElementKind::kVertex, world, camera_, kView, false);
    const std::vector<std::uint32_t> found = brush.Sweep({0, 0}, {600, 400}, 600);
    EXPECT_GT(found.size(), ball->CountOf(ElementKind::kVertex) / 3);
    EXPECT_TRUE(std::ranges::all_of(
        found, [&](std::uint32_t vertex) { return ball->Position(vertex).z > middle - 1.5; }));
  }
}

TEST_P(ElementBrushTest, TakesTrianglesSmallerThanAPixel) {
  const auto ball = std::make_shared<const MeshElements>(MakeSphere(2, 512, 256));
  const ElementBrush brush = BrushFor(ball, ElementKind::kTriangle);
  const std::size_t found =
      Swept(*ball, ElementKind::kTriangle, brush, kMiddle, kMiddle, 100).count();
  EXPECT_GT(found, ball->triangles().size() * 2 / 5);
  EXPECT_LT(found, ball->triangles().size() * 3 / 5);
}

TEST_P(ElementBrushTest, LooksIntoACutPart) {
  // The upper half is gone, so the inside of the bottom is seen.
  const Cut cut{.point = {0, 0, 10}, .normal = {0, 0, 1}};
  const ElementBrush brush = BrushFor(box_, ElementKind::kTriangle, false, cut);
  const ElementSet found = Swept(*box_, ElementKind::kTriangle, brush, kMiddle, kMiddle, 5);
  ASSERT_EQ(found.count(), 2U);
  for (const std::uint32_t triangle : found.Elements()) {
    for (const std::uint32_t vertex : box_->triangles()[triangle]) {
      EXPECT_EQ(box_->Position(vertex).z, 0);
    }
  }
}

TEST_P(ElementBrushTest, TakesWholeShells) {
  const ElementBrush brush = BrushFor(box_, ElementKind::kShell);
  EXPECT_EQ(brush.Sweep(kMiddle, kMiddle, 5), std::vector<std::uint32_t>{0});
}

INSTANTIATE_TEST_SUITE_P(BothProjections, ElementBrushTest,
                         testing::Values(Projection::kPerspective, Projection::kOrthographic));

}  // namespace
}  // namespace mulciber
