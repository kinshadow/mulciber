#include "core/document/organize.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <memory>
#include <set>

#include "core/document/arrange.h"
#include "core/geometry/pieces.h"

namespace mulciber {
namespace {

bool Touches(const Bounds& a, const Bounds& b) {
  return a.minimum.x <= b.maximum.x && b.minimum.x <= a.maximum.x && a.minimum.y <= b.maximum.y &&
         b.minimum.y <= a.maximum.y && a.minimum.z <= b.maximum.z && b.minimum.z <= a.maximum.z;
}

// The number of a triangle in its piece, and of that piece.
struct Place {
  std::size_t piece = 0;
  std::uint32_t triangle = 0;
};

// Shares out what belongs to single triangles. `add` gets the number of a piece, an item with the
// new number of its triangle, and its text.
template <typename Add>
void ShareOut(const std::vector<SurfaceColors::Painted>& items, const std::string& text,
              const std::vector<Place>& places, const Add& add) {
  for (SurfaceColors::Painted item : items) {
    const Place& place = places[item.triangle];
    item.triangle = place.triangle;
    add(place.piece, item, std::string_view(text).substr(item.start, item.length));
  }
}

void Append(std::vector<SurfaceColors::Painted>& items, std::string& all_text,
            SurfaceColors::Painted item, std::string_view text) {
  item.start = all_text.size();
  items.push_back(item);
  all_text += text;
}

std::vector<Part> PiecesOf(const Part& part) {
  const std::vector<MeshPiece> pieces = SeparatePieces(part.mesh);
  if (pieces.size() == 1) {
    return {part};
  }
  std::vector<Place> places(part.mesh->triangles().size());
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    for (std::size_t j = 0; j < pieces[i].triangles.size(); ++j) {
      places[pieces[i].triangles[j]] = {i, static_cast<std::uint32_t>(j)};
    }
  }
  std::vector<SurfaceColors> surfaces(pieces.size());
  if (part.surface) {
    for (SurfaceColors::Corners corners : part.surface->corners) {
      const Place& place = places[corners.triangle];
      corners.triangle = place.triangle;
      surfaces[place.piece].corners.push_back(corners);
    }
    ShareOut(part.surface->painted, part.surface->paint_text, places,
             [&](std::size_t piece, const SurfaceColors::Painted& item, std::string_view text) {
               Append(surfaces[piece].painted, surfaces[piece].paint_text, item, text);
             });
  }
  // What the file says about single triangles, if they are still the same.
  const PartFileData* const data =
      part.file_data && part.file_data->mesh == part.mesh ? part.file_data.get() : nullptr;
  std::vector<TriangleAttributes> attributes(pieces.size());
  if (data != nullptr && data->attributes) {
    for (const TriangleAttribute& attribute : *data->attributes) {
      std::vector<TriangleAttribute> shares(pieces.size(), {attribute.name, {}, {}});
      ShareOut(attribute.values, attribute.text, places,
               [&](std::size_t piece, const SurfaceColors::Painted& item, std::string_view text) {
                 Append(shares[piece].values, shares[piece].text, item, text);
               });
      for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (!shares[i].values.empty()) {
          attributes[i].push_back(std::move(shares[i]));
        }
      }
    }
  }
  std::vector<Part> result;
  result.reserve(pieces.size());
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    Part& piece = result.emplace_back(part);
    piece.mesh = pieces[i].mesh;
    piece.primitive.reset();
    piece.surface = surfaces[i].empty()
                        ? nullptr
                        : std::make_shared<const SurfaceColors>(std::move(surfaces[i]));
    if (data != nullptr) {
      PartFileData piece_data{piece.mesh, piece.surface, nullptr, data->settings, true};
      if (!attributes[i].empty()) {
        piece_data.attributes =
            std::make_shared<const TriangleAttributes>(std::move(attributes[i]));
      }
      piece.file_data = std::make_shared<const PartFileData>(std::move(piece_data));
    }
  }
  return result;
}

