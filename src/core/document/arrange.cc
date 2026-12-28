#include "core/document/arrange.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <numbers>
#include <ranges>
#include <utility>
#include <vector>

namespace mulciber {
Bounds ExactBounds(const Object& object, const Matrix4& world) {
  const bool has_printed = std::ranges::any_of(
      object.parts, [](const Part& part) { return part.role == PartRole::kNormal; });
  std::optional<Bounds> result;
  for (const Part& part : object.parts) {
    if (!has_printed || part.role == PartRole::kNormal) {
      const Bounds bounds = part.mesh->BoundsAfter(world * part.transform);
      result = result ? result->MergedWith(bounds) : bounds;
    }
  }
  return result.value_or(Bounds{});
}

std::optional<Bounds> ExactBoundsAfter(const Matrix4& matrix, const Scene& scene,
                                       const Selection& selection) {
  std::optional<Bounds> result;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (selection.contains({object.id, i})) {
        const Bounds bounds =
            ExactBounds(object, matrix * scene.WorldTransform(object.instances[i]));
        result = result ? result->MergedWith(bounds) : bounds;
      }
    }
  }
  return result;
}

namespace {

// Of what will be printed, or of everything if that is nothing.
Matrix4 FromAxes(const Vec3d& x, const Vec3d& y, const Vec3d& z) {
  Matrix4 result;
  std::size_t column = 0;
  for (const Vec3d& axis : {x, y, z}) {
    result.at(0, column) = axis.x;
    result.at(1, column) = axis.y;
    result.at(2, column) = axis.z;
    ++column;
  }
  return result;
}

// The directions of an object's axes, without its scale. A sheared object has no axes that are
// square to each other, so then only x is exact. Mirrored objects get a z that points the other
// way.
Matrix4 AxesOf(const Matrix4& world) {
  const Vec3d x = Normalized(world.TransformVector({1, 0, 0}));
  const Vec3d z = Normalized(Cross(x, world.TransformVector({0, 1, 0})));
  return FromAxes(x, Cross(z, x), z);
}

// The shortest turn from one direction to another. Both have length 1. Exact for quarter turns.
Matrix4 TurnBetween(const Vec3d& from, const Vec3d& to) {
  // Turning half around from `from` to the direction in the middle, and then half around to `to`.
  const Vec3d sum = from + to;
  if (Length(sum) < 1e-9) {
    // Opposite. Any axis that is square to them will do.
    const Vec3d other = std::abs(from.x) < 0.9 ? Vec3d{1, 0, 0} : Vec3d{0, 1, 0};
    const Vec3d axis = Normalized(Cross(from, other));
    const auto image = [&](const Vec3d& v) { return axis * (2 * Dot(axis, v)) - v; };
    return FromAxes(image({1, 0, 0}), image({0, 1, 0}), image({0, 0, 1}));
  }
  const double scale = 2 / Dot(sum, sum);
  const auto image = [&](const Vec3d& v) {
    const Vec3d halfway = from * (2 * Dot(from, v)) - v;
    return sum * (scale * Dot(sum, halfway)) - halfway;
  };
  return FromAxes(image({1, 0, 0}), image({0, 1, 0}), image({0, 0, 1}));
}

bool Overlap(const Bounds& a, const Bounds& b) {
  constexpr double kTouchingMm = 0.001;
  return a.minimum.x < b.maximum.x - kTouchingMm && b.minimum.x < a.maximum.x - kTouchingMm &&
         a.minimum.y < b.maximum.y - kTouchingMm && b.minimum.y < a.maximum.y - kTouchingMm &&
         a.minimum.z < b.maximum.z - kTouchingMm && b.minimum.z < a.maximum.z - kTouchingMm;
}

// Applies `change`, which is in the world. False if the result is of no use.
bool Change(const Scene& scene, const Object& object, Instance& instance, const Matrix4& change) {
  constexpr double kFarthestMm = 1e6;
  const Vec3d origin = scene.PlateOrigin(instance.plate);
  instance.transform = Matrix4::Translation(origin * -1) * change * Matrix4::Translation(origin) *
                       instance.transform;
  const Bounds bounds = scene.WorldBounds(object, instance);
  const auto is_near = [](const Vec3d& p) {
    return std::abs(p.x) <= kFarthestMm && std::abs(p.y) <= kFarthestMm &&
           std::abs(p.z) <= kFarthestMm;
  };
  return is_near(bounds.minimum) && is_near(bounds.maximum) &&
         instance.transform.Inverse().has_value();
}

// Calls `change` with each selected copy, its ID and its object.
template <typename Change>
void ForEachSelected(Scene& scene, const Selection& selection, const Change& change) {
  for (Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (selection.contains({object.id, i})) {
        change(InstanceId{object.id, i}, object, object.instances[i]);
      }
    }
  }
}

