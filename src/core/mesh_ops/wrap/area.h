#ifndef MULCIBER_CORE_MESH_OPS_WRAP_AREA_H_
#define MULCIBER_CORE_MESH_OPS_WRAP_AREA_H_

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/geometry/sides.h"
#include "core/geometry/surface_finder.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// A closed skin that is still at some distance from the old surface.
struct Skin {
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
};

// A part of a mesh that gets a new surface, while the rest stays exactly as it is.
//
// The area is wrapped together with a margin of what is around it. Of the skin, only the side
// counts that goes on from the front of the rest. It is cut a little inside of the outline, and a
// band of triangles joins it to the rest.
class Area {
 public:
  // `margin` is how much of the rest is needed around it. `step` is as for the skin.
  Area(const Mesh& mesh, std::span<const std::uint32_t> selected, double step, double margin,
       OperationContext& context);

  // The area with its margin.
  const Mesh& surroundings() const { return *surroundings_; }
  // Nothing else is joined to it, so it can be wrapped alone. Then there is no margin.
  bool is_separate() const { return outlines_.empty(); }

  // What lies over the area and a bit beyond, of a skin around surroundings(). Fails if it reaches
  // the back of the rest, as through a hole, and says where.
  Skin FrontOf(const Skin& skin, const SurfaceFinder& surroundings) const;

  // Without the triangles near the outline and beyond it. The numbers of the vertices stay.
  Skin Cut(Skin skin, const SurfaceFinder& surroundings) const;

  struct Joined {
    std::vector<Vec3f> vertices;
    std::vector<Triangle> triangles;
    // Which ones the first triangles were. They are the same as before.
    std::vector<std::uint32_t> old;
  };
  // Puts it in the place of the area. Fails if an outline is left over, and says where.
  Joined JoinedWith(const Mesh& skin) const;

 private:
  using Loop = std::vector<std::uint32_t>;

  bool IsSelected(std::size_t triangle) const { return is_selected_[triangle] != 0; }
  struct Seam {
    std::vector<std::size_t> outlines;
    std::vector<std::size_t> openings;
  };

  std::vector<std::uint8_t> PiecesToGiveBack(const std::vector<Seam>& seams,
                                             std::span<const Vec3f> vertices) const;
  std::vector<std::uint64_t> EdgesBetweenOutlines() const;
  std::vector<Seam> SeamsBetween(const std::vector<Loop>& openings,
                                 std::span<const Vec3f> vertices) const;
  void Untangle(std::vector<Vec3f>& vertices, std::uint32_t first,
                const std::vector<Triangle>& added) const;
  void TidySelection();
  void LeaveNarrowPieces();
  std::vector<std::uint32_t> SmallIslands() const;
  [[noreturn]] void FailAt(std::vector<Vec3d> places) const;
  void FindOutlines();
  void TakeSurroundings(double margin);

  const Mesh& mesh_;
  double step_;
  OperationContext& context_;
  std::vector<Triangle> triangles_;  // Of the mesh, where corners that count as one are one.
  BudgetVector<Side> across_;
  std::vector<std::uint8_t> is_selected_;
  std::vector<std::uint32_t> rest_;
  std::vector<Loop> outlines_;         // As the triangles of the rest go around.
  std::vector<std::uint32_t> pieces_;  // Of the area, for each triangle of the mesh.
  std::uint32_t piece_count_ = 0;
  std::vector<std::uint32_t> piece_of_outline_;
  std::optional<SurfaceFinder> outline_finder_;
  MeshPtr surroundings_;
  std::vector<std::uint8_t> is_area_;  // For each triangle of the surroundings.
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_WRAP_AREA_H_
