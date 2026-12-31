#include "core/view/camera.h"

#include <gtest/gtest.h>

#include <cmath>

#include "core/geometry/primitives.h"
#include "core/view/pick.h"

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

constexpr Vec3d kAnchor{20, 30, 10};

Camera Tilted() {
  Camera camera;
  camera.target = {5, 6, 7};
  camera.distance_mm = 200;
  return camera;
}

TEST(CameraTest, RayGoesThroughThePointThatIsSeenThere) {
  const Camera camera = Tilted();
  const Vec3d seen = Project(camera, 1.5, 100, kAnchor);
  const Ray ray = camera.RayThrough((seen.x + 1) / 2, (1 - seen.y) / 2, 1.5);
  const Vec3d to_anchor = kAnchor - ray.origin;
  EXPECT_NEAR(Length(Cross(to_anchor, ray.direction)), 0, 1e-9);
  EXPECT_GT(Dot(to_anchor, ray.direction), 0);
}

TEST(CameraTest, OrbitAndZoomKeepTheAnchorWhereItIsSeen) {
  Camera camera = Tilted();
  const Vec3d before = Project(camera, 1.5, 100, kAnchor);
  camera.Orbit(25, -10, kAnchor);
  camera.Zoom(1.7, kAnchor);
  const Vec3d after = Project(camera, 1.5, 100, kAnchor);
  EXPECT_NEAR(after.x, before.x, 1e-9);
  EXPECT_NEAR(after.y, before.y, 1e-9);
  EXPECT_NEAR(camera.distance_mm, 200 / 1.7, 1e-9);
}

TEST(CameraTest, PanMovesTheAnchorWithThePointer) {
  Camera camera = Tilted();
  const Vec3d before = Project(camera, 1.5, 100, kAnchor);
  camera.Pan(0.25, 0.1, 1.5, kAnchor);
  const Vec3d after = Project(camera, 1.5, 100, kAnchor);
  // Clip space is 2 wide, and its y goes up.
  EXPECT_NEAR(after.x - before.x, 0.5, 1e-9);
  EXPECT_NEAR(after.y - before.y, -0.2, 1e-9);
}

TEST(CameraTest, OrbitStopsAtTheTop) {
  Camera camera;
  camera.Orbit(0, 500, camera.target);
  EXPECT_EQ(camera.elevation_degrees, 90);
}

Camera Orthographic() {
  Camera camera = Tilted();
  camera.projection = Projection::kOrthographic;
  return camera;
}

// Where a point lands in an orthographic view, from the matrix and from Seen(), which must agree.
ViewPoint SeenOrthographic(const Camera& camera, const Vec3d& point) {
  const Vec3d in_view = camera.ViewMatrix().TransformPoint(point);
  const Vec3d clip = camera.ProjectionMatrix(1.5, 300).TransformPoint(in_view);
  EXPECT_LE(std::abs(clip.z), 1);
  const ViewPoint seen = camera.Seen(in_view, 1.5).value_or(ViewPoint{-1, -1});
  EXPECT_NEAR(seen.x, (clip.x + 1) / 2, 1e-9);
  EXPECT_NEAR(seen.y, (1 - clip.y) / 2, 1e-9);
  return seen;
}

TEST(CameraTest, OrthographicShowsTheTargetPlaneAsLargeAsPerspective) {
  const Camera camera = Orthographic();
  const Camera perspective = Tilted();
  // To the right, in the plane of the target.
  const Matrix4 world = camera.ViewMatrix().Inverse().value_or(Matrix4());
  const Vec3d beside = camera.target + world.TransformVector({30, 0, 0});
  const ViewPoint seen = SeenOrthographic(camera, beside);
  EXPECT_NEAR(2 * seen.x - 1, Project(perspective, 1.5, 100, beside).x, 1e-9);
  // Farther away, but not smaller.
  const ViewPoint far = SeenOrthographic(camera, beside + world.TransformVector({0, 0, -90}));
  EXPECT_NEAR(far.x, seen.x, 1e-9);
  // Nearer than where the camera would be, and still seen.
  const ViewPoint near = SeenOrthographic(camera, beside + world.TransformVector({0, 0, 250}));
  EXPECT_NEAR(near.x, seen.x, 1e-9);
}

