#include "core/geometry/move_face.h"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>
#include <utility>

#include "core/geometry/boolean.h"
#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

// The first triangle that looks in this direction and has its middle in this plane.
std::size_t FaceAt(const Mesh& mesh, const Vec3d& outward, double height) {
  for (std::size_t i = 0; i < mesh.triangles().size(); ++i) {
    const Triangle& t = mesh.triangles()[i];
    const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
    const Vec3d b = ToDouble(mesh.vertices()[t[1]]);
    const Vec3d c = ToDouble(mesh.vertices()[t[2]]);
    const Vec3d normal = Normalized(Cross(b - a, c - a));
    if (Dot(normal, outward) > 0.999 && std::abs(Dot(a, outward) - height) < 1e-3) {
      return i;
    }
  }
  ADD_FAILURE() << "no such face";
  return 0;
}

MeshPtr Combined(const MeshPtr& first, const MeshPtr& second, BooleanOperation operation) {
  return std::get<BooleanResult>(Combine(*first, *second, operation)).mesh;
}

MeshPtr At(const MeshPtr& mesh, const Vec3d& offset) {
  std::vector<Vec3f> vertices;
  for (const Vec3f& v : mesh->vertices()) {
    vertices.push_back(ToFloat(ToDouble(v) + offset));
  }
  return std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {mesh->triangles().begin(), mesh->triangles().end()}));
}

MeshPtr WithoutBox(const MeshPtr& mesh, const Vec3d& size, const Vec3d& offset) {
  return Combined(mesh, At(MakeBox(size), offset), BooleanOperation::kSubtract);
}

// Checks the result, and gives its volume.
double Moved(const MeshPtr& mesh, const Vec3d& outward, double height, double distance,
             bool keeps_triangles = true, const Matrix4& world = {}) {
  SolidProgress progress;
  const auto result = MoveFace(mesh, world, FaceAt(*mesh, outward, height), distance, progress);
  if (const auto* error = std::get_if<MoveFaceError>(&result)) {
    ADD_FAILURE() << "error " << static_cast<int>(*error);
    return 0;
  }
  const auto& moved = std::get<MovedFace>(result);
  EXPECT_EQ(moved.has_same_triangles, keeps_triangles);
  EXPECT_EQ(moved.mesh.origins.size(), moved.mesh.mesh->triangles().size());
  EXPECT_TRUE(CheckMesh(*moved.mesh.mesh).is_solid());
  EXPECT_TRUE(FindCrossings(*moved.mesh.mesh)->lines.empty());
  return SolidVolume(*moved.mesh.mesh).value_or(0);
}

std::optional<MoveFaceError> ErrorOf(const MeshPtr& mesh, const Vec3d& outward, double height,
                                     double distance) {
  SolidProgress progress;
  const auto result = MoveFace(mesh, {}, FaceAt(*mesh, outward, height), distance, progress);
  const auto* error = std::get_if<MoveFaceError>(&result);
  return error == nullptr ? std::nullopt : std::optional(*error);
}

constexpr Vec3d kUp{0, 0, 1};
constexpr Vec3d kDown{0, 0, -1};

// 20 wide below, 10 above, and 10 high.
MeshPtr Frustum() {
  std::vector<Vec3f> vertices = {{-10, -10, 0}, {10, -10, 0}, {10, 10, 0}, {-10, 10, 0},
                                 {-5, -5, 10},  {5, -5, 10},  {5, 5, 10},  {-5, 5, 10}};
  const MeshPtr box = MakeBox({1, 1, 1});
  return std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {box->triangles().begin(), box->triangles().end()}));
}

TEST(MoveFaceTest, AFlatFaceEndsAtItsEdges) {
  const MeshPtr box = MakeBox({10, 10, 10});
  EXPECT_EQ(FlatFaceAt(*box, {}, FaceAt(*box, kUp, 10)).size(), 2U);
  EXPECT_TRUE(FlatFaceAt(*box, {}, 1000).empty());
}

