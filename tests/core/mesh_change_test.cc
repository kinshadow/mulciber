#include "core/document/mesh_change.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/coloring.h"
#include "core/document/mesh_edit.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/mesh_faults.h"
#include "core/mesh_ops/runner/operations.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

constexpr ObjectId kId{1};
constexpr EditedPart kPlace{{kId, 0}, 0};

ElementSet SetOf(const MeshElements& elements, ElementKind kind,
                 const std::vector<std::uint32_t>& chosen) {
  ElementSet result = elements.None(kind);
  for (const std::uint32_t element : chosen) {
    result.Set(element, true);
  }
  return result;
}

// Triangles 2 and 3 are the top.
MeshPtr Box() { return BoxShape({0, 0, 0}, {10, 20, 30}).ToMesh(); }

MeshPtr BoxWithoutTop() {
  Shape box = BoxShape({0, 0, 0}, {10, 20, 30});
  box.triangles.erase(box.triangles.begin() + 2, box.triangles.begin() + 4);
  return box.ToMesh();
}

TEST(MeshChangeTest, SelectionsSurviveTheWayToAnOperationAndBack) {
  for (const MeshPtr& mesh : {Box(), TakenApart(BoxShape({0, 0, 0}, {1, 2, 3})).ToMesh()}) {
    const MeshElements elements(mesh);
    for (const ElementKind kind :
         {ElementKind::kVertex, ElementKind::kEdge, ElementKind::kTriangle, ElementKind::kShell}) {
      const ElementSet set = kind == ElementKind::kShell ? SetOf(elements, kind, {0})
                                                         : SetOf(elements, kind, {1, 4, 6});
      EXPECT_EQ(FromOperation(elements, ForOperation(elements, set), kind), set);
    }
  }
}

TEST(MeshChangeTest, FindsWhatToExtrude) {
  const MeshElements box(Box());
  const ToExtrude top = FindToExtrude(box, SetOf(box, ElementKind::kTriangle, {2, 3}), {});
  EXPECT_EQ(top.selection.triangles, (std::vector<std::uint32_t>{2, 3}));
  EXPECT_NEAR(top.normal.z, 1, 1e-9);
  EXPECT_FALSE(top.is_sheet || top.makes_tips);
  // Vertices with triangles between them count as those.
  EXPECT_EQ(
      FindToExtrude(box, SetOf(box, ElementKind::kVertex, {4, 5, 6, 7}), {}).selection.triangles,
      (std::vector<std::uint32_t>{2, 3}));
  std::uint32_t highest = 0;
  while (box.Position(highest) != Vec3f{10, 20, 30}) {
    ++highest;
  }
  const ToExtrude corner = FindToExtrude(box, SetOf(box, ElementKind::kVertex, {highest}), {});
  EXPECT_TRUE(corner.makes_tips);
  EXPECT_EQ(corner.selection.vertices, (std::vector<std::uint32_t>{box.MeshVertex(highest)}));
  EXPECT_GT(corner.normal.x, 0);
  // Everything looks everywhere.
  const ToExtrude all = FindToExtrude(box, SetOf(box, ElementKind::kShell, {0}), {});
  EXPECT_EQ(all.normal, (Vec3d{0, 0, 1}));
  EXPECT_FALSE(all.is_sheet);

  const MeshElements open(BoxWithoutTop());
  const ToExtrude rim = FindToExtrude(open, SetOf(open, ElementKind::kVertex, {4, 5}), {});
  EXPECT_EQ(rim.selection.edges.size(), 1U);
  EXPECT_EQ(rim.closed_edges, 0U);
  EXPECT_TRUE(FindToExtrude(open, SetOf(open, ElementKind::kShell, {0}), {}).is_sheet);
  EXPECT_EQ(FindToExtrude(box, SetOf(box, ElementKind::kEdge, {0, 1}), {}).closed_edges, 2U);
}

