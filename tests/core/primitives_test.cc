#include "core/geometry/primitives.h"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <string>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/boolean.h"
#include "core/geometry/mesh_check.h"
#include "core/io/primitive_records.h"

namespace mulciber {
namespace {

constexpr double kPi = std::numbers::pi;

std::vector<PrimitiveShape> AllShapes() {
  std::vector<PrimitiveShape> result;
  for (std::size_t i = 0; i < kPrimitiveShapeCount; ++i) {
    result.push_back(static_cast<PrimitiveShape>(i));
  }
  return result;
}

double VolumeOf(const Primitive& primitive) {
  return SolidVolume(*MakePrimitive(primitive)).value_or(-1);
}

// The share of a circle that a polygon inside it covers.
double Covered(int sides) { return sides / (2 * kPi) * std::sin(2 * kPi / sides); }

TEST(PrimitivesTest, HaveTheExpectedVolumes) {
  const Vec3d size{20, 30, 12};
  const double box = size.x * size.y * size.z;
  const int sides = 64;
  const double round = kPi / 4 * Covered(sides);
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kBox, size}), box, 0.01);
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kCylinder, size, 0, sides}), box * round, 0.01);
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kCone, size, 0, sides}), box * round / 3, 0.01);
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kPyramid, size}), box / 3, 0.01);
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kSphere, size, 0, 256}), box * kPi / 6, box * 0.001);
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kWedge, size}), box / 2, 0.01);
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kPrism, size}), box * 0.75, 0.01);
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kTetrahedron, size}), box / 6, 0.01);
  // A ring of 5 mm thickness, whose middle is a circle with a radius of 7.5 mm.
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kTorus, {20, 20, 5}, 0, 256}),
              2 * kPi * 7.5 * kPi * 2.5 * 2.5, 1);
  EXPECT_NEAR(VolumeOf({PrimitiveShape::kTube, {20, 20, 10}, 3, sides}),
              (10 * 10 - 7 * 7) * 10 * kPi * Covered(sides), 0.01);
}

TEST(PrimitivesTest, AreSolidAtTheirLimits) {
  const double huge = 1e9;
  for (const PrimitiveShape shape : AllShapes()) {
    const std::array variants = {
        DefaultPrimitive(shape),
        Corrected({shape, {0, 0, 0}, 0, 0}),
        Corrected({shape, {huge, huge, huge}, huge, 1'000'000}),
        Corrected({shape, {huge, 0, huge}, huge, 5}),
        Corrected({shape, {0, huge, 0}, 0, 1'000'000}),
    };
    for (const Primitive& primitive : variants) {
      ASSERT_TRUE(IsValid(primitive));
      const MeshPtr mesh = MakePrimitive(primitive);
      const MeshReport report = CheckMesh(*mesh);
      EXPECT_TRUE(report.is_solid()) << static_cast<int>(shape) << " " << primitive.size.x;
      EXPECT_EQ(report.flat_faces, 0U) << static_cast<int>(shape) << " " << primitive.size.x;
      EXPECT_EQ(mesh->bounds().minimum.z, 0);
      EXPECT_GT(SolidVolume(*mesh).value_or(-1), 0);
    }
  }
}

TEST(PrimitivesTest, FillTheirSize) {
  for (const PrimitiveShape shape : AllShapes()) {
    const Primitive primitive = DefaultPrimitive(shape);
    const Bounds bounds = MakePrimitive(primitive)->bounds();
    EXPECT_NEAR(Length(bounds.size() - primitive.size), 0, 0.01) << static_cast<int>(shape);
    EXPECT_NEAR(Length(bounds.center() - Vec3d{0, 0, primitive.size.z / 2}), 0, 0.01);
  }
}

TEST(PrimitivesTest, NewPrismsAndTetrahedraAreRegular) {
  const MeshPtr tetrahedron = MakePrimitive(DefaultPrimitive(PrimitiveShape::kTetrahedron));
  const auto corners = tetrahedron->vertices();
  ASSERT_EQ(corners.size(), 4U);
  for (std::size_t i = 0; i < 4; ++i) {
    for (std::size_t j = i + 1; j < 4; ++j) {
      EXPECT_NEAR(Length(ToDouble(corners[i]) - ToDouble(corners[j])), 20, 1e-4);
    }
  }
  const MeshPtr prism = MakePrimitive(DefaultPrimitive(PrimitiveShape::kPrism));
  for (std::size_t i = 1; i <= 6; ++i) {
    EXPECT_NEAR(Length(ToDouble(prism->vertices()[i]) - ToDouble(prism->vertices()[i % 6 + 1])), 10,
                1e-4);
  }
}

