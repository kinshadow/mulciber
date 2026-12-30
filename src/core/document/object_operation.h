#ifndef MULCIBER_CORE_DOCUMENT_OBJECT_OPERATION_H_
#define MULCIBER_CORE_DOCUMENT_OBJECT_OPERATION_H_

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

#include "core/document/changed_objects.h"
#include "core/document/document.h"
#include "core/geometry/solids.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// Shared by the functions that run a mesh operation on whole objects.

class ObjectOperationContext : public OperationContext {
 public:
  ObjectOperationContext(MemoryBudget& memory, SolidProgress& progress)
      : OperationContext(memory), progress_(progress) {}

  bool is_canceled() const override { return progress_.is_canceled(); }
  void ReportProgress(double fraction) override {
    farthest_ = std::max(farthest_, fraction);
    progress_.SetFraction(farthest_);
  }
  void ReportArea(std::span<const std::uint32_t> /*triangles*/) override {}
  void SetLibraryWork(const LibraryWork* /*work*/) override {}

 private:
  SolidProgress& progress_;
  double farthest_ = 0;
};

[[nodiscard]] ObjectChangeError ErrorFor(const OperationError& error);

[[nodiscard]] bool IsChosen(const Object& object, const std::vector<ObjectId>& objects);

// How much longer something in the part is in the world, at most, over all copies.
[[nodiscard]] double LargestScale(const Object& object, const Part& part);

// Moves the copies of `object` that stood on the plate in `before`, so that they still do. The
// lowest corner may be somewhere else now, and they would float a little above it, or be in it.
void KeepOnGround(const Scene& before, double ground_mm, Object& object);

// Sets the colors and painting of `part`, which has its new mesh, to those of `before`.
void CarryOver(Part& part, const Part& before, std::span<const TriangleSource> sources);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_OBJECT_OPERATION_H_
