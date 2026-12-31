#ifndef MULCIBER_CORE_MESH_OPS_FILL_HOLES_CURVED_PATCH_H_
#define MULCIBER_CORE_MESH_OPS_FILL_HOLES_CURVED_PATCH_H_

#include <cstddef>
#include <span>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// Makes the filling of a hole go on as the surface around it does. The filling is all triangles
// from the number `first` on. It gets more of them, about as large as `size`, and new vertices,
// which are moved until the surface bends as evenly as it can. Nothing else changes. `beside` are
// the triangles around the hole that have at least one corner on its outline.
void MakeCurved(BudgetVector<Vec3f>& vertices, BudgetVector<Triangle>& triangles, std::size_t first,
                std::span<const Triangle> beside, double size, OperationContext& context);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_FILL_HOLES_CURVED_PATCH_H_
