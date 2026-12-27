#include "core/mesh_ops/runner/repair.h"

#include <algorithm>
#include <array>
#include <new>
#include <optional>
#include <span>
#include <utility>

#include "core/geometry/joined_vertices.h"
#include "core/geometry/sides.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

using Kind = RepairError::Kind;

std::uint64_t BytesOf(std::size_t vertex_count, std::size_t triangle_count) {
  return std::uint64_t{vertex_count} * sizeof(Vec3f) +
         std::uint64_t{triangle_count} * sizeof(Triangle);
}

// About what CheckMesh() and JoinVertices() need, measured.
std::uint64_t EstimateCheckBytes(const Mesh& mesh) {
  return std::uint64_t{mesh.triangles().size()} * 48 + std::uint64_t{mesh.vertices().size()} * 28;
}

Kind ToKind(OperationError::Kind kind) {
  switch (kind) {
    case OperationError::Kind::kCanceled:
      return Kind::kCanceled;
    case OperationError::Kind::kOutOfMemory:
      return Kind::kOutOfMemory;
    case OperationError::Kind::kNothingLeft:
      return Kind::kNothingLeft;
    case OperationError::Kind::kFailed:
      break;
  }
  return Kind::kFailed;
}

// By the corners, because the numbers of vertices change with each step.
std::vector<std::array<std::uint32_t, 2>> EdgesBetween(const Mesh& mesh,
                                                       std::span<const Vec3f> outline) {
  std::vector<std::array<std::uint32_t, 2>> result;
  const auto is_on = [&](std::uint32_t vertex) {
    return std::ranges::find(outline, mesh.vertices()[vertex]) != outline.end();
  };
  Bounds bounds{ToDouble(outline.front()), ToDouble(outline.front())};
  for (const Vec3f& point : outline) {
    bounds = bounds.MergedWith({ToDouble(point), ToDouble(point)});
  }
  std::vector<bool> is_near(mesh.vertices().size());
  for (std::uint32_t i = 0; i < mesh.vertices().size(); ++i) {
    const Vec3d p = ToDouble(mesh.vertices()[i]);
    is_near[i] = p.x >= bounds.minimum.x && p.x <= bounds.maximum.x && p.y >= bounds.minimum.y &&
                 p.y <= bounds.maximum.y && p.z >= bounds.minimum.z && p.z <= bounds.maximum.z &&
                 is_on(i);
  }
  for (const Triangle& triangle : mesh.triangles()) {
    for (std::size_t i = 0; i < 3; ++i) {
      const std::uint32_t a = triangle.at(i);
      const std::uint32_t b = triangle.at((i + 1) % 3);
      if (is_near[a] && is_near[b]) {
        result.push_back({a, b});
      }
    }
  }
  return result;
}

// Follows the sources of a step back to the mesh that went into the first one.
void Follow(std::vector<TriangleSource>& sources, std::span<const TriangleSource> before) {
  for (TriangleSource& source : sources) {
    if (source.triangle != TriangleSource::kNew) {
      const TriangleSource& earlier = before[source.triangle];
      source = {earlier.triangle, source.is_changed || earlier.is_changed};
    }
  }
}

}  // namespace

const RepairScript& SimpleRepair() {
  // Some are done again: filling can add triangles that are double or flat, and only a closed shell
  // has an outside.
  static const RepairScript script = {{"stitch"},     {"remove_faulty"}, {"fix_facing"},
                                      {"fill_holes"}, {"remove_faulty"}, {"fix_facing"}};
  return script;
}

const RepairScript& StandardRepair() {
  static const RepairScript script = {
      {"stitch"},        {"remove_faulty"},        {"fix_facing"},   {"split_shared"},
      {"fill_holes"},    {"remove_faulty"},        {"split_shared"}, {"fix_facing"},
      {"remove_shells"}, {"resolve_intersections"}};
  return script;
}

void RepairProgress::Cancel() {
  is_canceled_ = true;
  const std::scoped_lock lock(mutex_);
  if (library_work_ != nullptr) {
    library_work_->cancel();
  }
}

