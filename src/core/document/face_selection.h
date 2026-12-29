#ifndef MULCIBER_CORE_DOCUMENT_FACE_SELECTION_H_
#define MULCIBER_CORE_DOCUMENT_FACE_SELECTION_H_

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

#include "core/document/coloring.h"
#include "core/document/document.h"
#include "core/geometry/nearest.h"

namespace mulciber {

struct PartPlace {
  ObjectId object;
  std::size_t part = 0;

  friend auto operator<=>(const PartPlace&, const PartPlace&) = default;
};

// Triangles that the user selected, of any parts of a scene (SE3). As copies of an object share
// their surface, they are selected in all of them.
class FaceSelection {
 public:
  bool empty() const { return parts_.empty(); }
  std::size_t count() const;
  bool Contains(const PartPlace& place, std::uint32_t triangle) const;
  void Clear() { parts_.clear(); }

  // Adds triangles, which must be sorted and each there only once. If all of them are selected
  // already, takes them away instead. Nothing happens if the part doesn't have them.
  void Toggle(const Scene& scene, const PartPlace& place, std::span<const std::uint32_t> triangles);

  // Forgets those of parts that are gone or have another surface now. Returns whether it did.
  bool KeepOnly(const Scene& scene);

  // In square millimeters. Of one copy, even if there are more.
  double Area(const Scene& scene) const;
  // For showing them on all copies that aren't in `hidden`.
  std::vector<Facet> Facets(const Scene& scene, const Selection& hidden) const;
  // The lines around each region of them, in the same way.
  std::vector<std::array<Vec3d, 2>> Border(const Scene& scene, const Selection& hidden) const;
  std::vector<ObjectId> Objects() const;

  Scene Colored(const Scene& scene, const ColorChoice& choice) const;

 private:
  struct Faces {
    MeshPtr mesh;                          // That they belong to.
    std::vector<std::uint32_t> triangles;  // Sorted, and never empty.
    // Around them, as numbers of vertices. Kept because finding them takes a while in large meshes.
    std::vector<std::array<std::uint32_t, 2>> border;
  };

  std::map<PartPlace, Faces> parts_;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_FACE_SELECTION_H_
