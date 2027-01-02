#ifndef MULCIBER_CORE_DOCUMENT_SURFACE_COLORS_H_
#define MULCIBER_CORE_DOCUMENT_SURFACE_COLORS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mulciber {

struct Color {
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
  std::uint8_t alpha = 255;

  friend bool operator==(const Color&, const Color&) = default;
};

[[nodiscard]] Color MeanOf(const std::array<Color, 3>& colors);

// Colors of single triangles of a mesh. Both lists are in the order of the triangles, and leave out
// those that have the color of the part.
struct SurfaceColors {
  // One color for each corner, blended between them. Painting is over them.
  struct Corners {
    std::uint32_t triangle = 0;
    std::array<Color, 3> colors;

    friend bool operator==(const Corners&, const Corners&) = default;
  };
  // Painted with filaments, in Bambu Studio's notation. See docs/file-formats.md.
  struct Painted {
    std::uint32_t triangle = 0;
    std::uint32_t length = 0;
    std::size_t start = 0;

    friend bool operator==(const Painted&, const Painted&) = default;
  };

  std::vector<Corners> corners;
  std::vector<Painted> painted;
  std::string paint_text;  // Of all painted triangles, one after the other.

  bool empty() const { return corners.empty() && painted.empty(); }
  std::string_view TextOf(const Painted& item) const {
    return std::string_view(paint_text).substr(item.start, item.length);
  }

  friend bool operator==(const SurfaceColors&, const SurfaceColors&) = default;
};

using SurfaceColorsPtr = std::shared_ptr<const SurfaceColors>;

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_SURFACE_COLORS_H_
