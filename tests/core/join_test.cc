#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <variant>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/crossings.h"
#include "core/geometry/face_gaps.h"
#include "core/geometry/join_openings.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/pieces.h"
#include "core/geometry/primitives.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

void ExpectOneSolid(const Mesh& mesh) {
  EXPECT_TRUE(CheckMesh(mesh).is_solid());
  const std::optional<Crossings> crossings = FindCrossings(mesh);
  ASSERT_TRUE(crossings);
  EXPECT_TRUE(crossings->lines.empty());
}

// --- Solids whose flat faces are near each other ---

MeshPtr Placed(const Mesh& mesh, const Matrix4& transform) {
  std::vector<Vec3f> vertices;
  for (const Vec3f& vertex : mesh.vertices()) {
    vertices.push_back(ToFloat(transform.TransformPoint(ToDouble(vertex))));
  }
  return std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {mesh.triangles().begin(), mesh.triangles().end()}));
}

MeshPtr Without(const MeshPtr& from, const Shape& cutter) {
  return std::get<BooleanResult>(Combine(*from, *cutter.ToMesh(), BooleanOperation::kSubtract))
      .mesh;
}

// Merges two solids and what is between them. Null if nothing is between them.
MeshPtr Joined(const MeshPtr& first, const MeshPtr& second, double largest_gap) {
  SolidProgress progress;
  const auto found = FillFaceGaps(*first, *second, largest_gap, progress);
  const std::vector<MeshPtr>& fillings = std::get<FaceGaps>(found).fillings;
  if (fillings.empty()) {
    return nullptr;
  }
  std::vector<SolidGroup> groups;
  for (const MeshPtr& mesh : {first, second}) {
    groups.push_back({.added = {{mesh, Matrix4()}}, .removed = {}});
  }
  for (const MeshPtr& mesh : fillings) {
    groups.push_back({.added = {{mesh, Matrix4()}}, .removed = {}});
  }
  return std::get<SolidMesh>(CombineGroups(groups, BooleanOperation::kMerge, progress)).mesh;
}

TEST(FaceGapsTest, TouchingBoxesBecomeOneWithoutAWall) {
  const MeshPtr joined = Joined(BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh(),
                                BoxShape({10, 0, 0}, {20, 10, 10}).ToMesh(), 0.1);
  ASSERT_TRUE(joined);
  ExpectOneSolid(*joined);
  EXPECT_EQ(SeparatePieces(joined).size(), 1U);
  EXPECT_NEAR(VolumeOf(*joined), 2000, 0.01);
}

TEST(FaceGapsTest, AGapIsFilledWhereBothFacesAre) {
  const MeshPtr joined = Joined(BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh(),
                                BoxShape({10.3F, 5, 5}, {20, 20, 20}).ToMesh(), 0.5);
  ASSERT_TRUE(joined);
  ExpectOneSolid(*joined);
  EXPECT_EQ(SeparatePieces(joined).size(), 1U);
  EXPECT_NEAR(VolumeOf(*joined), 1000 + 9.7 * 15 * 15 + 0.3 * 5 * 5, 0.05);
}

TEST(FaceGapsTest, FacesThatAreTooFarApartAreNotJoined) {
  const MeshPtr box = BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh();
  for (const float gap : {0.6F, 0.9F, 3.0F}) {
    EXPECT_FALSE(Joined(box, BoxShape({10 + gap, 0, 0}, {20, 10, 10}).ToMesh(), 0.5)) << gap;
  }
}

TEST(FaceGapsTest, HolesThatMeetStayOpen) {
  const MeshPtr first =
      Without(BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh(), BoxShape({-1, 4, 4}, {11, 6, 6}));
  // Equal, larger, and not quite in line.
  for (const Shape& hole : {BoxShape({9, 4, 4}, {21, 6, 6}), BoxShape({9, 3, 3}, {21, 7, 7}),
                            BoxShape({9, 4.5F, 4}, {21, 6.5F, 6})}) {
    const MeshPtr second = Without(BoxShape({10.2F, 0, 0}, {20, 10, 10}).ToMesh(), hole);
    const MeshPtr joined = Joined(first, second, 0.5);
    ASSERT_TRUE(joined);
    ExpectOneSolid(*joined);
    EXPECT_EQ(SeparatePieces(joined).size(), 1U);
    // A thin rod goes all the way through without touching anything.
    const auto touched = Combine(*joined, *BoxShape({-5, 4.9F, 4.9F}, {25, 5.1F, 5.1F}).ToMesh(),
                                 BooleanOperation::kIntersect);
    EXPECT_FALSE(std::get<BooleanResult>(touched).mesh);
  }
}

