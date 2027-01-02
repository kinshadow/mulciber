#include "core/geometry/flat_outline.h"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/io/primitive_records.h"
#include "core/io/project_reader.h"
#include "core/io/project_writer.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

using Kind = FlatShape::Kind;
constexpr double kPi = std::numbers::pi;

FlatShape Box(double x, double y, double width, double height) {
  return {.kind = Kind::kRectangle, .place = {x, y}, .width = width, .height = height};
}

FlatShape Circle(double x, double y, double diameter) {
  return {.kind = Kind::kCircle, .place = {x, y}, .width = diameter};
}

FlatShape Hole(FlatShape shape) {
  shape.is_hole = true;
  return shape;
}

MeshPtr Made(const FlatOutline& outline) {
  EXPECT_TRUE(IsValid(outline));
  const auto result = MakeOutline(outline);
  const auto* const mesh = std::get_if<MeshPtr>(&result);
  if (mesh == nullptr) {
    ADD_FAILURE() << "fault " << static_cast<int>(std::get<OutlineFault>(result));
    return MakeBox({1, 1, 1});
  }
  EXPECT_TRUE(CheckMesh(**mesh).is_solid());
  return *mesh;
}

void ExpectBounds(const Mesh& mesh, const Vec3d& minimum, const Vec3d& maximum) {
  EXPECT_NEAR(Length(mesh.bounds().minimum - minimum), 0, 0.02);
  EXPECT_NEAR(Length(mesh.bounds().maximum - maximum), 0, 0.02);
}

TEST(FlatOutlineTest, RaisesShapesWithHoles) {
  FlatShape plate = Box(0, 0, 40, 20);
  plate.corner = 5;
  const MeshPtr mesh =
      Made({.shapes = {plate, Hole(Circle(-10, 0, 6)), Hole(Circle(10, 0, 6))}, .depth_mm = 3});
  ExpectBounds(*mesh, {-20, -10, 0}, {20, 10, 3});
  const double area = (40 * 20) - ((4 - kPi) * 25) - (2 * kPi * 9);
  EXPECT_NEAR(VolumeOf(*mesh), 3 * area, 2);
}

TEST(FlatOutlineTest, AHoleTakesAwayOnlyFromWhatWasThereBefore) {
  const MeshPtr mesh = Made(
      {.shapes = {Box(0, 0, 20, 20), Hole(Box(0, 0, 10, 10)), Box(0, 0, 4, 4)}, .depth_mm = 1});
  EXPECT_NEAR(VolumeOf(*mesh), 400 - 100 + 16, 1e-3);
}

TEST(FlatOutlineTest, GoesIntoAFaceOrOverIt) {
  FlatOutline outline{.shapes = {Box(5, 5, 10, 10)}, .depth_mm = 4, .is_on_face = true};
  ExpectBounds(*Made(outline), {0, 0, -0.1}, {10, 10, 4});
  outline.use = OutlineUse::kCut;
  ExpectBounds(*Made(outline), {0, 0, -4}, {10, 10, 0.1});
}

TEST(FlatOutlineTest, PathsHaveLinesAndArcs) {
  // A slot: two lines, and half a circle at each end. It goes around in either direction.
  const FlatShape slot{.kind = Kind::kPath,
                       .place = {-10, -5},
                       .steps = {{{10, -5}}, {{10, 5}, 1}, {{-10, 5}}, {{-10, -5}, 1}}};
  const FlatShape other_way{.kind = Kind::kPath,
                            .place = {-10, -5},
                            .steps = {{{-10, 5}, -1}, {{10, 5}}, {{10, -5}, -1}}};
  for (const FlatShape& shape : {slot, other_way}) {
    const MeshPtr mesh = Made({.shapes = {shape}, .depth_mm = 1});
    ExpectBounds(*mesh, {-15, -5, 0}, {15, 5, 1});
    EXPECT_NEAR(VolumeOf(*mesh), 200 + (kPi * 25), 0.5);
  }
}

TEST(FlatOutlineTest, TurnedShapesStandOnThePlaneWithAnUprightAxis) {
  // A ring, drawn to the left of its axis, and the same above a level one.
  const FlatOutline upright{.shapes = {Box(-10, 30, 4, 6)}, .use = OutlineUse::kTurn};
  const FlatOutline level{
      .shapes = {Box(30, 12, 6, 4)}, .use = OutlineUse::kTurn, .is_axis_level = true, .axis_mm = 2};
  for (const FlatOutline& outline : {upright, level}) {
    const MeshPtr mesh = Made(outline);
    ExpectBounds(*mesh, {-12, -12, 0}, {12, 12, 6});
    EXPECT_NEAR(VolumeOf(*mesh), kPi * (144 - 64) * 6, 5);
  }
}

