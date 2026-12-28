#ifndef MULCIBER_CORE_GEOMETRY_MOVE_FACE_H_
#define MULCIBER_CORE_GEOMETRY_MOVE_FACE_H_

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/solids.h"
#include "core/geometry/vector.h"

namespace mulciber {

// The triangles that make one flat face with this one, itself among them. `world` is applied to the
// mesh first.
[[nodiscard]] std::vector<std::uint32_t> FlatFaceAt(const Mesh& mesh, const Matrix4& world,
                                                    std::size_t triangle);

struct MovedFace {
  // Not in the world, but where the mesh was.
  SolidMesh mesh;
  // True if it has the same triangles as before in the same order, and only corners have moved.
  // Otherwise what is between the old and the new face was added or cut away. Triangles of that
  // have the mesh number 1 in `mesh.origins`, and those from before have 0.
  bool has_same_triangles = true;
};

enum class MoveFaceError {
  kNotSolid,
  kTooFar,  // The sides meet before that.
  kNothingLeft,
  kFailed,
  kCanceled,
};

// Moves a flat face of a solid outward by this many millimeters in the world, or inward if it is
// negative (DT9). The sides around it follow in their own directions, so that a slanted side keeps
// its slope, and a hole its shape. Sides that lean away by less than 20 degrees from the face are
// not followed. There, straight walls are made.
//
// What is in the way becomes one with the face, or is cut away. Can be called from any thread.
[[nodiscard]] std::variant<MovedFace, MoveFaceError> MoveFace(const MeshPtr& mesh,
                                                              const Matrix4& world,
                                                              std::size_t triangle,
                                                              double distance_mm,
                                                              SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_MOVE_FACE_H_