TEST(FaceGapsTest, FacesMayLeanAndStandAnyway) {
  const double angle = 2 * std::numbers::pi / 180;
  const auto turned = [](double by, const Vec3d& offset) {
    Matrix4 result = Matrix4::Translation(offset);
    result.at(0, 0) = std::cos(by);
    result.at(2, 0) = -std::sin(by);
    result.at(0, 2) = std::sin(by);
    result.at(2, 2) = std::cos(by);
    return result;
  };
  const MeshPtr low = BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh();
  // Its lower side is 0.05 mm above the other at one end, and 0.4 mm at the other.
  const MeshPtr high = Placed(*low, turned(-angle, {0, 0, 10.05}));
  const MeshPtr joined = Joined(low, high, 0.6);
  ASSERT_TRUE(joined);
  ExpectOneSolid(*joined);
  EXPECT_GT(VolumeOf(*joined), 2015);

  const Matrix4 both = turned(0.7, {100, -50, 30});
  const MeshPtr also = Joined(Placed(*low, both), Placed(*high, both), 0.6);
  ASSERT_TRUE(also);
  ExpectOneSolid(*also);
  EXPECT_NEAR(VolumeOf(*also), VolumeOf(*joined), 0.05);
}

TEST(FaceGapsTest, FindsTheHolesThatMeetAndThoseThatAreCovered) {
  // The first has holes at 2 and 7, the second at 2.3 and 5. The last one is only over material.
  const MeshPtr first =
      Without(Without(BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh(), BoxShape({-1, 1, 4}, {11, 3, 6})),
              BoxShape({-1, 7.5F, 4}, {11, 8.5F, 6}));
  const MeshPtr second = Without(
      Without(BoxShape({10, 0, 0}, {20, 7, 10}).ToMesh(), BoxShape({9, 1.3F, 4}, {21, 3.3F, 6})),
      BoxShape({9, 4.5F, 4}, {21, 5.5F, 6}));
  SolidProgress progress;
  const auto found = FillFaceGaps(*first, *second, 0.5, progress);
  const auto& gaps = std::get<FaceGaps>(found);
  ASSERT_EQ(gaps.fillings.size(), 1U);
  ASSERT_EQ(gaps.pairs.size(), 1U);
  EXPECT_NEAR(gaps.pairs[0].first.area, 4, 1e-4);
  EXPECT_NEAR(gaps.pairs[0].first.middle.y, 2, 1e-4);
  EXPECT_NEAR(gaps.pairs[0].shift.y, -0.3, 1e-4);
  EXPECT_NEAR(gaps.pairs[0].shift.x, 0, 1e-9);
  // The one at 8 is beside the second box, so it isn't covered.
  EXPECT_TRUE(gaps.covered_in_first.empty());
  ASSERT_EQ(gaps.covered_in_second.size(), 1U);
  EXPECT_NEAR(gaps.covered_in_second[0].middle.y, 5, 1e-4);
}

// --- Surfaces with openings ---

struct Vec2d {
  double x = 0;
  double y = 0;
};
using Outline = std::vector<Vec2d>;

Outline Circle(int count, double radius, double x = 0) {
  Outline outline;
  for (int i = 0; i < count; ++i) {
    const double angle = 2 * std::numbers::pi * i / count;
    outline.push_back({x + radius * std::cos(angle), radius * std::sin(angle)});
  }
  return outline;
}
Outline Square(double half) { return {{-half, -half}, {half, -half}, {half, half}, {-half, half}}; }

double AreaOf(const Outline& outline) {
  double sum = 0;
  for (std::size_t i = 0; i < outline.size(); ++i) {
    const Vec2d& a = outline[i];
    const Vec2d& b = outline[(i + 1) % outline.size()];
    sum += (a.x * b.y - b.x * a.y) / 2;
  }
  return sum;
}

// A wall around an outline that is counterclockwise from above, from one height to the other. With
// `is_closed`, the end at `from` is closed. The other one is always open.
Shape Cup(const Outline& outline, float from, float to, bool is_closed = true) {
  Shape shape;
  const auto count = static_cast<std::uint32_t>(outline.size());
  Vec2d middle{0, 0};
  for (const Vec2d& corner : outline) {
    shape.vertices.push_back({static_cast<float>(corner.x), static_cast<float>(corner.y), from});
    middle = {middle.x + corner.x / count, middle.y + corner.y / count};
  }
  for (const Vec2d& corner : outline) {
    shape.vertices.push_back({static_cast<float>(corner.x), static_cast<float>(corner.y), to});
  }
  shape.vertices.push_back({static_cast<float>(middle.x), static_cast<float>(middle.y), from});
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t next = (i + 1) % count;
    shape.triangles.push_back({i, next, count + next});
    shape.triangles.push_back({i, count + next, count + i});
    if (is_closed) {
      shape.triangles.push_back({next, i, 2 * count});
    }
  }
  if (to < from) {
    shape.TurnOver();
  }
  return shape;
}

