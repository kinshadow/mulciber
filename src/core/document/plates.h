#ifndef MULCIBER_CORE_DOCUMENT_PLATES_H_
#define MULCIBER_CORE_DOCUMENT_PLATES_H_

#include <cstddef>
#include <optional>
#include <string>

#include "core/document/document.h"

namespace mulciber {

// Bambu Studio can't have more.
inline constexpr std::size_t kMostPlates = 36;

// What keeps a copy from being printed where it is.
enum class PlateFault { kNone, kOutside, kBlockedArea, kTooHigh };
// Looks at every triangle if it has to, so don't call it for each picture.
[[nodiscard]] PlateFault FaultOf(const Scene& scene, const Object& object,
                                 const Instance& instance);

// Those of the copies whose middle is over another plate than their own now belong to that. Nothing
// moves in the world.
[[nodiscard]] Scene WithPlatesUnder(Scene scene, const Selection& selection);

// Adds an empty one after the last. Nothing if there are too many. The others may move in the
// world, with everything on them.
[[nodiscard]] std::optional<Scene> WithPlateAdded(const Scene& scene);

// Puts the selected copies at the same place on another plate. Nothing if there is no such plate,
// or nothing changes.
[[nodiscard]] std::optional<Scene> OnOtherPlate(const Scene& scene, const Selection& selection,
                                                std::size_t plate);

struct PlateSpacing {
  double margin_mm = 5;  // At the edge of the plate, and around blocked areas.
  double gap_mm = 5;     // Between copies.
};

struct PlatesFilled {
  Scene scene;
  // Those that are too large for a plate stay where they were. If there are too few plates, the
  // others are beside them.
  Selection left_out;
  std::size_t plates_added = 0;
};
// Spreads the selected copies over the plates without turning them, and stands them on it. They
// fill the plate of the first one, then the others, then new ones if `may_add_plates`. Everything
// else stays, and nothing is put on, under or inside it.
[[nodiscard]] PlatesFilled FillPlates(const Scene& scene, const Selection& selection,
                                      const PlateSpacing& spacing, bool may_add_plates);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PLATES_H_
