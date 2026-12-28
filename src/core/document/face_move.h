#ifndef MULCIBER_CORE_DOCUMENT_FACE_MOVE_H_
#define MULCIBER_CORE_DOCUMENT_FACE_MOVE_H_

#include <cstddef>
#include <variant>

#include "core/document/document.h"
#include "core/geometry/move_face.h"

namespace mulciber {

// A flat face of a part, and how far it goes outward in the world. Inward if that is negative.
struct FaceMoveRequest {
  InstanceId copy;
  std::size_t part = 0;
  std::size_t triangle = 0;  // Any of the face.
  double distance_mm = 0;
};

// The scene with the face moved, in all copies of the object (DT9). Colors and painting stay on the
// old surfaces. What has to be added gets the color of the part. May take long, and can be called
// from any thread.
[[nodiscard]] std::variant<Scene, MoveFaceError> WithFaceMoved(const Scene& scene,
                                                               const FaceMoveRequest& request,
                                                               SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_FACE_MOVE_H_
