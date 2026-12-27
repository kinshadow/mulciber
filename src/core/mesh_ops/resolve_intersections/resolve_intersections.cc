#include <manifold/manifold.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "core/geometry/box_tree.h"
#include "core/geometry/crossings.h"
#include "core/geometry/shells.h"
#include "core/geometry/sides.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

using manifold::Manifold;

// Lets the user cancel Manifold while it is working.
class CancelableWork {
 public:
  explicit CancelableWork(OperationContext& context)
      : context_(context),
        work_{.cancel = [this] { manifold_.Cancel(); },
              .progress = [this] { return manifold_.Progress(); }} {
    context_.SetLibraryWork(&work_);
  }
  CancelableWork(const CancelableWork&) = delete;
  CancelableWork& operator=(const CancelableWork&) = delete;
  ~CancelableWork() { context_.SetLibraryWork(nullptr); }

  manifold::ExecutionContext& manifold() { return manifold_; }

 private:
  OperationContext& context_;
  manifold::ExecutionContext manifold_;
  LibraryWork work_;
};

// Merges closed shells that overlap into one outer surface.
class ResolveIntersections : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "resolve_intersections",
                                        .version = 1,
                                        .name = "Merge shells that cross",
                                        .doing = "Merging shells that cross",
                                        .settings = {}};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    return SideTable::EstimateBytes(triangles, vertices) + triangles * sizeof(Side) * 3 +
           EstimateShellsBytes(triangles) + triangles * kManifoldBytes +
           2 * EstimateResultBytes(vertices, triangles);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& /*selection*/,
                        const OperationSettings& /*settings*/,
                        OperationContext& context) const override {
    MemoryBudget& memory = context.memory();
    const auto across = SideTable(mesh.triangles(), mesh.vertices().size(), memory).Across(memory);
    const Shells found = FindShells(mesh.vertices(), mesh.triangles(), across, memory,
                                    [&context] { context.Check(); });
    context.ReportProgress(0.1);
    const std::vector<std::uint32_t> groups =
        GroupsOf(found, Length(mesh.bounds().maximum - mesh.bounds().minimum));
    if (std::ranges::count(groups, Shells::kNone) == std::ssize(groups)) {
      return {};
    }
    std::size_t crossing_count = 0;
    {
      const MemoryClaim claim(memory, BoxTree::EstimateBytes(mesh.triangles().size()));
      CrossingOptions options;
      options.should_stop = [&context] { return context.is_canceled(); };
      const auto crossings = FindCrossings(mesh, options);
      context.Check();
      crossing_count = crossings ? crossings->lines.size() : 0;
    }
    if (crossing_count == 0) {
      return {};
    }
    context.ReportProgress(0.4);
    return Merge(mesh, found, groups, context);
  }

 private:
  // What Manifold needs for each triangle that goes in, measured with a margin.
  static constexpr std::uint64_t kManifoldBytes = 600;

  // For each shell, the number of the solid that it belongs to: itself, or the one around it if it
  // is a cavity. Shells::kNone for those that stay as they are: nothing can overlap them, or they
  // enclose almost nothing. Many thin ones that cross would be cut into ever more triangles.
  static std::vector<std::uint32_t> GroupsOf(const Shells& found, double whole_mm) {
    std::vector<std::uint32_t> solids(found.shells.size(), Shells::kNone);
    std::vector<std::uint32_t> numbers;
    std::vector<Box> boxes;
    for (std::uint32_t i = 0; i < found.shells.size(); ++i) {
      const Shells::Shell& shell = found.shells[i];
      if (!shell.is_closed || !shell.is_even || IsPaperThin(shell, whole_mm)) {
        continue;
      }
      if (shell.volume_mm3 > 0) {
        solids[i] = i;
      } else if (shell.around != Shells::kNone && found.shells[shell.around].volume_mm3 > 0 &&
                 !IsPaperThin(found.shells[shell.around], whole_mm)) {
        solids[i] = shell.around;
      } else {
        continue;
      }
      numbers.push_back(i);
      Box box;
      box.Add(ToFloat(shell.bounds.minimum));
      box.Add(ToFloat(shell.bounds.maximum));
      boxes.push_back(box);
    }
    if (boxes.empty()) {
      return solids;
    }
    // A cavity always meets the solid that it is in, so both are kept or neither.
    const BoxTree tree(boxes);
    for (std::size_t i = 0; i < boxes.size(); ++i) {
      std::size_t meeting = 0;
      tree.ForEachMeeting(boxes[i], [&meeting](std::uint32_t) { ++meeting; });
      if (meeting < 2) {
        solids[numbers[i]] = Shells::kNone;
      }
    }
    return solids;
  }

  static OperationResult Merge(const Mesh& mesh, const Shells& found,
                               std::span<const std::uint32_t> groups, OperationContext& context) {
    MemoryBudget& memory = context.memory();
    // In groups by solid, so that each can be handed over by itself.
    BudgetVector<std::uint32_t> order(memory);
    BudgetVector<Triangle> triangles(memory);
    BudgetVector<TriangleSource> sources(memory);
    for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
      if (groups[found.numbers[i]] == Shells::kNone) {
        triangles.push_back(mesh.triangles()[i]);
        sources.push_back({i, false});
      } else {
        order.push_back(i);
      }
    }
    // The solid itself first, then its cavities one by one.
    const auto place_of = [&](std::uint32_t triangle) {
      const std::uint32_t shell = found.numbers[triangle];
      return std::tuple(groups[shell], groups[shell] != shell, shell);
    };
    std::ranges::stable_sort(order, {}, place_of);
    context.Check();

    const MemoryClaim claim(memory, order.size() * kManifoldBytes);
    CancelableWork work(context);
    const std::uint32_t id = Manifold::ReserveIDs(1);
    std::vector<Manifold> solids;
    std::size_t shell_count = 0;
    BudgetVector<std::uint32_t> new_numbers(mesh.vertices().size(), Shells::kNone, memory);
    for (std::size_t start = 0; start < order.size();) {
      std::size_t end = start;
      while (end < order.size() && place_of(order[end]) == place_of(order[start])) {
        ++end;
      }
      const bool is_cavity = std::get<1>(place_of(order[start]));
      Manifold solid = ToSolid(mesh, std::span(order).subspan(start, end - start), is_cavity, id,
                               new_numbers, work.manifold());
      ++shell_count;
      context.Check();
      if (solid.Status() != Manifold::Error::NoError) {
        throw OperationFailure(OperationError::Kind::kFailed);
      }
      if (is_cavity) {
        solids.back() -= solid;
      } else {
        solids.push_back(std::move(solid));
      }
      start = end;
    }
    const Manifold merged =
        Manifold::BatchBoolean(solids, manifold::OpType::Add).WithContext(work.manifold());
    const Manifold::Error status = merged.Status();
    context.Check();
    if (status != Manifold::Error::NoError) {
      throw OperationFailure(OperationError::Kind::kFailed);
    }
    const manifold::MeshGL output = merged.GetMeshGL();
    BudgetVector<Vec3f> vertices(mesh.vertices().begin(), mesh.vertices().end(), memory);
    const auto first_vertex = static_cast<std::uint32_t>(vertices.size());
    for (std::size_t i = 0; i < output.vertProperties.size(); i += output.numProp) {
      vertices.push_back(
          {output.vertProperties[i], output.vertProperties[i + 1], output.vertProperties[i + 2]});
    }
    for (std::size_t i = 0; i < output.NumTri(); ++i) {
      const Triangle triangle = {output.triVerts[i * 3], output.triVerts[i * 3 + 1],
                                 output.triVerts[i * 3 + 2]};
      const std::uint32_t source = output.faceID[i];
      triangles.push_back(
          {triangle[0] + first_vertex, triangle[1] + first_vertex, triangle[2] + first_vertex});
      sources.push_back({source, !HasSameCorners(mesh, source, triangles.back(), vertices)});
    }
    return MakeOperationResult(vertices, triangles, sources, shell_count - 1, context);
  }

  // Compares with the triangle that it came from. Begins with the same corner, if they are the
  // same.
  static bool HasSameCorners(const Mesh& mesh, std::uint32_t source, Triangle& triangle,
                             std::span<const Vec3f> vertices) {
    const Triangle& old = mesh.triangles()[source];
    for (int turn = 0; turn < 3; ++turn) {
      if (vertices[triangle[0]] == mesh.vertices()[old[0]] &&
          vertices[triangle[1]] == mesh.vertices()[old[1]] &&
          vertices[triangle[2]] == mesh.vertices()[old[2]]) {
        return true;
      }
      std::ranges::rotate(triangle, triangle.begin() + 1);
    }
    return false;
  }

  // `new_numbers` only has Shells::kNone, before and after.
  static Manifold ToSolid(const Mesh& mesh, std::span<const std::uint32_t> triangles,
                          bool turns_over, std::uint32_t id, std::span<std::uint32_t> new_numbers,
                          manifold::ExecutionContext& work) {
    manifold::MeshGL input;
    input.numProp = 3;
    input.triVerts.reserve(triangles.size() * 3);
    std::vector<std::uint32_t> used;
    for (const std::uint32_t triangle : triangles) {
      Triangle corners = mesh.triangles()[triangle];
      if (turns_over) {
        std::swap(corners[1], corners[2]);
      }
      for (const std::uint32_t corner : corners) {
        if (new_numbers[corner] == Shells::kNone) {
          new_numbers[corner] = static_cast<std::uint32_t>(used.size());
          used.push_back(corner);
          const Vec3f& place = mesh.vertices()[corner];
          input.vertProperties.insert(input.vertProperties.end(), {place.x, place.y, place.z});
        }
        input.triVerts.push_back(new_numbers[corner]);
      }
    }
    for (const std::uint32_t corner : used) {
      new_numbers[corner] = Shells::kNone;
    }
    input.faceID.assign(triangles.begin(), triangles.end());
    input.runIndex = {0, static_cast<std::uint32_t>(input.triVerts.size())};
    input.runOriginalID = {id};
    return work.FromMeshGL(input);
  }
};

}  // namespace

const MeshOperation& ResolveIntersectionsOperation() {
  static const ResolveIntersections operation;
  return operation;
}

}  // namespace mulciber
