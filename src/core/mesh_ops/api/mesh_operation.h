#ifndef MULCIBER_CORE_MESH_OPS_API_MESH_OPERATION_H_
#define MULCIBER_CORE_MESH_OPS_API_MESH_OPERATION_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/geometry/triangle_source.h"

namespace mulciber {

// What a mesh operation is, and how it is run. See docs/mesh-editing.md, "Modules".

// A number that the user can change. A switch is 0 or 1.
struct SettingInfo {
  std::string_view id;
  std::string_view name;
  double initial = 0;
  double minimum = 0;
  double maximum = 1;
  bool is_switch = false;
  bool is_length = false;  // In millimeters.
  bool is_whole = false;   // Without decimals.
};

struct OperationInfo {
  std::string_view id;  // Never changes, since scripts use it.
  int version = 1;      // Rises when the results change on purpose.
  std::string_view name;
  std::string_view doing;  // Shown while it runs, such as "Filling holes".
  std::vector<SettingInfo> settings;
  // Doing it again changes nothing more, as for repairs.
  bool settles = true;
  // Corners at the same place must have the same number, as WithJoinedVertices() makes them.
  bool needs_joined = false;
  // It is only for a selection, and does nothing without one.
  bool needs_selection = false;
};

// By the id of the setting. What is missing has its initial value.
using OperationSettings = std::map<std::string, double, std::less<>>;

// What an operation works on. Empty for the whole mesh. An operation says which of these it knows.
struct MeshSelection {
  std::vector<std::uint32_t> triangles = {};
  std::vector<std::array<std::uint32_t, 2>> edges = {};  // By their vertices, in any order.
  std::vector<std::uint32_t> vertices = {};

  bool empty() const { return triangles.empty() && edges.empty() && vertices.empty(); }
};

struct OperationResult {
  MeshPtr mesh;                         // Null if there was nothing to do.
  std::vector<TriangleSource> sources;  // One for each triangle of `mesh`.
  std::size_t fixed = 0;                // How many faults, or whatever this operation counts.
  double largest_move_mm = 0;           // Of any vertex, or of the surface between them.
  // What has become of the selection, for operations that move it. Otherwise empty.
  MeshSelection selected = {};
  // Triangles where there was only room for less than what was asked for. They are `selected`.
  std::size_t short_of = 0;
  // From operations that keep the surface: how many triangles could not stay as they were, where
  // there is no room or the surface crosses itself.
  std::size_t cut_away = 0;
};

struct OperationError {
  enum class Kind { kCanceled, kOutOfMemory, kNothingLeft, kFailed };
  Kind kind = Kind::kFailed;
  std::uint64_t needed_bytes = 0;  // For kOutOfMemory, about what was needed, if it is known.
  // Triangles of the mesh where it could not be done, if that is known.
  std::vector<std::uint32_t> where = {};
};

// How to reach a library function that takes long. Both can be called from any thread.
struct LibraryWork {
  std::function<void()> cancel;
  std::function<double()> progress;  // From 0 to 1.
};

// Given by whoever runs an operation. The only way for the operation to reach the outside.
class OperationContext {
 public:
  explicit OperationContext(MemoryBudget& memory) : memory_(memory) {}
  OperationContext(const OperationContext&) = delete;
  OperationContext& operator=(const OperationContext&) = delete;
  virtual ~OperationContext() = default;

  virtual bool is_canceled() const = 0;
  // From 0 to 1.
  virtual void ReportProgress(double fraction) = 0;
  // Triangles of the mesh that went in, that are being worked on.
  virtual void ReportArea(std::span<const std::uint32_t> triangles) = 0;
  // While a library is working. Null when it is done.
  virtual void SetLibraryWork(const LibraryWork* work) = 0;

  MemoryBudget& memory() { return memory_; }
  // For use inside of an operation: ends it if the user has canceled.
  void Check() const;

 private:
  MemoryBudget& memory_;
};

// One way to change a mesh. Has no state, and no effect except for its result. Never uses another
// operation. Corners of the mesh count as joined if they have the same number.
class MeshOperation {
 public:
  MeshOperation() = default;
  MeshOperation(const MeshOperation&) = delete;
  MeshOperation& operator=(const MeshOperation&) = delete;
  virtual ~MeshOperation() = default;

  virtual const OperationInfo& info() const = 0;
  // Beyond the mesh itself. May be too high, but should not be too low.
  virtual std::uint64_t EstimateMemory(const Mesh& mesh,
                                       const OperationSettings& settings) const = 0;
  // The settings that it really uses for a mesh, such as a length that fits its size.
  virtual OperationSettings Adjusted(const Mesh& /*mesh*/,
                                     const OperationSettings& settings) const {
    return settings;
  }

  // Can be called from any thread, and doesn't throw.
  [[nodiscard]] std::variant<OperationResult, OperationError> Run(const Mesh& mesh,
                                                                  const MeshSelection& selection,
                                                                  const OperationSettings& settings,
                                                                  OperationContext& context) const;

 protected:
  // Large lists must come from the budget of `context`. May throw what that throws.
  virtual OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                                const OperationSettings& settings,
                                OperationContext& context) const = 0;

  // The setting, inside its limits.
  double Setting(const OperationSettings& settings, std::string_view id) const;
};

// Ends an operation from the inside. Caught by Run().
class OperationFailure : public std::exception {
 public:
  explicit OperationFailure(OperationError::Kind kind, std::vector<std::uint32_t> where = {})
      : kind_(kind), where_(std::move(where)) {}
  const char* what() const noexcept override { return "the operation can't go on"; }
  OperationError::Kind kind() const { return kind_; }
  // Triangles of the mesh.
  const std::vector<std::uint32_t>& where() const { return where_; }

 private:
  OperationError::Kind kind_;
  std::vector<std::uint32_t> where_;
};

// Puts a result together. Leaves out vertices that no triangle uses, also from `selected`.
[[nodiscard]] OperationResult MakeOperationResult(std::span<const Vec3f> vertices,
                                                  std::span<const Triangle> triangles,
                                                  std::span<const TriangleSource> sources,
                                                  std::size_t fixed, OperationContext& context,
                                                  const MeshSelection& selected = {});
// What MakeOperationResult() needs, with the result.
[[nodiscard]] std::uint64_t EstimateResultBytes(std::size_t vertex_count,
                                                std::size_t triangle_count);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_API_MESH_OPERATION_H_
