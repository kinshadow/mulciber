#include <manifold/manifold.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "core/geometry/box_tree.h"
#include "core/geometry/crossings.h"
#include "core/geometry/outer_surface.h"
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

// Makes one outer surface of closed shells that overlap or pass through themselves.
class ResolveIntersections : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "resolve_intersections",
                                        .version = 2,
                                        .name = "Resolve crossings",
                                        .doing = "Resolving crossings",
                                        .settings = {}};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    return SideTable::EstimateBytes(triangles, vertices) + triangles * sizeof(Side) * 3 +
           EstimateShellsBytes(triangles) +
           std::max(triangles * kManifoldBytes, EstimateKeepOutsideBytes(triangles)) +
           2 * EstimateResultBytes(vertices, triangles);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& /*selection*/,
                        const OperationSettings& /*settings*/,
                        OperationContext& context) const override {
    // What is rounded can cross again, but less each time.
    constexpr int kMostRounds = 3;
    OperationResult result;
    for (int round = 0; round < kMostRounds; ++round) {
      const Mesh& before = result.mesh ? *result.mesh : mesh;
      OperationResult next = ResolveWithin(before, context);
      if (!next.mesh) {
        break;
      }
      // Later rounds are about the same faults.
      Follow(result, std::move(next), round == 0);
    }
    if (OperationResult next = MergeShells(result.mesh ? *result.mesh : mesh, context); next.mesh) {
      Follow(result, std::move(next), true);
    }
    return result;
  }

 private:
  // What Manifold needs for each triangle that goes in, measured with a margin.
  static constexpr std::uint64_t kManifoldBytes = 600;

  // Puts two steps after each other. `result` has the first one, or nothing yet.
  static void Follow(OperationResult& result, OperationResult next, bool counts) {
    if (result.mesh) {
      for (TriangleSource& source : next.sources) {
        const TriangleSource& before = result.sources[source.triangle];
        source = {before.triangle, before.is_changed || source.is_changed};
      }
    }
    next.fixed = result.fixed + (counts ? next.fixed : 0);
    result = std::move(next);
  }

  static Shells ShellsOf(const Mesh& mesh, OperationContext& context) {
    MemoryBudget& memory = context.memory();
    const auto across = SideTable(mesh.triangles(), mesh.vertices().size(), memory).Across(memory);
    return FindShells(mesh.vertices(), mesh.triangles(), across, memory,
                      [&context] { context.Check(); });
  }

  static Crossings CrossingsOf(const Mesh& mesh, OperationContext& context) {
    const MemoryClaim claim(context.memory(), BoxTree::EstimateBytes(mesh.triangles().size()));
    CrossingOptions options;
    options.should_stop = [&context] { return context.is_canceled(); };
    auto crossings = FindCrossings(mesh, options);
    context.Check();
    return crossings ? std::move(*crossings) : Crossings();
  }

  static double SizeOf(const Mesh& mesh) {
    return Length(mesh.bounds().maximum - mesh.bounds().minimum);
  }

  // Resolves shells that pass through themselves, each by itself.
  static OperationResult ResolveWithin(const Mesh& mesh, OperationContext& context) {
    MemoryBudget& memory = context.memory();
    const Shells found = ShellsOf(mesh, context);
    const auto can_resolve = [&, whole_mm = SizeOf(mesh)](const Shells::Shell& shell) {
      return shell.is_closed && shell.is_even && !IsPaperThin(shell, whole_mm);
    };
    if (std::ranges::none_of(found.shells, can_resolve)) {
      return {};
    }
    // With too many crossings to list, any shell may have some.
    const Crossings crossings = CrossingsOf(mesh, context);
    BudgetVector<std::uint8_t> crosses(found.shells.size(), crossings.has_more ? 1 : 0, memory);
    for (const auto& [a, b] : crossings.triangles) {
      if (found.numbers[a] == found.numbers[b]) {
        crosses[found.numbers[a]] = 1;
      }
    }
    for (std::size_t i = 0; i < crosses.size(); ++i) {
      if (!can_resolve(found.shells[i])) {
        crosses[i] = 0;
      }
    }
    BudgetVector<std::uint32_t> order(memory);
    for (std::uint32_t i = 0; i < found.numbers.size(); ++i) {
      if (crosses[found.numbers[i]] != 0) {
        order.push_back(i);
      }
    }
    std::ranges::stable_sort(order, {}, [&](std::uint32_t i) { return found.numbers[i]; });

    BudgetVector<Vec3f> vertices(mesh.vertices().begin(), mesh.vertices().end(), memory);
    BudgetVector<Triangle> triangles(memory);
    BudgetVector<TriangleSource> sources(memory);
    std::size_t fixed = 0;
    for (std::size_t start = 0; start < order.size();) {
      const std::uint32_t shell = found.numbers[order[start]];
      const std::size_t count = found.shells[shell].triangle_count;
      const auto surface =
          KeepOutside(mesh, std::span(order).subspan(start, count),
                      found.shells[shell].volume_mm3 < 0, memory, [&context] { context.Check(); });
      start += count;
      if (!surface || std::ranges::none_of(surface->sources, &TriangleSource::is_changed)) {
        crosses[shell] = 0;
        continue;
      }
      ++fixed;
      const auto old_count = static_cast<std::uint32_t>(mesh.vertices().size());
      const auto more = static_cast<std::uint32_t>(vertices.size()) - old_count;
      vertices.insert(vertices.end(), surface->new_vertices.begin(), surface->new_vertices.end());
      for (Triangle triangle : surface->triangles) {
        for (std::uint32_t& corner : triangle) {
          corner += corner < old_count ? 0 : more;
        }
        triangles.push_back(triangle);
      }
      sources.insert(sources.end(), surface->sources.begin(), surface->sources.end());
    }
    if (fixed == 0) {
      return {};
    }
    for (std::uint32_t i = 0; i < found.numbers.size(); ++i) {
      if (crosses[found.numbers[i]] == 0) {
        triangles.push_back(mesh.triangles()[i]);
        sources.push_back({i, false});
      }
    }
    return MakeOperationResult(vertices, triangles, sources, fixed, context);
  }

  static OperationResult MergeShells(const Mesh& mesh, OperationContext& context) {
    const Shells found = ShellsOf(mesh, context);
    context.ReportProgress(0.1);
    const std::vector<std::uint32_t> groups = GroupsOf(found, SizeOf(mesh));
    if (std::ranges::count(groups, Shells::kNone) == std::ssize(groups)) {
      return {};
    }
    if (CrossingsOf(mesh, context).lines.empty()) {
      return {};
    }
    context.ReportProgress(0.4);
    return Merge(mesh, found, groups, context);
  }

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
