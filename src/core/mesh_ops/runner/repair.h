#ifndef MULCIBER_CORE_MESH_OPS_RUNNER_REPAIR_H_
#define MULCIBER_CORE_MESH_OPS_RUNNER_REPAIR_H_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "core/mesh_ops/api/mesh_operation.h"
#include "core/mesh_ops/runner/repair_script.h"

namespace mulciber {

// Lets one thread watch and cancel the repairs of another.
class RepairProgress {
 public:
  struct Status {
    // Counted over all meshes, from 0.
    std::size_t step = 0;
    std::size_t step_count = 0;
    std::string_view doing;           // From OperationInfo. Empty before the first one.
    double fraction = 0;              // Of all steps, from 0 to 1.
    std::size_t faults_left = 0;      // In this mesh. Crossings aren't counted.
    std::size_t changes = 0;          // Steps that changed something, over all meshes.
    MeshPtr original;                 // The mesh that is being repaired. Null before the first one.
    MeshPtr mesh;                     // What has become of it so far.
    std::vector<std::uint32_t> area;  // The triangles of `mesh` that were worked on last.
  };

  RepairProgress() = default;
  RepairProgress(const RepairProgress&) = delete;
  RepairProgress& operator=(const RepairProgress&) = delete;
  ~RepairProgress() = default;

  void Cancel();
  // Ends it as well, but the steps that are finished count.
  void StopHere();
  bool is_canceled() const { return is_canceled_; }
  bool is_ending() const { return is_canceled_ || stops_here_; }
  Status Look();

 private:
  friend class RepairRunner;

  void Interrupt(std::atomic<bool>& reason);

  std::atomic<bool> is_canceled_ = false;
  std::atomic<bool> stops_here_ = false;
  std::atomic<double> step_fraction_ = 0;
  // An area is only kept if somebody looked since the last one, so that nobody has to wait.
  std::atomic<bool> wants_area_ = true;
  std::mutex mutex_;  // For what follows.
  Status status_;
  double farthest_ = 0;
  const LibraryWork* library_work_ = nullptr;
};

struct RepairOutcome {
  struct Step {
    const OperationInfo* operation = nullptr;
    std::size_t fixed = 0;
  };

  MeshPtr mesh;                         // The one that went in, if there was nothing to do.
  std::vector<TriangleSource> sources;  // By the triangles that went in. Empty if it is the same.
  std::vector<Step> steps;              // Those that did something.
  MeshReport before;                    // Without crossings.
  MeshReport after;
  double largest_move_mm = 0;
  bool was_stopped = false;  // Not all steps were done, since the user wanted no more.
};

struct RepairError {
  enum class Kind { kCanceled, kOutOfMemory, kMissingOperation, kNothingLeft, kFailed };
  Kind kind = Kind::kFailed;
  std::string operation = {};      // The id of the one that failed.
  std::uint64_t needed_bytes = 0;  // For kOutOfMemory, about what is needed in all.
};

struct RepairRequest {
  MeshPtr mesh;
  const RepairScript* script = nullptr;
  // Places of corners. If there are any, only open edges between them are worked on.
  std::vector<Vec3f> outline = {};
  // How this fits in with other meshes.
  std::size_t first_step = 0;
  std::size_t step_count = 0;  // 0 for those of this one.
};

// May take long, and can be called from any thread. The mesh that goes in never changes.
[[nodiscard]] std::variant<RepairOutcome, RepairError> RepairMesh(const RepairRequest& request,
                                                                  RepairProgress& progress,
                                                                  MemoryBudget& memory);

// About what a repair needs beyond the mesh itself.
[[nodiscard]] std::uint64_t EstimateRepairMemory(const Mesh& mesh, const RepairScript& script);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_RUNNER_REPAIR_H_
