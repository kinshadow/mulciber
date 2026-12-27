#ifndef MULCIBER_CORE_MESH_OPS_RUNNER_OPERATIONS_H_
#define MULCIBER_CORE_MESH_OPS_RUNNER_OPERATIONS_H_

#include <span>
#include <string_view>

#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// Every operation in this build. The list is in src/core/mesh_ops/CMakeLists.txt.
[[nodiscard]] std::span<const MeshOperation* const> AllOperations();

// Null if this build doesn't have it.
[[nodiscard]] const MeshOperation* FindOperation(std::string_view id);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_RUNNER_OPERATIONS_H_
