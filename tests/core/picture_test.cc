#include "core/view/picture.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr int kSize = 64;

using Pixel = std::array<std::uint8_t, 4>;

Pixel At(const std::vector<std::uint8_t>& pixels, int x, int y) {
  const auto start = static_cast<std::size_t>(y * kSize + x) * 4;
  return {pixels.at(start), pixels.at(start + 1), pixels.at(start + 2), pixels.at(start + 3)};
}

MeshPtr Box(const Vec3d& size) { return MakePrimitive({PrimitiveShape::kBox, size, 0, 0}); }

TEST(PictureTest, IsEmptyWithoutParts) {
  const std::vector<std::uint8_t> pixels = DrawPicture({}, kSize);
  EXPECT_EQ(pixels.size(), std::size_t{kSize} * kSize * 4);
  EXPECT_TRUE(std::ranges::all_of(pixels, [](std::uint8_t value) { return value == 0; }));
}

TEST(PictureTest, ShowsAPartInItsColorAndFitsItIn) {
  // Far away, which makes no difference.
  const std::vector<PicturedPart> parts = {
      {Box({500, 500, 500}), Matrix4::Translation({1e4, 0, 0}), {200, 0, 0, 255}}};
  const std::vector<std::uint8_t> pixels = DrawPicture(parts, kSize);
  const Pixel middle = At(pixels, kSize / 2, kSize / 2);
  EXPECT_GT(middle[0], 60);
  EXPECT_EQ(middle[1], 0);
  EXPECT_EQ(middle[3], 255);
  for (int i = 0; i < kSize; ++i) {
    EXPECT_EQ(At(pixels, i, 0)[3], 0);
    EXPECT_EQ(At(pixels, 0, i)[3], 0);
    EXPECT_EQ(At(pixels, i, kSize - 1)[3], 0);
    EXPECT_EQ(At(pixels, kSize - 1, i)[3], 0);
  }
}

TEST(PictureTest, WhatIsAboveOrInFrontHidesWhatIsBehind) {
  const Color red{200, 0, 0, 255};
  const Color blue{0, 0, 200, 255};
  const MeshPtr plate = Box({100, 100, 2});
  for (const bool red_first : {true, false}) {
    std::vector<PicturedPart> parts = {{plate, Matrix4::Translation({0, 0, 50}), red},
                                       {plate, Matrix4(), blue}};
    if (!red_first) {
      std::ranges::reverse(parts);
    }
    const std::vector<std::uint8_t> pixels = DrawPicture(parts, kSize);
    EXPECT_GT(At(pixels, kSize / 2, kSize / 4)[0], 50);
    // The lower one only shows below the upper one, and never through it.
    int last_red = 0;
    int last_blue = 0;
    for (int y = 0; y < kSize; ++y) {
      const Pixel pixel = At(pixels, kSize / 2, y);
      last_red = pixel[0] > 50 ? y : last_red;
      last_blue = pixel[2] > 50 ? y : last_blue;
      EXPECT_FALSE(pixel[2] > 50 && y < kSize / 2) << y;
    }
    EXPECT_GT(last_red, kSize / 2);
    EXPECT_GT(last_blue, last_red);
  }
}

TEST(PictureTest, ShowsPaintedTriangles) {
  const MeshPtr box = Box({100, 100, 100});
  const Color gray{100, 100, 100, 255};
  // Every triangle has its own color, so that nothing of the part's is left.
  auto surface = std::make_shared<SurfaceColors>();
  for (std::uint32_t i = 0; i < box->triangles().size(); ++i) {
    const Color blue{0, 0, 200, 255};
    surface->corners.push_back({i, {blue, blue, blue}});
  }
  const std::vector<std::uint8_t> pixels =
      DrawPicture(std::vector<PicturedPart>{{box, Matrix4(), gray, surface}}, kSize);
  const Pixel middle = At(pixels, kSize / 2, kSize / 2);
  EXPECT_EQ(middle[0], 0);
  EXPECT_GT(middle[2], 60);

  // With a filament, in Bambu Studio's notation: "8" is the second one.
  auto painted = std::make_shared<SurfaceColors>();
  for (std::uint32_t i = 0; i < box->triangles().size(); ++i) {
    painted->painted.push_back({i, 1, i});
    painted->paint_text += '8';
  }
  const std::vector<Color> filaments = {gray, {0, 200, 0, 255}};
  const Pixel green =
      At(DrawPicture(std::vector<PicturedPart>{{box, Matrix4(), gray, painted, filaments}}, kSize),
         kSize / 2, kSize / 2);
  EXPECT_EQ(green[0], 0);
  EXPECT_GT(green[1], 60);
}

}  // namespace
}  // namespace mulciber
