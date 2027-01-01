// The app's geometry for Python plugins. See sdk/python/mulciber/solid.py, which loads this
// library.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/mesh.h"
#include "core/geometry/primitives.h"
#include "core/geometry/solids.h"
#include "mulciber_plugin.h"

// A mesh that Python has. It never changes.
struct MulciberSolid {
  mulciber::MeshPtr mesh;
};

namespace mulciber {
namespace {

// What Python gets instead of an exception.
enum Status : std::int32_t { kFine = 0, kNotSolid = 1, kFailed = 2 };

Status StatusOf(const SolidError& error) {
  return error.kind == SolidError::Kind::kNotSolid ? kNotSolid : kFailed;
}

// Null if nothing is left.
MulciberSolid* Give(MeshPtr mesh) { return mesh ? new MulciberSolid{std::move(mesh)} : nullptr; }

}  // namespace
}  // namespace mulciber

extern "C" {
// Named like the other functions in C.
// NOLINTBEGIN(readability-identifier-naming)

MULCIBER_EXPORT MulciberSolid* mulciber_solid_make(const float* vertices,
                                                   std::uint64_t vertex_count,
                                                   const std::uint32_t* triangles,
                                                   std::uint64_t triangle_count) {
  try {
    std::vector<mulciber::Vec3f> places(static_cast<std::size_t>(vertex_count));
    for (std::size_t i = 0; i < places.size(); ++i) {
      places[i] = {vertices[3 * i], vertices[3 * i + 1], vertices[3 * i + 2]};
    }
    std::vector<mulciber::Triangle> corners(static_cast<std::size_t>(triangle_count));
    for (std::size_t i = 0; i < corners.size(); ++i) {
      corners[i] = {triangles[3 * i], triangles[3 * i + 1], triangles[3 * i + 2]};
    }
    auto mesh = mulciber::Mesh::Create(std::move(places), std::move(corners));
    auto* const made = std::get_if<mulciber::MeshPtr>(&mesh);
    return made != nullptr ? mulciber::Give(std::move(*made)) : nullptr;
  } catch (const std::exception&) {
    return nullptr;
  }
}

// `size` has 3 numbers. Settings that give no solid become the nearest that do.
MULCIBER_EXPORT MulciberSolid* mulciber_solid_shape(std::int32_t shape, const double* size,
                                                    double wall, std::int32_t sides) {
  try {
    return mulciber::Give(mulciber::MakePrimitive(
        mulciber::Corrected({.shape = static_cast<mulciber::PrimitiveShape>(shape),
                             .size = {size[0], size[1], size[2]},
                             .wall = wall,
                             .sides = sides})));
  } catch (const std::exception&) {
    return nullptr;
  }
}

// `operation` is a BooleanOperation. All others are taken from the first.
MULCIBER_EXPORT std::int32_t mulciber_solid_combine(const MulciberSolid* const* solids,
                                                    std::uint64_t count, std::int32_t operation,
                                                    MulciberSolid** result) {
  *result = nullptr;
  try {
    const auto what = static_cast<mulciber::BooleanOperation>(operation);
    std::vector<mulciber::SolidGroup> groups;
    for (const MulciberSolid* const solid : std::span(solids, static_cast<std::size_t>(count))) {
      // All that is taken away is one group, so that it is worked out at once.
      if (what != mulciber::BooleanOperation::kSubtract || groups.size() < 2) {
        groups.emplace_back();
      }
      groups.back().added.push_back({.mesh = solid->mesh, .transform = {}});
    }
    mulciber::SolidProgress progress;
    auto done = mulciber::CombineGroups(groups, what, progress);
    if (const auto* error = std::get_if<mulciber::SolidError>(&done)) {
      return mulciber::StatusOf(*error);
    }
    *result = mulciber::Give(std::get<mulciber::SolidMesh>(std::move(done)).mesh);
    return mulciber::kFine;
  } catch (const std::exception&) {
    return mulciber::kFailed;
  }
}

// `halves` has room for two.
MULCIBER_EXPORT std::int32_t mulciber_solid_split(const MulciberSolid* solid, const double* point,
                                                  const double* normal, MulciberSolid** halves) {
  halves[0] = nullptr;
  halves[1] = nullptr;
  try {
    mulciber::SolidProgress progress;
    auto done = mulciber::SplitByPlane({.mesh = solid->mesh, .transform = {}},
                                       {point[0], point[1], point[2]},
                                       {normal[0], normal[1], normal[2]}, progress);
    if (const auto* error = std::get_if<mulciber::SolidError>(&done)) {
      return mulciber::StatusOf(*error);
    }
    auto& split = std::get<mulciber::SplitMesh>(done);
    halves[0] = mulciber::Give(std::move(split.above.mesh));
    halves[1] = mulciber::Give(std::move(split.below.mesh));
    return mulciber::kFine;
  } catch (const std::exception&) {
    return mulciber::kFailed;
  }
}

// Less than 0 if it isn't a solid.
MULCIBER_EXPORT double mulciber_solid_volume(const MulciberSolid* solid) {
  try {
    return mulciber::SolidVolume(*solid->mesh).value_or(-1);
  } catch (const std::exception&) {
    return -1;
  }
}

// How many vertices and triangles there are.
MULCIBER_EXPORT void mulciber_solid_size(const MulciberSolid* solid, std::uint64_t* counts) {
  counts[0] = solid->mesh->vertices().size();
  counts[1] = solid->mesh->triangles().size();
}

MULCIBER_EXPORT void mulciber_solid_read(const MulciberSolid* solid, float* vertices,
                                         std::uint32_t* triangles) {
  for (const mulciber::Vec3f& vertex : solid->mesh->vertices()) {
    *vertices++ = vertex.x;
    *vertices++ = vertex.y;
    *vertices++ = vertex.z;
  }
  for (const mulciber::Triangle& triangle : solid->mesh->triangles()) {
    triangles = std::ranges::copy(triangle, triangles).out;
  }
}

MULCIBER_EXPORT void mulciber_solid_free(MulciberSolid* solid) { delete solid; }

// NOLINTEND(readability-identifier-naming)
}  // extern "C"
