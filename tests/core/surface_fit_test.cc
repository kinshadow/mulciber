#include "core/geometry/surface_fit.h"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

namespace mulciber {
namespace {

TEST(SurfaceFitTest, FindsThePlaneThroughPointsThatAreNearlyOnIt) {
  std::vector<Vec3d> points;
  for (int x = 0; x < 10; ++x) {
    for (int y = 0; y < 10; ++y) {
      const double off = (x + y) % 2 == 0 ? 0.01 : -0.01;
      points.push_back({x + 500.0, y + 300.0, 0.5 * x + off});
    }
  }
  const auto plane = FitPlane(points);
  ASSERT_TRUE(plane);
  const Vec3d expected = Normalized({-0.5, 0, 1});
  EXPECT_NEAR(std::abs(Dot(plane->normal, expected)), 1, 1e-6);
  EXPECT_NEAR(plane->DistanceTo({500, 300, 0}), 0, 0.002);
}

TEST(SurfaceFitTest, PointsOnALineHaveNoPlane) {
  EXPECT_FALSE(FitPlane(std::vector<Vec3d>{{0, 0, 0}, {1, 1, 1}, {2, 2, 2}, {5, 5, 5}}));
}

TEST(SurfaceFitTest, FindsACylinderFromAQuarterOfItsWall) {
  // Its axis leans by 45 degrees, but the search begins 3 degrees beside that.
  const Vec3d axis = Normalized({0, 1, 1});
  const Vec3d side{1, 0, 0};
  const Vec3d other = Cross(axis, side);
  std::vector<Vec3d> points;
  for (int i = 0; i <= 10; ++i) {
    const double angle = i * 0.157;
    for (int along = 0; along < 5; ++along) {
      points.push_back(Vec3d{100, 50, 20} + side * (4 * std::cos(angle)) +
                       other * (4 * std::sin(angle)) + axis * along);
    }
  }
  const auto cylinder = FitCylinder(points, Normalized(axis + side * 0.05));
  ASSERT_TRUE(cylinder);
  EXPECT_NEAR(cylinder->radius, 4, 1e-4);
  EXPECT_NEAR(std::abs(Dot(cylinder->axis, axis)), 1, 1e-8);
  EXPECT_NEAR(Length(cylinder->Outward({100, 50, 20})), 0, 1e-3);
}

TEST(SurfaceFitTest, TheNormalsOfAWallTellItsAxis) {
  const Vec3d axis =
      SquareToAll(std::vector<Vec3d>{{1, 0, 0.001}, {0, 1, 0}, {-0.7, 0.7, -0.001}, {0.7, 0.7, 0}});
  EXPECT_NEAR(std::abs(axis.z), 1, 1e-5);
}

}  // namespace
}  // namespace mulciber
