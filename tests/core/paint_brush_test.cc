#include "core/document/paint_brush.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <numbers>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/coloring.h"
#include "core/document/palette.h"
#include "core/geometry/primitives.h"
#include "core/io/project_reader.h"
#include "core/io/project_writer.h"
#include "core/view/colored_surface.h"

namespace mulciber {
namespace {

constexpr Color kRed{255, 0, 0, 255};
constexpr Color kBlue{0, 0, 255, 255};
constexpr Color kGreen{0, 160, 0, 255};

Part BoxPart(const Vec3d& size) {
  Part part;
  part.mesh = MakeBox(size);
  return part;
}

Scene SceneWith(const Part& part) {
  Scene scene;
  scene.objects = {Object{ObjectId{1}, "Box", {part}, {{0, Matrix4()}}}};
  return scene;
}

// The area in this state, in the units of the mesh.
double AreaOf(const Part& part, std::size_t state) {
  double area = 0;
  if (!part.surface) {
    return area;
  }
  for (const SurfaceColors::Painted& item : part.surface->painted) {
    const Triangle& triangle = part.mesh->triangles()[item.triangle];
    std::vector<PaintPiece> pieces;
    EXPECT_TRUE(ReadPaint(part.surface->TextOf(item),
                          {part.mesh->vertices()[triangle[0]], part.mesh->vertices()[triangle[1]],
                           part.mesh->vertices()[triangle[2]]},
                          pieces));
    for (const PaintPiece& piece : pieces) {
      const Vec3d a = ToDouble(piece.corners[0]);
      area +=
          piece.state == state
              ? Length(Cross(ToDouble(piece.corners[1]) - a, ToDouble(piece.corners[2]) - a)) / 2
              : 0;
    }
  }
  return area;
}

// A triangle on the top of a box, and a place on it.
PaintStroke::Spot OnTop(const Part& part, double x, double y) {
  const double top = part.mesh->bounds().maximum.z;
  const auto& triangles = part.mesh->triangles();
  for (std::uint32_t i = 0; i < triangles.size(); ++i) {
    const auto corner = [&](std::size_t k) {
      return ToDouble(part.mesh->vertices()[triangles[i].at(k)]);
    };
    if (corner(0).z < top || corner(1).z < top || corner(2).z < top) {
      continue;
    }
    const auto side = [&](std::size_t from, std::size_t to) {
      return ((corner(to).x - corner(from).x) * (y - corner(from).y)) -
             ((corner(to).y - corner(from).y) * (x - corner(from).x));
    };
    if (side(0, 1) >= 0 && side(1, 2) >= 0 && side(2, 0) >= 0) {
      return {i, {x, y, top}};
    }
  }
  ADD_FAILURE() << "not on the top";
  return {};
}

class PaintBrushTest : public testing::Test {
 protected:
  PaintStroke Stroke(const Part& part, double radius, std::size_t state,
                     const Matrix4& world = Matrix4()) const {
    return {part, std::make_shared<const MeshFeatures>(part.mesh), world, radius, state};
  }
};

TEST_F(PaintBrushTest, ASpotIsRoundOnLargeTriangles) {
  Part part = BoxPart({100, 100, 10});
  PaintStroke stroke = Stroke(part, 5, 1);
  const PaintStroke::Spot spot = OnTop(part, 7, 3);
  stroke.MoveTo(spot);
  part.surface = stroke.Result();
  ASSERT_NE(part.surface, nullptr);
  EXPECT_NEAR(AreaOf(part, 1), std::numbers::pi * 25, 0.5);
  // Painting the same again changes nothing.
  PaintStroke again = Stroke(part, 5, 1);
  again.MoveTo(spot);
  EXPECT_EQ(*again.Result(), *part.surface);
  // Taking it away leaves nothing.
  PaintStroke eraser = Stroke(part, 5.5, 0);
  eraser.MoveTo(spot);
  EXPECT_EQ(eraser.Result(), nullptr);
}

TEST_F(PaintBrushTest, ALineHasNoGaps) {
  Part part = BoxPart({100, 100, 10});
  PaintStroke stroke = Stroke(part, 2, 3);
  stroke.MoveTo(OnTop(part, -30, -20));
  stroke.MoveTo(OnTop(part, 30, -20));
  part.surface = stroke.Result();
  EXPECT_NEAR(AreaOf(part, 3), (60 * 4) + (std::numbers::pi * 4), 1.5);
  PaintStroke apart = Stroke(BoxPart({100, 100, 10}), 2, 3);
  apart.MoveTo(OnTop(part, -30, -20));
  apart.MoveTo(OnTop(part, 30, -20), true);
  part.surface = apart.Result();
  EXPECT_NEAR(AreaOf(part, 3), std::numbers::pi * 8, 0.5);
}

TEST_F(PaintBrushTest, StaysOnItsSideOfAThinWall) {
  Part part = BoxPart({100, 100, 1});
  PaintStroke stroke = Stroke(part, 5, 1);
  stroke.MoveTo(OnTop(part, 7, 3));
  part.surface = stroke.Result();
  EXPECT_NEAR(AreaOf(part, 1), std::numbers::pi * 25, 0.5);
}

TEST_F(PaintBrushTest, IsRoundOnAStretchedCopy) {
  Part part = BoxPart({20, 20, 5});
  PaintStroke stroke = Stroke(part, 5, 1, ScalingAround({4, 1, 1}, {}));
  PaintStroke::Spot spot = OnTop(part, 1, 0);
  spot.point.x *= 4;
  stroke.MoveTo(spot);
  part.surface = stroke.Result();
  EXPECT_NEAR(AreaOf(part, 1) * 4, std::numbers::pi * 25, 0.5);
}

TEST_F(PaintBrushTest, CoversOtherPaintingOnlyWhereItGoes) {
  Part part = BoxPart({100, 100, 10});
  const PaintStroke::Spot spot = OnTop(part, 7, 3);
  PaintStroke first = Stroke(part, 10, 1);
  first.MoveTo(spot);
  part.surface = first.Result();
  PaintStroke second = Stroke(part, 4, 20);
  second.MoveTo(spot);
  part.surface = second.Result();
  EXPECT_NEAR(AreaOf(part, 20), std::numbers::pi * 16, 0.5);
  EXPECT_NEAR(AreaOf(part, 1), std::numbers::pi * 84, 1);
}

TEST_F(PaintBrushTest, APaletteHasEachColorOnceAndStartsWithThatOfTheObject) {
  Scene scene = SceneWith(BoxPart({10, 10, 10}));
  scene.objects[0].parts[0].color = kBlue;
  EXPECT_EQ(AddToPalette(scene, kRed), 1U);
  EXPECT_EQ(AddToPalette(scene, kBlue), 0U);
  EXPECT_EQ(AddToPalette(scene, kRed), 1U);
  EXPECT_TRUE(scene.has_palette);
  for (std::size_t i = scene.filaments.size(); i < kMostPaletteColors; ++i) {
    EXPECT_TRUE(AddToPalette(scene, {static_cast<std::uint8_t>(i), 1, 1, 255}));
  }
  EXPECT_FALSE(AddToPalette(scene, kGreen));
}

class PaintedFileTest : public PaintBrushTest {
 protected:
  // A blue box with a red spot, and a green one.
  Scene PaintedScene() const {
    Scene scene = SceneWith(BoxPart({50, 50, 10}));
    scene.objects[0].parts[0].color = kBlue;
    Object other = scene.objects[0];
    other.id = ObjectId{2};
    other.name = "Other";
    other.parts[0].color = kGreen;
    other.instances[0].transform = Matrix4::Translation({70, 0, 0});
    scene.objects.push_back(other);
    const std::size_t red = AddToPalette(scene, kRed).value_or(0);
    EXPECT_TRUE(AddToPalette(scene, kGreen));
    Part& part = scene.objects[0].parts[0];
    PaintStroke stroke = Stroke(part, 5, red + 1);
    stroke.MoveTo(OnTop(part, 7, 3));
    part.surface = stroke.Result();
    return scene;
  }
};

TEST_F(PaintedFileTest, IsTheSameAfterSavingAndOpening) {
  const Scene scene = PaintedScene();
  const auto path = std::filesystem::path(testing::TempDir()) / "painted_brush.3mf";
  ASSERT_FALSE(WriteProject(scene, path, "1.0"));
  LoadProgress progress;
  const auto result = LoadProject(path, progress);
  const auto* const loaded = std::get_if<LoadedProject>(&result);
  ASSERT_NE(loaded, nullptr);
  EXPECT_TRUE(loaded->scene.has_palette);
  EXPECT_EQ(loaded->scene.filaments, scene.filaments);
  ASSERT_EQ(loaded->scene.objects.size(), 2U);
  const Part& part = loaded->scene.objects[0].parts[0];
  EXPECT_EQ(part.color, kBlue);
  ASSERT_NE(part.surface, nullptr);
  EXPECT_EQ(*part.surface, *scene.objects[0].parts[0].surface);
  EXPECT_EQ(loaded->scene.objects[1].parts[0].color, kGreen);
  EXPECT_EQ(loaded->scene.objects[1].parts[0].surface, nullptr);
  std::filesystem::remove(path);
}

TEST_F(PaintedFileTest, OthersFindAllColorsAsPainting) {
  const Scene scene = PaintedScene();
  // The first filament is blue, so only the other object needs painting all over.
  const Part first = ForOtherPrograms(scene.objects[0].parts[0], scene);
  EXPECT_NEAR(AreaOf(first, 2), std::numbers::pi * 25, 0.5);
  // The rest of the two triangles that it goes over.
  EXPECT_NEAR(AreaOf(first, 1), (50 * 50) - (std::numbers::pi * 25), 0.5);
  const Part second = ForOtherPrograms(scene.objects[1].parts[0], scene);
  EXPECT_NEAR(AreaOf(second, 3), (2 * 50 * 50) + (4 * 50 * 10), 1e-3);
}

TEST_F(PaintedFileTest, KeepsItsColorsWhenPastedIntoAnotherDocument) {
  const Scene source = PaintedScene();
  int next = 10;
  const auto new_id = [&next] { return ObjectId{static_cast<std::uint64_t>(next++)}; };
  const Selection all = {{ObjectId{1}, 0}};
  Scene target = SceneWith(BoxPart({5, 5, 5}));
  target.filaments = {kGreen, {200, 10, 10, 255}};  // A project.
  const Added in_project = WithCopies(target, source, all, new_id);
  EXPECT_EQ(in_project.scene.filaments, target.filaments);
  EXPECT_NEAR(AreaOf(in_project.scene.objects.back().parts[0], 2), std::numbers::pi * 25, 0.5);
  // One with other colors gets those that it lacks.
  Scene painted = SceneWith(BoxPart({5, 5, 5}));
  ASSERT_TRUE(AddToPalette(painted, kGreen));
  const Added in_painted = WithCopies(painted, source, all, new_id);
  ASSERT_EQ(in_painted.scene.filaments.size(), 3U);
  EXPECT_EQ(in_painted.scene.filaments.back(), kRed);
  EXPECT_NEAR(AreaOf(in_painted.scene.objects.back().parts[0], 3), std::numbers::pi * 25, 0.5);
}

TEST_F(PaintBrushTest, WhatIsntPaintedOfATriangleKeepsItsColor) {
  Part part = BoxPart({50, 50, 10});
  Scene scene = SceneWith(part);
  std::vector<std::uint32_t> all(12);
  for (std::uint32_t i = 0; i < all.size(); ++i) {
    all[i] = i;
  }
  scene = WithTrianglesColored(scene, ObjectId{1}, 0, all, kGreen);
  const std::size_t red = AddToPalette(scene, kRed).value_or(0);
  Part& colored = scene.objects[0].parts[0];
  PaintStroke stroke = Stroke(colored, 5, red + 1);
  stroke.MoveTo(OnTop(colored, 7, 3));
  colored.surface = stroke.Result();
  const ColoredSurface surface =
      MakeColoredSurface(*colored.mesh, *colored.surface, scene.filaments, kBlue);
  for (const auto& vertex : surface.vertices) {
    EXPECT_TRUE(vertex.color == kGreen || vertex.color == kRed);
  }
}

}  // namespace
}  // namespace mulciber
