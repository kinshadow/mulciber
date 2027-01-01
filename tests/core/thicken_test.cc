// A second side for surfaces that aren't closed (AR20 to AR22).
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <numbers>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/crossings.h"
#include "core/geometry/joined_vertices.h"
#include "core/geometry/mesh_check.h"
#include "core/mesh_ops/api/mesh_operation.h"
#include "core/mesh_ops/runner/operations.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

constexpr double kPi = std::numbers::pi;

class PlainContext : public OperationContext {
 public:
  using OperationContext::OperationContext;
  bool is_canceled() const override { return false; }
  void ReportProgress(double /*fraction*/) override {}
  void ReportArea(std::span<const std::uint32_t> /*triangles*/) override {}
  void SetLibraryWork(const LibraryWork* /*work*/) override {}
};

using Place = std::function<Vec3d(double, double)>;  // Of two numbers from 0 to 1.

void AddSheet(Shape& shape, std::uint32_t columns, std::uint32_t rows, const Place& place) {
  const auto first = static_cast<std::uint32_t>(shape.vertices.size());
  for (std::uint32_t j = 0; j <= rows; ++j) {
    for (std::uint32_t i = 0; i <= columns; ++i) {
      shape.vertices.push_back(
          ToFloat(place(static_cast<double>(i) / columns, static_cast<double>(j) / rows)));
    }
  }
  const std::uint32_t row = columns + 1;
  for (std::uint32_t j = 0; j < rows; ++j) {
    for (std::uint32_t i = 0; i < columns; ++i) {
      const std::uint32_t a = first + j * row + i;
      shape.triangles.push_back({a, a + 1, a + row + 1});
      shape.triangles.push_back({a, a + row + 1, a + row});
    }
  }
}

Shape Sheet(std::uint32_t columns, std::uint32_t rows, const Place& place) {
  Shape result;
  AddSheet(result, columns, rows, place);
  return result;
}

// Half of a pipe along Y, open at the bottom.
Shape HalfPipe(double radius) {
  return Sheet(24, 8, [radius](double a, double b) {
    return Vec3d{-radius * std::cos(kPi * a), b * 40, radius * std::sin(kPi * a)};
  });
}

// A box of 20 mm without a lid.
Shape OpenBox(std::uint32_t n) {
  Shape result;
  const auto add = [&](const Vec3d& from, const Vec3d& u, const Vec3d& v) {
    AddSheet(result, n, n, [=](double a, double b) { return from + u * (a * 20) + v * (b * 20); });
  };
  const Vec3d x = {1, 0, 0};
  const Vec3d y = {0, 1, 0};
  const Vec3d z = {0, 0, 1};
  add({0, 0, 0}, y, x);
  add({0, 0, 0}, x, z);
  add({20, 0, 0}, y, z);
  add({20, 20, 0}, x * -1, z);
  add({0, 20, 0}, y * -1, z);
  return result;
}

Shape TurnedOver(Shape shape) {
  for (Triangle& t : shape.triangles) {
    std::swap(t[1], t[2]);
  }
  return shape;
}

MeshPtr Joined(const Shape& shape) {
  MemoryBudget memory;
  const MeshPtr mesh = shape.ToMesh();
  const MeshPtr joined = WithJoinedVertices(*mesh, memory);
  return joined ? joined : mesh;
}

using Corners = std::array<std::array<float, 3>, 3>;

// In any order, as the surface may have been turned over.
Corners CornersOf(const Mesh& mesh, std::size_t triangle) {
  Corners result{};
  for (std::size_t i = 0; i < 3; ++i) {
    const Vec3f& p = mesh.vertices()[mesh.triangles()[triangle].at(i)];
    result.at(i) = {p.x, p.y, p.z};
  }
  std::ranges::sort(result);
  return result;
}

class ThickenTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("thicken") == nullptr) {
      GTEST_SKIP() << "thicken isn't in this build";
    }
  }

  static std::variant<OperationResult, OperationError> Run(const Mesh& mesh,
                                                           const OperationSettings& settings,
                                                           const MeshSelection& selection = {}) {
    MemoryBudget memory;
    PlainContext context(memory);
    auto result = FindOperation("thicken")->Run(mesh, selection, settings, context);
    EXPECT_EQ(memory.used(), 0U);
    return result;
  }

  // Always solid, without crossings, and with every old triangle where it was.
  static OperationResult Thickened(const Shape& shape, const OperationSettings& settings) {
    const MeshPtr mesh = Joined(shape);
    auto run = Run(*mesh, settings);
    EXPECT_TRUE(std::holds_alternative<OperationResult>(run));
    if (!std::holds_alternative<OperationResult>(run)) {
      return {};
    }
    auto result = std::get<OperationResult>(std::move(run));
    EXPECT_NE(result.mesh, nullptr);
    if (!result.mesh) {
      return {};
    }
    const auto check = CheckMesh(*result.mesh);
    EXPECT_TRUE(check.is_solid());
    EXPECT_FALSE(check.is_inside_out);
    EXPECT_TRUE(FindCrossings(*result.mesh)->lines.empty());
    EXPECT_EQ(result.cut_away, 0U);
    for (std::uint32_t i = 0; i < mesh->triangles().size(); ++i) {
      EXPECT_EQ(result.sources[i].triangle, i);
      EXPECT_EQ(CornersOf(*result.mesh, i), CornersOf(*mesh, i));
    }
    return result;
  }
};