TEST(MeshChangeTest, TheNormalPointsOutwardsInAMirroredPart) {
  const MeshElements box(Box());
  const Matrix4 mirrored = ScalingAround({-1, 1, 1}, {});
  EXPECT_NEAR(FindToExtrude(box, SetOf(box, ElementKind::kTriangle, {2, 3}), mirrored).normal.z, 1,
              1e-9);
}

class ChangedPartTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("move_vertices") == nullptr || FindOperation("extrude") == nullptr) {
      GTEST_SKIP();
    }
    Part part;
    part.name = "Box";
    part.mesh = Box();
    // Stretched, turned and moved.
    const Matrix4 transform = Matrix4::Translation({50, 60, 0}) * RotationAround(Axis::kZ, 90, {}) *
                              ScalingAround({2, 1, 1}, {});
    scene_.objects = {Object{kId, "Box", {part}, {{0, transform}}}};
  }

  ChangedObjects Changed(std::string_view operation, const MeshSelection& selection,
                         const std::optional<OperationSettings>& settings) {
    EXPECT_TRUE(settings);
    SolidProgress progress;
    MemoryBudget memory;
    auto run = WithOperation(scene_, kPlace, operation, selection,
                             settings.value_or(OperationSettings()), progress, memory);
    EXPECT_TRUE(std::holds_alternative<ChangedObjects>(run));
    return std::get<ChangedObjects>(std::move(run));
  }

  Matrix4 World() const { return WorldOf(scene_, kPlace); }

  Scene scene_;
};

TEST_F(ChangedPartTest, WhatTheUserWantsIsMeantInTheWorld) {
  const Bounds before = scene_.WorldBounds().value_or(Bounds());
  EXPECT_NEAR(before.size().y, 20, 1e-5);
  const MeshSelection top{.triangles = {2, 3}};
  const ChangedObjects moved =
      Changed("move_vertices", top, SettingsForMoving(World(), Matrix4::Translation({0, 3, 4}), 0));
  const Bounds after = moved.scene.WorldBounds().value_or(Bounds());
  EXPECT_NEAR(after.maximum.y, before.maximum.y + 3, 1e-5);
  EXPECT_NEAR(after.maximum.z, 34, 1e-5);
  EXPECT_EQ(moved.selected.triangles, top.triangles);

  const ChangedObjects pulled =
      Changed("extrude", top, SettingsForExtruding(World(), {.move = {0, 3, 4}}));
  EXPECT_NEAR(pulled.scene.WorldBounds().value_or(Bounds()).maximum.y, before.maximum.y + 3, 1e-5);
  // Each side goes 1 mm outwards, although the mesh is stretched.
  std::vector<std::uint32_t> all;
  for (std::uint32_t i = 0; i < 12; ++i) {
    all.push_back(i);
  }
  const ChangedObjects grown = Changed(
      "extrude", {.triangles = all}, SettingsForExtruding(World(), {.move = {}, .own_way_mm = 1}));
  const Vec3d size = grown.scene.WorldBounds().value_or(Bounds()).size();
  EXPECT_NEAR(size.x, before.size().x + 2, 1e-4);
  EXPECT_NEAR(size.y, before.size().y + 2, 1e-4);
  EXPECT_NEAR(size.z, before.size().z + 2, 1e-4);
}

TEST_F(ChangedPartTest, PaintingMovesWithItsTriangle) {
  // Part of a triangle is painted, so that it matters where its corners are.
  Part& part = scene_.objects[0].parts[0];
  auto colors = std::make_shared<SurfaceColors>();
  colors->paint_text = "4C14C1";
  colors->painted = {{2, 3, 0}, {8, 3, 3}};
  part.surface = colors;
  const ChangedObjects moved =
      Changed("move_vertices", {.triangles = {2, 3}},
              SettingsForMoving(World(), Matrix4::Translation({13, 7, 40}), 0));
  EXPECT_EQ(*moved.scene.objects[0].parts[0].surface, *colors);
  const ChangedObjects pulled =
      Changed("extrude", {.triangles = {2, 3}}, SettingsForExtruding(World(), {.move = {9, 9, 9}}));
  EXPECT_EQ(*pulled.scene.objects[0].parts[0].surface, *colors);
}

