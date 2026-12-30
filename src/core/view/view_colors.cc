#include "core/view/view_colors.h"

#include <cmath>

#include "core/geometry/vector.h"

namespace mulciber {
namespace {

// Found by a search for colors that stay far apart in tests/core/view_colors_test.cc, and that are
// close to the usual ones.
constexpr ForEachViewColor<Color> kRedGreenLight = {
    Color{0x40, 0x70, 0xff},  // selection
    Color{0xb0, 0xb4, 0xb8},  // object
    Color{0xb8, 0xb8, 0xb8},  // unpainted
    Color{0xf4, 0xf4, 0xf4},  // background
    Color{0xa0, 0xa0, 0xa0},  // grid
    Color{0xd0, 0x00, 0x00},  // xAxis
    Color{0x00, 0xd0, 0x70},  // yAxis
    Color{0x40, 0x70, 0xd0},  // zAxis
    Color{0xd0, 0x00, 0xa0},  // cut
    Color{0xd0, 0x00, 0xa0},  // hole
    Color{0xd0, 0x00, 0x70},  // overhang
    Color{0xa0, 0x00, 0x00},  // opening
    Color{0xd0, 0x00, 0xd0},  // sharedEdge
    Color{0xd0, 0xd0, 0x40},  // crossing
    Color{0x40, 0xa0, 0x00},  // repaired
};

constexpr ForEachViewColor<Color> kRedGreenDark = {
    Color{0x40, 0x70, 0xff},  // selection
    Color{0x8c, 0x91, 0x96},  // object
    Color{0xa0, 0xa0, 0xa0},  // unpainted
    Color{0x20, 0x20, 0x20},  // background
    Color{0x60, 0x60, 0x60},  // grid
    Color{0xd0, 0x00, 0x00},  // xAxis
    Color{0x00, 0xd0, 0x70},  // yAxis
    Color{0x40, 0x70, 0xd0},  // zAxis
    Color{0xa0, 0x00, 0x70},  // cut
    Color{0xa0, 0x00, 0x70},  // hole
    Color{0xa0, 0x00, 0x70},  // overhang
    Color{0xa0, 0x40, 0x00},  // opening
    Color{0xa0, 0x00, 0xd0},  // sharedEdge
    Color{0x40, 0xd0, 0xff},  // crossing
    Color{0x40, 0xd0, 0x40},  // repaired
};

constexpr ForEachViewColor<Color> kBlueYellowLight = {
    Color{0x40, 0x70, 0xd0},  // selection
    Color{0xb0, 0xb4, 0xb8},  // object
    Color{0xb8, 0xb8, 0xb8},  // unpainted
    Color{0xf4, 0xf4, 0xf4},  // background
    Color{0xa0, 0xa0, 0xa0},  // grid
    Color{0xd0, 0x40, 0x40},  // xAxis
    Color{0xa0, 0xa0, 0x00},  // yAxis
    Color{0x40, 0x70, 0xd0},  // zAxis
    Color{0xd0, 0x00, 0xd0},  // cut
    Color{0xd0, 0x00, 0xd0},  // hole
    Color{0xd0, 0x00, 0x70},  // overhang
    Color{0xd0, 0x00, 0x00},  // opening
    Color{0xa0, 0x00, 0xd0},  // sharedEdge
    Color{0x00, 0xff, 0xd0},  // crossing
    Color{0x00, 0xa0, 0x40},  // repaired
};

constexpr ForEachViewColor<Color> kBlueYellowDark = {
    Color{0x00, 0xd0, 0xff},  // selection
    Color{0x8c, 0x91, 0x96},  // object
    Color{0xa0, 0xa0, 0xa0},  // unpainted
    Color{0x20, 0x20, 0x20},  // background
    Color{0x60, 0x60, 0x60},  // grid
    Color{0xd0, 0x40, 0x40},  // xAxis
    Color{0xa0, 0xa0, 0x00},  // yAxis
    Color{0x40, 0x70, 0xd0},  // zAxis
    Color{0xd0, 0x00, 0xd0},  // cut
    Color{0xd0, 0x00, 0xd0},  // hole
    Color{0xd0, 0x00, 0x70},  // overhang
    Color{0xd0, 0x00, 0x00},  // opening
    Color{0xa0, 0x00, 0xd0},  // sharedEdge
    Color{0x00, 0xd0, 0xd0},  // crossing
    Color{0x40, 0x70, 0x00},  // repaired
};

double ToLinear(std::uint8_t channel) {
  const double value = channel / 255.0;
  return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

// See https://bottosson.github.io/posts/oklab/.
Vec3d ToOklab(const Color& color) {
  const double red = ToLinear(color.red);
  const double green = ToLinear(color.green);
  const double blue = ToLinear(color.blue);
  const double l = std::cbrt(0.4122214708 * red + 0.5363325363 * green + 0.0514459929 * blue);
  const double m = std::cbrt(0.2119034982 * red + 0.6806995451 * green + 0.1073969566 * blue);
  const double s = std::cbrt(0.0883024619 * red + 0.2817188376 * green + 0.6299787005 * blue);
  return {0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
          1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
          0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s};
}

bool LiesOnObjects(ViewColor color) {
  switch (color) {
    case ViewColor::kSelection:
    case ViewColor::kCut:
    case ViewColor::kHole:
    case ViewColor::kOverhang:
    case ViewColor::kOpening:
    case ViewColor::kSharedEdge:
    case ViewColor::kCrossing:
    case ViewColor::kRepaired:
      return true;
    default:
      return false;
  }
}

}  // namespace

const ForEachViewColor<Color>& ColorsOf(ViewColorSet set, bool dark) {
  if (set == ViewColorSet::kRedGreen) {
    return dark ? kRedGreenDark : kRedGreenLight;
  }
  return dark ? kBlueYellowDark : kBlueYellowLight;
}

double ColorDistance(const Color& a, const Color& b) { return Length(ToOklab(a) - ToOklab(b)); }

std::optional<ViewColor> HiddenOn(ViewColor color, const ForEachViewColor<Color>& colors) {
  const auto is_hidden_on = [&](ViewColor ground) {
    return ColorDistance(colors.at(static_cast<std::size_t>(color)),
                         colors.at(static_cast<std::size_t>(ground))) < kVisibleDistance;
  };
  if (color != ViewColor::kBackground && is_hidden_on(ViewColor::kBackground)) {
    return ViewColor::kBackground;
  }
  if (LiesOnObjects(color) && is_hidden_on(ViewColor::kObject)) {
    return ViewColor::kObject;
  }
  return std::nullopt;
}

bool IsLight(const Color& color) {
  constexpr double kMiddle = 0.6;
  return ToOklab(color).x > kMiddle;
}

}  // namespace mulciber
