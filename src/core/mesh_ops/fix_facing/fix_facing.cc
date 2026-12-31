#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "core/geometry/shells.h"
#include "core/geometry/sides.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

// Turns the triangles of each shell the same way, and closed shells to the outside. A shell inside
// another one is a cavity if it faces inward. Whether that was meant can't be known, so it stays.
class FixFacing : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "fix_facing",
                                        .version = 1,
                                        .name = "Turn triangles to face out",
                                        .doing = "Turning triangles to face out",
                                        .settings = {},
                                        .needs_joined = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    return triangles * (sizeof(Triangle) + sizeof(TriangleSource) + sizeof(Side) * 3 + 1) +
           SideTable::EstimateBytes(triangles, vertices) + EstimateShellsBytes(triangles) +
           EstimateResultBytes(vertices, triangles);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& /*settings*/,
                        OperationContext& context) const override {
    BudgetVector<std::uint8_t> turns(mesh.triangles().size(), 0, context.memory());
    if (selection.triangles.empty()) {
      FindTurns(mesh, turns, context);
    } else {
      for (const std::uint32_t triangle : selection.triangles) {
        if (triangle < turns.size()) {
          turns[triangle] = 1;
        }
      }
    }
    context.ReportProgress(0.8);
    const auto count = static_cast<std::size_t>(std::ranges::count(turns, 1));
    if (count == 0) {
      return {};
    }
    BudgetVector<Triangle> triangles(mesh.triangles().begin(), mesh.triangles().end(),
                                     context.memory());
    BudgetVector<TriangleSource> sources(context.memory());
    sources.reserve(triangles.size());
    for (std::uint32_t i = 0; i < triangles.size(); ++i) {
      if (turns[i] != 0) {
        std::swap(triangles[i][1], triangles[i][2]);
      }
      sources.push_back({i, turns[i] != 0});
    }
    return MakeOperationResult(mesh.vertices(), triangles, sources, count, context);
  }

 private:
  static void FindTurns(const Mesh& mesh, BudgetVector<std::uint8_t>& turns,
                        OperationContext& context) {
    const auto across = SideTable(mesh.triangles(), mesh.vertices().size(), context.memory())
                            .Across(context.memory());
    context.ReportProgress(0.3);
    const Shells found = FindShells(mesh.vertices(), mesh.triangles(), across, context.memory(),
                                    [&context] { context.Check(); });
    // Whether to turn a shell as a whole, on top of evening it out.
    BudgetVector<std::uint8_t> turns_shell(found.shells.size(), 0, context.memory());
    for (std::size_t i = 0; i < found.shells.size(); ++i) {
      const Shells::Shell& shell = found.shells[i];
      if (shell.is_closed && shell.around == Shells::kNone) {
        turns_shell[i] = shell.volume_mm3 < 0 ? 1 : 0;
      } else if (!shell.is_even) {
        // As most of it was.
        turns_shell[i] = shell.turned_area_mm2 > shell.area_mm2 / 2 ? 1 : 0;
      } else if (shell.is_closed) {
        // Goes with the outermost one, in case that everything is inside out. Each is smaller than
        // the one around it, so this ends.
        std::size_t outer = i;
        while (found.shells[outer].around != Shells::kNone) {
          outer = found.shells[outer].around;
        }
        const Shells::Shell& outermost = found.shells[outer];
        turns_shell[i] = outermost.is_even && outermost.volume_mm3 < 0 ? 1 : 0;
      }
    }
    for (std::size_t i = 0; i < turns.size(); ++i) {
      const std::uint32_t shell = found.numbers[i];
      turns[i] =
          !found.shells[shell].is_one_sided && found.is_turned[i] != turns_shell[shell] ? 1 : 0;
    }
  }
};

}  // namespace

const MeshOperation& FixFacingOperation() {
  static const FixFacing operation;
  return operation;
}

}  // namespace mulciber
