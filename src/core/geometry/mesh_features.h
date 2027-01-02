#ifndef MULCIBER_CORE_GEOMETRY_MESH_FEATURES_H_
#define MULCIBER_CORE_GEOMETRY_MESH_FEATURES_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/nearest.h"

namespace mulciber {

// Something on the surface of a mesh that a person would point at.
struct Feature {
  enum class Kind {
    kPoint,   // Just a place.
    kCorner,  // Where edges end.
    kEdge,    // Straight.
    kCircle,  // An edge that is round, or part of it.
    kFace,    // Flat.
    kRound,   // The wall of a round hole or pin, or part of it.
  };
  Kind kind = Kind::kPoint;
  // The place itself, or the middle of the edge, circle or round wall. On a face, any point.
  Vec3d point;
  // Along an edge or an axis, or outward from a face. Has length 1.
  Vec3d direction = {0, 0, 1};
  double radius = 0;         // For kCircle and kRound.
  double sweep_degrees = 0;  // The same. 360 if it goes all around.
  double length = 0;         // For kEdge, and along the axis for kRound.
  double area = 0;           // For kFace. May be 0 for the others.
  bool is_hole = false;      // For kRound: material is around it, and not inside.

  std::vector<std::array<Vec3d, 2>> outline;  // To show what is meant.
  std::vector<Facet> surface;                 // To measure from.

  // True if distances are measured from its middle, as a person would for a hole. Less than about
  // half a circle is only a rounded corner.
  bool uses_middle() const {
    return (kind == Kind::kCircle || kind == Kind::kRound) && sweep_degrees >= 170;
  }
};

// Triangles that hang together.
struct SurfaceArea {
  std::vector<std::uint32_t> triangles;       // Sorted.
  std::vector<std::array<Vec3d, 2>> outline;  // After the transform.
};

// Knows which triangles of a mesh are beside each other, so that features can be found quickly.
class MeshFeatures {
 public:
  // Takes about as long as checking the mesh. Can be called from any thread.
  explicit MeshFeatures(MeshPtr mesh);

  // What is at `point`, which is on a triangle, after `world` was applied to the mesh. Corners are
  // preferred to edges and those to faces, if they are no more than `reach_mm` away.
  Feature At(std::size_t triangle, const Vec3d& point, const Matrix4& world, double reach_mm) const;
  // Only the point, or a corner that is as near.
  Feature PointAt(std::size_t triangle, const Vec3d& point, const Matrix4& world,
                  double reach_mm) const;

  // Everything around a triangle, up to edges where the surface bends by more than this. With 0, it
  // is flat.
  SurfaceArea AreaAt(std::size_t triangle, const Matrix4& world, double most_degrees) const;

  // The triangle at each side, starting at the first corner, or kNoNeighbor if there isn't exactly
  // one.
  static constexpr std::uint32_t kNoNeighbor = 0xffffffff;
  const std::array<std::uint32_t, 3>& NeighborsOf(std::size_t triangle) const {
    return neighbors_[triangle];
  }

 private:
  friend class FeatureFinder;

  MeshPtr mesh_;
  std::vector<Triangle> faces_;  // With the same vertex for all that are at the same place.
  // For each side of a face, starting at its first corner: the face there, or kNone if there isn't
  // exactly one.
  std::vector<std::array<std::uint32_t, 3>> neighbors_;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_MESH_FEATURES_H_
