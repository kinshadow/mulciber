#ifndef MULCIBER_CORE_DOCUMENT_PART_EDIT_H_
#define MULCIBER_CORE_DOCUMENT_PART_EDIT_H_

#include <cstddef>
#include <optional>
#include <string>

#include "core/document/document.h"

namespace mulciber {

// Changing one part of an object, and holes. All copies of the object have the same parts, so all
// of them change.

// False if the object has a locked copy.
[[nodiscard]] bool CanEditParts(const Object& object);

// The same scene, but the object of `copy` has only this part. So everything that arranges whole
// objects can arrange the part. Nothing if there is no such part.
[[nodiscard]] std::optional<Scene> WithOnlyPart(const Scene& scene, const InstanceId& copy,
                                                std::size_t part);

// Moves, turns and scales a part as `copy` was in `arranged`, which was made from WithOnlyPart().
[[nodiscard]] std::optional<Scene> WithPartArranged(const Scene& scene, const InstanceId& copy,
                                                    std::size_t part, const Scene& arranged);

// Adds a part at the end, whose place in the world is `world` for this copy. If the same part is
// already there, it goes to the right of that.
[[nodiscard]] std::optional<Scene> WithPartAdded(const Scene& scene, const InstanceId& copy,
                                                 Part part, const Matrix4& world);

// The whole object goes if nothing is left that is printed.
[[nodiscard]] Scene WithoutPart(const Scene& scene, ObjectId object, std::size_t part);

// Adds a hole to an object, and gives the number of the new part. It is at most half as wide as the
// object. A box, a cylinder or a prism goes through it from top to bottom. Other shapes are in the
// middle of its top side, half inside. With `plane`, which goes from a work plane to the world, all
// are at its origin, half inside. Nothing if there is no such copy.
struct AddedHole {
  Scene scene;
  std::size_t part = 0;
};
[[nodiscard]] std::optional<AddedHole> WithHole(const Scene& scene, const InstanceId& copy,
                                                PrimitiveShape shape, std::string name,
                                                const std::optional<Matrix4>& plane = std::nullopt);

[[nodiscard]] bool HasHoles(const Object& object);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PART_EDIT_H_
