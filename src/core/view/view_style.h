#ifndef MULCIBER_CORE_VIEW_VIEW_STYLE_H_
#define MULCIBER_CORE_VIEW_VIEW_STYLE_H_

namespace mulciber {

// How the viewport draws parts (VI3).
enum class ViewStyle {
  kShaded,
  kEdges,      // Shaded, with the edges of all triangles.
  kWireframe,  // Only the edges, also of what is behind.
  kXray,       // See-through, so that what is inside can be seen.
};

enum class Projection {
  kPerspective,
  kOrthographic,  // Things that are farther away aren't smaller.
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_VIEW_STYLE_H_