// Makes an object of each of `parts`, whose place is that of the parts of `object`. The others go
// with those that they touch.
std::vector<Object> TakenApart(const Object& object, const std::vector<Part>& parts,
                               const std::vector<Instance>& instances,
                               const std::function<ObjectId()>& new_id) {
  std::vector<Object> result;
  for (const Part& part : parts) {
    const std::optional<Matrix4> to_part = part.transform.Inverse();
    if (!to_part) {
      return {};
    }
    Object& added = result.emplace_back();
    added.id = new_id();
    added.name = part.name.empty() ? object.name : part.name;
    added.file_data = part.former_object ? part.former_object : object.file_data;
    for (Instance instance : instances) {
      instance.transform = instance.transform * part.transform;
      added.instances.push_back(std::move(instance));
    }
    added.parts.push_back(part);
    added.parts.front().transform = Matrix4();
    added.parts.front().former_object = nullptr;
  }
  for (const Part& other : object.parts) {
    if (other.role == PartRole::kNormal) {
      continue;
    }
    const Bounds bounds = other.mesh->BoundsAfter(other.transform);
    for (std::size_t i = 0; i < parts.size(); ++i) {
      if (Touches(bounds, parts[i].mesh->BoundsAfter(parts[i].transform))) {
        Part& copy = result[i].parts.emplace_back(other);
        copy.transform = parts[i].transform.Inverse().value_or(Matrix4()) * other.transform;
      }
    }
  }
  return result;
}

// `parts_of` gives the parts that become objects of their own.
std::optional<Regrouped> TakeApart(
    const Scene& scene, const Selection& selection, const std::function<ObjectId()>& new_id,
    const std::function<std::vector<Part>(const Object&)>& parts_of) {
  Regrouped result{scene, {}};
  result.scene.objects.clear();
  bool has_changed = false;
  for (const Object& object : scene.objects) {
    std::vector<Instance> taken;
    Object rest = object;
    rest.instances.clear();
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const bool is_selected = selection.contains({object.id, i});
      (is_selected ? taken : rest.instances).push_back(object.instances[i]);
    }
    std::vector<Object> added;
    if (!taken.empty()) {
      if (const std::vector<Part> parts = parts_of(object); parts.size() > 1) {
        added = TakenApart(object, parts, taken, new_id);
      }
    }
    if (added.empty()) {
      result.scene.objects.push_back(object);
      for (std::size_t i = 0; i < object.instances.size(); ++i) {
        if (selection.contains({object.id, i})) {
          result.changed.insert({object.id, i});
        }
      }
      continue;
    }
    has_changed = true;
    if (!rest.instances.empty()) {
      result.scene.objects.push_back(std::move(rest));
    }
    for (Object& part : added) {
      for (std::size_t i = 0; i < part.instances.size(); ++i) {
        result.changed.insert({part.id, i});
      }
      result.scene.objects.push_back(std::move(part));
    }
  }
  return has_changed ? std::optional(std::move(result)) : std::nullopt;
}

}  // namespace

std::optional<Regrouped> Grouped(const Scene& scene, const std::vector<InstanceId>& copies,
                                 const std::string& name, ObjectId new_id) {
  struct Member {
    const Object* object = nullptr;
    const Instance* instance = nullptr;
  };
  std::vector<Member> members;
  Selection removed;
  std::set<ObjectFileDataPtr> data;
  for (const InstanceId& id : copies) {
    const auto object = std::ranges::find(scene.objects, id.object, &Object::id);
    if (object != scene.objects.end() && id.index < object->instances.size() &&
        removed.insert(id).second) {
      members.push_back({&*object, &object->instances[id.index]});
      if (object->file_data) {
        data.insert(object->file_data);
      }
    }
  }
  if (members.size() < 2) {
    return std::nullopt;
  }
  const std::optional<Matrix4> inverse = scene.WorldTransform(*members.front().instance).Inverse();
  if (!inverse) {
    return std::nullopt;
  }
  const Matrix4 to_group = *inverse;
  Object group;
  group.id = new_id;
  group.name = name;
  group.instances = {*members.front().instance};
  if (data.size() == 1) {
    group.file_data = *data.begin();
  }
  for (const Member& member : members) {
    const Matrix4 change = to_group * scene.WorldTransform(*member.instance);
    for (Part part : member.object->parts) {
      part.transform = change * part.transform;
      if (member.object->parts.size() == 1 && !member.object->name.empty()) {
        part.name = member.object->name;
      }
      if (!part.former_object && member.object->file_data != group.file_data) {
        part.former_object = member.object->file_data;
      }
      group.parts.push_back(std::move(part));
    }
  }
  Scene result = scene;
  const auto place = std::ranges::find(result.objects, copies.front().object, &Object::id);
  result.objects.insert(place == result.objects.end() ? place : place + 1, std::move(group));
  return Regrouped{Without(result, removed), {{new_id, 0}}};
}

