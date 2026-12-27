#include "core/view/handles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace mulciber {
namespace {

constexpr ViewSize kSize{800, 600};
constexpr Vec3d kPivot{20, 30, 10};
const Matrix4 kFrame = Matrix4::Translation(kPivot);

// From a change inside kFrame.
Matrix4 InWorld(const Matrix4& change) {
  return kFrame * change * Matrix4::Translation(kPivot * -1);
}

Camera MakeCamera() {
  Camera camera;
  camera.target = {0, 0, 0};
  camera.distance_mm = 300;
  return camera;
}

ViewPoint Seen(const Camera& camera, const Vec3d& point) {
  const auto place = camera.Seen(camera.ViewMatrix().TransformPoint(point), kSize.aspect_ratio());
  EXPECT_TRUE(place.has_value());
  return place.value_or(ViewPoint{});
}

// The ray through where `point` is seen.
Ray RayTo(const Camera& camera, const Vec3d& point) {
  const ViewPoint place = Seen(camera, point);
  return camera.RayThrough(place.x, place.y, kSize.aspect_ratio());
}

TEST(HandlesTest, HaveTheSameSizeOnTheScreenAtEveryDistance) {
  for (const Projection projection : {Projection::kPerspective, Projection::kOrthographic}) {
    for (const double distance : {50.0, 300.0, 5000.0}) {
      Camera camera = MakeCamera();
      camera.projection = projection;
      camera.distance_mm = distance;
      camera.elevation_degrees = 0;
      camera.azimuth_degrees = 0;
      const double length = HandleLength(camera, {}, kSize);
      const double pixels =
          (Seen(camera, {0, 0, 0}).y - Seen(camera, {0, 0, length}).y) * kSize.height;
      EXPECT_NEAR(pixels, 85, 0.5) << distance;
    }
  }
}

TEST(HandlesTest, FindsTheHandleUnderThePointer) {
  const Camera camera = MakeCamera();
  const double length = HandleLength(camera, kPivot, kSize);
  const auto lines = MakeHandles(ArrangeTool::kMove, camera, kFrame, length);
  const auto at = [&](const Vec3d& point, double beside = 0) {
    const ViewPoint place = Seen(camera, point);
    return HandleAt(lines, camera, kSize, place.x * kSize.width + beside, place.y * kSize.height);
  };
  EXPECT_EQ(at(kPivot + Vec3d{length * 0.8, 0, 0}), Handle::kX);
  EXPECT_EQ(at(kPivot + Vec3d{0, length * 0.8, 0}), Handle::kY);
  EXPECT_EQ(at(kPivot + Vec3d{0, 0, length * 0.8}, 5), Handle::kZ);
  EXPECT_EQ(at(kPivot + Vec3d{0.45, 0.45, 0} * length), Handle::kPlate);
  EXPECT_EQ(at(kPivot + Vec3d{0, 0, length * 0.8}, 30), std::nullopt);
  // Behind the camera.
  EXPECT_FALSE(HandleAt(MakeHandles(ArrangeTool::kMove, camera,
                                    Matrix4::Translation(camera.Position() * 2), 1),
                        camera, kSize, 400, 300)
                   .has_value());
}

// Seen from the front, the ring around X lies on the arrow along Z.
TEST(HandlesTest, OfTwoInOnePlaceTheFirstIsFound) {
  Camera camera = MakeCamera();
  camera.target = kPivot;
  camera.azimuth_degrees = 0;
  camera.elevation_degrees = 0;
  const double length = HandleLength(camera, kPivot, kSize);
  std::vector<HandleLine> lines =
      MakeHandles(ArrangeTool::kMove, camera, Matrix4::Translation(kPivot), length);
  std::erase_if(lines, [](const HandleLine& line) { return line.handle != Handle::kZ; });
  for (const HandleLine& line :
       MakeHandles(ArrangeTool::kRotate, camera, Matrix4::Translation(kPivot), length)) {
    if (line.handle == Handle::kX) {
      lines.push_back(line);
    }
  }
  // Above that is the ring's letter.
  for (int i = 1; i < 60; ++i) {
    const ViewPoint place = Seen(camera, kPivot + Vec3d{0, 0, length * i / 100});
    for (const double beside : {-5.0, 0.0, 0.3, 5.0}) {
      EXPECT_EQ(
          HandleAt(lines, camera, kSize, place.x * kSize.width + beside, place.y * kSize.height),
          Handle::kZ)
          << i << " " << beside;
    }
  }
}

TEST(HandlesTest, WhatIsMovedStaysUnderThePointer) {
  for (const Projection projection : {Projection::kPerspective, Projection::kOrthographic}) {
    Camera camera = MakeCamera();
    camera.projection = projection;
    const double length = HandleLength(camera, kPivot, kSize);
    for (const auto& [handle, movement] :
         {std::pair(Handle::kX, Vec3d{12.3, 0, 0}), std::pair(Handle::kY, Vec3d{0, -7.7, 0}),
          std::pair(Handle::kZ, Vec3d{0, 0, 5.5}), std::pair(Handle::kPlate, Vec3d{4, -9, 0})}) {
      HandleDrag drag(ArrangeTool::kMove, handle, kFrame, length, RayTo(camera, kPivot));
      drag.MoveTo(RayTo(camera, kPivot + movement), {});
      EXPECT_NEAR(Length(drag.movement() - movement), 0, 1e-6);
      const Vec3d moved = InWorld(drag.Change(true)).TransformPoint({1, 2, 3});
      EXPECT_NEAR(Length(moved - (Vec3d{1, 2, 3} + movement)), 0, 1e-6);
    }
  }
}

TEST(HandlesTest, SnapsToSteps) {
  const Camera camera = MakeCamera();
  const double length = HandleLength(camera, kPivot, kSize);
  HandleDrag move(ArrangeTool::kMove, Handle::kX, kFrame, length, RayTo(camera, kPivot));
  move.MoveTo(RayTo(camera, kPivot + Vec3d{12.3, 0, 0}), {.distance_mm = 5});
  EXPECT_DOUBLE_EQ(move.movement().x, 10);

  const auto on_ring = [&](double degrees) {
    return RayTo(
        camera,
        RotationAround(Axis::kZ, degrees, kPivot).TransformPoint(kPivot + Vec3d{length, 0, 0}));
  };
  HandleDrag turn(ArrangeTool::kRotate, Handle::kZ, kFrame, length, on_ring(10));
  turn.MoveTo(on_ring(50), {});
  EXPECT_NEAR(turn.angle(), 40, 1e-6);
  turn.MoveTo(on_ring(50), {.angle_degrees = 15});
  EXPECT_DOUBLE_EQ(turn.angle(), 45);
  turn.MoveTo(on_ring(-80), {});
  EXPECT_NEAR(turn.angle(), -90, 1e-6);
}

TEST(HandlesTest, ARingThatIsSeenFromTheSideStillTurns) {
  Camera camera = MakeCamera();
  camera.elevation_degrees = 0;
  camera.azimuth_degrees = 0;
  const double length = 40;
  // The nearest point of the ring around z, then to the right, which is counterclockwise.
  HandleDrag drag(ArrangeTool::kRotate, Handle::kZ, {}, length, RayTo(camera, {0, -length, 0}));
  drag.MoveTo(RayTo(camera, {length / 2, -length, 0}), {});
  EXPECT_NEAR(drag.angle(), 0.5 * 180 / 3.14159265, 0.01);
}

TEST(HandlesTest, ScalesOneAxisOrAll) {
  const Camera camera = MakeCamera();
  const double length = HandleLength(camera, kPivot, kSize);
  const Vec3d tip = kPivot + Vec3d{length, 0, 0};
  HandleDrag drag(ArrangeTool::kScale, Handle::kX, kFrame, length, RayTo(camera, tip));
  drag.MoveTo(RayTo(camera, tip + Vec3d{length / 2, 0, 0}), {});
  EXPECT_NEAR(drag.factor(), 1.5, 1e-6);
  const Vec3d corner = kPivot + Vec3d{2, 2, 2};
  EXPECT_NEAR(
      Length(InWorld(drag.Change(false)).TransformPoint(corner) - (kPivot + Vec3d{3, 2, 2})), 0,
      1e-5);
  EXPECT_NEAR(Length(InWorld(drag.Change(true)).TransformPoint(corner) - (kPivot + Vec3d{3, 3, 3})),
              0, 1e-5);
  // Never turns inside out, however far the pointer goes.
  drag.MoveTo(RayTo(camera, kPivot - Vec3d{length * 2, 0, 0}), {});
  EXPECT_GT(drag.factor(), 0);
}

TEST(HandlesTest, FollowTheAxesOfTheFrame) {
  const Camera camera = MakeCamera();
  const Matrix4 frame = RotationAround(Axis::kZ, 90, kPivot) * kFrame;
  HandleDrag drag(ArrangeTool::kMove, Handle::kX, frame, 40, RayTo(camera, kPivot));
  drag.MoveTo(RayTo(camera, kPivot + Vec3d{0, 8, 0}), {});
  EXPECT_NEAR(Length(drag.movement() - Vec3d{8, 0, 0}), 0, 1e-6);
  HandleDrag flat(ArrangeTool::kMove, Handle::kPlate, frame, 40, RayTo(camera, kPivot));
  flat.MoveTo(RayTo(camera, kPivot + Vec3d{-3, 8, 0}), {});
  EXPECT_NEAR(Length(flat.movement() - Vec3d{8, 3, 0}), 0, 1e-6);
}

TEST(HandlesTest, NothingChangesWhereThePointerCannotBeFollowed) {
  Camera camera = MakeCamera();
  camera.elevation_degrees = 5;
  const double length = HandleLength(camera, {}, kSize);
  HandleDrag drag(ArrangeTool::kMove, Handle::kPlate, {}, length, RayTo(camera, {1, 1, 0}));
  drag.MoveTo(RayTo(camera, {5, 5, 0}), {});
  const Vec3d before = drag.movement();
  // Above the horizon.
  drag.MoveTo(camera.RayThrough(0.5, 0, kSize.aspect_ratio()), {});
  EXPECT_EQ(drag.movement(), before);

  // An axis that points at the viewer.
  camera.elevation_degrees = 0;
  camera.azimuth_degrees = 0;
  HandleDrag end_on(ArrangeTool::kMove, Handle::kY, {}, length, RayTo(camera, {0, 0, 0}));
  end_on.MoveTo(camera.RayThrough(0.5, 0.5, kSize.aspect_ratio()), {});
  EXPECT_EQ(end_on.movement(), Vec3d{});
}

TEST(HandlesTest, SnapsTheNearestEdgeOrMiddleToTheGrid) {
  EXPECT_DOUBLE_EQ(SnappedToGrid(3, 11, 0, 0, 10), -1);      // The upper edge.
  EXPECT_DOUBLE_EQ(SnappedToGrid(3, 11, 7.5, 0, 10), 7);     // The lower edge.
  EXPECT_DOUBLE_EQ(SnappedToGrid(3, 11, 3.2, 0, 10), 3);     // The middle.
  EXPECT_NEAR(SnappedToGrid(3, 11, 1.8, 2, 10), 1, 1e-9);    // To the line at 12.
  EXPECT_DOUBLE_EQ(SnappedToGrid(3, 11, 1.25, 0, 0), 1.25);  // Without a grid.
}

TEST(HandlesTest, MovesToTheLinesOfAGrid) {
  const Camera camera = MakeCamera();
  const Snapping snapping{.grid = Snapping::Grid{{{17, 26, 5}, {24, 35, 15}}, {0, 0, 0}, 10}};
  HandleDrag drag(ArrangeTool::kMove, Handle::kPlate, kFrame, 50, RayTo(camera, kPivot));
  drag.MoveTo(RayTo(camera, kPivot + Vec3d{5.6, 13.7, 0}), snapping);
  EXPECT_NEAR(drag.movement().x, 6, 1e-6);   // 24 to 30.
  EXPECT_NEAR(drag.movement().y, 14, 1e-6);  // 26 to 40.
  EXPECT_DOUBLE_EQ(drag.movement().z, 0);

  HandleDrag up(ArrangeTool::kMove, Handle::kZ, kFrame, 50, RayTo(camera, kPivot));
  up.MoveTo(RayTo(camera, kPivot + Vec3d{0, 0, 4.6}), snapping);
  EXPECT_NEAR(up.movement().z, 5, 1e-6);
  EXPECT_DOUBLE_EQ(up.movement().x, 0);
}

}  // namespace
}  // namespace mulciber
