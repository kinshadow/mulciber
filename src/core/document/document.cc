#include "core/document/document.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <utility>

#include "core/document/dimensions.h"

namespace mulciber {
namespace {

std::size_t SizeOf(const SurfaceColors& colors) {
  return colors.corners.size() * sizeof(SurfaceColors::Corners) +
         colors.painted.size() * sizeof(SurfaceColors::Painted) + colors.paint_text.size();
}

// About how much memory `scene` uses, without what is in `counted` already. Adds to that.
std::size_t CountMemory(const Scene& scene, std::set<const void*>& counted) {
  std::size_t bytes = sizeof(Scene);
  for (const Object& object : scene.objects) {
    bytes += sizeof(Object) + object.instances.size() * sizeof(Instance) +
             object.parts.size() * sizeof(Part);
    for (const Part& part : object.parts) {
      if (counted.insert(part.mesh.get()).second) {
        bytes += part.mesh->size_bytes();
      }
      if (part.surface && counted.insert(part.surface.get()).second) {
        bytes += SizeOf(*part.surface);
      }
    }
  }
  return bytes;
}

}  // namespace

bool IsUsable(const Bed& bed) {
  constexpr double kSmallestMm = 10;
  constexpr double kLargestMm = 10'000;
  return std::min({bed.width_mm, bed.depth_mm, bed.height_mm}) >= kSmallestMm &&
         std::max({bed.width_mm, bed.depth_mm, bed.height_mm}) <= kLargestMm;
}

Bounds Scene::WorldBounds(const Object& object, const Instance& instance) const {
  const Matrix4 world = WorldTransform(instance);
  const auto bounds_of = [&world](const Part& part) {
    return part.mesh->bounds().Transformed(world * part.transform);
  };
  Bounds result = bounds_of(object.parts.front());
  for (const Part& part : object.parts) {
    result = result.MergedWith(bounds_of(part));
  }
  return result;
}

std::optional<Bounds> Scene::WorldBounds() const {
  std::optional<Bounds> result;
  for (const Object& object : objects) {
    for (const Instance& instance : object.instances) {
      const Bounds bounds = WorldBounds(object, instance);
      result = result ? result->MergedWith(bounds) : bounds;
    }
  }
  return result;
}

std::optional<Bounds> Scene::WorldBounds(const Selection& selection) const {
  std::optional<Bounds> result;
  for (const Object& object : objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (selection.contains({object.id, i})) {
        const Bounds bounds = WorldBounds(object, object.instances[i]);
        result = result ? result->MergedWith(bounds) : bounds;
      }
    }
  }
  return result;
}

bool Scene::IsOutsidePlate(const Object& object, const Instance& instance) const {
  static constexpr double kToleranceMm = 0.01;
  return std::ranges::any_of(object.parts, [&](const Part& part) {
    if (part.role != PartRole::kNormal) {
      return false;
    }
    const Matrix4 on_plate = instance.transform * part.transform;
    if (bed.is_round) {
      const double middle_x = bed.width_mm / 2;
      const double middle_y = bed.depth_mm / 2;
      return std::ranges::any_of(part.mesh->vertices(), [&](const Vec3f& vertex) {
        const Vec3d point = on_plate.TransformPoint(ToDouble(vertex));
        return std::hypot((point.x - middle_x) / (middle_x + kToleranceMm),
                          (point.y - middle_y) / (middle_y + kToleranceMm)) > 1;
      });
    }
    const auto sticks_out = [this](const Bounds& bounds) {
      return bounds.minimum.x < -kToleranceMm || bounds.minimum.y < -kToleranceMm ||
             bounds.maximum.x > bed.width_mm + kToleranceMm ||
             bounds.maximum.y > bed.depth_mm + kToleranceMm;
    };
    // The box is quick, but larger than a part that was turned.
    return sticks_out(part.mesh->bounds().Transformed(on_plate)) &&
           sticks_out(part.mesh->BoundsAfter(on_plate));
  });
}

Bounds Scene::PlateBounds() const {
  const Vec3d size{bed.width_mm, bed.depth_mm, 0};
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
  return {static_cast<double>(plate % columns) * kStride * bed.width_mm,
          -static_cast<double>(row) * kStride * bed.depth_mm, 0};
}

Matrix4 Scene::WorldTransform(const Instance& instance) const {
  return Matrix4::Translation(PlateOrigin(instance.plate)) * instance.transform;
}

Color MeanOf(const std::array<Color, 3>& colors) {
  const auto mean = [&colors](std::uint8_t Color::*channel) {
    return static_cast<std::uint8_t>(
        (colors[0].*channel + colors[1].*channel + colors[2].*channel + 1) / 3);
  };
  return {mean(&Color::red), mean(&Color::green), mean(&Color::blue), mean(&Color::alpha)};
}

std::optional<Color> Scene::PartColor(const Part& part) const {
  if (part.filament && *part.filament < filaments.size()) {
    return filaments[*part.filament];
  }
  return part.color;
}

void Document::Reset(Scene scene) {
  std::map<ObjectId, ObjectId> new_ids;
  for (Object& object : scene.objects) {
    const ObjectId id = NewId();
    new_ids[object.id] = id;
    object.id = id;
  }
  for (Dimension& dimension : scene.dimensions) {
    for (DimensionEnd& end : dimension.ends) {
      end.copy.object = new_ids[end.copy.object];
    }
  }
  undo_.clear();
  redo_.clear();
  scene_ = std::make_shared<const Scene>(std::move(scene));
}

void Document::Amend(Scene scene) {
  scene_ = std::make_shared<const Scene>(WithDimensionsFollowing(*scene_, std::move(scene)));
}

void Document::Commit(std::string name, Scene scene) {
  scene = WithDimensionsFollowing(*scene_, std::move(scene));
  undo_.push_back({std::move(name), std::move(scene_)});
  redo_.clear();
  scene_ = std::make_shared<const Scene>(std::move(scene));
  ForgetOldSteps();
}

void Document::SetUndoMemory(std::size_t bytes) {
  undo_memory_ = bytes;
  ForgetOldSteps();
}

void Document::ForgetOldSteps() {
  std::set<const void*> counted;
  CountMemory(*scene_, counted);
  std::size_t used = 0;
  std::size_t kept = 0;
  while (kept < undo_.size()) {
    used += CountMemory(*undo_[undo_.size() - 1 - kept].scene, counted);
    if (kept > 0 && used > undo_memory_) {
      break;
    }
    ++kept;
  }
  undo_.erase(undo_.begin(), undo_.end() - static_cast<std::ptrdiff_t>(kept));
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