struct Attempt {
  std::size_t openings = 0;
  std::vector<OpeningPair> pairs;
  std::variant<JoinedOpenings, JoinError> result = JoinError::kFailed;

  const JoinedOpenings& joined() const { return std::get<JoinedOpenings>(result); }
  bool has_worked() const { return std::holds_alternative<JoinedOpenings>(result); }
};

Attempt Join(const std::vector<MeshPtr>& meshes, double largest_gap, double largest_move) {
  Attempt attempt;
  const std::vector<Opening> openings = FindOpenings(meshes);
  attempt.openings = openings.size();
  attempt.pairs = PairOpenings(openings, largest_gap);
  SolidProgress progress;
  attempt.result = JoinOpenings(meshes, attempt.pairs, largest_move, progress);
  return attempt;
}

using Way = JoinedOpenings::Way;

TEST(JoinOpeningsTest, EqualOpeningsThatTouchNeedNoNewTriangles) {
  const Shape low = Cup(Circle(24, 5), 0, 10);
  const Shape high = Cup(Circle(24, 5), 20, 10);
  // Also as an STL file has them.
  const Attempt attempt = Join({low.ToMesh(), TakenApart(high).ToMesh()}, 0.1, 0);
  ASSERT_TRUE(attempt.has_worked());
  EXPECT_EQ(attempt.joined().way, Way::kBand);
  const Mesh& mesh = *attempt.joined().mesh.mesh;
  ExpectOneSolid(mesh);
  EXPECT_EQ(mesh.triangles().size(), low.triangles.size() + high.triangles.size());
  EXPECT_NEAR(VolumeOf(mesh), 20 * AreaOf(Circle(24, 5)), 0.01);
}

TEST(JoinOpeningsTest, ABandClosesAGapAndChangesNothingElse) {
  const Shape low = Cup(Circle(24, 5), 0, 10);
  const Shape high = Cup(Circle(24, 5), 20, 10.5F);
  const Attempt attempt = Join({low.ToMesh(), high.ToMesh()}, 1, 0);
  ASSERT_TRUE(attempt.has_worked());
  EXPECT_EQ(attempt.joined().way, Way::kBand);
  const Mesh& mesh = *attempt.joined().mesh.mesh;
  ExpectOneSolid(mesh);
  EXPECT_NEAR(VolumeOf(mesh), 20 * AreaOf(Circle(24, 5)), 0.01);
  for (const Shape& shape : {low, high}) {
    for (std::size_t i = 0; i + 1 < shape.vertices.size(); ++i) {
      EXPECT_NE(std::ranges::find(mesh.vertices(), shape.vertices[i]), mesh.vertices().end());
    }
  }
  // Each new triangle belongs to what is beside it.
  const auto& origins = attempt.joined().mesh.origins;
  ASSERT_EQ(origins.size(), mesh.triangles().size());
  EXPECT_EQ(origins.front(), (SolidTriangle{0, 0}));
  EXPECT_TRUE(std::ranges::all_of(origins, [&](const SolidTriangle& origin) {
    return origin.mesh < 2 && origin.triangle < low.triangles.size();
  }));
}

TEST(JoinOpeningsTest, NearCornersMoveTogetherButNoFartherThanAllowed) {
  const Shape low = Cup(Circle(24, 5), 0, 10);
  const Shape high = Cup(Circle(12, 5.1), 20, 10.2F);
  const Attempt attempt = Join({low.ToMesh(), high.ToMesh()}, 1, 0.2);
  ASSERT_TRUE(attempt.has_worked());
  EXPECT_EQ(attempt.joined().way, Way::kMoved);
  const Mesh& mesh = *attempt.joined().mesh.mesh;
  ExpectOneSolid(mesh);
  // 12 pairs have become one corner each, and only they have moved.
  EXPECT_EQ(mesh.vertices().size(), 25U + 24 + 13);
  for (const Shape& shape : {low, high}) {
    for (std::size_t i = 0; i + 1 < shape.vertices.size(); ++i) {
      const Vec3d old = ToDouble(shape.vertices[i]);
      double nearest = 100;
      for (const Vec3f& vertex : mesh.vertices()) {
        nearest = std::min(nearest, Length(ToDouble(vertex) - old));
      }
      EXPECT_LE(nearest, old.z > 10.5 || old.z < 9.5 ? 0 : 0.2 + 1e-6);
    }
  }
}

