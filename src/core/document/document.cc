#include "core/document/document.h"

#include <utility>

namespace mulciber {

std::optional<Bounds> Scene::WorldBounds() const {
  std::optional<Bounds> result;
  for (const Object& object : objects) {
    const Bounds bounds = object.WorldBounds();
    result = result ? result->MergedWith(bounds) : bounds;
  }
  return result;
}

void Document::Commit(std::string name, Scene scene) {
  undo_.push_back({std::move(name), std::move(scene_)});
  redo_.clear();
  scene_ = std::make_shared<const Scene>(std::move(scene));
}

bool Document::Undo() {
  if (undo_.empty()) {
    return false;
  }
  Step step = std::move(undo_.back());
  undo_.pop_back();
  std::swap(scene_, step.scene);
  redo_.push_back(std::move(step));
  return true;
}

bool Document::Redo() {
  if (redo_.empty()) {
    return false;
  }
  Step step = std::move(redo_.back());
  redo_.pop_back();
  std::swap(scene_, step.scene);
  undo_.push_back(std::move(step));
  return true;
}

std::optional<std::string_view> Document::undo_name() const {
  return undo_.empty() ? std::nullopt : std::optional<std::string_view>(undo_.back().name);
}

std::optional<std::string_view> Document::redo_name() const {
  return redo_.empty() ? std::nullopt : std::optional<std::string_view>(redo_.back().name);
}

}  // namespace mulciber