TEST_F(ThickenTest, GoesToTheHollowSideWhicheverWayTheSurfaceFaces) {
  struct Sample {
    std::string name;
    Shape shape;
    double inside_mm3;
    double outside_mm3;
  };
  const double pipe = kPi / 2 * 40;
  const std::vector<Sample> samples = {
      {"pipe", HalfPipe(10), pipe * (100 - 64), pipe * (144 - 100)},
      {"box", OpenBox(1), 8000 - 16 * 16 * 18, 24 * 24 * 22 - 8000},
      {"fine box", OpenBox(8), 8000 - 16 * 16 * 18, 24 * 24 * 22 - 8000},
  };
  for (const Sample& sample : samples) {
    for (const Shape& shape : {sample.shape, TurnedOver(sample.shape)}) {
      const OperationResult inside = Thickened(shape, {{"thickness", 2}});
      const OperationResult outside = Thickened(shape, {{"thickness", 2}, {"other_side", 1}});
      ASSERT_TRUE(inside.mesh && outside.mesh) << sample.name;
      EXPECT_NEAR(VolumeOf(*inside.mesh), sample.inside_mm3, sample.inside_mm3 * 0.01)
          << sample.name;
      EXPECT_NEAR(VolumeOf(*outside.mesh), sample.outside_mm3, sample.outside_mm3 * 0.01)
          << sample.name;
      EXPECT_EQ(inside.short_of + outside.short_of, 0U) << sample.name;
      EXPECT_EQ(inside.fixed, 1U);
    }
  }
}

TEST_F(ThickenTest, StaysClearOfItselfInTightPlaces) {
  const auto waves = [](double a, double b) { return Vec3d{a * 30, b * 10, 3 * std::sin(a * 20)}; };
  const auto fold = [](double a, double b) {
    const double along = std::abs(a - 0.5) * 40;
    return Vec3d{along * std::sin(0.35) * (a < 0.5 ? 0 : 1), b * 20, along};
  };
  Shape facing = Sheet(5, 5, [](double a, double b) { return Vec3d{a * 20, b * 20, 3}; });
  AddSheet(facing, 7, 7, [](double a, double b) { return Vec3d{b * 20, a * 20, 0}; });
  for (const Shape& shape : {Sheet(60, 6, waves), Sheet(8, 4, fold), HalfPipe(3)}) {
    for (const double other_side : {0.0, 1.0}) {
      const OperationResult result =
          Thickened(shape, {{"thickness", 2}, {"other_side", other_side}});
      // What is thinner is marked.
      EXPECT_GE(result.selected.triangles.size(), result.short_of);
    }
  }
  // There, both become one.
  const OperationResult one = Thickened(facing, {{"thickness", 2}});
  ASSERT_TRUE(one.mesh);
  EXPECT_NEAR(VolumeOf(*one.mesh), 20 * 20 * 3, 5);
}

TEST_F(ThickenTest, SaysWhereThereIsLessRoom) {
  Shape sheets;
  for (const double z : {0.0, 1.0, 9.0}) {
    AddSheet(sheets, 4, 4, [z](double a, double b) { return Vec3d{a * 20, b * 20, z}; });
  }
  const OperationResult result = Thickened(sheets, {{"thickness", 2}});
  // Those of the middle sheet, with the lowest 1 mm behind them.
  EXPECT_EQ(result.short_of, 32U);
  ASSERT_EQ(result.selected.triangles.size(), 32U);
  EXPECT_EQ(result.selected.triangles.front(), 32U);
  EXPECT_EQ(result.fixed, 3U);
}

TEST_F(ThickenTest, PartsMayTouchAtACorner) {
  Shape shape;
  for (const Vec3d& p :
       std::vector<Vec3d>{{0, 0, 0}, {10, 0, 0}, {10, 10, 0}, {-10, 0, 0}, {-10, -10, 2}}) {
    shape.vertices.push_back(ToFloat(p));
  }
  shape.triangles = {{0, 1, 2}, {0, 3, 4}};
  Thickened(shape, {{"thickness", 1}});
}

