#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/geometry/surface_finder.h"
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
    last_ = fraction;
  }
  void ReportArea(std::span<const std::uint32_t> triangles) override {
    reported_ += triangles.size();
  }
  void SetLibraryWork(const LibraryWork* /*work*/) override {}
  std::size_t reported() const { return reported_; }

 private:
  double last_ = 0;
  std::size_t reported_ = 0;
};

OperationResult Simplify(const Mesh& mesh, const OperationSettings& settings,
                         const MeshSelection& selection = {}) {
  MemoryBudget memory;
  PlainContext context(memory);
  auto run = FindOperation("simplify")->Run(mesh, selection, settings, context);
  EXPECT_TRUE(std::holds_alternative<OperationResult>(run));
  return std::get<OperationResult>(std::move(run));
}

Shape ShapeOf(const Mesh& mesh) {
  return {{mesh.vertices().begin(), mesh.vertices().end()},
          {mesh.triangles().begin(), mesh.triangles().end()}};
}

// With bumps of about 0.5 mm.
MeshPtr BumpyBall(std::size_t sides, std::size_t rings) {
  Shape shape = ShapeOf(*MakeSphere(20, sides, rings));
  const Vec3d middle = MakeSphere(20, sides, rings)->bounds().center();
  for (Vec3f& vertex : shape.vertices) {
    const Vec3d way = ToDouble(vertex) - middle;
    const double height = 0.5 * std::sin(way.x) * std::sin(way.y) * std::sin(way.z);
    vertex = ToFloat(middle + way * (1 + height / 10));
  }
  return shape.ToMesh();
}

// Corners in the same place get one number.
Shape Joined(Shape shape) {
  std::map<std::array<float, 3>, std::uint32_t> numbers;
  for (Triangle& triangle : shape.triangles) {
    for (std::uint32_t& corner : triangle) {
      const Vec3f& p = shape.vertices[corner];
      corner = numbers.try_emplace({p.x, p.y, p.z}, corner).first->second;
    }
  }
  return shape;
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

// A box with a grid on each side, with `steps` of `width`. Its bottom is at `low`.
Shape GridBox(std::uint32_t steps, float width, float low) {
  Shape shape;
  const auto size = static_cast<float>(steps);
  const auto add_side = [&](auto place) {
    Shape side = FlatSquare(steps);
    for (Vec3f& vertex : side.vertices) {
      const Vec3f p = place(vertex.x, vertex.y);
      vertex = {p.x * width, p.y * width, p.z * width + low};
    }
    shape.Add(side);
  };
  add_side([](float x, float y) { return Vec3f{y, x, 0}; });
  add_side([=](float x, float y) { return Vec3f{x, y, size}; });
  add_side([](float x, float y) { return Vec3f{x, 0, y}; });
  add_side([=](float x, float y) { return Vec3f{y, size, x}; });
  add_side([](float x, float y) { return Vec3f{0, y, x}; });
  add_side([=](float x, float y) { return Vec3f{size, x, y}; });
  return Joined(std::move(shape));
}

// The farthest from places all over `from` to the surface of `to`. Not the way the operation
// measures it.
double FarthestFrom(const Mesh& from, const Mesh& to) {
  const SurfaceFinder finder(to);
  std::mt19937 random(7);
  std::uniform_real_distribution<double> part(0, 1);
  double result = 0;
  const std::size_t each = 1 + 60000 / from.triangles().size();
  for (const Triangle& t : from.triangles()) {
    const Vec3d a = ToDouble(from.vertices()[t[0]]);
    const Vec3d b = ToDouble(from.vertices()[t[1]]);
    const Vec3d c = ToDouble(from.vertices()[t[2]]);
    for (std::size_t i = 0; i < each; ++i) {
      double u = part(random);
      double v = part(random);
      if (u + v > 1) {
        u = 1 - u;
        v = 1 - v;
      }
      const Vec3d place = a + (b - a) * u + (c - a) * v;
      result = std::max(result, finder.NearestTo(place, 1e9).distance);
    }
  }
  return result;
}

using Corners = std::array<std::array<float, 3>, 3>;

Corners CornersOf(const Mesh& mesh, std::uint32_t triangle) {
  Corners result = {};
  for (std::size_t k = 0; k < 3; ++k) {
    const Vec3f& p = mesh.vertices()[mesh.triangles()[triangle].at(k)];
    result.at(k) = {p.x, p.y, p.z};
  }
  std::ranges::rotate(result, std::ranges::min_element(result));
  return result;
}

double AreaOf(const Mesh& mesh) {
  double area = 0;
  for (const Triangle& t : mesh.triangles()) {
    const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
    area +=
        Length(Cross(ToDouble(mesh.vertices()[t[1]]) - a, ToDouble(mesh.vertices()[t[2]]) - a)) / 2;
  }
  return area;
}

// The app can be built without it (MO3).
class SimplifyTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("simplify") == nullptr) {
      GTEST_SKIP() << "simplify isn't in this build";
    }
  }
};