RepairProgress::Status RepairProgress::Look() {
  const std::scoped_lock lock(mutex_);
  Status result = status_;
  double within = step_fraction_;
  if (library_work_ != nullptr) {
    // What came before the library started stays.
    within += (1 - within) * std::clamp(library_work_->progress(), 0.0, 1.0);
  }
  // A library may find more to do while it works, but the bar should never go back.
  farthest_ = std::max(
      farthest_,
      std::min(1.0, (static_cast<double>(status_.step) + within) /
                        static_cast<double>(std::max<std::size_t>(status_.step_count, 1))));
  result.fraction = farthest_;
  wants_area_ = true;
  return result;
}

// Runs the steps for one mesh, and tells RepairProgress about it.
class RepairRunner : public OperationContext {
 public:
  RepairRunner(const RepairRequest& request, RepairProgress& progress, MemoryBudget& memory)
      : OperationContext(memory), request_(request), progress_(progress) {}

  bool is_canceled() const override { return progress_.is_canceled(); }
  void ReportProgress(double fraction) override { progress_.step_fraction_ = fraction; }

  void ReportArea(std::span<const std::uint32_t> triangles) override {
    if (progress_.wants_area_.exchange(false)) {
      constexpr std::size_t kMaxShown = 5000;
      const auto shown = triangles.first(std::min(triangles.size(), kMaxShown));
      const std::scoped_lock lock(progress_.mutex_);
      progress_.status_.area.assign(shown.begin(), shown.end());
    }
  }

  void SetLibraryWork(const LibraryWork* work) override {
    const std::scoped_lock lock(progress_.mutex_);
    progress_.library_work_ = work;
    if (work != nullptr && progress_.is_canceled_) {
      work->cancel();
    }
  }

  std::variant<RepairOutcome, RepairError> Run() {
    for (const RepairStep& step : *request_.script) {
      if (FindOperation(step.operation) == nullptr) {
        return RepairError{.kind = Kind::kMissingOperation, .operation = step.operation};
      }
    }
    std::string_view current;
    try {
      return RunSteps(current);
    } catch (const OperationFailure& failure) {
      return RepairError{.kind = ToKind(failure.kind()), .operation = std::string(current)};
    } catch (const OverBudget& refusal) {
      return RepairError{.kind = Kind::kOutOfMemory,
                         .operation = std::string(current),
                         .needed_bytes = refusal.needed_bytes};
    } catch (const std::bad_alloc&) {
      return RepairError{.kind = Kind::kOutOfMemory, .operation = std::string(current)};
    }
  }

 private:
  std::variant<RepairOutcome, RepairError> RunSteps(std::string_view& current) {
    RepairOutcome outcome;
    outcome.mesh = request_.mesh;
    outcome.before = CheckedReport(*request_.mesh);
    outcome.after = outcome.before;
    std::size_t number = request_.first_step;
    MeshPtr mesh = request_.mesh;
    std::optional<MemoryClaim> held;  // For `mesh` and `outcome.sources`.
    StartStep(number, {}, mesh, outcome.after);
    if (const MeshPtr joined = Joined(*mesh)) {
      held.emplace(memory(), BytesOf(joined->vertices().size(), joined->triangles().size()));
      mesh = joined;
    }
    bool has_changed = false;
    for (const RepairStep& step : *request_.script) {
      const MeshOperation& operation = *FindOperation(step.operation);
      current = operation.info().id;
      StartStep(number++, operation.info().doing, mesh, outcome.after);
      MeshSelection selection;
      if (!request_.outline.empty()) {
        selection.edges = EdgesBetween(*mesh, request_.outline);
        if (selection.edges.empty()) {
          continue;
        }
      }
      auto run = operation.Run(*mesh, selection, step.settings, *this);
      if (const auto* error = std::get_if<OperationError>(&run)) {
        return RepairError{
            .kind = ToKind(error->kind),
            .operation = std::string(current),
            .needed_bytes = std::max(error->needed_bytes,
                                     error->kind == OperationError::Kind::kOutOfMemory
                                         ? memory().used() + operation.EstimateMemory(*mesh)
                                         : 0)};
      }
      auto& result = std::get<OperationResult>(run);
      if (!result.mesh) {
        continue;
      }
      if (has_changed) {
        Follow(result.sources, outcome.sources);
      }
      has_changed = true;
      outcome.sources = std::move(result.sources);
      mesh = result.mesh;
      held.reset();
      held.emplace(memory(), BytesOf(mesh->vertices().size(), mesh->triangles().size()) +
                                 outcome.sources.size() * sizeof(TriangleSource));
      outcome.mesh = mesh;
      outcome.steps.push_back({&operation.info(), result.fixed});
      outcome.largest_move_mm = std::max(outcome.largest_move_mm, result.largest_move_mm);
      outcome.after = CheckedReport(*mesh);
    }
    StartStep(number, {}, mesh, outcome.after);
    return outcome;
  }