TEST(FlatOutlineTest, TurnsAroundItsAxisOnAFaceAndStartsUpward) {
  FlatOutline outline{.shapes = {Box(10, 0, 4, 6)},
                      .use = OutlineUse::kTurn,
                      .is_on_face = true,
                      .turn_degrees = 90,
                      .axis_mm = 0};
  ExpectBounds(*Made(outline), {0, -3, 0}, {12, 3, 12});
  outline.axis_mm = 20;
  ExpectBounds(*Made(outline), {8, -3, 0}, {20, 3, 12});
  outline.is_axis_level = true;
  outline.axis_mm = -3;
  const MeshPtr mesh = Made(outline);
  ExpectBounds(*mesh, {8, -3, 0}, {12, 3, 6});
  EXPECT_NEAR(VolumeOf(*mesh), kPi * 36 * 4 / 4, 0.5);
  outline.axis_mm = 3;
  EXPECT_GT(VolumeOf(*Made(outline)), 0);
}

TEST(FlatOutlineTest, SaysWhyThereIsNoSolid) {
  const auto fault = [](const FlatOutline& outline) {
    const auto result = MakeOutline(outline);
    const auto* const found = std::get_if<OutlineFault>(&result);
    return found != nullptr ? std::optional(*found) : std::nullopt;
  };
  EXPECT_EQ(fault({}), OutlineFault::kEmpty);
  EXPECT_EQ(fault({.shapes = {Box(0, 0, 1, 1), Hole(Box(0, 0, 2, 2))}}), OutlineFault::kEmpty);
  EXPECT_EQ(fault({.shapes = {{.kind = Kind::kPath, .steps = {{{5, 0}}}}}}), OutlineFault::kEmpty);
  EXPECT_EQ(fault({.shapes = {Box(0, 0, 4, 4)}, .use = OutlineUse::kTurn}),
            OutlineFault::kCrossesAxis);
}

TEST(FlatOutlineTest, CorrectsNumbersAndRefusesWhatIsNone) {
  FlatShape shape = Box(0, 0, 10, 4);
  shape.corner = 50;
  const FlatOutline corrected = Corrected({.shapes = {shape}, .depth_mm = -1, .turn_degrees = 700});
  EXPECT_EQ(corrected.shapes[0].corner, 2);
  EXPECT_EQ(corrected.turn_degrees, 360);
  EXPECT_TRUE(IsValid(corrected));
  EXPECT_FALSE(IsValid({.shapes = {shape}}));
  EXPECT_FALSE(IsValid({.shapes = {Box(std::nan(""), 0, 1, 1)}}));
  EXPECT_FALSE(IsValid({.shapes = {Circle(0, std::numeric_limits<double>::infinity(), 1)}}));
}

TEST(FlatOutlineTest, FillsTheSameAreaFlat) {
  double area = 0;
  for (const auto& t : FilledAreas({Box(0, 0, 20, 20), Hole(Box(0, 0, 10, 10))})) {
    area += (((t[1].x - t[0].x) * (t[2].y - t[0].y)) - ((t[1].y - t[0].y) * (t[2].x - t[0].x))) / 2;
  }
  EXPECT_NEAR(area, 300, 1e-6);
  EXPECT_TRUE(FilledAreas({}).empty());
}

TEST(FlatOutlineTest, FindsCornersBeforeLinesBeforeAreas) {
  const std::vector<FlatShape> shapes = {Box(0, 0, 20, 20), Circle(0, 0, 6)};
  EXPECT_EQ(GripAt(shapes, {9.6, 9.7}, 1), (OutlineGrip{0, 2}));
  EXPECT_EQ(GripAt(shapes, {10.5, 3}, 1), (OutlineGrip{0, std::nullopt}));
  EXPECT_EQ(GripAt(shapes, {0.5, 0.5}, 1), (OutlineGrip{1, std::nullopt}));
  EXPECT_EQ(GripAt(shapes, {6, 6}, 1), (OutlineGrip{0, std::nullopt}));
  EXPECT_EQ(GripAt(shapes, {12, 3}, 1), std::nullopt);
}