TEST(JoinOpeningsTest, OpeningsOfDifferentShapesAreJoined) {
  const std::vector<Outline> outlines = {Circle(40, 5), Circle(7, 6), Square(4), Square(7),
                                         Circle(16, 5, 2)};
  for (const float gap : {0.0F, 0.05F, 2.0F}) {
    for (const Outline& low : outlines) {
      for (const Outline& high : outlines) {
        SCOPED_TRACE(testing::Message() << gap << " " << low.size() << " " << high.size());
        const std::vector<MeshPtr> meshes = {Cup(low, 0, 10).ToMesh(),
                                             Cup(high, 20 + gap, 10 + gap).ToMesh()};
        const Attempt attempt = Join(meshes, 6, 0);
        ASSERT_EQ(attempt.pairs.size(), 1U);
        ASSERT_TRUE(attempt.has_worked());
        ExpectOneSolid(*attempt.joined().mesh.mesh);
        const double volume = VolumeOf(*attempt.joined().mesh.mesh);
        const double without_gap = 10 * (AreaOf(low) + AreaOf(high));
        EXPECT_GE(volume, without_gap - 0.1);
        EXPECT_LE(volume, without_gap + gap * 200 + 0.1);
      }
    }
  }
}

TEST(JoinOpeningsTest, TubesWithAWallStayTubes) {
  // Closed at the far ends by a ring, so that both ends of the wall are open here.
  const auto tube = [](float from, float to, int count) {
    Shape shape = Cup(Circle(count, 6), from, to, false);
    Shape inner = Cup(Circle(count, 4), from, to, false);
    inner.TurnOver();
    const auto outer_count = static_cast<std::uint32_t>(shape.vertices.size());
    shape.Add(inner);
    const auto n = static_cast<std::uint32_t>(count);
    for (std::uint32_t i = 0; i < n; ++i) {
      const std::uint32_t next = (i + 1) % n;
      Triangle a{next, i, outer_count + i};
      Triangle b{next, outer_count + i, outer_count + next};
      if (to < from) {
        std::swap(a[1], a[2]);
        std::swap(b[1], b[2]);
      }
      shape.triangles.push_back(a);
      shape.triangles.push_back(b);
    }
    return shape.ToMesh();
  };
  for (const float gap : {0.0F, 0.5F}) {
    const Attempt attempt = Join({tube(0, 10, 32), tube(20 + gap, 10 + gap, 20)}, 1, 0);
    EXPECT_EQ(attempt.openings, 4U);
    ASSERT_EQ(attempt.pairs.size(), 2U);
    ASSERT_TRUE(attempt.has_worked());
    const Mesh& mesh = *attempt.joined().mesh.mesh;
    ExpectOneSolid(mesh);
    const auto touched =
        Combine(mesh, *BoxShape({-2, -2, -5}, {2, 2, 30}).ToMesh(), BooleanOperation::kIntersect);
    EXPECT_FALSE(std::get<BooleanResult>(touched).mesh);
  }
}

TEST(JoinOpeningsTest, OpeningsWithoutAPartnerStay) {
  // Open at both ends, and another one that is far away.
  const Attempt attempt = Join(
      {Cup(Circle(12, 5), 0, 10, false).ToMesh(), Cup(Circle(12, 5), 20, 10.2F).ToMesh()}, 0.5, 0);
  EXPECT_EQ(attempt.openings, 3U);
  EXPECT_EQ(attempt.pairs.size(), 1U);
  ASSERT_TRUE(attempt.has_worked());
  EXPECT_EQ(CheckMesh(*attempt.joined().mesh.mesh).holes.size(), 1U);
}

TEST(JoinOpeningsTest, OnlyOpeningsThatLookAtEachOtherAreNearEnough) {
  const MeshPtr low = Cup(Circle(12, 5), 0, 10).ToMesh();
  const auto pairs_with = [&](const MeshPtr& other, double gap) {
    return PairOpenings(FindOpenings(std::vector{low, other}), gap).size();
  };
  EXPECT_EQ(pairs_with(Cup(Circle(12, 5), 20, 10.4F).ToMesh(), 0.5), 1U);
  EXPECT_EQ(pairs_with(Cup(Circle(12, 5), 20, 10.6F).ToMesh(), 0.5), 0U);
  // This one looks the same way.
  EXPECT_EQ(pairs_with(Cup(Circle(12, 5), 5, 10.4F).ToMesh(), 0.5), 0U);
}