TEST_F(ThickenTest, GoesAlongADirection) {
  const Shape roof =
      Sheet(10, 4, [](double a, double b) { return Vec3d{a * 20, b * 20, 5 * std::sin(kPi * a)}; });
  const OperationResult result = Thickened(roof, {{"thickness", 3}, {"way_z", -1}});
  ASSERT_TRUE(result.mesh);
  EXPECT_NEAR(VolumeOf(*result.mesh), 20 * 20 * 3, 0.1);

  // Nothing can get thicker along its own surface.
  const auto run = Run(*Joined(OpenBox(1)), {{"thickness", 3}, {"way_z", -1}});
  ASSERT_TRUE(std::holds_alternative<OperationError>(run));
  EXPECT_EQ(std::get<OperationError>(run).kind, OperationError::Kind::kFailed);
  EXPECT_EQ(std::get<OperationError>(run).where.size(), 8U);
}

TEST_F(ThickenTest, AStripWithOnlyOneSideHasNothingBehindIt) {
  const Shape strip = Sheet(40, 1, [](double a, double b) {
    const double turn = a < 1 ? 2 * kPi * a : 0;
    const double across = (b - 0.5) * (a < 1 ? 6 : -6);
    const double radius = 10 + across * std::cos(turn / 2);
    return Vec3d{radius * std::cos(turn), radius * std::sin(turn), across * std::sin(turn / 2)};
  });
  const auto run = Run(*Joined(strip), {{"thickness", 1}});
  ASSERT_TRUE(std::holds_alternative<OperationError>(run));
  EXPECT_EQ(std::get<OperationError>(run).where.size(), strip.triangles.size());
}

TEST_F(ThickenTest, LeavesClosedAndOtherShellsAlone) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  const MeshPtr box = Joined(shape);
  const auto nothing = Run(*box, {{"thickness", 1}});
  EXPECT_EQ(std::get<OperationResult>(nothing).mesh, nullptr);

  AddSheet(shape, 2, 2, [](double a, double b) { return Vec3d{a * 10, b * 10, 20}; });
  AddSheet(shape, 2, 2, [](double a, double b) { return Vec3d{a * 10, b * 10, 30}; });
  const MeshPtr mesh = Joined(shape);
  const auto run = Run(*mesh, {{"thickness", 1}}, {.triangles = {13}});
  const auto& result = std::get<OperationResult>(run);
  ASSERT_TRUE(result.mesh);
  EXPECT_EQ(result.fixed, 1U);
  // The box, both sheets, and for one of them the back and the sides.
  EXPECT_EQ(result.mesh->triangles().size(), 12U + 8 + 8 + 8 + 16);
  EXPECT_FALSE(CheckMesh(*result.mesh).is_solid());
}

TEST_F(ThickenTest, ClosedShellsThatTouchAlongAnEdgeStayFull) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.Add(BoxShape({10, 10, 0}, {20, 20, 10}));
  EXPECT_EQ(std::get<OperationResult>(Run(*Joined(shape), {{"thickness", 1}})).mesh, nullptr);
}

TEST_F(ThickenTest, TheThicknessIsInMillimetersInAScaledPart) {
  const Shape sheet = Sheet(2, 2, [](double a, double b) { return Vec3d{a * 2, b * 2, 0}; });
  const OperationResult result =
      Thickened(sheet, {{"thickness", 2}, {"mm_x", 10}, {"mm_y", 10}, {"mm_z", 5}});
  ASSERT_TRUE(result.mesh);
  EXPECT_NEAR(VolumeOf(*result.mesh), 2 * 2 * 0.4, 1e-5);
}

// Always the same bumps, whatever the library.
double Bump(std::uint32_t& state) {
  state = state * 1664525U + 1013904223U;
  return static_cast<double>(state >> 16U) / 65535 * 2 - 1;
}

TEST_F(ThickenTest, ARoughSurfaceStaysOrIsCutIfThatIsAllowed) {
  int kept = 0;
  for (const double bumps_mm : {0.05, 0.15, 0.4, 1.0}) {
    std::uint32_t state = 1;
    const Shape rough = Sheet(40, 40, [&](double a, double b) {
      return Vec3d{a * 20 + bumps_mm * Bump(state), b * 20 + bumps_mm * Bump(state),
                   bumps_mm * 2 * Bump(state)};
    });
    const MeshPtr mesh = Joined(rough);
    const auto run = Run(*mesh, {{"thickness", 2}});
    if (std::holds_alternative<OperationResult>(run)) {
      ++kept;
      EXPECT_TRUE(CheckMesh(*std::get<OperationResult>(run).mesh).is_solid()) << bumps_mm;
    } else {
      EXPECT_FALSE(std::get<OperationError>(run).where.empty()) << bumps_mm;
      const auto cut = Run(*mesh, {{"thickness", 2}, {"may_cut", 1}});
      if (const auto* result = std::get_if<OperationResult>(&cut)) {
        EXPECT_TRUE(CheckMesh(*result->mesh).is_solid()) << bumps_mm;
        EXPECT_GT(result->cut_away, 0U) << bumps_mm;
      }
    }
  }
  EXPECT_GE(kept, 2);
}

}  // namespace
}  // namespace mulciber
