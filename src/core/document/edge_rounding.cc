#include "core/document/edge_rounding.h"

#include <algorithm>
#include <new>
#include <utility>

#include "core/document/object_operation.h"

namespace mulciber {

std::variant<Scene, RoundEdgesError> WithEdgesRounded(const Scene& scene, const SharpEdges& edges,
                                                      const EdgeRoundingRequest& request,
                                                      MemoryBudget& memory,
                                                      SolidProgress& progress) {
  try {
    Scene result = scene;
    const auto object = std::ranges::find(result.objects, request.object, &Object::id);
    if (object == result.objects.end() || request.part >= object->parts.size() ||
        object->parts[request.part].mesh != edges.mesh()) {
      return RoundEdgesError{};
    }
    auto run = RoundEdges(edges, request.edges, request.shape, memory, progress);
    if (auto* const error = std::get_if<RoundEdgesError>(&run)) {
      return std::move(*error);
    }
    auto& rounded = std::get<RoundedEdges>(run);
    Part& part = object->parts[request.part];
    const Part before = part;
    part.mesh = std::move(rounded.mesh);
    part.ForgetSettings();
    CarryOver(part, before, rounded.sources);
    if (progress.is_canceled()) {
      return RoundEdgesError{.kind = RoundEdgesError::Kind::kCanceled};
    }
    return result;
  } catch (const std::bad_alloc&) {
    return RoundEdgesError{};
  }
}

}  // namespace mulciber
