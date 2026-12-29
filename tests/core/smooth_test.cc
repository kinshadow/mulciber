#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

class PlainContext : public OperationContext {
 public:
  using OperationContext::OperationContext;
  bool is_canceled() const override { return false; }
  void ReportProgress(double fraction) override {
    EXPECT_GE(fraction, last_ - 1e-9);
    EXPECT_LE(fraction, 1);
    last_ = fraction;
  }
  void ReportArea(std::span<const std::uint32_t> /*triangles*/) override {}
  void SetLibraryWork(const LibraryWork* /*work*/) override {}

 private:
  double last_ = 0;
};

OperationResult Smooth(const Mesh& mesh, double strength, const MeshSelection& selection = {}) {
  MemoryBudget memory;
  PlainContext context(memory);
  auto run = FindOperation("smooth")->Run(mesh, selection, {{"strength", strength}}, context);
  EXPECT_TRUE(std::holds_alternative<OperationResult>(run));
  return std::get<OperationResult>(std::move(run));
}

Shape ShapeOf(const Mesh& mesh) {
  return {{mesh.vertices().begin(), mesh.vertices().end()},
          {mesh.triangles().begin(), mesh.triangles().end()}};
}

constexpr double kRadius = 20;

Shape Ball() { return ShapeOf(*MakeSphere(kRadius, 100, 60)); }

// Moves every corner in or out by chance.
Shape Rough(Shape ball, double most) {
  std::mt19937 random(5);
  const Vec3d middle = ball.ToMesh()->bounds().center();
  for (Vec3f& vertex : ball.vertices) {
    const double part = static_cast<double>(random()) / static_cast<double>(std::mt19937::max());
    const Vec3d way = ToDouble(vertex) - middle;
    vertex = ToFloat(middle + way * (1 + most * (2 * part - 1) / Length(way)));
  }
  return ball;
}

// How far the corners are from a ball, on average.
double RoughnessOf(const Mesh& mesh) {
  const Vec3d middle = mesh.bounds().center();
  double sum = 0;
  for (const Vec3f& vertex : mesh.vertices()) {
    sum += std::abs(Length(ToDouble(vertex) - middle) - kRadius);
  }
  return sum / static_cast<double>(mesh.vertices().size());
}

// A flat square with a side of `size` in as many steps.
Shape FlatSquare(std::uint32_t size) {
  Shape shape;
  for (std::uint32_t y = 0; y <= size; ++y) {
    for (std::uint32_t x = 0; x <= size; ++x) {
      shape.vertices.push_back({static_cast<float>(x), static_cast<float>(y), 0});
    }
  }
  const std::uint32_t row = size + 1;
  for (std::uint32_t y = 0; y < size; ++y) {
    for (std::uint32_t x = 0; x < size; ++x) {
      const std::uint32_t a = y * row + x;
      shape.triangles.push_back({a, a + 1, a + row + 1});
      shape.triangles.push_back({a, a + row + 1, a + row});
    }
  }
  return shape;
}

bool HasCrossings(const Mesh& mesh) {
  const std::optional<Crossings> crossings = FindCrossings(mesh, {});
  return !crossings || !crossings->lines.empty();
}

// The app can be built without it (MO3).
class SmoothTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("smooth") == nullptr) {
      GTEST_SKIP() << "smooth isn't in this build";
    }
  }
};

TEST_F(SmoothTest, TakesAwayBumpsAndKeepsTheSize) {
  const MeshPtr ball = Ball().ToMesh();
  const MeshPtr rough = Rough(Ball(), 0.2).ToMesh();
  const double before = RoughnessOf(*rough);
  for (const double strength : {0.1, 0.25, 0.4}) {
    const OperationResult result = Smooth(*rough, strength);
    ASSERT_NE(result.mesh, nullptr) << strength;
    const double now = RoughnessOf(*result.mesh);
    EXPECT_LT(now, before * (strength > 0.2 ? 0.25 : 0.6)) << strength;
    EXPECT_NEAR(VolumeOf(*result.mesh), VolumeOf(*ball), VolumeOf(*ball) * 0.005) << strength;
    EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
    EXPECT_FALSE(HasCrossings(*result.mesh));
  }
  EXPECT_EQ(Smooth(*rough, 0).mesh, nullptr);
}

TEST_F(SmoothTest, KeepsTheTrianglesAndSaysHowFarItWent) {
  const MeshPtr rough = Rough(Ball(), 0.2).ToMesh();
  const OperationResult result = Smooth(*rough, 0.3);
  ASSERT_NE(result.mesh, nullptr);
  EXPECT_TRUE(std::ranges::equal(result.mesh->triangles(), rough->triangles()));
  double farthest = 0;
  for (std::size_t i = 0; i < rough->vertices().size(); ++i) {
    farthest = std::max(
        farthest, Length(ToDouble(result.mesh->vertices()[i]) - ToDouble(rough->vertices()[i])));
  }
  EXPECT_NEAR(result.largest_move_mm, farthest, 1e-6);
  for (std::uint32_t i = 0; i < result.sources.size(); ++i) {
    EXPECT_EQ(result.sources[i], (TriangleSource{i, false}));
  }
}