// Rounding alone moves nothing, or it would be an undo step without a change.
void MoveBy(Instance& instance, const Vec3d& distance) {
  constexpr double kNothing = 1e-9;
  if (Length(distance) > kNothing) {
    instance.transform = Matrix4::Translation(distance) * instance.transform;
  }
}

}  // namespace

Vec3d Direction(Axis axis) {
  return {axis == Axis::kX ? 1.0 : 0.0, axis == Axis::kY ? 1.0 : 0.0, axis == Axis::kZ ? 1.0 : 0.0};
}

Matrix4 RotationAround(Axis axis, double degrees, const Vec3d& pivot) {
  const double turn = std::remainder(degrees, 360.0);
  const double radians = turn * std::numbers::pi / 180;
  double sine = std::sin(radians);
  double cosine = std::cos(radians);
  if (std::remainder(turn, 90.0) == 0) {
    sine = std::round(sine);
    cosine = std::round(cosine);
  }
  // The two other axes, in the order in which this one turns them.
  const std::size_t first = (static_cast<std::size_t>(axis) + 1) % 3;
  const std::size_t second = (static_cast<std::size_t>(axis) + 2) % 3;
  Matrix4 rotation;
  rotation.at(first, first) = cosine;
  rotation.at(first, second) = -sine;
  rotation.at(second, first) = sine;
  rotation.at(second, second) = cosine;
  return Matrix4::Translation(pivot) * rotation * Matrix4::Translation(pivot * -1);
}

Matrix4 ScalingAround(const Vec3d& factors, const Vec3d& pivot) {
  Matrix4 scaling;
  scaling.at(0, 0) = factors.x;
  scaling.at(1, 1) = factors.y;
  scaling.at(2, 2) = factors.z;
  return Matrix4::Translation(pivot) * scaling * Matrix4::Translation(pivot * -1);
}

std::optional<Bounds> ExactBounds(const Scene& scene, const Selection& selection) {
  return ExactBoundsAfter(Matrix4(), scene, selection);
}

Frames MakeFrames(const Scene& scene, const Selection& selection, const ArrangeOptions& options) {
  Frames result;
  // The middle is that of a box along the axes, so it depends on them.
  const Matrix4 plane = options.plane.value_or(Matrix4());
  const Matrix4 to_plane = plane.Inverse().value_or(Matrix4());
  const auto whole = options.pivot == Pivot::kSelection
                         ? ExactBoundsAfter(to_plane, scene, selection)
                         : std::optional<Bounds>();
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const InstanceId id{object.id, i};
      if (!selection.contains(id)) {
        continue;
      }
      const Matrix4 world = scene.WorldTransform(object.instances[i]);
      Vec3d origin = options.point;
      if (whole) {
        origin = plane.TransformPoint(whole->center());
      } else if (options.pivot == Pivot::kEachObject) {
        origin = plane.TransformPoint(ExactBounds(object, to_plane * world).center());
      }
      const Matrix4 axes = options.uses_object_axes ? AxesOf(world) : AxesOf(plane);
      result.emplace(id, Matrix4::Translation(origin) * axes);
    }
  }
  return result;
}