TEST(PrimitivesTest, OnlyFiniteNumbersAreValid) {
  EXPECT_FALSE(IsValid({PrimitiveShape::kBox, {std::nan(""), 1, 1}}));
  EXPECT_FALSE(IsValid({PrimitiveShape::kBox, {1, std::numeric_limits<double>::infinity(), 1}}));
  EXPECT_FALSE(IsValid({PrimitiveShape::kBox, {-1, 1, 1}}));
  EXPECT_FALSE(IsValid({PrimitiveShape::kTube, {20, 20, 20}, std::nan(""), 64}));
}

TEST(PrimitiveRecordsTest, ReadingGivesBackWhatWasWritten) {
  PrimitiveRecords records;
  for (const PrimitiveShape shape : AllShapes()) {
    Primitive primitive = DefaultPrimitive(shape);
    primitive.size.x = 100.0 / 3;
    records[static_cast<std::uint32_t>(records.size() + 1)] = {HashOf(*MakePrimitive(primitive)),
                                                               Corrected(primitive)};
  }
  const OwnData data{records,
                     {{3, 1, "0123456789abcdef", PartRole::kNegative, 1,
                       RotationAround(Axis::kZ, 30, {1.0 / 3, 2, 3})},
                      {3, 2, "0", PartRole::kSupportEnforcer, 2, Matrix4()}}};
  EXPECT_EQ(ParseOwnData(ToJson(data)), data);
}

// Part of the file format, so these must not change.
TEST(PrimitiveRecordsTest, TheFormatStaysTheSame) {
  const Primitive tube = DefaultPrimitive(PrimitiveShape::kTube);
  const OwnData expected{{{7, {"0123456789abcdef", tube}}},
                         {{7, 5, "a", PartRole::kNegative, 1, Matrix4::Translation({1, 2, 3})}}};
  EXPECT_EQ(ParseOwnData(R"({"version": 1, "later": true, "primitives": [
      {"object": 7, "mesh": "0123456789abcdef", "shape": "tube", "size": [20, 20, 20],
       "wall": 3, "sides": 64}],
      "other_parts": [{"object": 7, "mesh_object": 5, "mesh": "a", "role": "negative_part",
       "place": 1, "transform": [1, 0, 0, 0, 1, 0, 0, 0, 1, 1, 2, 3]}]})"),
            expected);
  EXPECT_EQ(HashOf(*MakeBox({20, 20, 20})), "3a3b12c603345fa5");
}

TEST(PrimitiveRecordsTest, IgnoresWhatIsWrong) {
  const auto with = [](const std::string& entry) {
    return ParseOwnData(R"({"version": 1, "primitives": [)" + entry + "]}").primitives.size();
  };
  EXPECT_EQ(with(R"({"object": 1, "mesh": "a", "shape": "box", "size": [1, 1, 1]})"), 1U);
  for (const char* const entry :
       {"", "3", "{}", R"({"object": -1, "mesh": "a", "shape": "box", "size": [1, 1, 1]})",
        R"({"object": 1, "mesh": 5, "shape": "box", "size": [1, 1, 1]})",
        R"({"object": 1, "mesh": "a", "shape": "blob", "size": [1, 1, 1]})",
        R"({"object": 1, "mesh": "a", "shape": "box", "size": [1, 1]})",
        R"({"object": 1, "mesh": "a", "shape": "box", "size": [1, 1, "1"]})",
        R"({"object": 1, "mesh": "a", "shape": "box", "size": [1, 1, 1e300]})",
        R"({"object": 1, "mesh": "a", "shape": "cone", "size": [1, 1, 1], "sides": 1e300})"}) {
    EXPECT_EQ(with(entry), 0U) << entry;
  }
  const auto with_part = [](const std::string& rest) {
    return ParseOwnData(R"({"version": 1, "other_parts": [{"object": 1, "mesh_object": 2,
        "mesh": "a", "place": 0, )" +
                        rest + "}]}")
        .other_parts.size();
  };
  const std::string good = R"("transform": [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0])";
  EXPECT_EQ(with_part(R"("role": "modifier_part", )" + good), 1U);
  EXPECT_EQ(with_part(R"("role": "normal_part", )" + good), 0U);
  EXPECT_EQ(with_part(good), 0U);
  // Flat, and too short.
  EXPECT_EQ(
      with_part(R"("role": "modifier_part", "transform": [1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0])"),
      0U);
  EXPECT_EQ(with_part(R"("role": "modifier_part", "transform": [1, 0, 0])"), 0U);
  EXPECT_TRUE(ParseOwnData("not JSON").empty());
  EXPECT_TRUE(ParseOwnData(R"({"version": 2, "primitives": []})").empty());
}

}  // namespace
}  // namespace mulciber
