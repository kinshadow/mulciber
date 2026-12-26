#ifndef MULCIBER_CORE_GEOMETRY_SOLIDS_H_
#define MULCIBER_CORE_GEOMETRY_SOLIDS_H_

#include <cstddef>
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

  struct Impl;
  Impl& impl() const { return *impl_; }

 private:
  std::unique_ptr<Impl> impl_;
};

struct PlacedMesh {
  MeshPtr mesh;
  Matrix4 transform;  // May mirror, but not flatten.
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

// Merges all groups, or takes all others from the first, or keeps what is in all of them. The
// result is null if nothing is left. Nothing that goes in is changed or repaired. May take long.
[[nodiscard]] std::variant<MeshPtr, SolidError> CombineGroups(const std::vector<SolidGroup>& groups,
                                                              BooleanOperation operation,
                                                              SolidProgress& progress);

struct SplitMesh {
  MeshPtr above;  // On the side that the normal points to. Null if nothing is there.
  MeshPtr below;
};
// Cuts a solid along the plane through `point`, and closes both halves.
[[nodiscard]] std::variant<SplitMesh, SolidError> SplitByPlane(const MeshPtr& mesh,
                                                               const Vec3d& point,
                                                               const Vec3d& normal,
                                                               SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SOLIDS_H_