std::optional<Vec3d> SizeIn(const Scene& scene, const Selection& selection, const Matrix4& frame) {
  const auto frame_from_world = frame.Inverse();
  if (!frame_from_world) {
    return std::nullopt;
  }
  const auto bounds = ExactBoundsAfter(*frame_from_world, scene, selection);
  return bounds ? std::optional(bounds->size()) : std::nullopt;
}

std::optional<Scene> TransformedIn(const Scene& scene, const Frames& frames,
                                   const Matrix4& change) {
  Scene result = scene;
  bool is_usable = true;
  Selection selection;
  for (const auto& [id, frame] : frames) {
    selection.insert(id);
  }
  ForEachSelected(result, selection,
                  [&](const InstanceId& id, const Object& object, Instance& instance) {
                    const Matrix4& frame = frames.at(id);
                    const auto frame_from_world = frame.Inverse();
                    is_usable = is_usable && frame_from_world &&
                                Change(scene, object, instance, frame * change * *frame_from_world);
                  });
  return is_usable ? std::optional(std::move(result)) : std::nullopt;
}

std::optional<Scene> Transformed(const Scene& scene, const Selection& selection,
                                 const Matrix4& change) {
  Scene result = scene;
  bool is_usable = true;
  ForEachSelected(result, selection,
                  [&](const InstanceId&, const Object& object, Instance& instance) {
                    is_usable = is_usable && Change(scene, object, instance, change);
                  });
  return is_usable ? std::optional(std::move(result)) : std::nullopt;
}

Scene PlacedOnPlate(const Scene& scene, const Selection& selection, double ground_mm) {
  Scene result = scene;
  ForEachSelected(
      result, selection,
      [&scene, ground_mm](const InstanceId&, const Object& object, Instance& instance) {
        const double lowest = ExactBounds(object, scene.WorldTransform(instance)).minimum.z;
        instance.transform = Matrix4::Translation({0, 0, ground_mm - lowest}) * instance.transform;
      });
  return result;
}

Scene Aligned(const Scene& scene, const Selection& selection, const InstanceId& fixed, Axis axis,
              AlignSide side) {
  const Vec3d along = Direction(axis);
  const auto place_of = [&](const Bounds& bounds) {
    return Dot(along, side == AlignSide::kLow    ? bounds.minimum
                      : side == AlignSide::kHigh ? bounds.maximum
                                                 : bounds.center());
  };
  Scene result = scene;
  const auto target = ExactBounds(scene, {fixed});
  if (!target) {
    return result;
  }
  ForEachSelected(result, selection,
                  [&](const InstanceId& id, const Object& object, Instance& instance) {
                    if (id != fixed) {
                      const Bounds bounds = ExactBounds(object, scene.WorldTransform(instance));
                      MoveBy(instance, along * (place_of(*target) - place_of(bounds)));
                    }
                  });
  return result;
}

Scene WithEqualGaps(const Scene& scene, const Selection& selection, Axis axis) {
  struct Span {
    Instance* instance = nullptr;
    double start = 0;
    double end = 0;
  };
  const Vec3d along = Direction(axis);
  Scene result = scene;
  std::vector<Span> spans;
  double filled = 0;
  ForEachSelected(
      result, selection, [&](const InstanceId&, const Object& object, Instance& instance) {
        const Bounds bounds = ExactBounds(object, scene.WorldTransform(instance));
        spans.push_back({&instance, Dot(along, bounds.minimum), Dot(along, bounds.maximum)});
        filled += spans.back().end - spans.back().start;
      });
  constexpr std::size_t kFewest = 3;
  if (spans.size() < kFewest) {
    return result;
  }
  std::ranges::stable_sort(spans, {}, [](const Span& span) { return span.start + span.end; });
  const double gap =
      (spans.back().end - spans.front().start - filled) / static_cast<double>(spans.size() - 1);
  double next = spans.front().end + gap;
  for (std::size_t i = 1; i + 1 < spans.size(); ++i) {
    MoveBy(*spans[i].instance, along * (next - spans[i].start));
    next += spans[i].end - spans[i].start + gap;
  }
  return result;
}