TEST(JoinOpeningsTest, PairsCanBeChosen) {
  // One has two openings, and the farther one is wanted.
  const std::vector<MeshPtr> meshes = {Cup(Circle(12, 5), 0, 10, false).ToMesh(),
                                       Cup(Circle(12, 5), 30, 13).ToMesh(),
                                       Cup(Circle(12, 5), -20, -0.2F).ToMesh()};
  const std::vector<Opening> openings = FindOpenings(meshes);
  ASSERT_EQ(openings.size(), 4U);
  const auto of_mesh = [&](std::size_t mesh, bool is_high) {
    return static_cast<std::size_t>(
        std::ranges::find_if(openings,
                             [&](const Opening& opening) {
                               return opening.mesh == mesh && (opening.outline[0].z > 5) == is_high;
                             }) -
        openings.begin());
  };
  const OpeningPair high{of_mesh(0, true), of_mesh(1, true)};
  EXPECT_EQ(PairOpenings(openings, 0.5).size(), 1U);
  const std::vector<OpeningPair> both =
      PairOpenings(openings, 0.5, {.pairs = {high}, .left_open = {}});
  ASSERT_EQ(both.size(), 2U);
  EXPECT_EQ(both[0], high);
  EXPECT_EQ(PairOpenings(openings, 0.5, {.pairs = {high}, .left_open = {of_mesh(2, false)}}),
            std::vector{high});
  // Not within one mesh, and not twice.
  EXPECT_EQ(PairOpenings(openings, 0,
                         {.pairs = {{of_mesh(0, true), of_mesh(0, false)}, high, high, {9, 0}},
                          .left_open = {}}),
            std::vector{high});
}

TEST(JoinOpeningsTest, SaysWhatIsNew) {
  const Shape low = Cup(Circle(24, 5), 0, 10);
  const Shape high = Cup(Circle(24, 5), 20, 10.2F);
  const std::size_t old_count = low.triangles.size() + high.triangles.size();
  const Attempt band = Join({low.ToMesh(), high.ToMesh()}, 1, 0);
  ASSERT_TRUE(band.has_worked());
  EXPECT_EQ(band.joined().added.size(), 48U);
  EXPECT_EQ(band.joined().added.front(), old_count);
  EXPECT_TRUE(band.joined().moved.empty());
  const Attempt moved = Join({low.ToMesh(), high.ToMesh()}, 1, 0.1);
  ASSERT_TRUE(moved.has_worked());
  EXPECT_TRUE(moved.joined().added.empty());
  // The walls, but not what closes the far ends.
  EXPECT_EQ(moved.joined().moved.size(), 96U);
  // Edges that cross each other in one plane.
  const Attempt step = Join({low.ToMesh(), Cup(Square(4.5), 20, 10).ToMesh()}, 6, 0);
  ASSERT_TRUE(step.has_worked());
  EXPECT_EQ(step.joined().way, Way::kStep);
  EXPECT_FALSE(step.joined().added.empty());
}

TEST(JoinOpeningsTest, SurfacesThatPassThroughEachOtherAreRefused) {
  // The narrow one reaches through the wall of the other.
  const Attempt attempt =
      Join({Cup(Circle(12, 5), 0, 10).ToMesh(), Cup(Circle(12, 5, 3), 20, 8).ToMesh()}, 3, 0);
  ASSERT_EQ(attempt.pairs.size(), 1U);
  ASSERT_FALSE(attempt.has_worked());
  EXPECT_EQ(std::get<JoinError>(attempt.result), JoinError::kCrossing);
}

TEST(JoinOpeningsTest, CanBeCanceled) {
  const std::vector<MeshPtr> meshes = {Cup(Circle(12, 5), 0, 10).ToMesh(),
                                       Cup(Circle(12, 5), 20, 10).ToMesh()};
  SolidProgress progress;
  progress.Cancel();
  const auto result = JoinOpenings(meshes, PairOpenings(FindOpenings(meshes), 1), 0, progress);
  ASSERT_TRUE(std::holds_alternative<JoinError>(result));
  EXPECT_EQ(std::get<JoinError>(result), JoinError::kCanceled);
}

}  // namespace
}  // namespace mulciber