TEST_F(SimplifyTest, StaysWithinTheChosenDistanceOnBothSides) {
  const MeshPtr mesh = BumpyBall(100, 60);
  std::size_t last = mesh->triangles().size();
  for (const double most : {0.1, 0.3}) {
    const OperationResult result = Simplify(*mesh, {{"change_mm", most}});
    ASSERT_NE(result.mesh, nullptr) << most;
    EXPECT_LT(result.mesh->triangles().size(), last * 9 / 10) << most;
    last = result.mesh->triangles().size();
    EXPECT_LE(result.largest_move_mm, most);
    EXPECT_GT(result.largest_move_mm, most / 3);
    // Between the places that were measured it may be a very little more.
    EXPECT_LE(FarthestFrom(*mesh, *result.mesh), most * 1.05) << most;
    EXPECT_LE(FarthestFrom(*result.mesh, *mesh), most * 1.05) << most;
    EXPECT_TRUE(CheckMesh(*result.mesh).is_solid()) << most;
    const std::optional<Crossings> crossings = FindCrossings(*result.mesh, {});
    ASSERT_TRUE(crossings);
    EXPECT_TRUE(crossings->lines.empty()) << most;
    EXPECT_EQ(result.fixed, mesh->triangles().size() - last);
  }
  EXPECT_LT(last, 4000U);
}

TEST_F(SimplifyTest, ReachesTheChosenCount) {
  const MeshPtr mesh = BumpyBall(100, 60);
  double moved = 0;
  for (const std::size_t count : {3000U, 100U}) {
    const OperationResult result =
        Simplify(*mesh, {{"change_mm", 1e6}, {"triangles", static_cast<double>(count)}});
    ASSERT_NE(result.mesh, nullptr);
    // Triangles go in pairs.
    EXPECT_LE(result.mesh->triangles().size(), count);
    EXPECT_GE(result.mesh->triangles().size(), count - 1);
    EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
    EXPECT_GT(result.largest_move_mm, moved);
    moved = result.largest_move_mm;
    EXPECT_LE(FarthestFrom(*mesh, *result.mesh), moved * 1.05);
  }
  // Whichever comes first.
  const OperationResult both = Simplify(*mesh, {{"change_mm", 0.01}, {"triangles", 100}});
  ASSERT_NE(both.mesh, nullptr);
  EXPECT_LE(both.largest_move_mm, 0.01);
  EXPECT_EQ(Simplify(*mesh, {{"triangles", 1e6}}).mesh, nullptr);
}

TEST_F(SimplifyTest, KeepsTheShapeOfWhatHasEdges) {
  // A box with a grid on each side can go back to 12 triangles without any change.
  const MeshPtr mesh = GridBox(12, 1, 0).ToMesh();
  ASSERT_NEAR(VolumeOf(*mesh), 1728, 1e-3);
  const OperationResult result = Simplify(*mesh, {{"change_mm", 0.001}});
  ASSERT_NE(result.mesh, nullptr);
  EXPECT_EQ(result.mesh->triangles().size(), 12U);
  EXPECT_NEAR(VolumeOf(*result.mesh), 1728, 1e-3);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
}