TEST(CameraTest, OrthographicMovementsKeepTheAnchorUnderThePointer) {
  Camera camera = Orthographic();
  const ViewPoint before = SeenOrthographic(camera, kAnchor);
  const Ray ray = camera.RayThrough(before.x, before.y, 1.5);
  EXPECT_NEAR(Length(Cross(kAnchor - ray.origin, ray.direction)), 0, 1e-6);
  EXPECT_GT(Dot(kAnchor - ray.origin, ray.direction), 0);

  camera.Orbit(25, -10, kAnchor);
  camera.Zoom(1.7, kAnchor);
  ViewPoint after = SeenOrthographic(camera, kAnchor);
  EXPECT_NEAR(after.x, before.x, 1e-9);
  EXPECT_NEAR(after.y, before.y, 1e-9);
  camera.Pan(0.25, 0.1, 1.5, kAnchor);
  after = SeenOrthographic(camera, kAnchor);
  EXPECT_NEAR(after.x, before.x + 0.25, 1e-9);
  EXPECT_NEAR(after.y, before.y + 0.1, 1e-9);
}

TEST(CameraTest, OrthographicFitShowsTheWholeBox) {
  const Bounds bounds{{10, 20, 0}, {110, 60, 30}};
  Camera camera = Orthographic();
  camera.FitTo(bounds, 1.5);
  for (const Vec3d& corner :
       {bounds.minimum, bounds.maximum, Vec3d{10, 60, 30}, Vec3d{110, 20, 0}}) {
    const ViewPoint seen = SeenOrthographic(camera, corner);
    EXPECT_TRUE(seen.x >= 0 && seen.x <= 1 && seen.y >= 0 && seen.y <= 1);
  }
}

TEST(CameraTest, FindsThePointAtTheDepthOfTheTarget) {
  for (const Camera& camera : {Tilted(), Orthographic()}) {
    const Vec3d point = camera.AtTargetDepth(camera.RayThrough(0.8, 0.3, 1.5));
    const Vec3d in_view = camera.ViewMatrix().TransformPoint(point);
    EXPECT_NEAR(in_view.z, -camera.distance_mm, 1e-6);
    const ViewPoint seen = camera.Seen(in_view, 1.5).value_or(ViewPoint{});
    EXPECT_NEAR(seen.x, 0.8, 1e-9);
    EXPECT_NEAR(seen.y, 0.3, 1e-9);
  }
}

TEST(PickTest, FindsTheNearestSurfaceOfMovedAndScaledParts) {
  Scene scene;
  Part part;
  part.mesh = MakeBox({2, 2, 2});
  part.transform.at(2, 2) = 5;  // 10 mm high.
  scene.objects.push_back({ObjectId{1}, "A", {part}, {{0, Matrix4::Translation({50, 50, 0})}}});
  const Ray down{{50.5, 50.5, 100}, {0, 0, -1}};
  const auto point = Pick(scene, down);
  ASSERT_TRUE(point.has_value());
  ExpectNear(point.value_or(PickHit{}).point, {50.5, 50.5, 10});
  EXPECT_FALSE(Pick(scene, {{0, 0, 100}, {0, 0, -1}}).has_value());
  EXPECT_FALSE(Pick(scene, {{50.5, 50.5, 100}, {0, 0, 1}}).has_value());
}

TEST(PickTest, NormalPointsAtTheViewerAlsoOnMirroredObjects) {
  for (const double side : {1.0, -1.0}) {
    Scene scene;
    Part part;
    part.mesh = MakeBox({2, 2, 2});
    part.transform.at(0, 0) = side;
    scene.objects.push_back({ObjectId{1}, "A", {part}, {{}}});
    const auto from_above = Pick(scene, {{0.5, 0.2, 100}, {0, 0, -1}});
    ExpectNear(from_above.value_or(PickHit{}).normal, {0, 0, 1});
    const auto from_right = Pick(scene, {{100, 0.2, 1.1}, {-1, 0, 0}});
    ExpectNear(from_right.value_or(PickHit{}).normal, {1, 0, 0});
  }
}

TEST(PickTest, TellsWhichCopyWasHit) {
  Scene scene;
  Part part;
  part.mesh = MakeBox({2, 2, 2});
  scene.objects.push_back({ObjectId{7}, "A", {part}, {{}, {0, Matrix4::Translation({50, 0, 0})}}});
  const auto hit = Pick(scene, {{50.5, 0.5, 100}, {0, 0, -1}});
  ASSERT_TRUE(hit.has_value());
  EXPECT_EQ(hit.value_or(PickHit{}).instance, (InstanceId{ObjectId{7}, 1}));
}