TEST(MeshChangeTest, AFlatPartCannotBeChanged) {
  const Matrix4 flat = ScalingAround({1, 1, 0}, {});
  EXPECT_FALSE(SettingsForMoving(flat, {}, 0));
  EXPECT_FALSE(SettingsForExtruding(flat, {.move = {0, 0, 1}}));
}

Vec3d Moved(const Matrix4& change, const Vec3d& place) { return change.TransformPoint(place); }

TEST(MeshChangeTest, LinesUpOnAPlaneOrALine) {
  const MeshElements box(Box());
  const ElementSet all = SetOf(box, ElementKind::kShell, {0});
  const auto change = [&](LineUp line_up, const Matrix4& axes = {}) {
    return LineUpChange(box, all, {}, axes, line_up);
  };
  const auto expect_near = [](const Vec3d& a, const Vec3d& b) {
    EXPECT_LT(Length(a - b), 1e-6) << a.x << " " << a.y << " " << a.z;
  };
  expect_near(Moved(change(LineUp::kSameZ), {1, 2, 3}), {1, 2, 15});
  expect_near(Moved(change(LineUp::kAlongZ), {1, 2, 3}), {5, 10, 3});
  // The box is thinnest along x, and longest along z.
  expect_near(Moved(change(LineUp::kPlane), {1, 2, 3}), {5, 2, 3});
  expect_near(Moved(change(LineUp::kLine), {1, 2, 3}), {5, 10, 3});
  // Along other axes.
  const Matrix4 turned = RotationAround(Axis::kY, 90, {});
  expect_near(Moved(change(LineUp::kSameZ, turned), {1, 2, 3}), {5, 2, 3});
  // Two vertices have no best plane, but still get a result.
  const ElementSet two = SetOf(box, ElementKind::kVertex, {0, 5});
  const Matrix4 line = LineUpChange(box, two, {}, {}, LineUp::kLine);
  expect_near(Moved(line, ToDouble(box.Position(5))), ToDouble(box.Position(5)));
}

TEST(MeshChangeTest, UsesWhatFitsOfASelection) {
  const MeshElements box(Box());
  // Vertices become the triangles or edges between them.
  const ElementSet top = SetOf(box, ElementKind::kVertex, {4, 5, 6, 7});
  EXPECT_EQ(ToDivide(box, top, 2).selection.triangles, (std::vector<std::uint32_t>{2, 3}));
  EXPECT_EQ(ToAddFaces(box, top).selection.vertices.size(), 4U);
  const ElementSet five = SetOf(box, ElementKind::kVertex, {0, 4, 5, 6, 7});
  EXPECT_FALSE(ToAddFaces(box, five).selection.edges.empty());
  EXPECT_TRUE(ToDivide(box, SetOf(box, ElementKind::kVertex, {4}), 1).selection.empty());
  // Of 12 triangles, 2 are selected, and one of them may stay.
  Part part;
  part.mesh = Box();
  const MeshJob simplify =
      ToSimplify(part, box, SetOf(box, ElementKind::kTriangle, {2, 3}), 2, {0.5, 0.1});
  EXPECT_EQ(simplify.settings.at("triangles"), 11);
  EXPECT_DOUBLE_EQ(simplify.settings.at("change_mm"), 0.05);
}

TEST(MeshChangeTest, TheEdgeLengthForEvenTrianglesHasLimits) {
  const MeshElements box(Box());
  const ElementSet top = SetOf(box, ElementKind::kTriangle, {2, 3});
  const auto count = [&](double length_mm) {
    const double area = 10 * 20 * 4;  // At twice the size.
    return area / (std::sqrt(3.0) / 4 * length_mm * length_mm);
  };
  EXPECT_NEAR(count(EdgeLengthFor(box, top, 2, 0)), 2, 1e-6);
  EXPECT_EQ(EdgeLengthFor(box, top, 2, 3), 3);
  EXPECT_NEAR(count(EdgeLengthFor(box, top, 2, 1e-9)), 5e6, 1);
  Part part;
  part.mesh = Box();
  const MeshJob job = ToRemesh(part, box, top, 2, 3, false);
  EXPECT_EQ(job.selection.triangles, (std::vector<std::uint32_t>{2, 3}));
  EXPECT_DOUBLE_EQ(job.settings.at("length"), 1.5);
  EXPECT_EQ(job.settings.at("keeps_sharp"), 0);
}

