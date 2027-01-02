#ifndef MULCIBER_CORE_GEOMETRY_SHARP_EDGES_H_
#define MULCIBER_CORE_GEOMETRY_SHARP_EDGES_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/geometry/flat_faces.h"
#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/geometry/vector.h"

namespace mulciber {

// A straight piece of an edge where the surface of a solid bends a lot. Seen from outside, with its
// first end below, the left and the right triangle are on these sides of it.
struct SharpEdge {
  std::array<std::uint32_t, 2> ends = {};  // In SharpEdges::places().
  std::uint32_t left = 0;
  std::uint32_t right = 0;
  double bend_degrees = 0;  // 90 for a box.
  bool is_inner = false;    // Like where a wall stands on a floor.
};

// From a place to the nearest one between two others.
[[nodiscard]] double DistanceToLine(const Vec3d& place, const Vec3d& a, const Vec3d& b);

// All sharp edges of a solid. Once made, it can be asked from several threads.
class SharpEdges {
 public:
  static constexpr double kLeastDegrees = 25;

  // Nothing if the mesh isn't solid. Lengths and angles are those after `to_world`, and so are all
  // places, except that it doesn't move them. Takes about as long as checking the mesh.
  static std::optional<SharpEdges> Find(const MeshPtr& mesh, const Matrix4& to_world,
                                        MemoryBudget& memory);

  const MeshPtr& mesh() const { return mesh_; }
  const Matrix4& to_world() const { return to_world_; }  // Without moving.
  std::span<const SharpEdge> edges() const { return edges_; }

  // The one that is nearest to a place on a triangle and beside the same surface, if it is within
  // `reach_mm`.
  std::optional<std::uint32_t> NearestTo(std::size_t triangle, const Vec3d& place,
                                         double reach_mm) const;
  // All that go on from an edge without a corner, such as around a hole. Sorted.
  std::vector<std::uint32_t> LineOf(std::uint32_t edge) const;
  // All around the surface that a triangle belongs to. Sorted. None if the flat face there has no
  // sharp edge itself, since the others could be far away, such as at the bottom of a box whose top
  // was rounded.
  std::vector<std::uint32_t> AroundSurfaceOf(std::size_t triangle) const;

  // Those that end at a place.
  std::span<const std::uint32_t> EdgesAt(std::uint32_t place) const {
    return std::span(edges_at_).subspan(starts_[place], starts_[place + 1] - starts_[place]);
  }

  // What the edges are made of. Triangles have the same numbers as in the mesh, but corners at the
  // same place are one, and the front is always outside.
  std::span<const Vec3d> places() const { return places_; }
  std::span<const Triangle> triangles() const { return triangles_; }
  // The flat face that a triangle is in. Very thin triangles belong to one beside them.
  std::uint32_t FlatFaceOf(std::uint32_t triangle) const { return flat_faces_.numbers[triangle]; }
  // Of the flat face that a triangle is in.
  const Vec3d& NormalOf(std::uint32_t triangle) const {
    return normals_[flat_faces_.largest[flat_faces_.numbers[triangle]]];
  }
  // For each triangle, which surface between sharp edges it belongs to.
  std::span<const std::uint32_t> surfaces() const { return surfaces_; }
  double rounding_mm() const { return rounding_mm_; }

 private:
  SharpEdges() = default;

  void JoinThinFaces(std::span<const Side> across);
  void FindEdges(std::span<const Side> across);
  void FindSurfaces(std::span<const Side> across);

  MeshPtr mesh_;
  Matrix4 to_world_;
  std::vector<Vec3d> places_;
  std::vector<Triangle> triangles_;
  std::vector<Vec3d> normals_;
  FlatFaces flat_faces_;
  std::vector<std::uint32_t> surfaces_;
  std::vector<SharpEdge> edges_;
  // For each place, its sharp edges: those from starts_[place] to starts_[place + 1].
  std::vector<std::uint32_t> starts_;
  std::vector<std::uint32_t> edges_at_;
  double rounding_mm_ = 0;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SHARP_EDGES_H_
