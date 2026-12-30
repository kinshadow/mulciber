#include "core/view/view_colors.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace mulciber {
namespace {

using Matrix = std::array<std::array<double, 3>, 3>;

// How people without one kind of cone see linear red, green and blue. From Machado, Oliveira and
// Fernandes, "A Physiologically-based Model for Simulation of Color Vision Deficiency", 2009.
constexpr Matrix kUsual = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
constexpr Matrix kProtanopia = {{{0.152286, 1.052583, -0.204868},
                                 {0.114503, 0.786281, 0.099216},
                                 {-0.003882, -0.048116, 1.051998}}};
constexpr Matrix kDeuteranopia = {{{0.367322, 0.860646, -0.227968},
                                   {0.280085, 0.672501, 0.047413},
                                   {-0.011820, 0.042940, 0.968881}}};
constexpr Matrix kTritanopia = {{{1.255528, -0.076749, -0.178779},
                                 {-0.078411, 0.930809, 0.147602},
                                 {0.004733, 0.691367, 0.303900}}};

Color SeenWith(const Matrix& vision, const Color& color) {
  std::array<double, 3> linear{};
  const std::array<std::uint8_t, 3> channels = {color.red, color.green, color.blue};
  for (std::size_t i = 0; i < 3; ++i) {
    const double value = channels.at(i) / 255.0;
    linear.at(i) = value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
  }
  std::array<std::uint8_t, 3> seen{};
  for (std::size_t i = 0; i < 3; ++i) {
    double sum = 0;
    for (std::size_t j = 0; j < 3; ++j) {
      sum += vision.at(i).at(j) * linear.at(j);
    }
    sum = std::clamp(sum, 0.0, 1.0);
    const double value = sum <= 0.0031308 ? sum * 12.92 : 1.055 * std::pow(sum, 1 / 2.4) - 0.055;
    seen.at(i) = static_cast<std::uint8_t>(std::lround(value * 255));
  }
  return {seen[0], seen[1], seen[2]};
}

// What is seen together and means something else.
std::vector<std::pair<ViewColor, ViewColor>> PairsToTellApart() {
  using enum ViewColor;
  std::vector<std::pair<ViewColor, ViewColor>> result = {
      {kXAxis, kYAxis},         {kXAxis, kZAxis},         {kYAxis, kZAxis},
      {kOpening, kSharedEdge},  {kOpening, kCrossing},    {kOpening, kRepaired},
      {kSharedEdge, kCrossing}, {kSharedEdge, kRepaired}, {kCrossing, kRepaired},
      {kSelection, kCut},       {kSelection, kHole},      {kSelection, kUnpainted}};
  for (const ViewColor color :
       {kSelection, kCut, kHole, kOverhang, kOpening, kSharedEdge, kCrossing, kRepaired}) {
    result.emplace_back(color, kObject);
  }
  for (std::size_t i = 0; i < kViewColorCount; ++i) {
    if (static_cast<ViewColor>(i) != kBackground) {
      result.emplace_back(static_cast<ViewColor>(i), kBackground);
    }
  }
  return result;
}

void ExpectAllApart(ViewColorSet set, const std::vector<Matrix>& visions) {
  for (const bool dark : {false, true}) {
    const ForEachViewColor<Color>& colors = ColorsOf(set, dark);
    for (std::size_t vision = 0; vision < visions.size(); ++vision) {
      for (const auto& [first, second] : PairsToTellApart()) {
        const auto a = static_cast<std::size_t>(first);
        const auto b = static_cast<std::size_t>(second);
        EXPECT_GT(ColorDistance(SeenWith(visions[vision], colors.at(a)),
                                SeenWith(visions[vision], colors.at(b))),
                  0.15)
            << kViewColorIds.at(a) << " and " << kViewColorIds.at(b) << ", dark: " << dark
            << ", vision " << vision;
      }
    }
  }
}

TEST(ViewColorsTest, MeasuresHowDifferentColorsLook) {
  const Color black{0, 0, 0};
  const Color white{255, 255, 255};
  EXPECT_NEAR(ColorDistance(black, white), 1, 1e-6);
  EXPECT_EQ(ColorDistance(white, white), 0);
  // Red and green look alike without the cones for green, and the test has to see that.
  const Color red{0xd3, 0x2f, 0x2f};
  const Color green{0x2e, 0x8b, 0x30};
  EXPECT_GT(ColorDistance(red, green), 0.25);
  EXPECT_LT(ColorDistance(SeenWith(kDeuteranopia, red), SeenWith(kDeuteranopia, green)), 0.05);
}

TEST(ViewColorsTest, SetsCanBeToldApartWithoutRedOrGreen) {
  ExpectAllApart(ViewColorSet::kRedGreen, {kUsual, kProtanopia, kDeuteranopia});
}

TEST(ViewColorsTest, SetsCanBeToldApartWithoutBlue) {
  ExpectAllApart(ViewColorSet::kBlueYellow, {kUsual, kTritanopia});
}

TEST(ViewColorsTest, FindsWhatCanHardlyBeSeen) {
  ForEachViewColor<Color> colors = ColorsOf(ViewColorSet::kRedGreen, false);
  for (std::size_t i = 0; i < kViewColorCount; ++i) {
    EXPECT_EQ(HiddenOn(static_cast<ViewColor>(i), colors), std::nullopt) << kViewColorIds.at(i);
  }
  const auto of = [&colors](ViewColor color) -> Color& {
    return colors.at(static_cast<std::size_t>(color));
  };
  of(ViewColor::kGrid) = {0xf0, 0xf0, 0xf0};
  EXPECT_EQ(HiddenOn(ViewColor::kGrid, colors), ViewColor::kBackground);
  of(ViewColor::kOpening) = of(ViewColor::kObject);
  EXPECT_EQ(HiddenOn(ViewColor::kOpening, colors), ViewColor::kObject);
  // The axes don't lie on objects.
  of(ViewColor::kXAxis) = of(ViewColor::kObject);
  EXPECT_EQ(HiddenOn(ViewColor::kXAxis, colors), std::nullopt);
  // It is the others that can't be seen then.
  of(ViewColor::kBackground) = of(ViewColor::kZAxis);
  EXPECT_EQ(HiddenOn(ViewColor::kBackground, colors), std::nullopt);
  EXPECT_EQ(HiddenOn(ViewColor::kZAxis, colors), ViewColor::kBackground);
}

TEST(ViewColorsTest, KnowsWhatBlackCanBeReadOn) {
  EXPECT_TRUE(IsLight({0xef, 0xef, 0xef}));
  EXPECT_TRUE(IsLight({0xff, 0xff, 0}));
  EXPECT_FALSE(IsLight({0x2d, 0x2d, 0x2d}));
  EXPECT_FALSE(IsLight({0, 0, 0xff}));
}

}  // namespace
}  // namespace mulciber
