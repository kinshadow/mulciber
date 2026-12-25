#include "core/document/document.h"

#include <utility>

namespace mulciber {

std::optional<Bounds> Scene::WorldBounds() const {
  std::optional<Bounds> result;
  for (const Object& object : objects) {
    for (const Instance& instance : object.instances) {
      const Matrix4 world = WorldTransform(instance);
      for (const Part& part : object.parts) {
        const Bounds bounds = part.mesh->bounds().Transformed(world * part.transform);
        result = result ? result->MergedWith(bounds) : bounds;
      }
    }
  }
  return result;
}

Bounds Scene::PlateBounds() const {
  const Vec3d size{plate_width_mm, plate_depth_mm, 0};
  Bounds result{{0, 0, 0}, size};
  for (std::size_t i = 1; i < plates.size(); ++i) {
    const Vec3d origin = PlateOrigin(i);
    result = result.MergedWith({origin, origin + size});
  }
  return result;
}

Vec3d Scene::PlateOrigin(std::size_t plate) const {
  constexpr double kStride = 1.2;
  std::size_t columns = 1;
  while (columns * columns < plates.size()) {
    ++columns;
  }
  const std::size_t row = plate / columns;
  return {static_cast<double>(plate % columns) * kStride * plate_width_mm,
          -static_cast<double>(row) * kStride * plate_depth_mm, 0};
}

Matrix4 Scene::WorldTransform(const Instance& instance) const {
  return Matrix4::Translation(PlateOrigin(instance.plate)) * instance.transform;
}

std::optional<Color> Scene::PartColor(const Part& part) const {
  if (part.filament && *part.filament < filaments.size()) {
    return filaments[*part.filament];
  }
  return part.color;
}

void Document::Reset(Scene scene) {
  for (Object& object : scene.objects) {
    object.id = NewId();
  }
  undo_.clear();
  redo_.clear();
  scene_ = std::make_shared<const Scene>(std::move(scene));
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
