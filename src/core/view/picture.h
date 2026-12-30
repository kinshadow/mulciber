#ifndef MULCIBER_CORE_VIEW_PICTURE_H_
#define MULCIBER_CORE_VIEW_PICTURE_H_

#include <cstdint>
#include <span>
#include <vector>

#include "core/document/document.h"
#include "core/document/surface_colors.h"
#include "core/geometry/mesh.h"

namespace mulciber {

// A part in a picture.
struct PicturedPart {
  MeshPtr mesh;
  Matrix4 world;
  Color color;  // Of what has none of its own in `surface`.
  SurfaceColorsPtr surface = nullptr;
  std::vector<Color> filaments = {};  // That `surface` names.

  friend bool operator==(const PicturedPart&, const PicturedPart&) = default;
};

// Draws parts from the front left and above, as large as they fit in a square of `size` pixels.
// Returns red, green, blue and alpha for each pixel, starting at the top left. What is behind the
// parts is transparent. For small pictures, so it doesn't need a graphics card.
std::vector<std::uint8_t> DrawPicture(std::span<const PicturedPart> parts, int size);

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_PICTURE_H_