std::optional<Scene> LaidOnFace(const Scene& scene, const InstanceId& instance, const Vec3d& normal,
                                double ground_mm) {
  const Selection selection{instance};
  const auto bounds = ExactBounds(scene, selection);
  if (!bounds || !(Length(normal) > 0)) {
    return std::nullopt;
  }
  const Vec3d middle = bounds->center();
  const Matrix4 turn = Matrix4::Translation(middle) * TurnBetween(Normalized(normal), {0, 0, -1}) *
                       Matrix4::Translation(middle * -1);
  const auto turned = Transformed(scene, selection, turn);
  return turned ? std::optional(PlacedOnPlate(*turned, selection, ground_mm)) : std::nullopt;
}

Scene Without(const Scene& scene, const Selection& selection) {
  Scene result = scene;
  for (Object& object : result.objects) {
    std::vector<Instance> kept;
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (!selection.contains({object.id, i})) {
        kept.push_back(object.instances[i]);
      }
    }
    object.instances = std::move(kept);
  }
  std::erase_if(result.objects, [](const Object& object) { return object.instances.empty(); });
  return result;
}

namespace {

bool UsesFilaments(const Object& object) {
  return std::ranges::any_of(object.parts, [](const Part& part) {
    return part.filament || (part.surface && !part.surface->painted.empty());
  });
}

// They go by their number.
void AddMissingFilaments(Scene& scene, const Scene& source) {
  if (scene.filaments.size() < source.filaments.size()) {
    scene.filaments.insert(
        scene.filaments.end(),
        source.filaments.begin() + static_cast<std::ptrdiff_t>(scene.filaments.size()),
        source.filaments.end());
  }
}

}  // namespace

Added WithCopies(const Scene& target, const Scene& source, const Selection& selection,
                 const std::function<ObjectId()>& new_id) {
  constexpr double kGapMm = 5;
  constexpr int kMostTries = 1000;
  Added result{target, {}};
  Scene& scene = result.scene;
  std::vector<Bounds> occupied;
  for (const Object& object : target.objects) {
    for (const Instance& instance : object.instances) {
      occupied.push_back(ExactBounds(object, target.WorldTransform(instance)));
    }
  }
  bool has_filaments = false;
  std::vector<Bounds> places;
  for (const Object& object : source.objects) {
    Object copy = object;
    copy.instances.clear();
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (selection.contains({object.id, i})) {
        Instance instance = object.instances[i];
        if (instance.plate >= target.plates.size()) {
          instance.plate = 0;
        }
        places.push_back(ExactBounds(object, target.WorldTransform(instance)));
        copy.instances.push_back(instance);
      }
    }
    if (copy.instances.empty()) {
      continue;
    }
    has_filaments = has_filaments || UsesFilaments(copy);
    copy.id = new_id();
    for (std::size_t i = 0; i < copy.instances.size(); ++i) {
      result.added.insert({copy.id, i});
    }
    scene.objects.push_back(std::move(copy));
  }
  if (places.empty()) {
    return result;
  }
  if (has_filaments) {
    AddMissingFilaments(scene, source);
  }

  Bounds whole = places.front();
  for (const Bounds& place : places) {
    whole = whole.MergedWith(place);
  }
  const double step = whole.size().x + kGapMm;
  const auto is_free = [&](double distance) {
    const Vec3d moved{distance, 0, 0};
    return std::ranges::none_of(places, [&](const Bounds& place) {
      const Bounds there{place.minimum + moved, place.maximum + moved};
      return std::ranges::any_of(occupied,
                                 [&](const Bounds& other) { return Overlap(there, other); });
    });
  };
  int tries = 0;
  while (tries < kMostTries && !is_free(tries * step)) {
    ++tries;
  }
  ForEachSelected(scene, result.added, [&](const InstanceId&, const Object&, Instance& instance) {
    instance.transform = Matrix4::Translation({tries * step, 0, 0}) * instance.transform;
  });
  return result;
}

