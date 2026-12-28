#include "core/document/copies.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <numbers>
#include <utility>

#include "core/document/part_edit.h"
#include "core/document/plates.h"

namespace mulciber {
namespace {

// Counterclockwise if `axis`, which has length 1, points at the viewer.
Matrix4 TurnAround(const Vec3d& point, const Vec3d& axis, double degrees) {
  // Exact for quarter turns.
  const double quarters = degrees / 90;
  double sine = std::sin(degrees * std::numbers::pi / 180);
  double cosine = std::cos(degrees * std::numbers::pi / 180);
  if (std::abs(quarters - std::round(quarters)) < 1e-12) {
    sine = std::round(sine);
    cosine = std::round(cosine);
  }
  const std::array<Vec3d, 3> units = {Vec3d{1, 0, 0}, Vec3d{0, 1, 0}, Vec3d{0, 0, 1}};
  Matrix4 turn;
  for (std::size_t column = 0; column < 3; ++column) {
    const Vec3d& unit = units.at(column);
    const Vec3d image =
        unit * cosine + Cross(axis, unit) * sine + axis * (Dot(axis, unit) * (1 - cosine));
    turn.at(0, column) = image.x;
    turn.at(1, column) = image.y;
    turn.at(2, column) = image.z;
  }
  return Matrix4::Translation(point) * turn * Matrix4::Translation(point * -1);
}

}  // namespace

std::vector<Matrix4> ChangesFor(const GridCopies& grid, const Vec3d& size) {
  std::int64_t total = 1;
  for (const int count : grid.counts) {
    if (count < 1 || count > kMostCopies) {
      return {};
    }
    total *= count;
  }
  if (total > kMostCopies) {
    return {};
  }
  const Vec3d step{size.x + grid.gaps_mm[0], size.y + grid.gaps_mm[1], size.z + grid.gaps_mm[2]};
  std::vector<Matrix4> result;
  for (int z = 0; z < grid.counts[2]; ++z) {
    for (int y = 0; y < grid.counts[1]; ++y) {
      for (int x = 0; x < grid.counts[0]; ++x) {
        if (x + y + z > 0) {
          result.push_back(Matrix4::Translation({step.x * x, step.y * y, step.z * z}));
        }
      }
    }
  }
  return result;
}

std::vector<Matrix4> ChangesFor(const CircleCopies& circle, const Vec3d& middle) {
  if (circle.count < 2 || circle.count > kMostCopies) {
    return {};
  }
  constexpr double kWholeTurn = 360;
  const bool is_whole = std::abs(std::abs(circle.sweep_degrees) - kWholeTurn) < 1e-9;
  const double step = circle.sweep_degrees / (is_whole ? circle.count : circle.count - 1);
  std::vector<Matrix4> result;
  for (int i = 1; i < circle.count; ++i) {
    const Matrix4 turn = TurnAround(circle.center, circle.axis, step * i);
    result.push_back(
        circle.turns_along ? turn : Matrix4::Translation(turn.TransformPoint(middle) - middle));
  }
  return result;
}

Matrix4 MirroringAt(const Vec3d& point, const Vec3d& normal) {
  const std::array<double, 3> n = {normal.x, normal.y, normal.z};
  Matrix4 mirror;
  for (std::size_t row = 0; row < 3; ++row) {
    for (std::size_t column = 0; column < 3; ++column) {
      mirror.at(row, column) = (row == column ? 1 : 0) - 2 * n.at(row) * n.at(column);
    }
  }
  return Matrix4::Translation(point) * mirror * Matrix4::Translation(point * -1);
}

std::optional<Added> WithChangedCopies(const Scene& scene, const Selection& selection,
                                       std::optional<std::size_t> part,
                                       std::span<const Matrix4> changes,
                                       const std::function<ObjectId()>& new_id) {
  Added result{scene, {}};
  if (part) {
    if (selection.size() != 1) {
      return std::nullopt;
    }
    const InstanceId copy = *selection.begin();
    const std::optional<Scene> alone = WithOnlyPart(scene, copy, *part);
    const auto object = std::ranges::find(result.scene.objects, copy.object, &Object::id);
    if (!alone || object == result.scene.objects.end() || !CanEditParts(*object)) {
      return std::nullopt;
    }
    const Matrix4 world = scene.WorldTransform(object->instances[copy.index]);
    const std::optional<Matrix4> back = world.Inverse();
    if (!back) {
      return std::nullopt;
    }
    const Part original = object->parts[*part];
    for (const Matrix4& change : changes) {
      if (!Transformed(*alone, selection, change)) {
        return std::nullopt;
      }
      Part& added = object->parts.emplace_back(original);
      added.transform = *back * change * world * original.transform;
    }
    return result;
  }
  std::vector<Object> originals;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (selection.contains({object.id, i})) {
        originals.emplace_back(object).instances = {object.instances[i]};
      }
    }
  }
  // Only what is copied, so that it doesn't matter how much else there is.
  Scene single;
  single.plates = scene.plates;
  single.bed = scene.bed;
  for (const Matrix4& change : changes) {
    single.objects = originals;
    Selection added;
    for (Object& object : single.objects) {
      object.id = new_id();
      added.insert({object.id, 0});
    }
    std::optional<Scene> changed = Transformed(single, added, change);
    if (!changed) {
      return std::nullopt;
    }
    std::ranges::move(changed->objects, std::back_inserter(result.scene.objects));
    result.added.insert(added.begin(), added.end());
  }
  result.scene = WithPlatesUnder(std::move(result.scene), result.added);
  return result;
}

}  // namespace mulciber
