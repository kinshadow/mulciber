#include <cstddef>
#include <cstdint>

#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {
namespace {

// Removes the selected triangles, which mostly leaves a hole.
class Delete : public MeshOperation {
 public:
  const OperationInfo& info() const override {
    static const OperationInfo own_info{.id = "delete",
                                        .version = 1,
                                        .name = "Delete",
                                        .doing = "Deleting",
                                        .settings = {},
                                        .needs_selection = true};
    return own_info;
  }

  std::uint64_t EstimateMemory(const Mesh& mesh,
                               const OperationSettings& /*settings*/) const override {
    const std::uint64_t triangles = mesh.triangles().size();
    return triangles * (sizeof(Triangle) + sizeof(TriangleSource) + 1) +
           EstimateResultBytes(mesh.vertices().size(), triangles);
  }

 protected:
  OperationResult DoRun(const Mesh& mesh, const MeshSelection& selection,
                        const OperationSettings& /*settings*/,
                        OperationContext& context) const override {
    BudgetVector<std::uint8_t> goes(mesh.triangles().size(), 0, context.memory());
    std::size_t count = 0;
    for (const std::uint32_t triangle : selection.triangles) {
      if (triangle < goes.size() && goes[triangle] == 0) {
        goes[triangle] = 1;
        ++count;
      }
    }
    context.Check();
    if (count == 0) {
      return {};
    }
    if (count == goes.size()) {
      throw OperationFailure(OperationError::Kind::kNothingLeft);
    }
    BudgetVector<Triangle> triangles(context.memory());
    BudgetVector<TriangleSource> sources(context.memory());
    triangles.reserve(goes.size() - count);
    sources.reserve(goes.size() - count);
    for (std::uint32_t i = 0; i < goes.size(); ++i) {
      if (goes[i] == 0) {
        triangles.push_back(mesh.triangles()[i]);
        sources.push_back({i, false});
      }
    }
    context.ReportProgress(0.5);
    return MakeOperationResult(mesh.vertices(), triangles, sources, count, context);
  }
};

}  // namespace

const MeshOperation& DeleteOperation() {
  static const Delete operation;
  return operation;
}

}  // namespace mulciber