TEST_F(SimplifyTest, SolidsThatTouchStaySolidInFilesWithoutNumbers) {
  // One stands on the other. In an STL file, corners are joined where they lie on each other. They
  // share corners there but no edges, since one has a coarser grid.
  Shape shape = GridBox(12, 1, 0);
  shape.Add(GridBox(6, 2, 12));
  const MeshPtr mesh = shape.ToMesh();
  ASSERT_TRUE(CheckMesh(*Joined(shape).ToMesh()).is_solid());
  const OperationResult result = Simplify(*mesh, {{"change_mm", 0.001}});
  ASSERT_NE(result.mesh, nullptr);
  EXPECT_LT(result.mesh->triangles().size(), mesh->triangles().size() / 10);
  EXPECT_NEAR(VolumeOf(*result.mesh), 2 * 1728, 1e-2);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  EXPECT_TRUE(CheckMesh(*Joined(ShapeOf(*result.mesh)).ToMesh()).is_solid());
}

TEST_F(SimplifyTest, BordersKeepTheirPlace) {
  const MeshPtr mesh = FlatSquare(20).ToMesh();
  const OperationResult result = Simplify(*mesh, {{"change_mm", 0.01}});
  ASSERT_NE(result.mesh, nullptr);
  EXPECT_EQ(result.mesh->triangles().size(), 2U);
  EXPECT_NEAR(AreaOf(*result.mesh), 400, 1e-3);

  // A bent border, on a surface that is flat.
  Shape round = FlatSquare(40);
  for (Vec3f& vertex : round.vertices) {
    const double wide = 10 + 3 * std::sin(vertex.y / 5);
    vertex.x = static_cast<float>(vertex.x * wide / 40);
  }
  const MeshPtr before = round.ToMesh();
  const OperationResult after = Simplify(*before, {{"change_mm", 0.1}});
  ASSERT_NE(after.mesh, nullptr);
  EXPECT_LT(after.mesh->triangles().size(), 60U);
  EXPECT_LE(FarthestFrom(*before, *after.mesh), 0.1);
  EXPECT_LE(FarthestFrom(*after.mesh, *before), 0.105);
}

TEST_F(SimplifyTest, OpensNoGapsInWhatIsNotJoined) {
  // Two halves that only lie on each other at their borders, as after opening an STL file.
  const MeshPtr whole = BumpyBall(80, 50);
  Shape low;
  Shape high;
  low.vertices = high.vertices = ShapeOf(*whole).vertices;
  for (const Triangle& t : whole->triangles()) {
    const bool is_low =
        whole->vertices()[t[0]].x + whole->vertices()[t[1]].x + whole->vertices()[t[2]].x < 0;
    (is_low ? low : high).triangles.push_back(t);
  }
  low.Add(high);
  const OperationResult result = Simplify(*low.ToMesh(), {{"change_mm", 0.2}});
  ASSERT_NE(result.mesh, nullptr);
  EXPECT_LT(result.mesh->triangles().size(), whole->triangles().size() * 2 / 3);
  EXPECT_TRUE(CheckMesh(*Joined(ShapeOf(*result.mesh)).ToMesh()).is_solid());
  // Nothing at all can be done with single triangles.
  EXPECT_EQ(Simplify(*TakenApart(ShapeOf(*whole)).ToMesh(), {{"change_mm", 1}}).mesh, nullptr);
}

