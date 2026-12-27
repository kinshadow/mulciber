#include "core/geometry/plane_section.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/split_view.h"
#include "core/geometry/primitives.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

constexpr ObjectId kId{1};

using Lines = std::vector<std::array<Vec3d, 2>>;

double LengthOf(const Lines& lines) {
  double result = 0;
  for (const auto& [from, to] : lines) {
    result += Length(to - from);
  }
  return result;
}

// True if as many lines begin or end at each point as a closed outline has.
bool IsClosed(const Lines& lines) {
  std::map<std::tuple<double, double, double>, int> ends;
  for (const auto& line : lines) {
    for (const Vec3d& end : line) {
      ++ends[{end.x, end.y, end.z}];
    }
  }
  return std::ranges::all_of(ends, [](const auto& entry) { return entry.second % 2 == 0; });
}

Scene SceneWith(const MeshPtr& mesh, const Matrix4& transform = {}) {
  Scene scene;
  Object object;
  object.id = kId;
  Part part;
  part.mesh = mesh;
  object.parts.push_back(part);
  object.instances = {{0, transform}};
  scene.objects.push_back(object);
  return scene;
}

TEST(PlaneSectionTest, GoesAroundABox) {
  const MeshPtr box = BoxShape({0, 0, 0}, {10, 20, 30}).ToMesh();
  const MeshPlane plane{{0, 0, 1}, 12};
  const Lines lines = SectionLines(*box, plane);
  EXPECT_EQ(lines.size(), 8U);
  EXPECT_NEAR(LengthOf(lines), 60, 1e-6);
  EXPECT_TRUE(IsClosed(lines));
  EXPECT_TRUE(SidesOf(*box, plane).is_cut());
}

TEST(PlaneSectionTest, IsClosedAtEveryAngle) {
  const MeshPtr ball = MakeSphere(10, 48, 24);  // Stands at height 0.
  for (int i = 0; i < 40; ++i) {
    const Vec3d normal =
        Normalized({std::sin(i * 1.3), std::cos(i * 0.7), std::sin(i * 2.1) + 0.2});
    const double height = i % 9 - 4.0;
    const Lines lines = SectionLines(*ball, {normal, height + normal.z * 10});
    EXPECT_TRUE(IsClosed(lines)) << i;
    const double circle = 2 * 3.14159265 * std::sqrt(100 - height * height);
    EXPECT_NEAR(LengthOf(lines), circle, circle * 0.02) << i;
  }
}

TEST(PlaneSectionTest, AFaceOnThePlaneIsOnlyTouched) {
  const MeshPtr box = BoxShape({0, 0, 0}, {10, 20, 30}).ToMesh();
  EXPECT_FALSE(SidesOf(*box, {{0, 0, 1}, 30}).is_cut());
  EXPECT_FALSE(SidesOf(*box, {{0, 0, 1}, 0}).is_cut());
  // Once around it, not twice.
  EXPECT_NEAR(LengthOf(SectionLines(*box, {{0, 0, 1}, 30})), 60, 1e-6);
  EXPECT_TRUE(SectionLines(*box, {{0, 0, 1}, 0}).empty());
}

TEST(SplitViewTest, FollowsHowTheObjectIsPlaced) {
  const Matrix4 placed = Matrix4::Translation({50, 60, 70}) * RotationAround(Axis::kY, 30, {}) *
                         ScalingAround({-3, 1, 2}, {});
  const Vec3d normal = Normalized({1, 2, 0.5});
  const Scene scene = SceneWith(MakeSphere(10, 48, 24), placed);
  const SplitView view = FindSplit(scene, {{kId, 0}}, {52, 61, 72}, normal);
  EXPECT_EQ(view.cut.size(), 1U);
  EXPECT_FALSE(view.lines.empty());
  for (const auto& line : view.lines) {
    for (const Vec3d& end : line) {
      EXPECT_NEAR(Dot(end - Vec3d{52, 61, 72}, normal), 0, 1e-4);
    }
  }
}

TEST(SplitViewTest, LeavesOutWhatThePlaneMisses) {
  Scene scene = SceneWith(BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh());
  scene.objects[0].instances.push_back({0, Matrix4::Translation({30, 0, 40})});
  const Selection both = {{kId, 0}, {kId, 1}};
  EXPECT_EQ(FindSplit(scene, both, {0, 0, 5}, {0, 0, 1}).cut, Selection({{kId, 0}}));
  EXPECT_TRUE(FindSplit(scene, both, {0, 0, 25}, {0, 0, 1}).lines.empty());
  // Parts on both sides are separated, even if the plane goes through none.
  scene.objects[0].parts.push_back(scene.objects[0].parts[0]);
  scene.objects[0].parts[1].transform = Matrix4::Translation({0, 0, 15});
  const SplitView between = FindSplit(scene, both, {0, 0, 12}, {0, 0, 1});
  EXPECT_EQ(between.cut.size(), 1U);
  EXPECT_TRUE(between.lines.empty());
}

// It runs each time the plane is dragged a little (BO15).
TEST(SplitViewTest, IsFastWithAMillionTriangles) {
  const Scene scene = SceneWith(MakeSphere(50, 1000, 501));
  ASSERT_GE(scene.objects[0].parts[0].mesh->triangles().size(), 1'000'000U);
  double fastest_ms = 1e9;
  for (int i = 0; i < 5; ++i) {
    const auto start = std::chrono::steady_clock::now();
    const SplitView view = FindSplit(scene, {{kId, 0}}, {0, 0, 1.0 * i}, Normalized({1, 0.2, 1}));
    const std::chrono::duration<double, std::milli> taken =
        std::chrono::steady_clock::now() - start;
    EXPECT_FALSE(view.lines.empty());
    fastest_ms = std::min(fastest_ms, taken.count());
  }
  RecordProperty("fastest_ms", std::to_string(fastest_ms));
#ifdef NDEBUG
  EXPECT_LT(fastest_ms, 50);
#endif
}

}  // namespace
}  // namespace mulciber