TEST(PickTest, CutTakesAwayWhatIsOnItsSide) {
  Scene scene;
  Part part;
  part.mesh = MakeBox({10, 10, 10});
  // One that stands in the other, and one that is cut away completely.
  Part inner;
  inner.mesh = MakeBox({2, 2, 6});
  scene.objects.push_back({ObjectId{1}, "A", {part}, {{}}});
  scene.objects.push_back({ObjectId{2}, "B", {inner}, {{0, Matrix4::Translation({0, 0, 3})}}});
  scene.objects.push_back({ObjectId{3}, "C", {part}, {{0, Matrix4::Translation({0, 0, 20})}}});
  const Cut cut{{0, 0, 4}, {0, 0, 1}};

  // Inside the solid, the cut is what is seen.
  const PickHit filled = Pick(scene, {{4, 1, 100}, {0, 0, -1}}, {}, cut).value_or(PickHit{});
  EXPECT_TRUE(filled.is_on_cut);
  EXPECT_EQ(filled.instance.object, ObjectId{1});
  ExpectNear(filled.point, {4, 1, 4});
  ExpectNear(filled.normal, {0, 0, 1});
  // From below it is in the way of nothing.
  const PickHit bottom = Pick(scene, {{4, 1, -100}, {0, 0, 1}}, {}, cut).value_or(PickHit{});
  EXPECT_FALSE(bottom.is_on_cut);
  ExpectNear(bottom.point, {4, 1, 0});
  // From the side, there is nothing above it.
  EXPECT_FALSE(Pick(scene, {{4, -100, 5}, {0, 1, 0}}, {}, cut).has_value());
  EXPECT_TRUE(Pick(scene, {{4, -100, 3}, {0, 1, 0}}, {}, cut).has_value());
  // Without what is around it, the inner one is cut too.
  const PickHit inside =
      Pick(scene, {{0.5, 0.2, 100}, {0, 0, -1}}, {{ObjectId{1}, 0}}, cut).value_or(PickHit{});
  EXPECT_TRUE(inside.is_on_cut);
  EXPECT_EQ(inside.instance.object, ObjectId{2});
}

TEST(TiltedPlaneTest, KeepsItsArrowThroughAFrame) {
  for (const Vec3d& arrow :
       {Vec3d{0, 0, 1}, Vec3d{0, -1, 0}, Vec3d{1, 0, 0}, Vec3d{0.6, 0, -0.8}, Vec3d{0, 0.6, 0.8}}) {
    TiltedPlane plane{.point = {1, 2, 3}};
    plane.SetArrow(arrow);
    ExpectNear(plane.Arrow(), arrow);
    TiltedPlane copy;
    copy.SetFrame(plane.Frame());
    ExpectNear(copy.Arrow(), arrow);
    ExpectNear(copy.point, {1, 2, 3});
    for (const Vec3d& corner : plane.OutlineAround({{0, 0, 0}, {10, 10, 10}})) {
      EXPECT_NEAR(Dot(corner - plane.point, arrow), 0, 1e-9);
    }
  }
}

TEST(PickTest, FindsOnlyWhatIsCompletelyInsideABox) {
  Scene scene;
  Part part;
  part.mesh = MakeBox({2, 2, 2});
  scene.objects.push_back(
      {ObjectId{7}, "A", {part}, {{}, {0, Matrix4::Translation({1000, 0, 0})}}});
  Camera camera;
  camera.FitTo(scene.WorldBounds(scene.objects[0], scene.objects[0].instances[0]), 1);
  EXPECT_EQ(FindInside(scene, camera, 1, {}), (Selection{{ObjectId{7}, 0}}));
  EXPECT_TRUE(FindInside(scene, camera, 1, {0, 0, 0.5, 1}).empty());
}

TEST(CameraTest, TheTargetIsNeverCutOffHoweverFarTheRestReaches) {
  Camera camera;
  for (const double distance : {0.1, 1.0, 300.0}) {
    camera.distance_mm = distance;
    for (const double radius : {distance, 6000.0, 1e7}) {
      const Matrix4 projection = camera.ProjectionMatrix(1.5, radius);
      for (const double depth : {distance / 2, distance, distance * 1.5}) {
        const double z = projection.at(2, 2) * -depth + projection.at(2, 3);
        EXPECT_LE(std::abs(z / depth), 1) << distance << " " << radius << " " << depth;
      }
    }
  }
}

TEST(CameraTest, TurnsOnlyIfASurfaceWouldBeSeenFromBehind) {
  const Camera before;
  Camera camera = before;
  camera.TurnToSee({});
  camera.TurnToSee((camera.Position() - camera.target) * 3);
  EXPECT_EQ(camera, before);
  for (const Vec3d& facing : {Vec3d{0, 0, -5}, Vec3d{0, 1, 0}, Vec3d{-2, 0, 0}, Vec3d{0, 1, -1}}) {
    camera = before;
    camera.TurnToSee(facing);
    const Vec3d way = Normalized(camera.Position() - camera.target);
    EXPECT_GT(Dot(way, Normalized(facing)), 0.7);
  }
}

}  // namespace
}  // namespace mulciber
