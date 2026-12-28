#ifndef MULCIBER_CORE_GEOMETRY_SOLIDS_H_
#define MULCIBER_CORE_GEOMETRY_SOLIDS_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/mesh.h"

namespace mulciber {

// Lets one thread watch and cancel the work of another.
class SolidProgress {
 public:
  SolidProgress();
  SolidProgress(const SolidProgress&) = delete;
  SolidProgress& operator=(const SolidProgress&) = delete;
  ~SolidProgress();

  void Cancel();
  bool is_canceled() const;
  // From 0 to 1, over all steps.
  double fraction() const;

  // For the thread that works: it is about to do step `index` of `count`.
  void StartStep(std::size_t index, std::size_t count);
  // How much of the step is done, from 0 to 1.
  void SetFraction(double fraction);

  struct Impl;
  Impl& impl() const { return *impl_; }

 private:
  std::unique_ptr<Impl> impl_;
};

struct PlacedMesh {
  MeshPtr mesh;
  Matrix4 transform;  // May mirror, but not flatten.
  // Whether to find out which of its triangles each new one lies on. This leaves more triangles,
  // since those in one plane are then not joined.
  bool is_traced = false;
};

// What `added` covers, without what `removed` covers.
struct SolidGroup {
  std::vector<PlacedMesh> added;
  std::vector<PlacedMesh> removed;
};

struct SolidError {
  enum class Kind { kNotSolid, kTooLarge, kFailed, kCanceled };
  Kind kind = Kind::kFailed;
  std::size_t group = 0;  // For kNotSolid, the first group with a mesh that isn't one.
};

// Where a triangle of a result comes from.
struct SolidTriangle {
  // Which mesh, counted over all groups: what is added first, and then what is removed.
  std::uint32_t mesh = 0;
  std::uint32_t triangle = 0;  // Only right if the mesh is traced.

  friend bool operator==(const SolidTriangle&, const SolidTriangle&) = default;
};

struct SolidMesh {
  MeshPtr mesh;                        // Null if nothing is left.
  std::vector<SolidTriangle> origins;  // One for each triangle.
};

// Merges all groups, or takes all others from the first, or keeps what is in all of them. The
// mesh is null if nothing is left. Nothing that goes in is changed or repaired. May take long.
[[nodiscard]] std::variant<SolidMesh, SolidError> CombineGroups(
    const std::vector<SolidGroup>& groups, BooleanOperation operation, SolidProgress& progress);

struct SplitMesh {
  // On the side that the normal points to. In the origins, 0 is the mesh and 1 is the plane.
  SolidMesh above;
  SolidMesh below;
};
// Cuts a solid along the plane through `point`, and closes both halves. The plane is where the mesh
// is after its transform.
[[nodiscard]] std::variant<SplitMesh, SolidError> SplitByPlane(const PlacedMesh& mesh,
                                                               const Vec3d& point,
                                                               const Vec3d& normal,
                                                               SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SOLIDS_H_