std::size_t NearestPlate(const Scene& scene, const Vec3d& point) {
  const Vec3d plate_size{scene.bed.width_mm, scene.bed.depth_mm, 0};
  std::size_t plate = 0;
  const auto distance_to = [&](std::size_t index) {
    const Vec3d middle = scene.PlateOrigin(index) + plate_size * 0.5;
    return std::hypot(middle.x - point.x, middle.y - point.y);
  };
  for (std::size_t i = 1; i < scene.plates.size(); ++i) {
    if (distance_to(i) < distance_to(plate)) {
      plate = i;
    }
  }
  return plate;
}

Instance FreePlace(const Scene& scene, const Bounds& bounds, const Vec3d& target,
                   const FreePlaceOptions& options) {
  const Vec3d plate_size{scene.bed.width_mm, scene.bed.depth_mm, 0};
  const std::size_t plate = NearestPlate(scene, target);

  // Everything from here on is about the middle of the new thing, from the corner of the plate.
  // Each box is where that can't be.
  constexpr double kGapMm = 5;
  const Vec3d half = bounds.size() * 0.5;
  const Vec3d margin{half.x + kGapMm, half.y + kGapMm, 0};
  const Vec3d origin = scene.PlateOrigin(plate);
  std::vector<Bounds> taken;
  for (const Object& object : scene.objects) {
    for (const Instance& instance : object.instances) {
      if (instance.plate == plate || !options.stays_on_plate) {
        const Bounds box = scene.WorldBounds(object, instance);
        taken.push_back({box.minimum - origin - margin, box.maximum - origin + margin});
      }
    }
  }
  // In the middle if it is larger than the plate.
  const auto within = [&options](double value, double space, double length) {
    if (!options.stays_on_plate) {
      return value;
    }
    return space >= length ? length / 2 : std::clamp(value, space / 2, length - space / 2);
  };
  const Vec3d wanted{within(target.x - origin.x, bounds.size().x, plate_size.x),
                     within(target.y - origin.y, bounds.size().y, plate_size.y), 0};

  // The nearest place is the wanted one, or touches the side of a box in one or both directions.
  // Boxes far away hardly matter, and looking at all of them could take long.
  constexpr std::size_t kMostSides = 50;
  const auto distance = [&wanted](const Vec3d& place) {
    return std::hypot(place.x - wanted.x, place.y - wanted.y);
  };
  std::ranges::stable_sort(taken, {}, [&](const Bounds& box) { return distance(box.center()); });
  std::vector<double> columns = {wanted.x};
  std::vector<double> rows = {wanted.y};
  for (const Bounds& box : taken | std::views::take(kMostSides)) {
    columns.insert(columns.end(), {box.maximum.x, box.minimum.x});
    rows.insert(rows.end(), {box.minimum.y, box.maximum.y});
  }
  const auto is_free = [&](const Vec3d& place) {
    return within(place.x, bounds.size().x, plate_size.x) == place.x &&
           within(place.y, bounds.size().y, plate_size.y) == place.y &&
           std::ranges::none_of(taken, [&place](const Bounds& box) {
             return place.x > box.minimum.x && place.x < box.maximum.x && place.y > box.minimum.y &&
                    place.y < box.maximum.y;
           });
  };
  std::optional<Vec3d> best;
  for (const double y : rows) {
    for (const double x : columns) {
      const Vec3d place{x, y, 0};
      if ((!best || distance(place) < distance(*best)) && is_free(place)) {
        best = place;
      }
    }
  }
  if (!best) {
    best = wanted;
    for (const Bounds& box : taken) {
      best->x = std::max(best->x, box.maximum.x);
    }
  }
  const Vec3d middle = bounds.center();
  return {plate, Matrix4::Translation(
                     *best - Vec3d{middle.x, middle.y, bounds.minimum.z - options.ground_mm})};
}

