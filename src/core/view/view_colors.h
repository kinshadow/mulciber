#ifndef MULCIBER_CORE_VIEW_VIEW_COLORS_H_
#define MULCIBER_CORE_VIEW_VIEW_COLORS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "core/document/surface_colors.h"

namespace mulciber {

// The colors in the view that mean something (U19).
enum class ViewColor : std::uint8_t {
  kSelection,
  kObject,     // One without a color of its own.
  kUnpainted,  // While painting other than colors is shown.
  kBackground,
  kGrid,
  kXAxis,
  kYAxis,
  kZAxis,
  kCut,   // The outline of what cuts, and what a tool is about to use.
  kHole,  // A part that is taken away from the others.
  kOverhang,
  kOpening,     // A fault, as the next two are.
  kSharedEdge,  // Of more than two faces.
  kCrossing,
  kRepaired,
};
inline constexpr std::size_t kViewColorCount = 15;

// In the order of ViewColor. These are also the names in the profile.
inline constexpr std::array<const char*, kViewColorCount> kViewColorIds = {
    "selection", "object", "unpainted", "background", "grid",       "xAxis",    "yAxis",    "zAxis",
    "cut",       "hole",   "overhang",  "opening",    "sharedEdge", "crossing", "repaired",
};

template <typename Value>
using ForEachViewColor = std::array<Value, kViewColorCount>;

// Sets of colors that people can tell apart who can't see all of them.
enum class ViewColorSet : std::uint8_t {
  kRedGreen,    // For protanopia and deuteranopia.
  kBlueYellow,  // For tritanopia.
};
[[nodiscard]] const ForEachViewColor<Color>& ColorsOf(ViewColorSet set, bool dark);

// How different two colors look to most people: 0 if they are the same, 1 for black and white.
// It is the distance in the color space Oklab. Transparency is ignored.
[[nodiscard]] double ColorDistance(const Color& a, const Color& b);

// Closer colors than this can hardly be told apart on a thin line or a small area.
inline constexpr double kVisibleDistance = 0.1;

// What `color` can hardly be seen on (U20): the background, or objects without a color. Nothing if
// it can be seen on all that it lies on.
[[nodiscard]] std::optional<ViewColor> HiddenOn(ViewColor color,
                                                const ForEachViewColor<Color>& colors);

// Whether black is easier to read on `color` than white.
[[nodiscard]] bool IsLight(const Color& color);

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_VIEW_COLORS_H_