TEST(MeshChangeTest, RebuildingTakesTheSelectionOrEverything) {
  const MeshElements box(Box());
  const MeshJob area = ToRebuild(box, SetOf(box, ElementKind::kTriangle, {2, 3}), 2, 1, 4);
  EXPECT_EQ(area.selection.triangles, (std::vector<std::uint32_t>{2, 3}));
  EXPECT_FALSE(area.takes_all);
  EXPECT_DOUBLE_EQ(area.settings.at("precision"), 0.5);
  EXPECT_DOUBLE_EQ(area.settings.at("gap"), 2);
  // A vertex has no triangle that is selected as a whole.
  const MeshJob vertex = ToRebuild(box, SetOf(box, ElementKind::kVertex, {0}), 1, 1, 0);
  EXPECT_TRUE(vertex.selection.empty());
  EXPECT_FALSE(vertex.takes_all);
  EXPECT_TRUE(ToRebuild(box, box.None(ElementKind::kTriangle), 1, 1, 0).takes_all);
}

TEST(MeshChangeTest, ThickeningGoesWhereTheUserMeansInTheWorld) {
  const MeshPtr mesh = BoxWithoutTop();
  const MeshElements box(mesh);
  // X of the mesh goes along Y of the world, and is twice as long.
  const Matrix4 world = Matrix4::Translation({5, 6, 7}) * RotationAround(Axis::kZ, 90, {}) *
                        ScalingAround({2, 1, 1}, {});
  const ElementSet none = box.None(ElementKind::kTriangle);
  const auto job =
      ToThicken(box, none, world, {.thickness_mm = 3, .other_side = true, .way = Vec3d{0, 1, 0}});
  ASSERT_TRUE(job);
  EXPECT_TRUE(job->takes_all);
  EXPECT_EQ(job->settings.at("thickness"), 3);
  EXPECT_NEAR(job->settings.at("way_x"), -1, 1e-9);
  EXPECT_NEAR(job->settings.at("way_y"), 0, 1e-9);
  EXPECT_NEAR(job->settings.at("mm_x"), 2, 1e-9);
  const auto behind = ToThicken(box, SetOf(box, ElementKind::kVertex, {0}), world, {});
  ASSERT_TRUE(behind);
  EXPECT_FALSE(behind->takes_all || behind->selection.triangles.empty());
  EXPECT_FALSE(behind->settings.contains("way_x"));
  EXPECT_FALSE(ToThicken(box, none, ScalingAround({1, 1, 0}, {}), {}));
}

TEST(MeshChangeTest, FindsTheHollowSideInTheWorld) {
  MemoryBudget memory;
  EXPECT_FALSE(FindHollowSide(*Box(), {}, {}, memory));
  for (const MeshPtr& mesh :
       {BoxWithoutTop(), TakenApart(BoxShape({0, 0, 0}, {1, 1, 1})).ToMesh()}) {
    const Matrix4 world = Matrix4::Translation({100, 0, 0}) * ScalingAround({1, 1, 3}, {});
    const auto side = FindHollowSide(*mesh, {}, world, memory);
    ASSERT_EQ(side.has_value(), mesh->triangles().size() == 10);
    if (side) {
      // From the surface into the box.
      const Vec3d middle = Vec3d{105, 10, 45} - side->place;
      EXPECT_GT(Dot(side->direction, middle), 0);
      EXPECT_NEAR(Length(side->direction), 1, 1e-9);
    }
  }
  EXPECT_EQ(memory.used(), 0U);
}

