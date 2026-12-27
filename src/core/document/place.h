#ifndef MULCIBER_CORE_DOCUMENT_PLACE_H_
#define MULCIBER_CORE_DOCUMENT_PLACE_H_

#include <optional>

#include "core/geometry/mesh_features.h"
#include "core/geometry/vector.h"

namespace mulciber {

// How two faces are placed against each other, or two round things in line (DT3, DT5).
struct PlaceOptions {
  // Where on the other face. The numbers are used in the user interface.
  enum class LineUp {
    kMiddles,
    kClicked,  // The points that were clicked meet.
    kNothing,  // Only the distance to the face changes.
  };
  LineUp line_up = LineUp::kMiddles;
  double gap_mm = 0;  // Between faces. Along the axis of round things, from where they would be.
  // On the face. For one that doesn't lie flat, x is level, and y goes up.
  double shift_x_mm = 0;
  double shift_y_mm = 0;
  double turn_degrees = 0;  // Around the direction of the face, or around the axis.
  // Faces look the same way, instead of at each other. Round things are turned end over end.
  bool is_turned_over = false;
  bool lines_up_heights = false;  // Of round things. Otherwise they only move across the axis.
};

// Flat faces go with flat faces, and round holes, pins and rims with each other.
[[nodiscard]] bool CanPlaceWith(const Feature& moving, const Feature& target);
[[nodiscard]] bool IsRoundThing(const Feature& feature);

// What to do with the object that has `moving`, in the world. Turns it as little as possible.
// Nothing if they don't go together.
[[nodiscard]] std::optional<Matrix4> PlacementOf(const Feature& moving, const Feature& target,
                                                 const PlaceOptions& options);

// Of the area of a face. Can be outside of it, or in a hole.
[[nodiscard]] Vec3d MiddleOfFace(const Feature& face);

// The smallest turn around the origin that takes one direction to the other. Both have length 1.
[[nodiscard]] Matrix4 TurnFromTo(const Vec3d& from, const Vec3d& to);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PLACE_H_
