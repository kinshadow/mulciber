#ifndef MULCIBER_CORE_DOCUMENT_DOCUMENT_H_
#define MULCIBER_CORE_DOCUMENT_DOCUMENT_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

// Stays the same for the life of the document. Never used twice, also after undo.
enum class ObjectId : std::uint64_t {};

struct Object {
  ObjectId id{};
  std::string name;
  MeshPtr mesh;  // Never null.
  Matrix4 transform;

  Bounds WorldBounds() const { return mesh->bounds().Transformed(transform); }
  friend bool operator==(const Object&, const Object&) = default;
};

// Everything that can be undone. Copying it is cheap, since meshes are shared.
struct Scene {
  std::vector<Object> objects;

  std::optional<Bounds> WorldBounds() const;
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

  ObjectId NewId() { return ObjectId{next_id_++}; }

  // Makes `scene` the current one, as a single undo step. `name` is for the undo menu, such as "Add
  // Box". Forgets the steps that could be redone.
  void Commit(std::string name, Scene scene);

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

  ScenePtr scene_;
  std::vector<Step> undo_;
  std::vector<Step> redo_;
  std::uint64_t next_id_ = 1;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_DOCUMENT_H_