Added WithModels(const Scene& scene, const std::vector<Model>& models,
                 const std::function<ObjectId()>& new_id, const FreePlaceOptions& options) {
  constexpr double kGapMm = 5;
  Added result{scene, {}};
  for (const Model& model : models) {
    if (std::ranges::any_of(model.scene.objects, UsesFilaments)) {
      AddMissingFilaments(result.scene, model.scene);
    }
    std::vector<Bounds> boxes;
    std::optional<Bounds> whole;
    // What is on the first plate that has something. The other plates are beside that.
    std::optional<Bounds> first_plate;
    std::size_t first = model.scene.plates.size();
    for (const Object& object : model.scene.objects) {
      for (const Instance& instance : object.instances) {
        const Bounds& box =
            boxes.emplace_back(ExactBounds(object, model.scene.WorldTransform(instance)));
        whole = whole ? whole->MergedWith(box) : box;
        if (!first_plate || instance.plate < first) {
          first = instance.plate;
          first_plate = box;
        } else if (instance.plate == first) {
          first_plate = first_plate->MergedWith(box);
        }
      }
    }
    if (!whole || !first_plate) {
      continue;
    }
    first_plate->minimum.z = whole->minimum.z;
    const Instance place = FreePlace(result.scene, *first_plate, model.target, options);
    Matrix4 move = Matrix4::Translation(result.scene.PlateOrigin(place.plate)) * place.transform;
    // Something may still be in the way of the other plates.
    double farthest = -std::numeric_limits<double>::infinity();
    bool is_free = true;
    for (const Object& object : result.scene.objects) {
      for (const Instance& instance : object.instances) {
        const Bounds other = result.scene.WorldBounds(object, instance);
        farthest = std::max(farthest, other.maximum.x);
        is_free = is_free && std::ranges::none_of(boxes, [&](const Bounds& box) {
                    return Overlap(box.Transformed(move), other);
                  });
      }
    }
    if (!is_free) {
      const double left = whole->Transformed(move).minimum.x;
      move = Matrix4::Translation({farthest + kGapMm - left, 0, 0}) * move;
    }

    const Scene& target = result.scene;
    const Vec3d plate_size{target.bed.width_mm, target.bed.depth_mm, 0};
    std::vector<Object> objects;
    std::size_t box = 0;
    for (const Object& object : model.scene.objects) {
      if (object.instances.empty()) {
        continue;
      }
      Object& added = objects.emplace_back(object);
      added.id = new_id();
      for (std::size_t i = 0; i < added.instances.size(); ++i) {
        Instance& instance = added.instances[i];
        const Matrix4 world = move * model.scene.WorldTransform(instance);
        const Vec3d middle = boxes[box++].Transformed(move).center();
        const std::size_t nearest = NearestPlate(target, middle);
        const Vec3d on_plate = middle - target.PlateOrigin(nearest);
        const bool is_on_it = on_plate.x >= 0 && on_plate.x <= plate_size.x && on_plate.y >= 0 &&
                              on_plate.y <= plate_size.y;
        instance.plate = is_on_it ? nearest : place.plate;
        instance.transform = Matrix4::Translation(target.PlateOrigin(instance.plate) * -1) * world;
        result.added.insert({added.id, i});
      }
    }
    result.scene.objects.insert(result.scene.objects.end(),
                                std::make_move_iterator(objects.begin()),
                                std::make_move_iterator(objects.end()));
  }
  return result;
}

}  // namespace mulciber
