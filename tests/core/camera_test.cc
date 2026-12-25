#include "core/view/camera.h"

#include <gtest/gtest.h>

#include <cmath>

namespace mulciber {
namespace {

// Where a point lands in clip space, after dividing by w.
Vec3d Project(const Camera& camera, double aspect_ratio, double radius_mm, const Vec3d& point) {
  const Vec3d view = camera.ViewMatrix().TransformPoint(point);
  const Vec3d clip = camera.ProjectionMatrix(aspect_ratio, radius_mm).TransformPoint(view);
  return clip * (1 / -view.z);
}

void ExpectNear(const Vec3d& actual, const Vec3d& expected) {
  EXPECT_NEAR(actual.x, expected.x, 1e-9);
  EXPECT_NEAR(actual.y, expected.y, 1e-9);
  EXPECT_NEAR(actual.z, expected.z, 1e-9);
}

TEST(CameraTest, LooksFromTheFrontAtAzimuthZero) {
  Camera camera;
  camera.distance_mm = 100;
  camera.azimuth_degrees = 0;
  camera.elevation_degrees = 0;
  ExpectNear(camera.Position(), {0, -100, 0});
  // Right is +x, up is +z, and the target is 100 mm ahead.
  ExpectNear(camera.ViewMatrix().TransformPoint({1, 0, 2}), {1, 2, -100});
}

TEST(CameraTest, IsDefinedWhenLookingStraightDown) {
  Camera camera;
  camera.distance_mm = 100;
  camera.azimuth_degrees = 0;
  camera.elevation_degrees = 90;
  ExpectNear(camera.ViewMatrix().TransformPoint({3, 4, 0}), {3, 4, -100});
}

TEST(CameraTest, FitShowsTheWholeBoxInWideAndTallWindows) {
  const Bounds bounds{{10, 20, 0}, {110, 60, 30}};
  for (const double aspect_ratio : {0.4, 1.0, 2.5}) {
    Camera camera;
    camera.FitTo(bounds, aspect_ratio);
    for (const double x : {bounds.minimum.x, bounds.maximum.x}) {
      for (const double y : {bounds.minimum.y, bounds.maximum.y}) {
        for (const double z : {bounds.minimum.z, bounds.maximum.z}) {
          const Vec3d p = Project(camera, aspect_ratio, Length(bounds.size()) / 2, {x, y, z});
          EXPECT_LE(std::abs(p.x), 1);
          EXPECT_LE(std::abs(p.y), 1);
          EXPECT_LE(std::abs(p.z), 1 + 1e-9);
        }
      }
    }
  }
}

TEST(CameraTest, NearerPointsHaveSmallerDepth) {
  Camera camera;
  camera.azimuth_degrees = 0;
  camera.elevation_degrees = 0;
  EXPECT_LT(Project(camera, 1, 100, {0, -50, 0}).z, Project(camera, 1, 100, {0, 50, 0}).z);
}

}  // namespace
}  // namespace mulciber