  void StartStep(std::size_t number, std::string_view doing, const MeshPtr& mesh,
                 const MeshReport& report) {
    Check();
    progress_.step_fraction_ = 0;
    const std::scoped_lock lock(progress_.mutex_);
    RepairProgress::Status& status = progress_.status_;
    status.step = number;
    status.step_count = request_.step_count > 0 ? request_.step_count : request_.script->size();
    status.doing = doing;
    status.faults_left = report.fault_count();
    status.original = request_.mesh;
    status.mesh = mesh;
    status.area.clear();
  }

  MeshReport CheckedReport(const Mesh& mesh) {
    const MemoryClaim claim(memory(), EstimateCheckBytes(mesh));
    return CheckMesh(mesh);
  }

  // The same mesh with one vertex for each position. Null if that changes nothing, or if the mesh
  // is closed as it is, in which case joining more could spoil it.
  MeshPtr Joined(const Mesh& mesh) {
    const MemoryClaim claim(memory(), EstimateCheckBytes(mesh) +
                                          BytesOf(mesh.vertices().size(), mesh.triangles().size()));
    const std::vector<std::uint32_t> numbers = JoinVertices(mesh.vertices());
    bool has_double = false;
    for (std::uint32_t i = 0; i < numbers.size(); ++i) {
      has_double = has_double || numbers[i] != i;
    }
    if (!has_double || IsClosed(mesh)) {
      return nullptr;
    }
    std::vector<Triangle> triangles;
    triangles.reserve(mesh.triangles().size());
    for (const Triangle& t : mesh.triangles()) {
      triangles.push_back({numbers[t[0]], numbers[t[1]], numbers[t[2]]});
    }
    // Keeps vertices that are no longer used, which the next operation leaves out.
    return std::get<MeshPtr>(
        Mesh::Create({mesh.vertices().begin(), mesh.vertices().end()}, std::move(triangles)));
  }

  bool IsClosed(const Mesh& mesh) {
    if (std::ranges::any_of(mesh.triangles(), [](const Triangle& t) {
          return t[0] == t[1] || t[1] == t[2] || t[2] == t[0];
        })) {
      return false;
    }
    bool result = true;
    SideTable(mesh.triangles(), mesh.vertices().size(), memory())
        .ForEachEdge([&result](std::span<const SideTable::Entry> sides) {
          result = result && sides.size() == 2;
        });
    return result;
  }

  const RepairRequest& request_;
  RepairProgress& progress_;
};

std::variant<RepairOutcome, RepairError> RepairMesh(const RepairRequest& request,
                                                    RepairProgress& progress,
                                                    MemoryBudget& memory) {
  return RepairRunner(request, progress, memory).Run();
}

std::uint64_t EstimateRepairMemory(const Mesh& mesh, const RepairScript& script) {
  std::uint64_t largest = EstimateCheckBytes(mesh);
  for (const RepairStep& step : script) {
    if (const MeshOperation* operation = FindOperation(step.operation)) {
      largest = std::max(largest, operation->EstimateMemory(mesh));
    }
  }
  return largest + BytesOf(mesh.vertices().size(), mesh.triangles().size()) +
         mesh.triangles().size() * sizeof(TriangleSource);
}

}  // namespace mulciber