TEST_F(SimplifyTest, ChangesOnlyWhatIsSelected) {
  const MeshPtr mesh = BumpyBall(100, 60);
  MeshSelection selection;
  std::multiset<Corners> others;
  for (std::uint32_t i = 0; i < mesh->triangles().size(); ++i) {
    if (mesh->vertices()[mesh->triangles()[i][0]].x > 0) {
      selection.triangles.push_back(i);
    } else {
      others.insert(CornersOf(*mesh, i));
    }
  }
  const OperationResult result = Simplify(*mesh, {{"change_mm", 0.3}}, selection);
  ASSERT_NE(result.mesh, nullptr);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  EXPECT_LT(result.mesh->triangles().size() - others.size(), selection.triangles.size() / 2);
  ASSERT_EQ(result.sources.size(), result.mesh->triangles().size());
  std::size_t changed = 0;
  for (std::uint32_t i = 0; i < result.sources.size(); ++i) {
    const Corners corners = CornersOf(*result.mesh, i);
    const auto other = others.find(corners);
    if (other != others.end()) {
      others.erase(other);
    }
    // The sources say which are the same as before.
    const bool is_same = corners == CornersOf(*mesh, result.sources[i].triangle);
    EXPECT_EQ(result.sources[i].is_changed, !is_same);
    changed += is_same ? 0U : 1U;
  }
  EXPECT_TRUE(others.empty()) << others.size() << " of the others are gone";
  EXPECT_GT(changed, 0U);
}

TEST_F(SimplifyTest, ThinWallsDoNotCross) {
  // A wavy plate 0.3 mm thick, which may move by as much as that.
  constexpr std::uint32_t kSize = 40;
  Shape shape = FlatSquare(kSize);
  const Shape bottom = shape;
  shape.Add(bottom);
  const auto count = static_cast<std::uint32_t>(bottom.vertices.size());
  for (std::uint32_t i = 0; i < shape.vertices.size(); ++i) {
    Vec3f& p = shape.vertices[i];
    p.z = static_cast<float>(std::sin(p.x / 4) * std::cos(p.y / 5)) + (i < count ? 0.3F : 0.0F);
  }
  for (std::size_t i = bottom.triangles.size(); i < shape.triangles.size(); ++i) {
    std::swap(shape.triangles[i][1], shape.triangles[i][2]);
  }
  constexpr std::uint32_t kRow = kSize + 1;
  const auto wall = [&](std::uint32_t a, std::uint32_t b) {
    shape.triangles.push_back({a, a + count, b + count});
    shape.triangles.push_back({a, b + count, b});
  };
  for (std::uint32_t i = 0; i < kSize; ++i) {
    wall(i, i + 1);
    wall(i * kRow + kSize, (i + 1) * kRow + kSize);
    wall(kSize * kRow + i + 1, kSize * kRow + i);
    wall((i + 1) * kRow, i * kRow);
  }
  const MeshPtr mesh = shape.ToMesh();
  ASSERT_TRUE(CheckMesh(*mesh).is_solid());
  const OperationResult result = Simplify(*mesh, {{"change_mm", 0.3}});
  ASSERT_NE(result.mesh, nullptr);
  EXPECT_LT(result.mesh->triangles().size(), mesh->triangles().size() / 3);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  const std::optional<Crossings> crossings = FindCrossings(*result.mesh, {});
  ASSERT_TRUE(crossings);
  EXPECT_TRUE(crossings->lines.empty());
}

TEST_F(SimplifyTest, GivesTheSameEachTimeAndShowsWhatItDoes) {
  // Large enough to be worked on in several blocks at once.
  const MeshPtr mesh = BumpyBall(200, 85);
  MemoryBudget memory;
  std::vector<Triangle> first;
  for (int i = 0; i < 2; ++i) {
    PlainContext context(memory);
    const auto run = FindOperation("simplify")
                         ->Run(*mesh, {}, {{"change_mm", 1}, {"triangles", 25000}}, context);
    const auto* result = std::get_if<OperationResult>(&run);
    ASSERT_TRUE(result != nullptr && result->mesh != nullptr);
    EXPECT_TRUE(CheckMesh(*result->mesh).is_solid());
    EXPECT_GT(context.reported(), 0U);
    std::vector<Triangle> triangles(result->mesh->triangles().begin(),
                                    result->mesh->triangles().end());
    if (i == 0) {
      first = std::move(triangles);
    } else {
      EXPECT_EQ(triangles, first);
    }
  }
}

}  // namespace
}  // namespace mulciber
