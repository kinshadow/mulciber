#include "core/io/project_changes.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <pugixml.hpp>
#include <utility>

namespace mulciber {
namespace {

using Kind = SaveNote::Kind;

bool IsReshaped(const Part& part) {
  return part.file_data != nullptr && part.file_data->mesh != part.mesh;
}

bool HasPainting(const PartFileData& data) {
  return (data.surface && !data.surface->painted.empty()) || data.attributes != nullptr;
}

bool HasText(const PartFileData& data) {
  pugi::xml_document document;
  document.load_buffer(data.settings.data(), data.settings.size());
  const pugi::xml_node part = document.document_element();
  return part.child("text_info") || part.child("BambuStudioShape") || part.child("slic3rpe:shape");
}

// Objects that aren't cut also have an entry, with 0.
bool IsLinked(const std::string& cut) {
  pugi::xml_document document;
  document.load_buffer(cut.data(), cut.size());
  return document.document_element().child("cut_id").attribute("id").as_ullong() != 0;
}

// True if an object has print settings that differ from those of the project.
bool HasOwnSettings(const ObjectFileData& data) {
  pugi::xml_document document;
  document.load_buffer(data.settings.data(), data.settings.size());
  return std::ranges::any_of(
      document.document_element().children("metadata"), [](const pugi::xml_node& node) {
        const std::string_view key = node.attribute("key").value();
        return !key.empty() && key != "name" && key != "extruder" && key != "module";
      });
}

bool HasHeightSettings(const ObjectFileData& data) {
  return !data.layer_heights.empty() || !data.layer_ranges.empty() || !data.brim_ears.empty();
}

std::set<SaveNote> AllNotes(const Scene& scene, const ProjectIndex* index) {
  std::set<SaveNote> result;
  const bool has_settings = index != nullptr && index->has_settings;
  for (const Object& object : scene.objects) {
    const auto add = [&](Kind kind) { result.insert({kind, object.name, 0}); };
    if (object.file_data != nullptr && has_settings && !HasOriginalShape(object)) {
      const ObjectFileData& data = *object.file_data;
      if (HasHeightSettings(data)) {
        add(Kind::kHeightSettings);
      }
      if (IsLinked(data.cut)) {
        add(Kind::kCutLink);
      }
    }
    for (const Part& part : object.parts) {
      if (part.former_object && has_settings) {
        const auto add_part = [&](Kind kind) { result.insert({kind, part.name, 0}); };
        if (HasOwnSettings(*part.former_object)) {
          add_part(Kind::kObjectSettings);
        }
        if (HasHeightSettings(*part.former_object)) {
          add_part(Kind::kHeightSettings);
        }
        if (IsLinked(part.former_object->cut)) {
          add_part(Kind::kCutLink);
        }
      }
      if (IsReshaped(part) && HasPainting(*part.file_data)) {
        add(Kind::kPainting);
      }
      if (part.file_data && (IsReshaped(part) || part.file_data->is_piece) && has_settings &&
          HasText(*part.file_data)) {
        add(Kind::kText);
      }
      if (has_settings) {
        if (NeedsNewFilaments(part, scene, *index)) {
          result.insert({Kind::kNewFilaments, {}, 0});
        }
        continue;
      }
      if (part.filament || (part.surface && !part.surface->painted.empty() &&
                            !scene.filaments.empty() && !scene.has_palette)) {
        result.insert({Kind::kFilaments, {}, 0});
      }
      if (part.role != PartRole::kNormal) {
        add(index != nullptr ? Kind::kLeftOutParts : Kind::kUncutParts);
      }
    }
  }
  if (has_settings) {
    for (const std::size_t plate : ChangedPlates(scene, *index)) {
      if (index->sliced_plates.contains(plate)) {
        result.insert({Kind::kSlicing, {}, plate});
      }
    }
  }
  return result;
}

// What of a copy matters to the slicer. Meshes and data from the file count as different if they
// are at another address, which is right since they never change.
struct Printed {
  std::vector<Part> parts;
  const ObjectFileData* file_data = nullptr;
  Matrix4 transform;

