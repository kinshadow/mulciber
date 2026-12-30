#ifndef MULCIBER_CORE_DOCUMENT_ARRANGE_H_
#define MULCIBER_CORE_DOCUMENT_ARRANGE_H_

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "core/document/document.h"

namespace mulciber {

// Changes of place, angle and size. All of them take a scene and give a new one, for one undo step.

enum class Axis { kX, kY, kZ };

[[nodiscard]] Vec3d Direction(Axis axis);

// Counterclockwise when `axis` points at the viewer. Exact for quarter turns.
[[nodiscard]] Matrix4 RotationAround(Axis axis, double degrees, const Vec3d& pivot);

// `factors` are for the three axes of the world. `pivot` stays where it is.
[[nodiscard]] Matrix4 ScalingAround(const Vec3d& factors, const Vec3d& pivot);

// What turning and scaling goes around (TR9). The numbers are used in the user interface.
enum class Pivot { kSelection, kEachObject, kPoint };

struct ArrangeOptions {
  Pivot pivot = Pivot::kSelection;
  Vec3d point = {};               // In the world, for Pivot::kPoint.
  bool uses_object_axes = false;  // Or else those of the plate (TR10).
  // From a work plane to the world, whose axes are used instead of those of the plate.
  std::optional<Matrix4> plane = std::nullopt;
};

// The directions of an object's axes, without its scale. A sheared object has no axes that are
// square to each other, so then only x is exact. Mirrored objects get a z that points the other
// way.
[[nodiscard]] Matrix4 AxesOf(const Matrix4& world);

// For each selected copy, what it is changed around and along: the axes and the origin of the
// frame, in the world. Looks at every vertex if it has to.
using Frames = std::map<InstanceId, Matrix4>;
[[nodiscard]] Frames MakeFrames(const Scene& scene, const Selection& selection,
                                const ArrangeOptions& options);

// The size along the axes of a frame.
[[nodiscard]] std::optional<Vec3d> SizeIn(const Scene& scene, const Selection& selection,
                                          const Matrix4& frame);

// Applies `change` to each copy in `frames`, inside its own frame. Nothing if the result is of no
// use, as in Transformed().
[[nodiscard]] std::optional<Scene> TransformedIn(const Scene& scene, const Frames& frames,
                                                 const Matrix4& change);

// Of one object at a place, with everything if nothing of it will be printed.
[[nodiscard]] Bounds ExactBounds(const Object& object, const Matrix4& world);

// The bounds of what will be printed of the selected copies, in the world. If that is nothing, such
// as for a lone modifier, of everything. Looks at every vertex if it has to, so don't call it for
// each picture. Nothing if no copy is selected.
[[nodiscard]] std::optional<Bounds> ExactBounds(const Scene& scene, const Selection& selection);

// The same, after `matrix` was applied to the world.
[[nodiscard]] std::optional<Bounds> ExactBoundsAfter(const Matrix4& matrix, const Scene& scene,
                                                     const Selection& selection);

// Applies `change`, which is in the world, to the selected copies. Nothing if that would flatten
// them, or put them farther than a kilometer away.
[[nodiscard]] std::optional<Scene> Transformed(const Scene& scene, const Selection& selection,
                                               const Matrix4& change);

// Moves each selected copy up or down until it stands on the plate, or on a ground at another
// height.
[[nodiscard]] Scene PlacedOnPlate(const Scene& scene, const Selection& selection,
                                  double ground_mm = 0);

// Which part of the bounds along an axis. The numbers are used in the user interface.
enum class AlignSide { kLow, kMiddle, kHigh };

// Moves the selected copies along `axis`, until that side of each is where the one of `fixed` is,
// which stays (DT6).
[[nodiscard]] Scene Aligned(const Scene& scene, const Selection& selection, const InstanceId& fixed,
                            Axis axis, AlignSide side);

// Moves the selected copies along `axis`, until the gaps between them are equal. The first and the
// last by their middles stay. If there is too little space, all overlap by the same length. Needs
// at least three.
[[nodiscard]] Scene WithEqualGaps(const Scene& scene, const Selection& selection, Axis axis);

// Turns one copy so that a face of it lies on the plate. `normal` points out of the face, in the
// world. Nothing if there is no such copy.
[[nodiscard]] std::optional<Scene> LaidOnFace(const Scene& scene, const InstanceId& instance,
                                              const Vec3d& normal, double ground_mm = 0);

// Without the selected copies. An object goes when its last copy does.
[[nodiscard]] Scene Without(const Scene& scene, const Selection& selection);

struct Added {
  Scene scene;
  Selection added;
};
// Adds independent objects with the shapes of the selected copies in `source`, which may be another
// scene or `target` itself. They are at the same place, or to the right of it if something is
// there. Filaments go by their number, and `target` gets those that it doesn't have.
[[nodiscard]] Added WithCopies(const Scene& target, const Scene& source, const Selection& selection,
                               const std::function<ObjectId()>& new_id);

// The plate whose middle is nearest to a point of the world.
[[nodiscard]] std::size_t NearestPlate(const Scene& scene, const Vec3d& point);

// Where to put something new with these bounds: standing on the plate that is nearest to `target`,
// and as near to that point of the world as possible without touching anything there. If the plate
// is full, to the right of everything on it.
//
// Without plates, it stands on `ground_mm`, and may be anywhere. It still belongs to the nearest
// plate.
struct FreePlaceOptions {
  bool stays_on_plate = true;
  double ground_mm = 0;
};
[[nodiscard]] Instance FreePlace(const Scene& scene, const Bounds& bounds, const Vec3d& target,
                                 const FreePlaceOptions& options = {});

// What another file has.
struct Model {
  Scene scene;
  Vec3d target;  // Where it should be, in the world.
};
// Adds all objects of the models. Those of one model stay as they are to each other, also if they
// are on several plates. Each model goes to the free place that is nearest to its target, or to the
// right of everything if there is none. Filaments go by their number, as in WithCopies().
[[nodiscard]] Added WithModels(const Scene& scene, const std::vector<Model>& models,
                               const std::function<ObjectId()>& new_id,
                               const FreePlaceOptions& options = {});

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_ARRANGE_H_