TEST(MoveFaceTest, ABoxGrowsAndShrinks) {
  const MeshPtr box = MakeBox({10, 10, 10});
  EXPECT_NEAR(Moved(box, kUp, 10, 2.5), 1250, 1e-3);
  EXPECT_NEAR(Moved(box, kUp, 10, -2.5), 750, 1e-3);
  EXPECT_NEAR(Moved(box, kDown, 0, 2.5), 1250, 1e-3);
  EXPECT_NEAR(Moved(box, {1, 0, 0}, 5, 100), 11000, 1e-2);
}

TEST(MoveFaceTest, SlantedSidesKeepTheirSlope) {
  const auto volume = [](double low, double high, double height) {
    return height / 3 * (low * low + low * high + high * high);
  };
  EXPECT_NEAR(Moved(Frustum(), kUp, 10, 4), volume(20, 6, 14), 1e-2);
  EXPECT_NEAR(Moved(Frustum(), kUp, 10, -4), volume(20, 14, 6), 1e-2);
  EXPECT_NEAR(Moved(Frustum(), kDown, 0, 4), volume(24, 10, 14), 1e-2);
  EXPECT_EQ(ErrorOf(Frustum(), kUp, 10, 11), MoveFaceError::kTooFar);
}

TEST(MoveFaceTest, DistancesAreThoseInTheWorld) {
  // Twice as wide, turned over, and three times as high.
  Matrix4 world = Matrix4::Translation({100, 50, 7});
  world.at(0, 0) = -2;
  world.at(2, 2) = 3;
  EXPECT_NEAR(Moved(MakeBox({10, 10, 10}), kUp, 10, 6, true, world), 1200, 1e-2);
  EXPECT_NEAR(Moved(MakeBox({10, 10, 10}), {1, 0, 0}, 5, 6, true, world), 1300, 1e-2);
}

TEST(MoveFaceTest, HolesGoAlong) {
  const MeshPtr plate = WithoutBox(MakeBox({10, 10, 10}), {4, 4, 30}, {0, 0, -5});
  EXPECT_NEAR(Moved(plate, kUp, 10, 5), 84 * 15, 1e-2);
  EXPECT_NEAR(Moved(plate, kUp, 10, -5), 84 * 5, 1e-2);
  // A wall of the hole itself.
  EXPECT_NEAR(Moved(plate, {1, 0, 0}, -2, -1), 840 - 40, 1e-2);
}

TEST(MoveFaceTest, RoundSidesFollow) {
  const MeshPtr cylinder =
      MakePrimitive({.shape = PrimitiveShape::kCylinder, .size = {20, 20, 10}, .sides = 64});
  const double before = SolidVolume(*cylinder).value_or(0);
  EXPECT_NEAR(Moved(cylinder, kUp, 10, 5), before * 1.5, before * 1e-5);
  EXPECT_NEAR(Moved(cylinder, kUp, 10, -5), before * 0.5, before * 1e-5);
}

TEST(MoveFaceTest, APocketCanBecomeAHole) {
  const MeshPtr box = WithoutBox(MakeBox({10, 10, 10}), {4, 4, 10}, {0, 0, 5});
  EXPECT_NEAR(Moved(box, kUp, 5, -2), 1000 - 16 * 7, 1e-2);
  EXPECT_NEAR(Moved(box, kUp, 5, -8, false), 840, 0.1);
  // Up to where it was cut in, and then beyond.
  EXPECT_NEAR(Moved(box, kUp, 5, 3), 1000 - 16 * 2, 1e-2);
  EXPECT_NEAR(Moved(box, kUp, 5, 7, false), 1000 + 16 * 2, 0.1);
}

TEST(MoveFaceTest, NothingIsLeftOfAHoleThatEndsBefore) {
  // Pushed in past the end of the hole, it is a plain box.
  const MeshPtr box = WithoutBox(MakeBox({10, 10, 10}), {4, 4, 10}, {0, 0, 7});
  EXPECT_NEAR(Moved(box, kUp, 10, -6, false), 400, 0.1);
  // The same for something that stands on it, when it is pulled out.
  const MeshPtr knob =
      Combined(MakeBox({10, 10, 10}), At(MakeBox({4, 4, 4}), {0, 0, 9}), BooleanOperation::kMerge);
  EXPECT_NEAR(Moved(knob, kUp, 10, 2), 1200 + 16, 1e-2);
  EXPECT_NEAR(Moved(knob, kUp, 10, 6, false), 1600, 0.1);
}

