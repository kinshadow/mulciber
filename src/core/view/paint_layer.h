#ifndef MULCIBER_CORE_VIEW_PAINT_LAYER_H_
#define MULCIBER_CORE_VIEW_PAINT_LAYER_H_

#include <memory>
#include <set>

#include "core/document/document.h"

namespace mulciber {

// Which painting of the triangles is shown. The numbers are used in QML.
enum class PaintLayer { kColors, kSupports, kSeam, kFuzzySkin };

// The painting of a part in `layer`, with states instead of filaments: 1 is "here" and 2 is "not
// here". Null if there is none. Not for kColors, which is Part::surface.
[[nodiscard]] SurfaceColorsPtr LayerOf(const Part& part, PaintLayer layer);

// All that are in the scene, and kColors.
[[nodiscard]] std::set<PaintLayer> LayersOf(const Scene& scene);

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_PAINT_LAYER_H_
