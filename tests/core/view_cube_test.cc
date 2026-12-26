#include "core/view/view_cube.h"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>
#include <vector>

namespace mulciber {
namespace {

Camera CameraAt(double azimuth, double elevation) {
  Camera camera;
  camera.azimuth_degrees = azimuth;
  camera.elevation_degrees = elevation;
  return camera;
}

ViewPoint MiddleOf(const CubeArea& area) {
  return {(area.corners[0].x + area.corners[2].x) / 2, (area.corners[0].y + area.corners[2].y) / 2};
}

TEST(ViewCubeTest, FromTheFrontOnlyTheFrontIsSeenUpright) {
  const std::vector<CubeArea> faces = CubeFaces(CameraAt(0, 0));
  ASSERT_EQ(faces.size(), 1U);
  EXPECT_EQ(faces[0].face, (CubeSpot{0, -1, 0}));
  EXPECT_NEAR(faces[0].corners[0].x, -1, 1e-9);
  EXPECT_NEAR(faces[0].corners[0].y, -1, 1e-9);
  EXPECT_NEAR(faces[0].corners[2].x, 1, 1e-9);
  EXPECT_NEAR(faces[0].corners[2].y, 1, 1e-9);
}

TEST(ViewCubeTest, NothingIsBesideTheCube) {
  EXPECT_EQ(CubeSpotAt(CameraAt(0, 0), {1.1, 0}), std::nullopt);
  EXPECT_EQ(CubeSpotAt(CameraAt(45, 35), {0, kCubeRadius + 0.01}), std::nullopt);
}

TEST(ViewCubeTest, FindsFacesEdgesAndCorners) {
  const Camera front = CameraAt(0, 0);
  EXPECT_EQ(CubeSpotAt(front, {0, 0}), (CubeSpot{0, -1, 0}));
  EXPECT_EQ(CubeSpotAt(front, {0.9, 0}), (CubeSpot{1, -1, 0}));
  EXPECT_EQ(CubeSpotAt(front, {-0.9, -0.9}), (CubeSpot{-1, -1, 1}));
  EXPECT_EQ(CubeSpotAt(CameraAt(45, 35), {0, 0}), (CubeSpot{1, -1, 1}));
}

TEST(ViewCubeTest, WhatIsMarkedIsWhereItCanBeClicked) {
  for (const double azimuth : {-170.0, -30.0, 20.0, 100.0}) {
    for (const double elevation : {-60.0, 0.0, 25.0, 80.0}) {
      const Camera camera = CameraAt(azimuth, elevation);
      for (int i = 0; i < 27; ++i) {
        const CubeSpot spot{i % 3 - 1, i / 3 % 3 - 1, i / 9 - 1};
        for (const CubeArea& area : CubeAreasOf(camera, spot)) {
          EXPECT_EQ(CubeSpotAt(camera, MiddleOf(area)), spot) << azimuth << " " << elevation;
        }
      }
    }
  }
}

TEST(ViewCubeTest, TurnsAnySpotToTheFrontAndKeepsThePivotInPlace) {
  const Vec3d pivot{20, -10, 5};
  for (int i = 0; i < 27; ++i) {
    const CubeSpot spot{i % 3 - 1, i / 3 % 3 - 1, i / 9 - 1};
    if (spot == CubeSpot{}) {
      continue;
    }
    Camera camera = CameraAt(130, 20);
    const Vec3d before = camera.ViewMatrix().TransformPoint(pivot);
    TurnTo(camera, spot, pivot);
    const Vec3d after = camera.ViewMatrix().TransformPoint(pivot);
    EXPECT_NEAR(Length(after - before), 0, 1e-6);
    EXPECT_EQ(CubeSpotAt(camera, {0, 0}), spot);
    // The direction to the camera is that of the spot.
    const Vec3d direction = Normalized(
        {static_cast<double>(spot.x), static_cast<double>(spot.y), static_cast<double>(spot.z)});
    EXPECT_NEAR(Dot(Normalized(camera.Position() - camera.target), direction), 1, 1e-6);
  }
}

TEST(ViewCubeTest, FromAboveTheNearestSideStaysAtTheBottom) {
  Camera camera = CameraAt(100, 20);
  TurnTo(camera, {0, 0, 1}, {});
  EXPECT_NEAR(std::remainder(camera.azimuth_degrees - 90, 360), 0, 1e-9);
  EXPECT_NEAR(camera.elevation_degrees, 90, 1e-9);
}

}  // namespace
}  // namespace mulciber