TEST(MoveFaceTest, SpacesInsideArentLeftBehind) {
  const MeshPtr hollow = WithoutBox(MakeBox({10, 10, 10}), {4, 4, 2}, {0, 0, 6});
  EXPECT_NEAR(Moved(hollow, kUp, 10, -1), 900 - 32, 1e-2);
  EXPECT_NEAR(Moved(hollow, kUp, 10, -5, false), 500, 0.1);
}

TEST(MoveFaceTest, BecomesOneWithWhatIsInTheWay) {
  // A U, whose left arm is pulled over to the right one and beyond.
  const MeshPtr shape = WithoutBox(MakeBox({30, 10, 20}), {10, 20, 20}, {0, 0, 10});
  // Some triangles beside it would turn over, so this adds material too.
  EXPECT_NEAR(Moved(shape, {1, 0, 0}, -5, 4, false), 6000 - 600, 0.1);
  EXPECT_NEAR(Moved(shape, {1, 0, 0}, -5, 12, false), 6000, 0.5);
}

TEST(MoveFaceTest, SidesThatAreNearlyFlatArentFollowed) {
  // Sides that rise by 1 on 5.
  std::vector<Vec3f> vertices = {{-10, -10, 0}, {10, -10, 0}, {10, 10, 0}, {-10, 10, 0},
                                 {-5, -5, 1},   {5, -5, 1},   {5, 5, 1},   {-5, 5, 1}};
  const MeshPtr box = MakeBox({1, 1, 1});
  const MeshPtr low = std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {box->triangles().begin(), box->triangles().end()}));
  const double before = SolidVolume(*low).value_or(0);
  EXPECT_NEAR(Moved(low, kUp, 1, 5, false), before + 500, 0.1);
}

TEST(MoveFaceTest, CornersInTheMiddleOfAnEdgeGoAlong) {
  // A round hole through the tip leaves such corners. Its ridges meet the edges of the pyramid.
  const MeshPtr pyramid = MakePrimitive({.shape = PrimitiveShape::kPyramid, .size = {20, 20, 20}});
  const MeshPtr hole = At(
      MakePrimitive({.shape = PrimitiveShape::kCylinder, .size = {10, 10, 30}, .sides = 64}), {});
  const MeshPtr mesh = Combined(pyramid, hole, BooleanOperation::kSubtract);
  const Vec3d front = Normalized({0, -2, 1});
  const std::size_t face = FaceAt(*mesh, front, Dot({0, -10, 0}, front));
  const double before = SolidVolume(*mesh).value_or(0);
  double last = 0;
  for (const double distance : {-2.0, -0.5, 0.2}) {
    SolidProgress progress;
    const auto result = MoveFace(mesh, {}, face, distance, progress);
    ASSERT_TRUE(std::holds_alternative<MovedFace>(result)) << distance;
    const Mesh& moved = *std::get<MovedFace>(result).mesh.mesh;
    EXPECT_TRUE(CheckMesh(moved).is_solid());
    const double volume = SolidVolume(moved).value_or(0);
    EXPECT_EQ(volume > before, distance > 0);
    EXPECT_GT(volume, last);
    last = volume;
  }
}

TEST(MoveFaceTest, SaysWhyItCannot) {
  const MeshPtr box = MakeBox({10, 10, 10});
  EXPECT_EQ(ErrorOf(box, kUp, 10, -10.5), MoveFaceError::kNothingLeft);
  std::vector<Triangle> triangles(box->triangles().begin(), box->triangles().end());
  triangles.pop_back();
  const MeshPtr open = std::get<MeshPtr>(
      Mesh::Create({box->vertices().begin(), box->vertices().end()}, std::move(triangles)));
  EXPECT_EQ(ErrorOf(open, kUp, 10, 1), MoveFaceError::kNotSolid);
  SolidProgress progress;
  progress.Cancel();
  const auto canceled = MoveFace(box, {}, 0, 1, progress);
  EXPECT_EQ(std::get<MoveFaceError>(canceled), MoveFaceError::kCanceled);
}

}  // namespace
}  // namespace mulciber
