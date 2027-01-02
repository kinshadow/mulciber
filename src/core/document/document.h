#ifndef MULCIBER_CORE_DOCUMENT_DOCUMENT_H_
#define MULCIBER_CORE_DOCUMENT_DOCUMENT_H_

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/document/file_data.h"
#include "core/document/surface_colors.h"
#include "core/geometry/flat_outline.h"
#include "core/geometry/mesh.h"
#include "core/geometry/primitives.h"
#include "core/geometry/text_shape.h"

namespace mulciber {

// Stays the same for the life of the document. Never used twice, also after undo.
enum class ObjectId : std::uint64_t {};

// What the slicer does with a part.
enum class PartRole { kNormal, kNegative, kModifier, kSupportBlocker, kSupportEnforcer };

struct Part {
  std::string name;
  PartRole role = PartRole::kNormal;
  MeshPtr mesh;                         // Never null.
  Matrix4 transform;                    // From the part to its object.
  std::optional<std::size_t> filament;  // An index into Scene::filaments, but may be too large.
  std::optional<Color> color;           // Used if there is no filament.
  SurfaceColorsPtr surface;             // Null if no triangle has a color of its own.
  // The settings that `mesh` was made from. Goes when the mesh is changed in another way.
  std::optional<Primitive> primitive = {};
  // The same if it is text. Null if it isn't.
  std::shared_ptr<const TextShape> text = nullptr;
  // The same if it was drawn.
  std::shared_ptr<const FlatOutline> outline = nullptr;
  PartFileDataPtr file_data = nullptr;  // Null if it isn't from a project file.
  // In a group, that of the object that the part came from, if the group has another one.
  ObjectFileDataPtr former_object = nullptr;

  // Call this when `mesh` becomes one that no settings give.
  void ForgetSettings() {
    primitive.reset();
    text.reset();
    outline.reset();
  }

  friend bool operator==(const Part&, const Part&) = default;
};

// One copy of an object.
struct Instance {
  std::size_t plate = 0;  // An index into Scene::plates.
  Matrix4 transform;      // From the object to the front left corner of its plate.
  InstanceFileDataPtr file_data = nullptr;
  // Hidden and locked copies can't be selected, so nothing changes them. Not saved.
  bool is_hidden = false;
  bool is_locked = false;

  friend bool operator==(const Instance&, const Instance&) = default;
};

struct Object {
  ObjectId id{};
  std::string name;
  std::vector<Part> parts;          // Never empty.
  std::vector<Instance> instances;  // Never empty.
  ObjectFileDataPtr file_data = nullptr;

  friend bool operator==(const Object&, const Object&) = default;
};

// Names one copy of one object. Stays valid while the object keeps its copies.
struct InstanceId {
  ObjectId object{};
  std::size_t index = 0;  // In Object::instances.

  friend auto operator<=>(const InstanceId&, const InstanceId&) = default;
};

using Selection = std::set<InstanceId>;

struct Plate {
  std::string name;  // May be empty.
  // Null for the one of a new document.
  PlateFileDataPtr file_data = nullptr;

  friend bool operator==(const Plate&, const Plate&) = default;
};

// What the printer can use of a plate, from its front left corner.
struct Bed {
  double width_mm = 256;
  double depth_mm = 256;
  double height_mm = 256;
  bool is_round = false;             // Then the circle or ellipse that fits in the width and depth.
  std::vector<Bounds> blocked = {};  // Areas where nothing can be printed, at any height.

  friend bool operator==(const Bed&, const Bed&) = default;
};

// False if a size is nothing that a printer could have, so that it must be a mistake.
[[nodiscard]] bool IsUsable(const Bed& bed);

// One end of a measurement that stays in view. All of it is in the coordinates of the object.
struct DimensionEnd {
  InstanceId copy;
  Vec3d place;       // Such as the middle of a hole.
  Vec3d on_surface;  // The nearest point there, to find it again after the mesh has changed.
  Vec3d outward;     // From its face, with length 1. 0 if it isn't on one.

  friend bool operator==(const DimensionEnd&, const DimensionEnd&) = default;
};

// See dimensions.h.
struct Dimension {
  enum class Kind {
    kDistance,
    kBetweenPlanes,  // Straight from one face to the plane of another that is parallel.
    kDiameter,
  };
  Kind kind = Kind::kDistance;
  std::array<DimensionEnd, 2> ends;

  friend bool operator==(const Dimension&, const Dimension&) = default;
};

// Everything that can be undone. Copying it is cheap, since meshes are shared.
struct Scene {
  std::vector<Color> filaments;
  // `filaments` are only the colors that were painted, and not those of a project. See palette.h.
  bool has_palette = false;
  std::vector<Plate> plates = {{}};  // Never empty.
  Bed bed;                           // Of every plate.
  std::vector<Object> objects;
  std::vector<Dimension> dimensions = {};

  // The front left corner of a plate. Plates lie side by side in one world, in rows that go to the
  // right and then toward the front, as Bambu Studio places them.
  Vec3d PlateOrigin(std::size_t plate) const;
  // From an object to the world.
  Matrix4 WorldTransform(const Instance& instance) const;
  // Nothing if the part has no color of its own.
  std::optional<Color> PartColor(const Part& part) const;

  Bounds WorldBounds(const Object& object, const Instance& instance) const;
  std::optional<Bounds> WorldBounds() const;  // Of all objects.
  // Of the copies in `selection` that exist.
  std::optional<Bounds> WorldBounds(const Selection& selection) const;
  // True if what will be printed sticks out over the side of its plate.
  bool IsOutsidePlate(const Object& object, const Instance& instance) const;
  Bounds PlateBounds() const;  // Of all plates.
  friend bool operator==(const Scene&, const Scene&) = default;
};

using ScenePtr = std::shared_ptr<const Scene>;

// A scene and its history. Use from one thread only. A ScenePtr from it can go to any thread, and
// never changes.
class Document {
 public:
  Document() : scene_(std::make_shared<const Scene>()) {}

  // Never null.
  const ScenePtr& scene() const { return scene_; }

  ObjectId NewId() { return NewIds(1); }
  // The first of as many that follow each other.
  ObjectId NewIds(std::uint64_t count) {
    return ObjectId{std::exchange(next_id_, next_id_ + count)};
  }

  // Replaces everything with `scene`, whose objects get new IDs. Can't be undone.
  void Reset(Scene scene);

  // Makes `scene` the current one, as a single undo step. `name` is for the undo menu, such as "Add
  // Box". Forgets the steps that could be redone. Dimensions follow what they measured.
  void Commit(std::string name, Scene scene);

  // Puts `scene` in the place of the current one, as a part of the same undo step. For something
  // that is done bit by bit, such as typing.
  void Amend(Scene scene);

  // Forgets the oldest steps when they keep more than about this much alive that the current scene
  // doesn't need. The latest step always stays.
  void SetUndoMemory(std::size_t bytes);

  // Return false if there is nothing to undo or redo.
  bool Undo();
  bool Redo();

  // The name of the step that would be undone or redone, or nothing.
  std::optional<std::string_view> undo_name() const;
  std::optional<std::string_view> redo_name() const;

 private:
  struct Step {
    std::string name;
    ScenePtr scene;  // What this step brings back.
  };

  void ForgetOldSteps();

  ScenePtr scene_;
  std::size_t undo_memory_ = std::size_t{1} << 30;
  std::vector<Step> undo_;
  std::vector<Step> redo_;
  std::uint64_t next_id_ = 1;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_DOCUMENT_H_
