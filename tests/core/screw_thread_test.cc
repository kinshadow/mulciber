#include "core/geometry/screw_thread.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string_view>
#include <variant>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/surface_finder.h"

namespace mulciber {
namespace {

double VolumeOf(const MeshPtr& mesh) { return SolidVolume(*mesh).value_or(-1); }

double Shared(const MeshPtr& a, const MeshPtr& b) {
  const auto run = Combine(*a, *b, BooleanOperation::kIntersect);
  const auto* const result = std::get_if<BooleanResult>(&run);
  return result != nullptr && result->mesh ? VolumeOf(result->mesh) : 0;
}

// Of a thread without bevels: what is inside of its profile, all around.
double ExactVolume(double width, double pitch, double length) {
  const double outer = width / 2;
  const double inner = CoreWidth(width, pitch) / 2;
  const double flank = (outer * outer + outer * inner + inner * inner) / 3;
  return std::numbers::pi * length * (outer * outer / 8 + inner * inner / 4 + flank * 5 / 8);
}

TEST(ScrewThreadTest, AllSizesAreSolidInEveryKind) {
  for (const ThreadSize& size : ThreadSizes()) {
    for (const ThreadKind kind : {ThreadKind::kHole, ThreadKind::kRod, ThreadKind::kRing}) {
      for (const bool is_left : {false, true}) {
        ScrewThread thread{.kind = kind,
                           .width = size.width,
                           .pitch = size.pitch,
                           .is_left_handed = is_left,
                           .bottom = -7.3,
                           .top = 0.0,
                           .is_open_at_bottom = is_left,
                           .ring_width = size.width + 1};
        EXPECT_EQ(Corrected(thread), thread) << size.name;
        const MeshPtr mesh = MakeScrewThread(thread);
        ASSERT_TRUE(mesh);
        EXPECT_TRUE(CheckMesh(*mesh).is_solid()) << size.name;
        EXPECT_GT(VolumeOf(mesh), 0) << size.name;
      }
    }
  }
}

TEST(ScrewThreadTest, HasTheProfileOfItsStandard) {
  // M10: 8.376 mm between the grooves, as in ISO 724.
  EXPECT_NEAR(CoreWidth(10, 1.5), 8.376, 0.001);
  EXPECT_NEAR(CoreWidth(6, 1), 4.917, 0.001);
  const ScrewThread thread{.kind = ThreadKind::kRod,
                           .width = 10,
                           .pitch = 1.5,
                           .allowance = 0,
                           .bottom = 0,
                           .top = 30,
                           .is_open_at_top = false};
  const MeshPtr mesh = MakeScrewThread(thread);
  const double exact = ExactVolume(10, 1.5, 30);
  EXPECT_NEAR(VolumeOf(mesh), exact, 0.004 * exact);
  const Bounds bounds = mesh->bounds();
  EXPECT_NEAR(bounds.size().x, 10, 0.02);
  EXPECT_FLOAT_EQ(static_cast<float>(bounds.size().z), 30.0F);
  // A right-hand thread goes up counterclockwise: the outer edge that is at x at height 0 is at y a
  // quarter of a turn higher.
  const SurfaceFinder finder(*mesh);
  EXPECT_LT(finder.NearestTo({5, 0, 15}).distance, 0.01);
  EXPECT_LT(finder.NearestTo({0, 5, 15 + 1.5 / 4}).distance, 0.01);
  EXPECT_GT(finder.NearestTo({0, 5, 15 - 1.5 / 4}).distance, 0.2);
}

TEST(ScrewThreadTest, AScrewFitsItsHole) {
  for (const bool is_left : {false, true}) {
    ScrewThread hole{.width = 8,
                     .pitch = 1.25,
                     .allowance = 0.1,
                     .is_left_handed = is_left,
                     .bottom = -12,
                     .top = 0};
    ScrewThread rod = hole;
    rod.kind = ThreadKind::kRod;
    rod.top = 4;
    const MeshPtr space = MakeScrewThread(hole);
    const MeshPtr screw = MakeScrewThread(rod);
    rod.top = -1;
    rod.is_open_at_top = false;
    const MeshPtr inside = MakeScrewThread(rod);
    // All of it that is in the hole is in the space.
    EXPECT_NEAR(Shared(space, inside), VolumeOf(inside), 1e-3);
    EXPECT_GT(VolumeOf(screw), VolumeOf(inside));
    // But the other hand doesn't fit.
    rod.is_left_handed = !is_left;
    EXPECT_LT(Shared(space, MakeScrewThread(rod)), 0.99 * VolumeOf(inside));
  }
}

TEST(ScrewThreadTest, ARingLeavesARod) {
  ScrewThread ring{.kind = ThreadKind::kRing,
                   .width = 10,
                   .pitch = 1.5,
                   .bottom = 0,
                   .top = 15,
                   .ring_width = 11};
  ScrewThread rod = ring;
  rod.kind = ThreadKind::kRod;
  const MeshPtr around = MakeScrewThread(ring);
  const MeshPtr screw = MakeScrewThread(rod);
  EXPECT_NEAR(Shared(around, screw), 0, 1e-3);
  // Together, they are a cylinder, with the part of the ring above it.
  const double radius = 5.5;
  EXPECT_NEAR(VolumeOf(around) + VolumeOf(screw), std::numbers::pi * radius * radius * 15, 60);
}

TEST(ScrewThreadTest, FindsTheSizeForAHoleAndAPin) {
  const auto name = [](double width, bool is_hole) {
    return ThreadSizes()[NearestThreadSize(width, is_hole)].name;
  };
  EXPECT_EQ(name(10, false), "M10");
  EXPECT_EQ(name(8.5, true), "M10");
  EXPECT_EQ(name(6.3, false), "1/4-20");
}

TEST(ScrewThreadTest, CorrectsWhatCannotBeMade) {
  const ScrewThread odd = Corrected(
      {.kind = ThreadKind::kRing, .width = 2, .pitch = 50, .allowance = 9, .bottom = 5, .top = -5});
  const MeshPtr mesh = MakeScrewThread(odd);
  ASSERT_TRUE(mesh);
  EXPECT_TRUE(CheckMesh(*mesh).is_solid());
  EXPECT_FALSE(MakeScrewThread(Corrected({.pitch = 0.2, .bottom = -1000})));
}

}  // namespace
}  // namespace mulciber
