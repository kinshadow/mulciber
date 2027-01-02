#ifndef MULCIBER_CORE_DOCUMENT_PAINT_TREE_H_
#define MULCIBER_CORE_DOCUMENT_PAINT_TREE_H_

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/geometry/vector.h"

namespace mulciber {

// Painting of one triangle, in Bambu Studio's notation: a tree that divides it into smaller ones,
// each with a state. 0 is not painted. The notation is described in docs/file-formats.md.

struct PaintPiece {
  std::array<Vec3f, 3> corners;
  std::size_t state = 0;
};

// Adds the pieces that the triangle is divided into. Returns false if the text makes no sense.
bool ReadPaint(std::string_view text, const std::array<Vec3f, 3>& corners,
               std::vector<PaintPiece>& pieces);

// The text for a triangle that isn't divided.
[[nodiscard]] std::string WholePaint(std::size_t state);

// The same painting for a triangle that starts at corner `first` of the old one. What isn't painted
// gets the state `unpainted`. The text must be one that can be read.
[[nodiscard]] std::string TurnedPaint(std::string_view text, std::size_t first,
                                      std::size_t unpainted);

// The same painting with other states. `new_state` is asked for each of them, 0 included. The text
// must be one that can be read.
[[nodiscard]] std::string RenumberedPaint(std::string_view text,
                                          const std::function<std::size_t(std::size_t)>& new_state);

// Whether the triangle has more than one piece.
[[nodiscard]] bool IsDivided(std::string_view text);

// Painting that can be changed.
struct PaintNode {
  std::size_t state = 0;  // If it isn't divided.
  // How it is divided, and the parts in the order of the text. None if it isn't.
  unsigned split_sides = 0;
  std::size_t special = 0;
  std::vector<PaintNode> parts;

  friend bool operator==(const PaintNode&, const PaintNode&) = default;
};

[[nodiscard]] std::optional<PaintNode> ReadPaintNode(std::string_view text);
[[nodiscard]] std::string WritePaintNode(const PaintNode& node);

// Something to paint.
struct PaintArea {
  enum class Relation { kOutside, kPartly, kInside };

  std::size_t state = 0;
  // Of a triangle, which is divided if it is partly inside. So small ones must be one or the other.
  std::function<Relation(const std::array<Vec3d, 3>&)> relation;
};

// Gives the state to everything inside, and puts parts together again that became the same.
void PaintInside(PaintNode& node, const std::array<Vec3d, 3>& corners, const PaintArea& area);

// Where a new triangle lies on a painted one.
struct PaintTarget {
  // By the shares of the second and the third corner of the painted one, as x and y.
  std::array<Vec3d, 3> places;
  // Its corners, for its size.
  std::array<Vec3d, 3> corners;
};

// Copies the painting of one triangle to others that lie on it.
class PaintCopier {
 public:
  // The pieces of the painted triangle, with places as in PaintTarget.
  explicit PaintCopier(std::span<const PaintPiece> pieces);

  // The painting of the new triangle. It is divided where that is needed, until the pieces have
  // sides of `finest`, so lines between states move by less than that.
  [[nodiscard]] std::string Copy(const PaintTarget& target, double finest) const;

  struct Box {
    double low_x = 0;
    double low_y = 0;
    double high_x = 0;
    double high_y = 0;
  };
  struct Area {
    std::array<Vec3d, 3> corners;
    Box box;
    std::size_t state = 0;
  };

 private:
  std::vector<Area> areas_;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PAINT_TREE_H_
