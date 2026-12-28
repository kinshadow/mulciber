#include "core/view/ground.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace mulciber {
namespace {

constexpr ViewSize kSize{1200, 800};

Camera CameraAt(double distance, double azimuth = 30, double elevation = 35) {
  Camera camera;
  camera.target = {40, 25, 0};
  camera.distance_mm = distance;
  camera.azimuth_degrees = azimuth;
  camera.elevation_degrees = elevation;
  return camera;
}

// Seven points for each character, and the letters are longer.
ViewSize SizeOf(const AxisLabel& label) { return {label.is_letter ? 50.0 : 42.0, 16}; }

std::vector<AxisLabel> Labels(const Camera& camera, double unit = 1) {
  return LabelsOfAxes(camera, kSize, {}, unit, VisibleStep(camera, kSize, unit), SizeOf);
}

TEST(GroundTest, PatchIsUnderTheCameraAndReachesFar) {
  for (const double distance : {1.0, 300.0, 1e6}) {
    const Camera camera = CameraAt(distance);
    const GroundPatch patch = PatchOfGrid(camera, Matrix4::Translation({10, 5, 0}), Axis::kZ, 1);
    const Vec3d middle = patch.place.TransformPoint({0.5, 0.5, 0});
    EXPECT_NEAR(middle.x, 40, distance * 1e-9 + 1e-9);
    EXPECT_NEAR(middle.y, 25, distance * 1e-9 + 1e-9);
    EXPECT_NEAR(middle.z, 0, 1e-9);
    EXPECT_GT(patch.size_mm, 20 * distance);
    EXPECT_NEAR(Length(patch.place.TransformVector({1, 0, 0})), patch.size_mm, distance * 1e-6);
  }
}

TEST(GroundTest, FarFromTheOriginTheNumbersStaySmallAndTheLinesStayWhereTheyAre) {
  Camera camera = CameraAt(5);
  camera.target = {1'000'000.25, -700'000.5, 0};
  const GroundPatch patch = PatchOfGrid(camera, {}, Axis::kZ, 1);
  EXPECT_LT(std::abs(patch.grid_x_mm), 1000);
  EXPECT_LT(std::abs(patch.grid_y_mm), 1000);
  EXPECT_NEAR(std::remainder(patch.grid_x_mm - 1'000'000.25, 1000), 0, 1e-6);
  EXPECT_NEAR(std::remainder(patch.grid_y_mm + 700'000.5, 1000), 0, 1e-6);
}

TEST(GroundTest, UprightGridsAndAxesGoThroughTheOrigin) {
  const Matrix4 origin = Matrix4::Translation({3, 4, 5});
  const Camera camera = CameraAt(200);
  for (const double along : {0.0, 0.3, 1.0}) {
    for (const double across : {0.0, 0.7, 1.0}) {
      const Vec3d place{along, across, 0};
      EXPECT_NEAR(PatchOfGrid(camera, origin, Axis::kY, 1).place.TransformPoint(place).y, 4, 1e-6);
      EXPECT_NEAR(PatchOfGrid(camera, origin, Axis::kX, 1).place.TransformPoint(place).x, 3, 1e-6);
    }
    const Vec3d on_x = PatchOfAxis(camera, origin, Axis::kX).place.TransformPoint({along, 0.5, 0});
    EXPECT_NEAR(on_x.y, 4, 1e-6);
    EXPECT_NEAR(on_x.z, 5, 1e-6);
    const Vec3d on_z = PatchOfAxis(camera, origin, Axis::kZ).place.TransformPoint({along, 0.5, 0});
    EXPECT_NEAR(on_z.x, 3, 1e-6);
    EXPECT_NEAR(on_z.y, 4, 1e-6);
  }
}

TEST(GroundTest, StepFollowsTheZoomInPowersOfTen) {
  EXPECT_DOUBLE_EQ(VisibleStep(CameraAt(200), kSize, 1), 10);
  EXPECT_DOUBLE_EQ(VisibleStep(CameraAt(20), kSize, 1), 1);
  EXPECT_DOUBLE_EQ(VisibleStep(CameraAt(2e6), kSize, 1), 100'000);
  EXPECT_DOUBLE_EQ(VisibleStep(CameraAt(1e-4), kSize, 1), 0.001);
  EXPECT_DOUBLE_EQ(VisibleStep(CameraAt(400), kSize, 25.4), 25.4);
}

TEST(GroundTest, LabelsNeverTouchAndAreNeverCutOff) {
  for (const Projection projection : {Projection::kPerspective, Projection::kOrthographic}) {
    for (const double elevation : {-40.0, 0.0, 3.0, 35.0, 90.0}) {
      for (const double azimuth : {0.0, 30.0, 45.0, 90.0, 200.0}) {
        for (double distance = 1; distance < 2e6; distance *= 7) {
          for (const double unit : {1.0, 25.4}) {
            Camera camera = CameraAt(distance, azimuth, elevation);
            camera.projection = projection;
            const std::vector<AxisLabel> labels = Labels(camera, unit);
            EXPECT_LT(labels.size(), 400U);
            for (std::size_t i = 0; i < labels.size(); ++i) {
              const ViewSize size = SizeOf(labels[i]);
              ASSERT_GE(labels[i].x, 0);
              ASSERT_GE(labels[i].y, 0);
              ASSERT_LE(labels[i].x + size.width, kSize.width);
              ASSERT_LE(labels[i].y + size.height, kSize.height);
              for (std::size_t j = 0; j < i; ++j) {
                const ViewSize other = SizeOf(labels[j]);
                ASSERT_TRUE(labels[i].x >= labels[j].x + other.width ||
                            labels[j].x >= labels[i].x + size.width ||
                            labels[i].y >= labels[j].y + other.height ||
                            labels[j].y >= labels[i].y + size.height)
                    << distance << " " << azimuth << " " << elevation;
              }
            }
          }
        }
      }
    }
  }
}

TEST(GroundTest, NamesTheAxesAndTheOriginAndUsesRoundDistances) {
  for (const double distance : {20.0, 300.0, 4000.0}) {
    Camera camera = CameraAt(distance);
    camera.target = {};
    const std::vector<AxisLabel> labels = Labels(camera);
    for (const Axis axis : {Axis::kX, Axis::kY, Axis::kZ}) {
      const auto is_on_axis = [axis](const AxisLabel& label) { return label.axis == axis; };
      EXPECT_EQ(std::ranges::count_if(
                    labels, [&](const AxisLabel& it) { return is_on_axis(it) && it.is_letter; }),
                1);
      EXPECT_GE(std::ranges::count_if(labels, is_on_axis), 4) << distance;
    }
    EXPECT_EQ(std::ranges::count_if(
                  labels, [](const AxisLabel& it) { return !it.is_letter && it.distance_mm == 0; }),
              1);
    const double step = VisibleStep(camera, kSize, 1);
    for (const AxisLabel& label : labels) {
      if (!label.is_letter) {
        EXPECT_NEAR(std::remainder(label.distance_mm, step), 0, 1e-9 * distance);
      }
    }
  }
}

TEST(GroundTest, LabelsStayOutOfCoveredAreasAndBesideTheirAxis) {
  Camera camera = CameraAt(300, 45);
  camera.target = {};
  const ViewArea covered{700, 100, 1000, 380};
  const std::vector<AxisLabel> labels =
      LabelsOfAxes(camera, kSize, {}, 1, VisibleStep(camera, kSize, 1), SizeOf, {covered});
  EXPECT_GT(labels.size(), 10U);
  for (const AxisLabel& label : labels) {
    const ViewSize size = SizeOf(label);
    EXPECT_TRUE(label.x > covered.right || label.x + size.width < covered.left ||
                label.y > covered.bottom || label.y + size.height < covered.top);
    // No point of the axis is on the text.
    for (int i = -4000; i <= 4000; ++i) {
      const auto seen =
          camera.Seen(camera.ViewMatrix().TransformPoint(Direction(label.axis) * (i / 20.0)), 1.5);
      if (seen) {
        const double x = seen->x * kSize.width;
        const double y = seen->y * kSize.height;
        EXPECT_FALSE(x > label.x && x < label.x + size.width && y > label.y &&
                     y < label.y + size.height)
            << label.distance_mm;
      }
    }
  }
}

TEST(GroundTest, HasNoLabelsOfAxesThatCantBeSeen) {
  Camera camera = CameraAt(100, 0, 90);
  camera.target = {50'000, 50'000, 0};
  EXPECT_TRUE(Labels(camera).empty());
}

}  // namespace
}  // namespace mulciber