TEST(MeshChangeTest, SaysWhereThickeningIsNotPossible) {
  if (FindOperation("thicken") == nullptr) {
    GTEST_SKIP() << "thicken isn't in this build";
  }
  const MeshPtr mesh = BoxWithoutTop();
  Scene scene;
  Part whole;
  whole.mesh = mesh;
  scene.objects = {Object{kId, "Box", {whole}, {Instance{}}}};
  const MeshElements box(mesh);
  const ElementSet none = box.None(ElementKind::kTriangle);
  const auto run = [&](const ThickenRequest& request, std::vector<std::uint32_t>& where) {
    const MeshJob job = ToThicken(box, none, {}, request).value_or(MeshJob());
    SolidProgress progress;
    MemoryBudget memory;
    return WithOperation(scene, kPlace, job.operation, job.selection, job.settings, progress,
                         memory, &where);
  };
  std::vector<std::uint32_t> where;
  const auto failed = run({.way = Vec3d{0, 0, 1}}, where);
  EXPECT_EQ(std::get<ObjectChangeError>(failed), ObjectChangeError::kFailed);
  EXPECT_EQ(where.size(), 8U);

  where.clear();
  const auto done = run({}, where);
  const auto& changed = std::get<ChangedObjects>(done);
  EXPECT_TRUE(where.empty());
  EXPECT_EQ(changed.fixed, 1U);
  EXPECT_EQ(changed.short_of + changed.cut_away, 0U);
  const Part* const part = FindPart(changed.scene, kPlace);
  ASSERT_NE(part, nullptr);
  EXPECT_NEAR(VolumeOf(*part->mesh), 10 * 20 * 30 - 6 * 16 * 28, 0.01);
}

TEST(MeshChangeTest, SimplifyingLeavesLinesBetweenColors) {
  Part part;
  part.mesh = Box();
  const MeshElements box(part.mesh);
  const ElementSet all = SetOf(box, ElementKind::kShell, {0});
  EXPECT_EQ(ToSimplify(part, box, all, 1, {}).selection.triangles.size(), 12U);
  auto colors = std::make_shared<SurfaceColors>();
  colors->paint_text = "4";
  colors->painted = {{2, 1, 0}, {3, 1, 0}};
  part.surface = colors;
  // Only what has no corner at the top.
  for (const std::uint32_t triangle : ToSimplify(part, box, all, 1, {}).selection.triangles) {
    for (const std::uint32_t corner : part.mesh->triangles()[triangle]) {
      EXPECT_LT(corner, 4U);
    }
  }
}

// A box without its top and its bottom, taken apart as in an STL file, and twice as large in the
// world.
class RepairJobTest : public testing::Test {
 protected:
  void SetUp() override {
    for (const char* operation : {"stitch", "fill_holes", "fix_facing"}) {
      if (FindOperation(operation) == nullptr) {
        GTEST_SKIP() << operation << " isn't in this build";
      }
    }
    Shape box = BoxShape({0, 0, 0}, {10, 10, 10});
    box.triangles.erase(box.triangles.begin(), box.triangles.begin() + 4);
    Use(TakenApart(box));
  }

  void Use(const Shape& shape) {
    Part part;
    part.name = "Box";
    part.mesh = shape.ToMesh();
    scene_.objects = {Object{kId, "Box", {part}, {{0, ScalingAround({2, 2, 2}, {})}}}};
    elements_.emplace(part.mesh);
  }

  ChangedObjects Done(const MeshJob& job) const {
    SolidProgress progress;
    MemoryBudget memory;
    auto run =
        WithOperation(scene_, kPlace, job.operation, job.selection, job.settings, progress, memory);
    EXPECT_TRUE(std::holds_alternative<ChangedObjects>(run));
    return std::get<ChangedObjects>(std::move(run));
  }

  static MeshReport CheckOf(const ChangedObjects& changed) {
    return CheckMesh(*FindPart(changed.scene, kPlace)->mesh);
  }