TEST(FlatOutlineTest, MovesCornersAndShapes) {
  const FlatShape box = WithCornerAt(Box(0, 0, 20, 20), 2, {30, 5});
  EXPECT_EQ(box.place, (FlatPoint{10, -2.5}));
  EXPECT_EQ(box.width, 40);
  EXPECT_EQ(box.height, 15);
  EXPECT_EQ(WithCornerAt(Circle(1, 1, 2), 0, {4, 5}).width, 10);
  const FlatShape path{.kind = Kind::kPath, .steps = {{{10, 0}}, {{10, 10}}, {{0, 0}}}};
  EXPECT_EQ(CornersOf(path).size(), 3U);
  const FlatShape moved = WithCornerAt(path, 0, {-5, 0});
  EXPECT_EQ(moved.place, (FlatPoint{-5, 0}));
  EXPECT_EQ(moved.steps[2].end, moved.place);
  EXPECT_EQ(Moved(path, 1, 2).steps[1].end, (FlatPoint{11, 12}));
}

TEST(FlatOutlineTest, ArcsGoThroughThreePlacesAndHaveARadius) {
  EXPECT_NEAR(BulgeThrough({1, 0}, {0, 1}, {-1, 0}), 1, 1e-12);
  EXPECT_NEAR(BulgeThrough({1, 0}, {0, -1}, {-1, 0}), -1, 1e-12);
  EXPECT_EQ(BulgeThrough({0, 0}, {1, 0}, {2, 0}), 0);
  // Three quarters of a circle with a radius of 1.
  const double large = BulgeThrough({1, 0}, {-1, 0}, {0, -1});
  const double distance = std::numbers::sqrt2;
  EXPECT_NEAR(4 * std::atan(large), 1.5 * kPi, 1e-9);
  EXPECT_NEAR(RadiusOf(distance, large), 1, 1e-9);
  EXPECT_NEAR(BulgeWithRadius(distance, 1, large), large, 1e-9);
  EXPECT_NEAR(RadiusOf(distance, BulgeWithRadius(distance, 7, -0.2)), 7, 1e-9);
  EXPECT_LT(BulgeWithRadius(distance, 7, -0.2), 0);
  EXPECT_NEAR(BulgeWithRadius(10, 1, 0.1), 1, 1e-9);
}

TEST(FlatOutlineTest, IsStoredAndReadAgain) {
  FlatShape plate = Box(1, 2, 30, 20);
  plate.corner = 2.5;
  const FlatShape path{.kind = Kind::kPath, .steps = {{{10, 0}}, {{10, 10}, 0.3}}, .is_hole = true};
  const FlatOutline outline{.shapes = {plate, Hole(Circle(3, 4, 5)), path},
                            .use = OutlineUse::kTurn,
                            .depth_mm = 7,
                            .is_on_face = true,
                            .turn_degrees = 200,
                            .is_axis_level = true,
                            .axis_mm = -40};
  OwnData data;
  data.outlines[7] = {"abc", std::make_shared<const FlatOutline>(outline)};
  const std::string json = ToJson(data);
  EXPECT_EQ(ParseOwnData(json), data);
  // What was damaged is left out.
  const auto count_after = [&json](const std::string& from, const std::string& to) {
    std::string changed = json;
    changed.replace(changed.find(from), from.size(), to);
    return ParseOwnData(changed).outlines.size();
  };
  EXPECT_EQ(count_after("\"circle\"", "\"star\""), 0U);
  EXPECT_EQ(count_after("\"turn\"", "\"turm\""), 0U);
  EXPECT_EQ(count_after("200.0", "1e9"), 0U);
}

TEST(FlatOutlineTest, StaysInAFileUntilTheMeshChanges) {
  const FlatOutline outline{.shapes = {Box(0, 0, 10, 10), Hole(Circle(0, 0, 4))}};
  Part part;
  part.mesh = Made(outline);
  part.outline = std::make_shared<const FlatOutline>(outline);
  Scene scene;
  scene.objects = {Object{ObjectId{1}, "Plate", {part}, {{}}}};
  const auto path = std::filesystem::path(testing::TempDir()) / "outline.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.0"));
  LoadProgress progress;
  const auto result = LoadProject(path, progress);
  const auto* const loaded = std::get_if<LoadedProject>(&result);
  ASSERT_NE(loaded, nullptr);
  Part read = loaded->scene.objects.at(0).parts.at(0);
  ASSERT_NE(read.outline, nullptr);
  EXPECT_EQ(*read.outline, outline);
  read.ForgetSettings();
  EXPECT_EQ(read.outline, nullptr);
  std::filesystem::remove(path);
}

}  // namespace
}  // namespace mulciber
