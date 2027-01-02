#ifndef MULCIBER_CORE_DOCUMENT_PALETTE_H_
#define MULCIBER_CORE_DOCUMENT_PALETTE_H_

#include <cstddef>
#include <optional>
#include <vector>

#include "core/document/document.h"

namespace mulciber {

// Painting names colors by their number in Scene::filaments. A document that isn't a project of
// Bambu Studio has none, so it gets a list of its own once something is painted, a palette. It only
// has the colors that were used, and the user doesn't see it as filaments.

inline constexpr std::size_t kMostPaletteColors = 32;

// The number of a color in the palette, which gets it if it isn't there yet. `scene` must have a
// palette or no filaments. Nothing if the palette is full.
std::optional<std::size_t> AddToPalette(Scene& scene, const Color& color);

// The color in the list that looks most like this one. The list must not be empty.
[[nodiscard]] std::size_t NearestColor(const std::vector<Color>& colors, const Color& color);

// Makes what is painted on an object of `source` name the same colors in `scene`, which may get
// more of them.
void AdoptPainting(Object& object, const Scene& source, Scene& scene);

// For a file that other programs read too. Those with filaments only look at painting, and take the
// first filament for the rest. So everything whose color isn't that one is painted. Others only
// look at the colors of triangles, so what is painted has those too.
[[nodiscard]] Part ForOtherPrograms(const Part& part, const Scene& scene);

// The reverse, for a part that comes from such a file.
void ReadFromOtherPrograms(Part& part, const std::vector<Color>& palette);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PALETTE_H_