  Scene scene_;
  std::optional<MeshElements> elements_;
};

TEST_F(RepairJobTest, FillsTheSelectedHoleOrAllOfThem) {
  const MeshElements& elements = *elements_;
  const auto faults = FindFaults(elements, CheckMesh(*elements.mesh()), {});
  ASSERT_EQ(faults.size(), 2U);
  const ElementSet none = elements.None(ElementKind::kEdge);
  const ElementSet hole = SetOf(elements, ElementKind::kEdge, faults[0].elements);

  const MeshJob one = ToFillHoles(elements, hole, 2, 0, HoleFilling::kFlat);
  EXPECT_FALSE(one.takes_all);
  const ChangedObjects filled = Done(one);
  EXPECT_EQ(filled.fixed, 1U);
  EXPECT_EQ(filled.selected.triangles.size(), 2U);  // What is new.
  EXPECT_EQ(CheckOf(filled).holes.size(), 1U);

  const MeshJob all = ToFillHoles(elements, none, 2, 0, HoleFilling::kMiddle);
  EXPECT_TRUE(all.takes_all);
  EXPECT_EQ(Done(all).fixed, 2U);
  EXPECT_TRUE(CheckOf(Done(all)).is_solid());

  // The outlines are 40 mm long in the mesh, and 80 in the world.
  EXPECT_FALSE(Done(ToFillHoles(elements, none, 2, 79, HoleFilling::kFlat)).is_changed);
  EXPECT_EQ(Done(ToFillHoles(elements, none, 2, 81, HoleFilling::kFlat)).fixed, 2U);

  // The edges of the sides that aren't open are nothing to fill.
  ElementSet inner = elements.Inverted(none);
  for (const FaultPlace& fault : faults) {
    for (const std::uint32_t edge : fault.elements) {
      inner.Set(edge, false);
    }
  }
  const MeshJob nothing = ToFillHoles(elements, inner, 2, 0, HoleFilling::kFlat);
  EXPECT_TRUE(nothing.selection.empty());
  EXPECT_FALSE(nothing.takes_all);
}

TEST_F(RepairJobTest, StitchesByTheDistanceInTheWorld) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.erase(shape.triangles.begin() + 2, shape.triangles.begin() + 4);
  Shape lid;
  lid.vertices = {{0, 0, 10.1F}, {10, 0, 10.1F}, {10, 10, 10.1F}, {0, 10, 10.1F}};
  lid.triangles = {{0, 1, 2}, {0, 2, 3}};
  shape.Add(lid);
  Use(shape);
  const ElementSet none = elements_->None(ElementKind::kTriangle);
  EXPECT_FALSE(Done(ToStitch(*elements_, none, 2, 0.19)).is_changed);
  const ChangedObjects stitched = Done(ToStitch(*elements_, none, 2, 0.21));
  EXPECT_TRUE(CheckOf(stitched).is_solid());
  EXPECT_NEAR(stitched.change_mm, 0.2, 1e-4);
}

TEST_F(RepairJobTest, TurnsWhatIsSelectedOrWhatIsWrong) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  std::swap(shape.triangles[2][0], shape.triangles[2][1]);
  Use(shape);
  const ChangedObjects automatic =
      Done(ToTurnFaces(*elements_, elements_->None(ElementKind::kTriangle)));
  EXPECT_EQ(automatic.fixed, 1U);
  EXPECT_TRUE(CheckOf(automatic).is_solid());
  EXPECT_EQ(automatic.selected.triangles, (std::vector<std::uint32_t>{2}));
  const ChangedObjects chosen =
      Done(ToTurnFaces(*elements_, SetOf(*elements_, ElementKind::kTriangle, {3})));
  EXPECT_EQ(chosen.fixed, 1U);
  EXPECT_FALSE(CheckOf(chosen).is_solid());
  EXPECT_TRUE(
      ToTurnFaces(*elements_, SetOf(*elements_, ElementKind::kEdge, {0})).selection.empty());
}

}  // namespace
}  // namespace mulciber
