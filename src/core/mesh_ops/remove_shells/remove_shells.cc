#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

#include "core/geometry/shells.h"
#include "core/geometry/sides.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

// Removes closed shells that are too small and thin to print. Merging solids leaves thousands of
// them in some files.
class RemoveShells : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "remove_shells",
                                        .version = 1,
                                        .name = "Remove specks",
                                        .doing = "Removing specks",
                                        .settings = {{.id = "size",
                                                      .name = "Largest size",
                                                      .initial = 1,
                                                      .minimum = 0,
                                                      .maximum = 1000,
                                                      .is_length = true}}};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    const std::uint64_t vertices = mesh.vertices().size();
    return SideTable::EstimateBytes(triangles, vertices) + EstimateShellsBytes(triangles) +
           triangles * (sizeof(Side) * 3 + sizeof(Triangle) + sizeof(TriangleSource)) +
           EstimateResultBytes(vertices, triangles);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& /*selection*/,
                        const OperationSettings& settings,
                        OperationContext& context) const override {
    MemoryBudget& memory = context.memory();
    const auto across = SideTable(mesh.triangles(), mesh.vertices().size(), memory).Across(memory);
    const Shells found = FindShells(mesh.vertices(), mesh.triangles(), across, memory,
                                    [&context] { context.Check(); });
    context.ReportProgress(0.6);
    // Far below the size of the whole, so that nothing is lost from a model in the wrong unit.
    constexpr double kLargestPart = 0.01;
    const double whole = SizeOf(mesh.bounds());
    const double largest = std::min(Setting(settings, "size"), whole * kLargestPart);
    const auto is_speck = [&](const Shells::Shell& shell) {
      return SizeOf(shell.bounds) <= largest && IsPaperThin(shell, whole);
    };
    const auto count = static_cast<std::size_t>(std::ranges::count_if(found.shells, is_speck));
    if (count == 0 || count == found.shells.size()) {
      return {};
    }
    BudgetVector<Triangle> triangles(memory);
    BudgetVector<TriangleSource> sources(memory);
    triangles.reserve(mesh.triangles().size());
    sources.reserve(mesh.triangles().size());
    for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
      if (!is_speck(found.shells[found.numbers[i]])) {
        triangles.push_back(mesh.triangles()[i]);
        sources.push_back({i, false});
      }
    }
    return MakeOperationResult(mesh.vertices(), triangles, sources, count, context);
  }

 private:
  static double SizeOf(const Bounds& bounds) { return Length(bounds.maximum - bounds.minimum); }
};

}  // namespace

const MeshOperation& RemoveShellsOperation() {
  static const RemoveShells operation;
  return operation;
}

}  // namespace mulciber
