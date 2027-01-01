#include "core/mesh_ops/api/mesh_operation.h"

#include <algorithm>
#include <limits>
#include <new>
#include <utility>

namespace mulciber {

void OperationContext::Check() const {
  if (is_canceled()) {
    throw OperationFailure(OperationError::Kind::kCanceled);
  }
}

std::variant<OperationResult, OperationError> MeshOperation::Run(const Mesh& mesh,
                                                                 const MeshSelection& selection,
                                                                 const OperationSettings& settings,
                                                                 OperationContext& context) const {
  using Kind = OperationError::Kind;
  try {
    context.Check();
    OperationResult result = DoRun(mesh, selection, settings, context);
    context.Check();
    return result;
  } catch (const OperationFailure& failure) {
    return OperationError{.kind = failure.kind(), .where = failure.where()};
  } catch (const OverBudget& refusal) {
    return OperationError{.kind = Kind::kOutOfMemory, .needed_bytes = refusal.needed_bytes};
  } catch (const std::bad_alloc&) {
    return OperationError{.kind = Kind::kOutOfMemory};
  } catch (const std::exception&) {
    return OperationError{.kind = Kind::kFailed};
  }
}

double MeshOperation::Setting(const OperationSettings& settings, std::string_view id) const {
  const auto setting = std::ranges::find(info().settings, id, &SettingInfo::id);
  if (setting == info().settings.end()) {
    throw OperationFailure(OperationError::Kind::kFailed);
  }
  const auto value = settings.find(id);
  return std::clamp(value == settings.end() ? setting->initial : value->second, setting->minimum,
                    setting->maximum);
}

OperationResult MakeOperationResult(std::span<const Vec3f> vertices,
                                    std::span<const Triangle> triangles,
                                    std::span<const TriangleSource> sources, std::size_t fixed,
                                    OperationContext& context, const MeshSelection& selected) {
  constexpr std::uint32_t kUnused = std::numeric_limits<std::uint32_t>::max();
  if (triangles.empty()) {
    throw OperationFailure(OperationError::Kind::kNothingLeft);
  }
  context.Check();
  BudgetVector<std::uint32_t> numbers(vertices.size(), kUnused, context.memory());
  for (const Triangle& triangle : triangles) {
    for (const std::uint32_t corner : triangle) {
      numbers[corner] = 0;
    }
  }
  std::uint32_t count = 0;
  for (std::uint32_t& number : numbers) {
    if (number != kUnused) {
      number = count++;
    }
  }
  const MemoryClaim claim(
      context.memory(),
      count * sizeof(Vec3f) + triangles.size() * (sizeof(Triangle) + sizeof(TriangleSource)));
  std::vector<Vec3f> new_vertices;
  new_vertices.reserve(count);
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    if (numbers[i] != kUnused) {
      new_vertices.push_back(vertices[i]);
    }
  }
  std::vector<Triangle> new_triangles;
  new_triangles.reserve(triangles.size());
  for (const Triangle& triangle : triangles) {
    new_triangles.push_back({numbers[triangle[0]], numbers[triangle[1]], numbers[triangle[2]]});
  }
  Mesh::CreateResult mesh = Mesh::Create(std::move(new_vertices), std::move(new_triangles));
  if (!std::holds_alternative<MeshPtr>(mesh)) {
    throw OperationFailure(OperationError::Kind::kFailed);
  }
  MeshSelection new_selected{.triangles = selected.triangles, .edges = {}, .vertices = {}};
  for (const auto& [a, b] : selected.edges) {
    if (numbers[a] != kUnused && numbers[b] != kUnused) {
      new_selected.edges.push_back({numbers[a], numbers[b]});
    }
  }
  for (const std::uint32_t vertex : selected.vertices) {
    if (numbers[vertex] != kUnused) {
      new_selected.vertices.push_back(numbers[vertex]);
    }
  }
  return {.mesh = std::get<MeshPtr>(std::move(mesh)),
          .sources = {sources.begin(), sources.end()},
          .fixed = fixed,
          .selected = std::move(new_selected)};
}

std::uint64_t EstimateResultBytes(std::size_t vertex_count, std::size_t triangle_count) {
  return std::uint64_t{vertex_count} * (sizeof(Vec3f) + sizeof(std::uint32_t)) +
         std::uint64_t{triangle_count} * (sizeof(Triangle) + sizeof(TriangleSource));
}

}  // namespace mulciber
