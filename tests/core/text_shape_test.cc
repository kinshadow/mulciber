#include "core/geometry/text_shape.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "core/document/document.h"
#include "core/geometry/boolean.h"
#include "core/geometry/mesh_check.h"
#include "core/io/primitive_records.h"

namespace mulciber {
namespace {

OutlineLoop Rectangle(double left, double bottom, double right, double top, bool is_hole = false) {
  OutlineLoop loop{{left, bottom},
                   {{.end = {right, bottom}}, {.end = {right, top}}, {.end = {left, top}}}};
  if (is_hole) {
    std::swap(loop.steps[0], loop.steps[2]);
  }
  return loop;
}

// Two letters on one line: a frame, which has a hole, and a bar that goes below the line.
TextShape MakeTwo() {
  TextShape text{.text = "og", .font = "Test", .height_mm = 10, .depth_mm = 2};
  text.glyphs = {{Rectangle(0, 0, 1, 1), Rectangle(0.25, 0.25, 0.75, 0.75, true)},
                 {Rectangle(0, -0.5, 0.5, 1)}};
  text.lines = {{{{0, 0, {0, 0}}, {1, 1, {1.5, 0}}}, 2, 2}};
  return text;
}

double VolumeOf(const TextShape& text) {
  const MeshPtr mesh = MakeText(text);
  return mesh ? SolidVolume(*mesh).value_or(-1) : 0;
}

TEST(TextShapeTest, IsASolidWithHoles) {
  const TextShape text = MakeTwo();
  ASSERT_TRUE(IsValid(text));
  const MeshPtr mesh = MakeText(text);
  ASSERT_TRUE(mesh);
  EXPECT_NEAR(SolidVolume(*mesh).value_or(0), 2 * (100 - 25 + 75), 1e-3);
  const Bounds bounds = mesh->bounds();
  EXPECT_NEAR(bounds.minimum.x, -10, 1e-5);
  EXPECT_NEAR(bounds.maximum.x, 10, 1e-5);
  // Capital letters are in the middle, and what goes below them doesn't matter.
  EXPECT_NEAR(bounds.maximum.y, 5, 1e-5);
  EXPECT_NEAR(bounds.minimum.y, -10, 1e-5);
  EXPECT_NEAR(bounds.minimum.z, 0, 1e-6);
  EXPECT_NEAR(bounds.maximum.z, 2, 1e-6);
}

TEST(TextShapeTest, FontsMayTurnTheirOutlinesEitherWay) {
  TextShape text = MakeTwo();
  text.glyphs[0] = {Rectangle(0, 0, 1, 1, true), Rectangle(0.25, 0.25, 0.75, 0.75)};
  EXPECT_NEAR(VolumeOf(text), 300, 1e-3);
}

TEST(TextShapeTest, LettersThatOverlapBecomeOne) {
  TextShape text = MakeTwo();
  text.letter_gap = -0.75;  // The bar now covers the right side of the frame.
  ASSERT_TRUE(IsValid(text));
  EXPECT_NEAR(VolumeOf(text), 2 * (75 + 75 - 25), 1e-3);
  const MeshPtr mesh = MakeText(text);
  ASSERT_TRUE(mesh);
  EXPECT_TRUE(SolidVolume(*mesh).has_value());
  EXPECT_NEAR(mesh->bounds().size().x, 12.5, 1e-5);
}

TEST(TextShapeTest, StandsOnThePlateToBeReadFromTheFront) {
  TextShape text = MakeTwo();
  text.use = TextUse::kStanding;
  const Bounds bounds = MakeText(text)->bounds();
  EXPECT_NEAR(bounds.minimum.z, 0, 1e-6);
  EXPECT_NEAR(bounds.maximum.z, 15, 1e-5);
  EXPECT_NEAR(bounds.minimum.y, -1, 1e-6);
  EXPECT_NEAR(bounds.maximum.y, 1, 1e-6);
  EXPECT_GT(VolumeOf(text), 0);  // Not inside out.
  // The bar is the right one, from the front.
  EXPECT_NEAR(bounds.minimum.x, -10, 1e-5);
}

TEST(TextShapeTest, OnAFaceItGoesALittleBeyondIt) {
  TextShape text = MakeTwo();
  text.use = TextUse::kRaised;
  EXPECT_NEAR(MakeText(text)->bounds().maximum.z, 2, 1e-6);
  EXPECT_LT(MakeText(text)->bounds().minimum.z, -0.05);
  text.use = TextUse::kCut;
  EXPECT_NEAR(MakeText(text)->bounds().minimum.z, -2, 1e-6);
  EXPECT_GT(MakeText(text)->bounds().maximum.z, 0.05);
}

TEST(TextShapeTest, LinesAreAligned) {
  TextShape text = MakeTwo();
  text.lines.push_back({{{1, 0, {0, 0}}}, 1, 0.5});
  text.line_height = 2;
  text.line_distance = 1.5;
  text.align = TextAlign::kLeft;
  EXPECT_NEAR(MakeText(text)->bounds().minimum.x, 0, 1e-5);
  EXPECT_NEAR(MakeText(text)->bounds().size().y, 10 + 30 + 5, 1e-5);
  text.align = TextAlign::kRight;
  EXPECT_NEAR(MakeText(text)->bounds().maximum.x, 0, 1e-5);
}

TEST(TextShapeTest, CurvesAreSmoothAtAnySize) {
  // About a circle, of four curves.
  constexpr double kControl = 0.5522847498;
  TextShape text = MakeTwo();
  text.glyphs[0] = {{{1, 0},
                     {{true, {1, kControl}, {kControl, 1}, {0, 1}},
                      {true, {-kControl, 1}, {-1, kControl}, {-1, 0}},
                      {true, {-1, -kControl}, {-kControl, -1}, {0, -1}},
                      {true, {kControl, -1}, {1, -kControl}, {1, 0}}}}};
  text.lines[0].glyphs.pop_back();
  for (const double height : {5.0, 200.0}) {
    text.height_mm = height;
    const double area = 3.14159265 * height * height;
    EXPECT_NEAR(VolumeOf(text) / 2, area, 0.02 * 2 * 3.15 * height + area * 3e-4);
  }
}

TEST(TextShapeTest, NothingToSeeIsNoMesh) {
  TextShape text = MakeTwo();
  text.lines[0].glyphs.clear();
  EXPECT_FALSE(MakeText(text));
}

TEST(TextShapeTest, WhatCannotBeRightIsRefused) {
  TextShape text = MakeTwo();
  text.lines[0].glyphs[0].glyph = 2;
  EXPECT_FALSE(IsValid(text));
  text = MakeTwo();
  text.glyphs[0][0].start.x = NAN;
  EXPECT_FALSE(IsValid(text));
  text = MakeTwo();
  text.height_mm = 0;
  EXPECT_FALSE(IsValid(text));
  EXPECT_TRUE(IsValid(Corrected(text)));
}

TEST(TextShapeTest, EverythingIsStored) {
  TextShape text = MakeTwo();
  text.text = "o\"\nü";
  text.is_italic = true;
  text.use = TextUse::kCut;
  text.align = TextAlign::kRight;
  text.letter_gap = 0.125;
  text.glyphs[1][0].steps[1] = {true, {0.1, 0.2}, {0.3, 0.4}, {0.5, 1}};
  ASSERT_TRUE(IsValid(text));
  OwnData data;
  data.texts[7] = {"abc", std::make_shared<const TextShape>(text)};
  const std::string json = ToJson(data);
  const OwnData parsed = ParseOwnData(json);
  ASSERT_TRUE(parsed.texts.contains(7));
  EXPECT_EQ(parsed.texts.at(7).mesh_hash, "abc");
  EXPECT_EQ(*parsed.texts.at(7).text, text);
}

TEST(TextShapeTest, DamagedRecordsAreLeftOut) {
  OwnData data;
  data.texts[7] = {"abc", std::make_shared<const TextShape>(MakeTwo())};
  const std::string json = ToJson(data);
  const auto with = [&json](const std::string& before, const std::string& after) {
    std::string changed = json;
    const auto found = changed.find(before);
    EXPECT_NE(found, std::string::npos) << before;
    changed.replace(found, before.size(), after);
    return ParseOwnData(changed).texts.size();
  };
  EXPECT_EQ(with("\"lying\"", "\"flying\""), 0U);
  EXPECT_EQ(with("\"glyphs\"", "\"glyph\""), 0U);
  EXPECT_EQ(with("\"height\": 10.0", "\"height\": 1e300"), 0U);
  EXPECT_EQ(with("0.25", "\"0.25\""), 0U);
}

}  // namespace
}  // namespace mulciber