TEST_F(SmoothTest, FlatSurfacesAndOpenEdgesStay) {
  EXPECT_EQ(Smooth(*FlatSquare(20).ToMesh(), 1).mesh, nullptr);
  // Uneven triangles on a flat surface don't matter either.
  Shape bent = FlatSquare(20);
  for (Vec3f& vertex : bent.vertices) {
    vertex.z = (static_cast<int>(vertex.x) + static_cast<int>(vertex.y)) % 2 == 0 ? 0.2F : -0.2F;
  }
  const MeshPtr mesh = bent.ToMesh();
  const OperationResult result = Smooth(*mesh, 0.5);
  ASSERT_NE(result.mesh, nullptr);
  double highest = 0;
  for (std::size_t i = 0; i < mesh->vertices().size(); ++i) {
    const Vec3f& old = mesh->vertices()[i];
    const Vec3f& now = result.mesh->vertices()[i];
    if (old.x == 0 || old.y == 0 || old.x == 20 || old.y == 20) {
      EXPECT_EQ(now, old);
    } else if (old.x > 3 && old.y > 3 && old.x < 17 && old.y < 17) {
      highest = std::max(highest, static_cast<double>(std::abs(now.z)));
    }
  }
  EXPECT_LT(highest, 0.05);
}

TEST_F(SmoothTest, KeepsTheShapeOfWhatHasFewTriangles) {
  // Beside a fine ball, which can be smoothed as strongly as was asked for.
  Shape shape = BoxShape({100, 0, 0}, {110, 20, 30});
  shape.Add(Rough(Ball(), 0.2));
  const OperationResult result = Smooth(*shape.ToMesh(), 1);
  ASSERT_NE(result.mesh, nullptr);
  for (std::size_t i = 0; i < 8; ++i) {
    EXPECT_EQ(result.mesh->vertices()[i], shape.vertices[i]);
  }
  EXPECT_GT(result.fixed, 1000U);
}

TEST_F(SmoothTest, ChangesOnlyWhatIsSelected) {
  const MeshPtr rough = Rough(Ball(), 0.2).ToMesh();
  MeshSelection upper;
  std::vector<bool> is_below(rough->vertices().size());
  for (std::uint32_t i = 0; i < rough->triangles().size(); ++i) {
    const Triangle& t = rough->triangles()[i];
    if (std::ranges::all_of(t, [&](std::uint32_t c) {
          return rough->vertices()[c].z > rough->bounds().center().z;
        })) {
      upper.triangles.push_back(i);
    } else {
      for (const std::uint32_t corner : t) {
        is_below[corner] = true;
      }
    }
  }
  const OperationResult result = Smooth(*rough, 0.3, upper);
  ASSERT_NE(result.mesh, nullptr);
  std::size_t moved = 0;
  for (std::size_t i = 0; i < is_below.size(); ++i) {
    const bool is_same = result.mesh->vertices()[i] == rough->vertices()[i];
    EXPECT_TRUE(is_same || !is_below[i]);
    moved += is_same ? 0U : 1U;
  }
  EXPECT_GT(moved, is_below.size() / 3);
  EXPECT_EQ(result.fixed, moved);
}

TEST_F(SmoothTest, WithoutNumbersItIsTheSame) {
  // As in an STL file, where each triangle has its own corners.
  const Shape shape = Rough(Ball(), 0.2);
  const OperationResult joined = Smooth(*shape.ToMesh(), 0.3);
  const OperationResult apart = Smooth(*TakenApart(shape).ToMesh(), 0.3);
  ASSERT_TRUE(joined.mesh && apart.mesh);
  for (std::size_t i = 0; i < shape.triangles.size(); ++i) {
    for (std::size_t k = 0; k < 3; ++k) {
      const Vec3f& a = joined.mesh->vertices()[joined.mesh->triangles()[i].at(k)];
      const Vec3f& b = apart.mesh->vertices()[apart.mesh->triangles()[i].at(k)];
      EXPECT_LT(Length(ToDouble(a) - ToDouble(b)), 1e-4);
    }
  }
}

TEST_F(SmoothTest, SurfacesNearEachOtherDoNotCross) {
  // A rough ball in another one that follows it closely, and stays.
  Shape shape = Rough(Ball(), 0.4);
  Shape outer = shape;
  const Vec3d middle = shape.ToMesh()->bounds().center();
  for (Vec3f& vertex : outer.vertices) {
    const Vec3d way = ToDouble(vertex) - middle;
    vertex = ToFloat(middle + way * (1 + 0.1 / Length(way)));
  }
  MeshSelection inner;
  for (std::uint32_t i = 0; i < shape.triangles.size(); ++i) {
    inner.triangles.push_back(i);
  }
  const MeshPtr alone = Smooth(*shape.ToMesh(), 0.3).mesh;
  Shape both = outer;
  both.Add(ShapeOf(*alone));
  ASSERT_TRUE(HasCrossings(*both.ToMesh()));
  shape.Add(outer);
  const MeshPtr mesh = shape.ToMesh();
  ASSERT_FALSE(HasCrossings(*mesh));
  const OperationResult result = Smooth(*mesh, 0.3, inner);
  ASSERT_NE(result.mesh, nullptr);
  EXPECT_FALSE(HasCrossings(*result.mesh));
  // Where there was room, it is still smooth.
  EXPECT_GT(result.fixed, inner.triangles.size() / 8);
}

}  // namespace
}  // namespace mulciber