  friend bool operator==(const Printed&, const Printed&) = default;
};

// From the object to the corner of `plate`, which may be another than its own.
Matrix4 OnPlate(const Scene& scene, const Instance& instance, std::size_t plate) {
  return instance.plate == plate
             ? instance.transform
             : Matrix4::Translation(scene.PlateOrigin(plate) * -1) * scene.WorldTransform(instance);
}

bool IsAtSamePlace(const Instance& a, const Instance& b) {
  return a.plate == b.plate && a.transform == b.transform;
}

std::map<std::size_t, std::vector<Printed>> ContentsOf(
    const Scene& scene, const std::vector<std::vector<std::size_t>>& plates) {
  std::map<std::size_t, std::vector<Printed>> result;
  for (std::size_t i = 0; i < scene.objects.size(); ++i) {
    const Object& object = scene.objects[i];
    std::vector<Part> parts = object.parts;
    for (Part& part : parts) {
      part.name.clear();
    }
    for (std::size_t j = 0; j < object.instances.size(); ++j) {
      result[plates[i][j]].push_back(
          {parts, object.file_data.get(), OnPlate(scene, object.instances[j], plates[i][j])});
    }
  }
  return result;
}

}  // namespace

bool HasOriginalShape(const Object& object) {
  return object.file_data != nullptr &&
         std::ranges::equal(object.parts, object.file_data->shape,
                            [](const Part& part, const std::pair<MeshPtr, Matrix4>& original) {
                              return part.mesh == original.first &&
                                     part.transform == original.second;
                            });
}

bool NeedsNewFilaments(const Part& part, const Scene& scene, const ProjectIndex& index) {
  const std::size_t count = index.scene.filaments.size();
  return (part.filament && *part.filament >= count) ||
         (part.surface && !part.surface->painted.empty() && scene.filaments.size() > count &&
          !index.meshes.contains(ProjectIndex::ShapeOf(part)));
}

ProjectMatches Match(const Scene& scene, const ProjectIndex& index) {
  const std::vector<Object>& old_objects = index.scene.objects;
  ProjectMatches result;
  result.objects.resize(scene.objects.size());
  std::vector<bool> is_taken(old_objects.size());
  // Those with the same ID come first, since what was cut or duplicated has the same data.
  for (const bool by_id : {true, false}) {
    for (std::size_t i = 0; i < scene.objects.size(); ++i) {
      const Object& object = scene.objects[i];
      for (std::size_t j = 0; j < old_objects.size() && !result.objects[i]; ++j) {
        const Object& old = old_objects[j];
        const bool is_match = by_id ? old.id != ObjectId{} && old.id == object.id
                                    : old.file_data && old.file_data == object.file_data;
        if (is_match && !is_taken[j]) {
          result.objects[i] = j;
          is_taken[j] = true;
        }
      }
    }
  }

  // Copies of matched objects come first here too.
  std::set<std::pair<std::size_t, std::size_t>> taken;
  const auto find = [&](const Instance& instance, std::size_t object, bool in_place) {
    const std::vector<Instance>& old = old_objects[object].instances;
    std::optional<ProjectMatches::Copy> found;
    for (std::size_t i = 0; i < old.size() && !found; ++i) {
      if (old[i].file_data == instance.file_data &&
          (!in_place || old[i].transform == instance.transform) &&
          taken.insert({object, i}).second) {
        found = ProjectMatches::Copy{object, i};
      }
    }
    return found;
  };
  result.copies.resize(scene.objects.size());
  for (std::size_t i = 0; i < scene.objects.size(); ++i) {
    result.copies[i].resize(scene.objects[i].instances.size());
  }
  std::map<const InstanceFileData*, std::size_t> objects_by_data;
  for (std::size_t i = 0; i < old_objects.size(); ++i) {
    for (const Instance& instance : old_objects[i].instances) {
      if (instance.file_data) {
        objects_by_data.try_emplace(instance.file_data.get(), i);
      }
    }
  }
  enum class Step { kInPlace, kSameObject, kAnywhere };
  for (const Step step : {Step::kInPlace, Step::kSameObject, Step::kAnywhere}) {
    for (std::size_t i = 0; i < scene.objects.size(); ++i) {
      const std::vector<Instance>& instances = scene.objects[i].instances;
      for (std::size_t j = 0; j < instances.size(); ++j) {
        std::optional<ProjectMatches::Copy>& copy = result.copies[i][j];
        std::optional<std::size_t> object = result.objects[i];
        if (step == Step::kAnywhere) {
          const auto found = objects_by_data.find(instances[j].file_data.get());
          object = found != objects_by_data.end() ? std::optional(found->second) : std::nullopt;
        }
        if (!copy && object) {
          copy = find(instances[j], *object, step == Step::kInPlace);
        }
      }
    }
  }
  return result;
}

std::vector<std::optional<std::size_t>> MatchPlates(const Scene& scene, const ProjectIndex& index) {
  const std::vector<Plate>& old_plates = index.scene.plates;
  std::vector<std::optional<std::size_t>> result(scene.plates.size());
  for (std::size_t i = 0; i < scene.plates.size(); ++i) {
    const PlateFileDataPtr& data = scene.plates[i].file_data;
    if (data == nullptr) {
      if (i < old_plates.size() && old_plates[i].file_data == nullptr) {
        result[i] = i;
      }
      continue;
    }
    const auto found = std::ranges::find(old_plates, data, &Plate::file_data);
    if (found != old_plates.end()) {
      result[i] = static_cast<std::size_t>(found - old_plates.begin());
    }
  }
  return result;
}

Scene WithBedOfFile(const Scene& scene, const ProjectIndex& index) {
  Scene result = scene;
  if (index.has_settings) {
    result.bed = index.scene.bed;
  }
  return result;
}

std::vector<std::vector<std::size_t>> PlatesOf(const Scene& shown_scene,
                                               const ProjectIndex& index) {
  const Scene scene = WithBedOfFile(shown_scene, index);
  const ProjectMatches matches = Match(scene, index);
  std::vector<std::vector<std::size_t>> result;
  for (std::size_t i = 0; i < scene.objects.size(); ++i) {
    const Object& object = scene.objects[i];
    std::vector<std::size_t>& plates = result.emplace_back();
    for (std::size_t j = 0; j < object.instances.size(); ++j) {
      const Instance& instance = object.instances[j];
      if (const auto& match = matches.copies[i][j];
          match &&
          IsAtSamePlace(index.scene.objects[match->object].instances[match->index], instance)) {
        plates.push_back(index.copies[match->object][match->index].plate);
        continue;
      }
      const Vec3d middle = scene.WorldBounds(object, instance).center();
      std::size_t plate = instance.plate;
      for (std::size_t k = 0; k < scene.plates.size(); ++k) {
        const Vec3d corner = scene.PlateOrigin(k);
        if (middle.x >= corner.x && middle.x <= corner.x + scene.bed.width_mm &&
            middle.y >= corner.y && middle.y <= corner.y + scene.bed.depth_mm) {
          plate = k;
        }
      }
      plates.push_back(plate);
    }
  }
  return result;
}

Scene WithHolesAfterParts(Scene scene) {
  for (Object& object : scene.objects) {
    const auto after_last = std::ranges::find(object.parts.rbegin(), object.parts.rend(),
                                              PartRole::kNormal, &Part::role)
                                .base();
    std::stable_partition(object.parts.begin(), after_last,
                          [](const Part& part) { return part.role != PartRole::kNegative; });
  }
  return scene;
}

std::set<std::size_t> ChangedPlates(const Scene& scene, const ProjectIndex& index) {
  const auto now =
      ContentsOf(WithHolesAfterParts(WithBedOfFile(scene, index)), PlatesOf(scene, index));
  std::vector<std::vector<std::size_t>> old_plates;
  for (const std::vector<ProjectIndex::Copy>& copies : index.copies) {
    std::vector<std::size_t>& plates = old_plates.emplace_back();
    std::ranges::transform(copies, std::back_inserter(plates), &ProjectIndex::Copy::plate);
  }
  const auto before = ContentsOf(index.scene, old_plates);
  // The G-code and its picture have the colors of filaments in them.
  const std::size_t shared = std::min(scene.filaments.size(), index.scene.filaments.size());
  const bool has_same_colors = std::equal(
      scene.filaments.begin(), scene.filaments.begin() + static_cast<std::ptrdiff_t>(shared),
      index.scene.filaments.begin());
  const std::vector<std::optional<std::size_t>> matches = MatchPlates(scene, index);
  std::set<std::size_t> result;
  const std::size_t count = std::max(index.scene.plates.size(), scene.plates.size());
  for (std::size_t i = 0; i < count; ++i) {
    const auto a = now.find(i);
    const auto b = before.find(i);
    const bool has_both = i < index.scene.plates.size() && i < scene.plates.size();
    if (has_both && matches[i] != i) {
      result.insert(i);  // Another one has this number now.
      continue;
    }
    const bool is_same = a == now.end() || b == before.end()
                             ? (a == now.end()) == (b == before.end())
                             : a->second == b->second;
    if (!is_same || !has_same_colors) {
      result.insert(i);
    }
  }
  return result;
}

std::vector<SaveNote> NotesFor(const Scene& scene, const Scene& saved_scene,
                               const ProjectIndex* index) {
  const std::set<SaveNote> notes = AllNotes(scene, index);
  const std::set<SaveNote> known = AllNotes(saved_scene, index);
  std::vector<SaveNote> result;
  std::ranges::set_difference(notes, known, std::back_inserter(result));
  return result;
}

}  // namespace mulciber