bool IsGroup(const Object& object) {
  return std::ranges::count(object.parts, PartRole::kNormal, &Part::role) > 1;
}

std::optional<Regrouped> Ungrouped(const Scene& scene, const Selection& selection,
                                   const std::function<ObjectId()>& new_id) {
  return TakeApart(scene, selection, new_id, [](const Object& object) {
    std::vector<Part> parts;
    std::ranges::copy_if(object.parts, std::back_inserter(parts),
                         [](const Part& part) { return part.role == PartRole::kNormal; });
    return parts;
  });
}

PartPieces FindPieces(const Scene& scene, const Selection& selection) {
  PartPieces result;
  for (const Object& object : scene.objects) {
    if (std::ranges::find(selection, object.id, &InstanceId::object) == selection.end()) {
      continue;
    }
    for (std::size_t i = 0; i < object.parts.size(); ++i) {
      if (object.parts[i].role == PartRole::kNormal) {
        result[{object.id, i}] = PiecesOf(object.parts[i]);
      }
    }
  }
  return result;
}

std::optional<Regrouped> Separated(const Scene& scene, const Selection& selection,
                                   const PartPieces& pieces,
                                   const std::function<ObjectId()>& new_id) {
  return TakeApart(scene, selection, new_id, [&pieces](const Object& object) {
    std::vector<Part> parts;
    for (std::size_t i = 0; i < object.parts.size(); ++i) {
      if (const auto found = pieces.find({object.id, i}); found != pieces.end()) {
        parts.insert(parts.end(), found->second.begin(), found->second.end());
      }
    }
    return parts;
  });
}

Scene Renamed(const Scene& scene, ObjectId object, std::optional<std::size_t> part,
              const std::string& name) {
  Scene result = scene;
  const auto found = std::ranges::find(result.objects, object, &Object::id);
  if (found == result.objects.end() || (part && *part >= found->parts.size())) {
    return result;
  }
  if (!part || found->parts.size() == 1) {
    found->name = name;
  }
  if (part || found->parts.size() == 1) {
    found->parts[part.value_or(0)].name = name;
  }
  return result;
}

Scene MovedInList(const Scene& scene, ObjectId object, ObjectId target) {
  Scene result = scene;
  const auto from = std::ranges::find(result.objects, object, &Object::id);
  const auto to = std::ranges::find(result.objects, target, &Object::id);
  if (from == result.objects.end() || to == result.objects.end()) {
    return result;
  }
  if (from < to) {
    std::rotate(from, from + 1, to + 1);
  } else {
    std::rotate(to, from, from + 1);
  }
  return result;
}

Scene WithHidden(const Scene& scene, const Selection& selection, bool is_hidden) {
  Scene result = scene;
  for (Object& object : result.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (selection.contains({object.id, i})) {
        object.instances[i].is_hidden = is_hidden;
      }
    }
  }
  return result;
}

Scene WithLocked(const Scene& scene, const Selection& selection, bool is_locked) {
  Scene result = scene;
  for (Object& object : result.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (selection.contains({object.id, i})) {
        object.instances[i].is_locked = is_locked;
      }
    }
  }
  return result;
}

Selection AllCopies(const Scene& scene) {
  Selection result;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      result.insert({object.id, i});
    }
  }
  return result;
}

Selection SameCopies(const Scene& scene, const Selection& copies, const Scene& other) {
  Selection result;
  for (const Object& object : scene.objects) {
    const auto found = std::ranges::find(other.objects, object.id, &Object::id);
    if (found == other.objects.end()) {
      continue;
    }
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      if (!copies.contains({object.id, i})) {
        continue;
      }
      if (found->instances.size() == object.instances.size()) {
        result.insert({object.id, i});
        continue;
      }
      for (std::size_t j = 0; j < found->instances.size(); ++j) {
        if (found->instances[j] == object.instances[i] && result.insert({object.id, j}).second) {
          break;
        }
      }
    }
  }
  return result;
}

bool SameWhenSaved(const Scene& a, const Scene& b) {
  const auto plain = [](const Scene& scene) {
    const Selection all = AllCopies(scene);
    return WithLocked(WithHidden(scene, all, false), all, false);
  };
  return &a == &b || (a.objects.size() == b.objects.size() && plain(a) == plain(b));
}

}  // namespace mulciber
