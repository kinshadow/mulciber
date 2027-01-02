#include "core/io/project_updater.h"

#include <miniz.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <locale>
#include <map>
#include <memory>
#include <new>
#include <nlohmann/json.hpp>
#include <optional>
#include <pugixml.hpp>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/document/palette.h"
#include "core/io/bambu_settings.h"
#include "core/io/model_outline.h"
#include "core/io/model_text.h"
#include "core/io/package.h"
#include "core/io/primitive_records.h"
#include "core/io/project_changes.h"
#include "core/view/picture.h"

namespace mulciber {
namespace {

using Key = ProjectIndex::Key;

constexpr std::string_view kCoreSpace = "http://schemas.microsoft.com/3dmanufacturing/core/2015/02";
constexpr std::string_view kProductionSpace =
    "http://schemas.microsoft.com/3dmanufacturing/production/2015/06";
constexpr const char* kModelRelationship =
    "http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel";
constexpr const char* kContentTypesName = "[Content_Types].xml";
constexpr const char* kEmptyContentTypes =
    R"(<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"/>)";

// Thrown and caught only in this file.
class SaveFailure : public std::runtime_error {
 public:
  explicit SaveFailure(SaveError error) : std::runtime_error("saving failed"), error_(error) {}
  SaveError error() const { return error_; }

 private:
  SaveError error_;
};

// A random one, as the Production extension asks for.
std::string NewUuid() {
  std::random_device random;
  constexpr std::string_view kDigits = "0123456789abcdef";
  std::string result = "xxxxxxxx-xxxx-4xxx-8xxx-xxxxxxxxxxxx";
  for (char& c : result) {
    if (c == 'x') {
      c = kDigits[random() % kDigits.size()];
    }
  }
  return result;
}

// The text of an XML part, which is read and written as a whole.
class XmlPart {
 public:
  explicit XmlPart(const std::string& text) {
    if (!document_.load_buffer(
            text.data(), text.size(),
            pugi::parse_default | pugi::parse_declaration | pugi::parse_comments)) {
      throw SaveFailure(SaveError::kCannotWrite);
    }
    before_ = Text();
  }

  pugi::xml_node root() { return document_.document_element(); }
  // Nothing if it says the same as before.
  std::optional<std::string> Changed() const {
    std::string text = Text();
    return text != before_ ? std::optional(std::move(text)) : std::nullopt;
  }

 private:
  std::string Text() const {
    std::ostringstream out;
    document_.save(out, "  ", pugi::format_default, pugi::encoding_utf8);
    return std::move(out).str();
  }

  pugi::xml_document document_;
  std::string before_;
};

// Sets <metadata key="..." value="..."/> in `node`.
void SetSetting(pugi::xml_node node, const char* key, const std::string& value) {
  pugi::xml_node entry = node.find_child_by_attribute("metadata", "key", key);
  if (!entry) {
    // Settings come before other elements.
    const pugi::xml_node last = node.last_child();
    pugi::xml_node after;
    for (const pugi::xml_node child : node.children("metadata")) {
      after = child;
    }
    entry = after  ? node.insert_child_after("metadata", after)
            : last ? node.prepend_child("metadata")
                   : node.append_child("metadata");
    entry.append_attribute("key") = key;
    entry.append_attribute("value");
  }
  entry.attribute("value") = value.c_str();
}

void RemoveSetting(pugi::xml_node node, const char* key) {
  while (const pugi::xml_node entry = node.find_child_by_attribute("metadata", "key", key)) {
    node.remove_child(entry);
  }
}

void SetAttribute(pugi::xml_node node, const char* name, std::size_t value) {
  if (!node.attribute(name)) {
    node.append_attribute(name);
  }
  node.attribute(name).set_value(std::to_string(value).c_str());
}

// Adds an element that is given as text, or an empty one with this name.
pugi::xml_node AppendText(pugi::xml_node parent, const std::string& text, const char* name) {
  if (!text.empty() && parent.append_buffer(text.data(), text.size())) {
    return parent.last_child();
  }
  return parent.append_child(name);
}

// Replaces pieces of a text. They must not overlap.
class Edits {
 public:
  explicit Edits(std::string_view text) : text_(text) {}

  void Replace(std::size_t start, std::size_t end, std::string replacement) {
    edits_[start] = {end, std::move(replacement)};
  }
  // Also takes the space before it, so that no empty line stays.
  void Remove(const TextElement& element) {
    const std::size_t before = text_.find_last_not_of(" \t\r\n", element.start - 1);
    Replace(before + 1, element.end, "");
  }
  // Puts new contents before the end of `element`.
  void Append(const TextElement& element, const std::string& contents) {
    if (contents.empty()) {
      return;
    }
    if (element.HasContents()) {
      const std::size_t last = text_.find_last_not_of(" \t\r\n", element.content_end - 1) + 1;
      Replace(last, element.content_end, "\n" + contents + " ");
      return;
    }
    StartTag tag(text_.substr(element.start));
    tag.set_empty(false);
    Replace(element.start, element.end, tag.ToText() + "\n" + contents + " </" + tag.name() + ">");
  }
  bool empty() const { return edits_.empty(); }

  std::string Apply() const {
    std::string result;
    std::size_t position = 0;
    for (const auto& [start, edit] : edits_) {
      if (start < position) {
        throw SaveFailure(SaveError::kCannotWrite);
      }
      result += text_.substr(position, start - position);
      result += edit.second;
      position = edit.first;
    }
    result += text_.substr(position);
    return result;
  }

 private:
  std::string_view text_;
  std::map<std::size_t, std::pair<std::size_t, std::string>> edits_;
};

class Updater {
 public:
  Updater(const Scene& scene, const ProjectIndex& index, Package& package)
      : scene_(scene), index_(index), package_(package), largest_id_(index.largest_id) {}

  Package::Changes Run();
  // Call after Run().
  ProjectIndexPtr NewIndex();

 private:
  // What becomes of an object of the scene.
  struct Target {
    const Object* object = nullptr;
    const Object* original = nullptr;  // In the file. Null if this is new, or a second copy.
    Key key;
    std::vector<Key> parts;     // Where their meshes are.
    bool keeps_object = false;  // Its element in the root model stays as it is.
  };

  void ReadRoot();
  void PlanObjects();
  Key KeyFor(const Part& part);
  std::string UuidAttribute() const;
  std::set<std::size_t> KnownItems() const;
  std::string ComponentsFor(const Target& target) const;
  std::optional<std::string> BuildItems();
  void UpdateRoot();
  void RemoveUnusedObjects(Edits& root_edits);
  void UpdateSettings();
  void FillObject(pugi::xml_node node, const Target& target) const;
  void FillPart(pugi::xml_node node, const Part& part, const Key& key) const;
  std::vector<PicturedPart> PartsOn(std::size_t plate) const;
  std::vector<pugi::xml_node> PlaceNodes(pugi::xml_node config);
  void UpdatePlates(pugi::xml_node config);
  void UpdateFilamentColors();
  std::vector<Color> FilamentsOfFile() const;
  void UpdatePlateNumbers();
  void UpdateAssembly(pugi::xml_node config) const;
  void UpdateSliceInfo(const std::set<std::size_t>& plates);
  template <typename Parse, typename Format>
  void UpdatePlaces(std::string_view name, std::string ObjectFileData::*entry, Parse parse,
                    Format format);
  void UpdateOwnData();
  void UpdateRelationships();
  void UpdateContentTypes();

  std::string Read(std::string_view name) {
    std::optional<std::string> text = package_.Read(name);
    if (!text) {
      throw SaveFailure(SaveError::kCannotWrite);
    }
    return *std::move(text);
  }
  bool Exists(std::string_view name) const {
    return std::ranges::find(package_.part_names(), name) != package_.part_names().end();
  }
  void RemovePart(const std::string& name) {
    if (Exists(name)) {
      changes_[name] = std::nullopt;
    }
  }
  std::string_view Slice(const TextElement& element) const {
    return std::string_view(root_text_).substr(element.start, element.end - element.start);
  }

  const Scene& scene_;
  const ProjectIndex& index_;
  Package& package_;
  Package::Changes changes_;

  std::string root_text_;
  ModelOutline outline_;
  double unit_mm_ = 1;
  std::string prefix_;  // Of the Production extension, such as "p:". Empty if it isn't declared.
  bool uses_other_models_ = false;  // If not, new meshes go in the root model.
  std::string core_declaration_;    // For elements that are added, or empty.

  std::uint32_t largest_id_ = 0;
  std::vector<Target> targets_;
  std::map<ProjectIndex::Shape, Key> meshes_;   // Of all parts of the scene.
  std::string new_resources_;                   // For the root model.
  std::vector<std::string> new_models_;         // Other package parts.
  std::map<Key, std::vector<Key>> components_;  // Of new and changed objects.
  ProjectMatches matches_;
  std::vector<std::vector<ProjectIndex::Copy>> copies_;  // Where they are in the new file.
  std::set<std::size_t> changed_plates_;
  std::vector<std::optional<std::size_t>> plates_;  // Which ones of the file they are.
  bool has_other_plates_ = false;                   // Some came, went or have another number.
};

void Updater::ReadRoot() {
  root_text_ = Read(index_.root_name);
  std::optional<ModelOutline> outline = OutlineOf(root_text_);
  if (!outline) {
    throw SaveFailure(SaveError::kCannotWrite);
  }
  outline_ = *std::move(outline);
  for (const ModelOutline::Resource& resource : outline_.resource_list) {
    largest_id_ = std::max(largest_id_, resource.id);
  }
  const StartTag model(std::string_view(root_text_).substr(outline_.model.start));
  if (model.PrefixFor(kCoreSpace) != "") {
    core_declaration_ = " xmlns=\"" + std::string(kCoreSpace) + "\"";
  }
  const std::optional<std::string> prefix = model.PrefixFor(kProductionSpace);
  if (prefix && !prefix->empty()) {
    prefix_ = *prefix + ":";
    uses_other_models_ = model.Get("requiredextensions").has_value();
  }
  constexpr std::array<std::pair<std::string_view, double>, 5> kUnits = {
      {{"micron", 0.001}, {"centimeter", 10}, {"inch", 25.4}, {"foot", 304.8}, {"meter", 1000}}};
  for (const auto& [name, size] : kUnits) {
    if (model.Get("unit") == name) {
      unit_mm_ = size;
    }
  }
}

std::string Updater::UuidAttribute() const {
  return prefix_.empty() ? std::string() : " " + prefix_ + "UUID=\"" + NewUuid() + "\"";
}

// Where the mesh of a part is. If it isn't in the file yet, writes it.
Key Updater::KeyFor(const Part& part) {
  const ProjectIndex::Shape shape = ProjectIndex::ShapeOf(part);
  const auto known = index_.meshes.find(shape);
  const auto [entry, is_new] =
      meshes_.try_emplace(shape, known != index_.meshes.end() ? known->second : Key());
  if (!is_new || known != index_.meshes.end()) {
    return entry->second;
  }
  Part written = part;
  if (index_.has_settings && written.surface && NeedsNewFilaments(part, scene_, index_)) {
    auto surface = std::make_shared<SurfaceColors>(*written.surface);
    surface->painted.clear();
    written.surface = std::move(surface);
  }
  if (!index_.has_settings && scene_.has_palette) {
    written = ForOtherPrograms(part, scene_);
  }
  // Bambu Studio shares meshes between objects by their number alone, so that must be new in the
  // whole package.
  MeshObject object;
  object.color_group = HasOwnColors(written) ? ++largest_id_ : 0;
  object.id = ++largest_id_;
  std::ostringstream out;
  out.imbue(std::locale::classic());
  if (!uses_other_models_) {
    object.unit_mm = unit_mm_;
    object.attributes =
        " name=\"" + EscapedXml(part.name) + "\"" + UuidAttribute() + core_declaration_;
    WriteMeshObject(out, object, written);
    new_resources_ += std::move(out).str();
    entry->second = {index_.root_name, object.id};
  } else {
    object.attributes = " p:UUID=\"" + NewUuid() + "\"";
    out << R"(<?xml version="1.0" encoding="UTF-8"?>
<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" xmlns:p="http://schemas.microsoft.com/3dmanufacturing/production/2015/06" requiredextensions="p">
 <resources>
)";
    WriteMeshObject(out, object, written);
    out << " </resources>\n <build/>\n</model>\n";
    std::string name;
    for (std::uint32_t number = object.id; name.empty() || Exists(name); ++number) {
      name = "3D/Objects/mulciber_" + std::to_string(number) + ".model";
    }
    changes_[name] = std::move(out).str();
    new_models_.push_back(name);
    entry->second = {std::move(name), object.id};
  }
  components_[entry->second] = {};
  return entry->second;
}

void Updater::PlanObjects() {
  matches_ = Match(scene_, index_);
  for (std::size_t i = 0; i < scene_.objects.size(); ++i) {
    const Object& object = scene_.objects[i];
    Target target;
    target.object = &object;
    for (const Part& part : object.parts) {
      target.parts.push_back(KeyFor(part));
    }
    // Only one object can stay the one that is in the file.
    if (const std::optional<std::size_t> match = matches_.objects[i]) {
      target.original = &index_.scene.objects[*match];
      target.key = index_.objects[*match];
      target.keeps_object = std::ranges::equal(
          object.parts, target.original->parts, [](const Part& a, const Part& b) {
            return a.transform == b.transform &&
                   ProjectIndex::ShapeOf(a) == ProjectIndex::ShapeOf(b);
          });
      const auto element =
          std::ranges::find_if(outline_.resource_list, [&](const ModelOutline::Resource& r) {
            return r.is_object && r.id == target.key.second;
          });
      const bool has_components = target.key.first == index_.root_name &&
                                  element != outline_.resource_list.end() && element->components;
      if (!target.keeps_object && !has_components) {
        target.key = {};
      }
    }
    if (target.key.second == 0) {
      target.key = {index_.root_name, ++largest_id_};
    }
    targets_.push_back(std::move(target));
  }
}

// The contents of <components>.
std::string Updater::ComponentsFor(const Target& target) const {
  std::string result;
  for (std::size_t i = 0; i < target.parts.size(); ++i) {
    const auto& [path, id] = target.parts[i];
    result += "    <component";
    if (path != index_.root_name) {
      result += " " + prefix_ + "path=\"/" + EscapedXml(path) + "\"";
    }
    Matrix4 transform = target.object->parts[i].transform;
    for (std::size_t row = 0; row < 3; ++row) {
      transform.at(row, 3) /= unit_mm_;
    }
    result += " objectid=\"" + std::to_string(id) + "\"" + UuidAttribute() + " transform=\"" +
              TransformText(transform) + "\"/>\n";
  }
  return result;
}

// The build items that the scene of the file has. Those whose object has nothing to show are
// missing.
std::set<std::size_t> Updater::KnownItems() const {
  std::set<std::size_t> result;
  for (const std::vector<ProjectIndex::Copy>& copies : index_.copies) {
    for (const ProjectIndex::Copy& copy : copies) {
      result.insert(copy.item);
    }
  }
  return result;
}

// The contents of <build>, or nothing if they stay the same.
// Nothing if they stay as they are.
std::optional<std::string> Updater::BuildItems() {
  std::vector<std::string> items;
  for (std::size_t i = 0; i < targets_.size(); ++i) {
    const Target& target = targets_[i];
    for (std::size_t j = 0; j < target.object->instances.size(); ++j) {
      const Instance& instance = target.object->instances[j];
      const Matrix4 world = scene_.WorldTransform(instance);
      std::string rest;
      StartTag tag("item", true);
      const std::optional<ProjectMatches::Copy>& match = matches_.copies[i][j];
      const bool is_original = match.has_value();
      bool is_same = false;
      std::string_view text;
      if (is_original) {
        const TextElement& element =
            outline_.items.at(index_.copies[match->object][match->index].item);
        text = Slice(element);
        tag = StartTag(text);
        is_same = index_.scene.WorldTransform(
                      index_.scene.objects[match->object].instances[match->index]) == world;
        rest = text.substr(element.content_start - element.start);
      }
      copies_[i][j].item = items.size();
      const std::string path_name = prefix_ + "path";
      const std::string id = std::to_string(target.key.second);
      const bool is_in_root = target.key.first == index_.root_name;
      if (is_same && tag.Get("objectid") == id && is_in_root == !tag.Get(path_name)) {
        items.emplace_back(text);
        continue;
      }
      tag.Set("objectid", id);
      if (is_in_root) {
        tag.Remove(path_name);
      } else {
        tag.Set(path_name, "/" + EscapedXml(target.key.first));
      }
      if (!is_original && !prefix_.empty()) {
        tag.Set(prefix_ + "UUID", NewUuid());
      }
      if (!is_same) {
        Matrix4 transform = world;
        for (std::size_t row = 0; row < 3; ++row) {
          transform.at(row, 3) /= unit_mm_;
        }
        tag.Set("transform", TransformText(transform));
      }
      if (!is_original && instance.file_data && !instance.file_data->printable.empty()) {
        tag.Set("printable", EscapedXml(instance.file_data->printable));
      } else if (!is_original && index_.has_settings) {
        tag.Set("printable", "1");
      }
      if (!is_original && !core_declaration_.empty()) {
        tag.Set("xmlns", std::string(kCoreSpace));
      }
      items.push_back(tag.ToText() + rest);
    }
  }
  // Items whose object has nothing to show aren't in the scene. They stay.
  const std::set<std::size_t> known = KnownItems();
  for (std::size_t i = 0; i < outline_.items.size(); ++i) {
    if (!known.contains(i)) {
      items.emplace_back(Slice(outline_.items[i]));
    }
  }
  bool is_same = items.size() == outline_.items.size();
  std::string result;
  for (std::size_t i = 0; i < items.size(); ++i) {
    is_same = is_same && items[i] == Slice(outline_.items[i]);
    result += "  " + items[i] + "\n";
  }
  return is_same ? std::nullopt : std::optional(result);
}

// Takes away the objects that only things needed that are gone now. What nothing needed before
// stays, since it may be there for a reason.
void Updater::RemoveUnusedObjects(Edits& root_edits) {
  const auto reachable = [this](std::vector<Key> open, bool is_new) {
    std::set<Key> result;
    while (!open.empty()) {
      const Key key = std::move(open.back());
      open.pop_back();
      if (!result.insert(key).second) {
        continue;
      }
      const auto changed = components_.find(key);
      const auto original = index_.components.find(key);
      if (is_new && changed != components_.end()) {
        open.insert(open.end(), changed->second.begin(), changed->second.end());
      } else if (original != index_.components.end()) {
        open.insert(open.end(), original->second.begin(), original->second.end());
      }
    }
    return result;
  };
  std::vector<Key> before = index_.objects;
  std::vector<Key> after;
  after.reserve(targets_.size());
  for (const Target& target : targets_) {
    after.push_back(target.key);
  }
  const std::string path_name = prefix_ + "path";
  const std::set<std::size_t> known = KnownItems();
  for (std::size_t i = 0; i < outline_.items.size(); ++i) {
    const StartTag tag(Slice(outline_.items[i]));
    if (!known.contains(i)) {
      // Has nothing to show, but is still there. Its object is in the root unless it has a path.
      const std::string id(tag.Get("objectid").value_or("0"));
      const std::string path(tag.Get(path_name).value_or("/" + index_.root_name));
      after.emplace_back(path.substr(1), static_cast<std::uint32_t>(std::stoul(id)));
    }
  }
  const std::set<Key> used_before = reachable(std::move(before), false);
  const std::set<Key> used_now = reachable(std::move(after), true);
  std::map<std::string, std::set<std::uint32_t>> gone;
  for (const Key& key : used_before) {
    if (!used_now.contains(key)) {
      gone[key.first].insert(key.second);
    }
  }
  const auto remove_from = [](const ModelOutline& outline, const std::set<std::uint32_t>& ids,
                              Edits& edits) {
    for (const ModelOutline::Resource& resource : outline.resource_list) {
      if (resource.is_object && ids.contains(resource.id)) {
        edits.Remove(resource);
      }
    }
  };
  for (const auto& [name, ids] : gone) {
    if (name == index_.root_name) {
      remove_from(outline_, ids, root_edits);
      continue;
    }
    const bool is_empty = std::ranges::all_of(index_.components, [&](const auto& entry) {
      return entry.first.first != name || ids.contains(entry.first.second);
    });
    if (is_empty) {
      RemovePart(name);
      continue;
    }
    const std::string text = Read(name);
    const std::optional<ModelOutline> outline = OutlineOf(text);
    if (!outline) {
      continue;  // It is only larger than it has to be.
    }
    Edits edits(text);
    remove_from(*outline, ids, edits);
    changes_[name] = edits.Apply();
  }
}

void Updater::UpdateRoot() {
  Edits edits(root_text_);
  for (const Target& target : targets_) {
    if (target.keeps_object) {
      continue;
    }
    components_[target.key] = target.parts;
    const auto element = std::ranges::find_if(
        outline_.resource_list,
        [&](const ModelOutline::Resource& r) { return r.is_object && r.id == target.key.second; });
    const std::optional<TextElement> old =
        element != outline_.resource_list.end() ? element->components : std::nullopt;
    if (old) {
      const TextElement& components = *old;
      const std::string name(StartTag(Slice(components)).name());
      std::string text = "<" + name;
      text.append(core_declaration_).append(">\n").append(ComponentsFor(target));
      text.append("   </").append(name).append(">");
      edits.Replace(components.start, components.end, std::move(text));
      continue;
    }
    new_resources_ += "  <object id=\"" + std::to_string(target.key.second) + "\"" +
                      UuidAttribute() + " type=\"model\"" + core_declaration_;
    if (!index_.has_settings) {
      new_resources_ += " name=\"" + EscapedXml(target.object->name) + "\"";
    }
    new_resources_ +=
        ">\n   <components>\n" + ComponentsFor(target) + "   </components>\n  </object>\n";
  }
  if (const std::optional<std::string> items = BuildItems()) {
    edits.Replace(outline_.build.content_start, outline_.build.content_end, "\n" + *items + " ");
  }
  RemoveUnusedObjects(edits);
  edits.Append(outline_.resources, new_resources_);
  if (!edits.empty()) {
    changes_[index_.root_name] = edits.Apply();
  }
}

// Makes the settings of a part fit what it is now. `node` may be new.
void Updater::FillPart(pugi::xml_node node, const Part& part, const Key& key) const {
  SetAttribute(node, "id", key.second);
  const std::string subtype(SubtypeOf(part.role));
  pugi::xml_attribute old_subtype = node.attribute("subtype");
  if (!old_subtype) {
    node.append_attribute("subtype") = subtype.c_str();
  } else if (part.role != PartRole::kNormal || part.file_data == nullptr) {
    old_subtype = subtype.c_str();
  }
  const bool is_new = part.file_data == nullptr || part.file_data->settings.empty();
  if (is_new) {
    SetSetting(node, "name", part.name);
    SetSetting(node, "matrix", "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1");
  } else if (!Setting(node, "name").empty() && Setting(node, "name") != part.name) {
    SetSetting(node, "name", part.name);
  }
  const auto* const slot = part.filament ? &*part.filament : nullptr;
  const std::size_t filament = slot != nullptr && *slot < index_.scene.filaments.size() ? *slot : 0;
  const auto extruder = [](const pugi::xml_node& from) {
    const std::string_view value = Setting(from, "extruder");
    return value.empty() ? std::string("0") : std::string(value);
  };
  std::string current = extruder(node);
  if (current == "0") {
    current = extruder(node.parent());
  }
  if (slot != nullptr && current != std::to_string(filament + 1)) {
    SetSetting(node, "extruder", std::to_string(filament + 1));
  }
  if (!is_new && part.file_data->mesh == part.mesh && !part.file_data->is_piece) {
    return;
  }
  // What was about the old mesh.
  for (const char* const name :
       {"source_file", "source_object_id", "source_volume_id", "source_offset_x", "source_offset_y",
        "source_offset_z", "source_in_inches", "source_in_meters", "mesh_shared"}) {
    RemoveSetting(node, name);
  }
  if (!is_new) {
    SetSetting(node, "matrix", "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1");
  }
  for (const char* const name : {"text_info", "BambuStudioShape", "slic3rpe:shape", "mesh_stat"}) {
    while (node.remove_child(name)) {
    }
  }
  pugi::xml_node statistics = node.append_child("mesh_stat");
  SetAttribute(statistics, "face_count", part.mesh->triangles().size());
  for (const char* const name : {"edges_fixed", "degenerate_facets", "facets_removed",
                                 "facets_reversed", "backwards_edges"}) {
    statistics.append_attribute(name) = 0;
  }
}

void Updater::FillObject(pugi::xml_node node, const Target& target) const {
  const Object& object = *target.object;
  SetAttribute(node, "id", target.key.second);
  if (Setting(node, "name") != object.name &&
      (object.file_data == nullptr || !Setting(node, "name").empty())) {
    SetSetting(node, "name", object.name);
  }
  const std::size_t filaments = std::max<std::size_t>(index_.scene.filaments.size(), 1);
  const std::string extruder(Setting(node, "extruder"));
  if (object.file_data == nullptr ||
      (!extruder.empty() && extruder.size() < 9 &&
       extruder.find_first_not_of("0123456789") == std::string::npos &&
       std::stoul(extruder) > filaments)) {
    SetSetting(node, "extruder", "1");
  }
  // Bambu Studio only looks at the filament of a part if the object has several.
  if (const auto& filament = object.parts.front().filament; object.parts.size() == 1 && filament) {
    const std::string number = std::to_string((*filament < filaments ? *filament : 0) + 1);
    if (Setting(node, "extruder") != number) {
      SetSetting(node, "extruder", number);
    }
  }
  std::size_t triangles = 0;
  for (std::size_t i = 0; i < object.parts.size(); ++i) {
    const Part& part = object.parts[i];
    triangles += part.mesh->triangles().size();
    if (target.keeps_object && part.file_data != nullptr && part.file_data->settings.empty()) {
      continue;  // The file says nothing about it, and that is fine.
    }
    FillPart(AppendText(node, part.file_data != nullptr ? part.file_data->settings : std::string(),
                        "part"),
             part, target.parts[i]);
  }
  for (const pugi::xml_node metadata : node.children("metadata")) {
    if (metadata.attribute("face_count") && !HasOriginalShape(object)) {
      SetAttribute(metadata, "face_count", triangles);
    }
  }
}

void Updater::UpdateSettings() {
  XmlPart part(Read(kModelSettings));
  pugi::xml_node config = part.root();
  std::set<std::uint32_t> ids;
  for (const Target& target : targets_) {
    const ObjectFileDataPtr& data = target.object->file_data;
    if (target.keeps_object && data != nullptr && data->settings.empty()) {
      continue;  // The file says nothing about it, and that is fine.
    }
    ids.insert(target.key.second);
    pugi::xml_node last;
    pugi::xml_node old;
    for (const pugi::xml_node node : config.children("object")) {
      last = node;
      if (node.attribute("id").as_uint() == target.key.second) {
        old = node;
      }
    }
    const pugi::xml_document text;
    const pugi::xml_node filled = AppendText(text, data != nullptr ? data->settings : "", "object");
    FillObject(filled, target);
    if (old) {
      config.insert_copy_before(filled, old);
      config.remove_child(old);
    } else if (last) {
      config.insert_copy_after(filled, last);
    } else {
      config.prepend_copy(filled);
    }
  }
  for (pugi::xml_node node = config.child("object"); node;) {
    const pugi::xml_node next = node.next_sibling("object");
    if (!ids.contains(node.attribute("id").as_uint())) {
      config.remove_child(node);
    }
    node = next;
  }
  UpdatePlates(config);
  UpdateAssembly(config);
  if (auto text = part.Changed()) {
    changes_[std::string(kModelSettings)] = std::move(text);
  }
}

// What will be printed on a plate.
std::vector<PicturedPart> Updater::PartsOn(std::size_t plate) const {
  constexpr Color kGray{200, 200, 200, 255};
  std::vector<PicturedPart> result;
  for (std::size_t i = 0; i < scene_.objects.size(); ++i) {
    const Object& object = scene_.objects[i];
    for (std::size_t j = 0; j < object.instances.size(); ++j) {
      if (copies_[i][j].plate != plate) {
        continue;
      }
      const Matrix4 world = scene_.WorldTransform(object.instances[j]);
      for (const Part& part : object.parts) {
        if (part.role == PartRole::kNormal) {
          result.push_back(
              {part.mesh, world * part.transform, scene_.PartColor(part).value_or(kGray)});
        }
      }
    }
  }
  return result;
}

std::string ToPng(const std::vector<std::uint8_t>& pixels, int size) {
  std::size_t length = 0;
  void* const data = tdefl_write_image_to_png_file_in_memory(pixels.data(), size, size, 4, &length);
  if (data == nullptr) {
    throw std::bad_alloc();
  }
  std::string result(static_cast<const char*>(data), length);
  mz_free(data);
  return result;
}

// Makes `config` have an element for each plate of the scene, in the same order.
std::vector<pugi::xml_node> Updater::PlaceNodes(pugi::xml_node config) {
  std::vector<pugi::xml_node> old_nodes;
  for (const pugi::xml_node node : config.children("plate")) {
    old_nodes.push_back(node);
  }
  std::vector<pugi::xml_node> nodes;
  const std::size_t count = scene_.plates.size();
  if (!has_other_plates_) {
    nodes = old_nodes;
    nodes.resize(std::min(nodes.size(), count));
  } else {
    // Those with another number now, or none, take their files along.
    for (std::size_t i = 0; i < old_nodes.size(); ++i) {
      if (i < count && plates_[i] == i) {
        continue;
      }
      const PlateFiles files = FilesOf(old_nodes[i], i);
      for (const std::vector<std::string>& names : {files.slicing, files.maps}) {
        std::ranges::for_each(names, [this](const std::string& name) { RemovePart(name); });
      }
      for (const auto& [name, size] : files.pictures) {
        RemovePart(name);
      }
      for (const char* const key : kPlateFileKeys) {
        RemoveSetting(old_nodes[i], key);
      }
    }
    pugi::xml_node last;
    for (const pugi::xml_node node : config.children("object")) {
      last = node;
    }
    for (std::size_t i = 0; i < count; ++i) {
      const PlateFileDataPtr& data = scene_.plates[i].file_data;
      const std::optional<std::size_t> old = plates_[i];
      const std::string number = std::to_string(i + 1);
      const pugi::xml_document text;
      const bool is_known = old && *old < old_nodes.size();
      const std::string settings = data != nullptr ? data->settings : std::string();
      const pugi::xml_node node = is_known ? old_nodes[*old] : AppendText(text, settings, "plate");
      const pugi::xml_node placed =
          last ? config.insert_copy_after(node, last) : config.prepend_copy(node);
      last = placed;
      if (!is_known || old != i) {
        SetSetting(placed, "plater_id", number);
        SetSetting(placed, "plater_name", scene_.plates[i].name);
        if (Setting(placed, "locked").empty()) {
          SetSetting(placed, "locked", "false");
        }
        SetSetting(placed, "thumbnail_file", "Metadata/plate_" + number + ".png");
      }
      nodes.push_back(placed);
    }
    for (const pugi::xml_node node : old_nodes) {
      config.remove_child(node);
    }
  }
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (Setting(nodes[i], "plater_name") != scene_.plates[i].name) {
      SetSetting(nodes[i], "plater_name", scene_.plates[i].name);
    }
  }
  return nodes;
}

// Replaces the strings in the array with this name in JSON. Does nothing if there is no such array.
void ReplaceArray(std::string& json, std::string_view name,
                  const std::vector<std::string>& values) {
  constexpr const char* kSpace = " \t\r\n";
  const std::string key = "\"" + std::string(name) + "\"";
  std::size_t start = json.find(key);
  start = start == std::string::npos ? start : json.find_first_not_of(kSpace, start + key.size());
  if (start == std::string::npos || json[start] != ':') {
    return;
  }
  start = json.find_first_not_of(kSpace, start + 1);
  const std::size_t end = json.find(']', start);
  if (start == std::string::npos || json[start] != '[' || end == std::string::npos) {
    return;
  }
  std::string text = "[";
  for (const std::string& value : values) {
    text += (text.size() > 1 ? ",\n        \"" : "\n        \"") + value + "\"";
  }
  json.replace(start, end - start + 1, text + "\n    ]");
}

// Such as "#FF8000".
std::string WithoutAlpha(const Color& color) {
  constexpr std::string_view kDigits = "0123456789ABCDEF";
  std::string result = "#";
  for (const unsigned value : {color.red, color.green, color.blue}) {
    result += kDigits[value / 16];
    result += kDigits[value % 16];
  }
  return result;
}

// The colors that the user has changed. The others keep their text.
void Updater::UpdateFilamentColors() {
  const std::vector<Color>& old = index_.scene.filaments;
  if (std::ranges::equal(FilamentsOfFile(), old) || !Exists(kProjectSettings)) {
    return;
  }
  std::string text = Read(kProjectSettings);
  const nlohmann::json settings = nlohmann::json::parse(text, nullptr, false);
  // Newer versions have filaments of several colors too. A chosen one takes the place of them all.
  for (const char* const name : {"filament_colour", "filament_multi_colour"}) {
    const auto found = settings.is_object() ? settings.find(name) : settings.end();
    if (found == settings.end() || !found->is_array() || found->size() != old.size()) {
      continue;
    }
    std::vector<std::string> colors;
    for (std::size_t i = 0; i < old.size(); ++i) {
      const nlohmann::json& before = (*found)[i];
      const Color& now = scene_.filaments[i];
      colors.push_back(now == old[i] && before.is_string() ? before.get<std::string>()
                                                           : WithoutAlpha(now));
    }
    // Anything else could end the array too early.
    if (std::ranges::all_of(colors, [](const std::string& color) {
          return color.find_first_not_of("#0123456789abcdefABCDEF ") == std::string::npos;
        })) {
      ReplaceArray(text, name, colors);
    }
  }
  changes_[std::string(kProjectSettings)] = std::move(text);
}

// Those that the file has a place for.
std::vector<Color> Updater::FilamentsOfFile() const {
  std::vector<Color> result = scene_.filaments;
  if (result.size() < index_.scene.filaments.size()) {
    return index_.scene.filaments;
  }
  result.resize(index_.scene.filaments.size());
  return result;
}

// What other package parts say about plates by their number.
void Updater::UpdatePlateNumbers() {
  if (!has_other_plates_) {
    return;
  }
  // It comes from slicing, which finds it again.
  RemovePart(std::string(kFilamentSequence));
  if (Exists(kProjectSettings)) {
    const auto changed = changes_.find(std::string(kProjectSettings));
    const std::string before =
        changed != changes_.end() ? changed->second.value_or("") : Read(kProjectSettings);
    std::string text = before;
    for (const bool is_x : {true, false}) {
      const std::string_view name = is_x ? "wipe_tower_x" : "wipe_tower_y";
      const auto place_of = [is_x](const Plate& plate) {
        if (plate.file_data == nullptr) {
          return std::string();
        }
        return is_x ? plate.file_data->tower_x : plate.file_data->tower_y;
      };
      // Bambu Studio also gives new plates the place on the first.
      std::string first;
      for (const Plate& plate : index_.scene.plates) {
        first = first.empty() ? place_of(plate) : first;
      }
      std::vector<std::string> places;
      for (const Plate& plate : scene_.plates) {
        const std::string own = place_of(plate);
        places.push_back(own.empty() ? first : own);
      }
      if (!first.empty()) {
        ReplaceArray(text, name, places);
      }
    }
    if (text != before) {
      changes_[std::string(kProjectSettings)] = std::move(text);
    }
  }
  const std::string name(kCustomLayers);
  XmlPart part(Exists(name) ? Read(name) : "<custom_gcodes_per_layer/>");
  while (part.root().remove_child("plate")) {
  }
  for (std::size_t i = 0; i < scene_.plates.size(); ++i) {
    const PlateFileDataPtr& data = scene_.plates[i].file_data;
    if (data != nullptr && !data->custom_layers.empty()) {
      const pugi::xml_node node = AppendText(part.root(), data->custom_layers, "plate");
      SetAttribute(node.child("plate_info"), "id", i + 1);
    }
  }
  if (!part.root().first_child()) {
    RemovePart(name);
  } else if (auto text = part.Changed()) {
    changes_[name] = std::move(text);
  }
}

void Updater::UpdatePlates(pugi::xml_node config) {
  std::vector<pugi::xml_node> nodes = PlaceNodes(config);
  std::uint32_t largest_number = 0;
  for (const pugi::xml_node node : nodes) {
    for (const pugi::xml_node copy : node.children("model_instance")) {
      const auto entry = copy.find_child_by_attribute("metadata", "key", "identify_id");
      largest_number = std::max(largest_number, entry.attribute("value").as_uint());
    }
  }
  struct Entry {
    std::size_t order = 0;  // Those that were there keep their order.
    pugi::xml_node node;
  };
  pugi::xml_document scratch;
  const pugi::xml_node holder = scratch.append_child("holder");
  std::vector<std::vector<Entry>> entries(nodes.size());
  for (std::size_t i = 0; i < targets_.size(); ++i) {
    const std::vector<Instance>& instances = targets_[i].object->instances;
    for (std::size_t j = 0; j < instances.size(); ++j) {
      const std::size_t plate = copies_[i][j].plate;
      if (plate >= nodes.size()) {
        continue;
      }
      const InstanceFileData* const data = instances[j].file_data.get();
      // Duplicates, and what comes from another project, get a new number.
      const std::optional<ProjectMatches::Copy>& match = matches_.copies[i][j];
      std::string& number = copies_[i][j].number;
      number = match ? index_.copies[match->object][match->index].number : std::string();
      const pugi::xml_node node =
          AppendText(holder, data != nullptr ? data->plate_entry : "", "model_instance");
      SetSetting(node, "object_id", std::to_string(targets_[i].key.second));
      SetSetting(node, "instance_id", std::to_string(j));
      std::size_t order = static_cast<std::size_t>(-1);
      if (!number.empty()) {
        std::size_t position = 0;
        for (const pugi::xml_node old : nodes[plate].children("model_instance")) {
          if (Setting(old, "identify_id") == number) {
            order = position;
          }
          ++position;
        }
      } else {
        number = std::to_string(++largest_number);
      }
      SetSetting(node, "identify_id", number);
      entries[plate].push_back({order, node});
    }
  }
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    std::ranges::stable_sort(entries[i], {}, &Entry::order);
    pugi::xml_node place = nodes[i].child("model_instance").previous_sibling();
    const bool had_any = !nodes[i].child("model_instance").empty();
    while (nodes[i].remove_child("model_instance")) {
    }
    if (!had_any) {
      place = nodes[i].last_child();
    }
    for (const Entry& entry : entries[i]) {
      place =
          place ? nodes[i].insert_copy_after(entry.node, place) : nodes[i].prepend_copy(entry.node);
    }
  }
  for (const std::size_t plate : changed_plates_) {
    if (plate >= nodes.size()) {
      continue;
    }
    const PlateFiles files = FilesOf(nodes[plate], plate);
    for (const std::string& name : files.slicing) {
      RemovePart(name);
    }
    for (const std::string& name : files.maps) {
      RemovePart(name);
    }
    for (const char* const key : {"gcode_file", "pattern_bbox_file", "top_file", "pick_file"}) {
      RemoveSetting(nodes[plate], key);
    }
    const std::vector<PicturedPart> parts = PartsOn(plate);
    if (parts.empty()) {
      RemoveSetting(nodes[plate], "thumbnail_file");
      RemoveSetting(nodes[plate], "thumbnail_no_light_file");
    }
    for (const auto& [name, size] : files.pictures) {
      if (parts.empty()) {
        RemovePart(name);
      } else if (Exists(name) || plates_[plate] != plate) {
        changes_[name] = ToPng(DrawPicture(parts, size), size);
      }
    }
  }
}

void Updater::UpdateAssembly(pugi::xml_node config) const {
  pugi::xml_node assembly = config.child("assemble");
  if (!assembly) {
    return;
  }
  // They keep their order.
  const auto key_of = [](const pugi::xml_node& node) {
    return std::array{node.attribute("object_id").as_int(), node.attribute("volume_id").as_int(-1),
                      node.attribute("instance_id").as_int(-1)};
  };
  std::map<std::array<int, 3>, std::size_t> order;
  for (const pugi::xml_node node : assembly.children("assemble_item")) {
    order.try_emplace(key_of(node), order.size());
  }
  // Bambu Studio refuses a project whose assembly has an object that doesn't exist. Those that have
  // no entry get a place of their own there.
  while (assembly.remove_child("assemble_item")) {
  }
  pugi::xml_document scratch;
  pugi::xml_node added = scratch.append_child("added");
  // Duplicates would be in the same place, so only the first one gets it.
  std::set<const void*> claimed;
  for (const Target& target : targets_) {
    const auto add = [&](const std::string& text) {
      pugi::xml_node node = AppendText(added, text, "assemble_item");
      SetAttribute(node, "object_id", target.key.second);
      return node;
    };
    const std::vector<Instance>& instances = target.object->instances;
    for (std::size_t i = 0; i < instances.size(); ++i) {
      const InstanceFileData* const data = instances[i].file_data.get();
      if (data != nullptr && !data->assembly.empty() && claimed.insert(data).second) {
        SetAttribute(add(data->assembly), "instance_id", i);
      }
    }
    if (HasOriginalShape(*target.object) && claimed.insert(target.object->file_data.get()).second) {
      for (const std::string& text : target.object->file_data->part_assembly) {
        add(text);
      }
    }
  }
  const auto place_of = [&](const pugi::xml_node& node) {
    const auto place = order.find(key_of(node));
    return place != order.end() ? place->second : order.size();
  };
  std::vector<pugi::xml_node> nodes(added.begin(), added.end());
  std::ranges::stable_sort(nodes, {}, place_of);
  for (const pugi::xml_node& node : nodes) {
    assembly.append_copy(node);
  }
}

void Updater::UpdateSliceInfo(const std::set<std::size_t>& plates) {
  if (plates.empty() || !Exists(kSliceInfo)) {
    return;
  }
  XmlPart part(Read(kSliceInfo));
  for (pugi::xml_node node = part.root().child("plate"); node;) {
    const pugi::xml_node next = node.next_sibling("plate");
    const auto entry = node.find_child_by_attribute("metadata", "key", "index");
    const std::size_t number = entry.attribute("value").as_uint();
    if (number > 0 && plates.contains(number - 1)) {
      part.root().remove_child(node);
    }
    node = next;
  }
  if (auto text = part.Changed()) {
    changes_[std::string(kSliceInfo)] = std::move(text);
  }
}

// Writes a package part that refers to objects by their place.
template <typename Parse, typename Format>
void Updater::UpdatePlaces(std::string_view name, std::string ObjectFileData::*entry, Parse parse,
                           Format format) {
  const std::string old_text = Exists(name) ? Read(name) : std::string();
  EntriesByPlace entries;
  std::set<const ObjectFileData*> claimed;
  for (std::size_t i = 0; i < targets_.size(); ++i) {
    const ObjectFileDataPtr& data = targets_[i].object->file_data;
    if (data == nullptr || (*data.*entry).empty() || !HasOriginalShape(*targets_[i].object)) {
      continue;
    }
    // A second copy isn't linked to the other parts of a cut object.
    if (entry == &ObjectFileData::cut && !claimed.insert(data.get()).second) {
      continue;
    }
    entries[i + 1] = *data.*entry;
  }
  const EntriesByPlace old_entries = parse(old_text);
  if (entries == old_entries) {
    return;
  }
  if (entries.empty()) {
    RemovePart(std::string(name));
  } else {
    changes_[std::string(name)] = format(entries, old_text);
  }
}

void Updater::UpdateOwnData() {
  OwnData own;
  if (!index_.has_settings) {
    own.plates = scene_.plates;
    own.bed = scene_.bed;
    if (scene_.has_palette) {
      own.palette = scene_.filaments;
    }
  }
  for (const Object& object : scene_.objects) {
    for (const Part& part : object.parts) {
      if (part.primitive) {
        own.primitives[meshes_.at(ProjectIndex::ShapeOf(part)).second] = {HashOf(*part.mesh),
                                                                          *part.primitive};
      }
      if (part.text) {
        own.texts[meshes_.at(ProjectIndex::ShapeOf(part)).second] = {HashOf(*part.mesh), part.text};
      }
      if (part.outline) {
        own.outlines[meshes_.at(ProjectIndex::ShapeOf(part)).second] = {HashOf(*part.mesh),
                                                                        part.outline};
      }
    }
  }
  own.dimensions =
      DimensionRecordsOf(scene_, [this](std::size_t i) { return targets_[i].key.second; });
  const std::string name(kOwnDataName);
  if (own.empty()) {
    RemovePart(name);
    return;
  }
  std::string text = ToJson(own);
  if (!Exists(name) || Read(name) != text) {
    changes_[name] = std::move(text);
  }
}

// The folder of a package part, with a slash at the end, or empty.
std::string FolderOf(const std::string& name) { return name.substr(0, name.rfind('/') + 1); }

void Updater::UpdateRelationships() {
  constexpr const char* kEmpty =
      R"(<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"/>)";
  const auto relationships_of = [](const std::string& name) {
    const std::string folder = FolderOf(name);
    return folder + "_rels/" + name.substr(folder.size()) + ".rels";
  };
  // What to add to each, as targets and their types.
  std::map<std::string, std::vector<std::pair<std::string, std::string>>> added;
  for (const std::string& name : new_models_) {
    added[relationships_of(index_.root_name)].emplace_back("/" + name, kModelRelationship);
  }
  if (const auto own = changes_.find(kOwnDataName);
      own != changes_.end() && own->second && !Exists(kOwnDataName)) {
    added["_rels/.rels"].emplace_back("/" + std::string(kOwnDataName), kOwnDataRelationship);
  }
  std::set<std::string> names;
  for (const std::string& name : package_.part_names()) {
    if (name.ends_with(".rels")) {
      names.insert(name);
    }
  }
  for (const auto& [name, targets] : added) {
    names.insert(name);
  }
  for (const std::string& name : names) {
    XmlPart part(Exists(name) ? Read(name) : kEmpty);
    pugi::xml_node root = part.root();
    // From "folder/_rels/x.rels" to "folder/".
    const std::string rels_folder = FolderOf(name);
    const std::string folder = rels_folder.substr(0, rels_folder.size() - 6);
    std::set<std::string> ids;
    for (pugi::xml_node node = root.first_child(); node;) {
      const pugi::xml_node next = node.next_sibling();
      const std::string target = node.attribute("Target").as_string();
      const auto change =
          changes_.find(target.starts_with('/') ? target.substr(1) : folder + target);
      if (change != changes_.end() && !change->second) {
        root.remove_child(node);
      } else {
        ids.insert(node.attribute("Id").as_string());
      }
      node = next;
    }
    if (const auto targets = added.find(name); targets != added.end()) {
      int number = 0;
      for (const auto& [target, type] : targets->second) {
        std::string id;
        do {
          id = "rel-" + std::to_string(++number);
        } while (!ids.insert(id).second);
        pugi::xml_node node = root.append_child("Relationship");
        node.append_attribute("Target") = target.c_str();
        node.append_attribute("Id") = id.c_str();
        node.append_attribute("Type") = type.c_str();
      }
    }
    if (!root.first_child() && Exists(name)) {
      RemovePart(name);
    } else if (auto text = part.Changed()) {
      changes_[name] = std::move(text);
    }
  }
}

void Updater::UpdateContentTypes() {
  // Every package must have it, but some don't.
  const bool is_missing = !Exists(kContentTypesName);
  XmlPart part(is_missing ? kEmptyContentTypes : Read(kContentTypesName));
  pugi::xml_node root = part.root();
  for (const auto& [name, contents] : changes_) {
    const std::string part_name = "/" + name;
    const pugi::xml_node exception =
        root.find_child_by_attribute("Override", "PartName", part_name.c_str());
    if (!contents) {
      root.remove_child(exception);
      continue;
    }
    const std::string extension = name.substr(name.rfind('.') + 1);
    if (exception || (Exists(name) && !is_missing) ||
        root.find_child_by_attribute("Default", "Extension", extension.c_str())) {
      continue;
    }
    // Elements with an extension come before those with a name.
    pugi::xml_node node = root.prepend_child("Default");
    node.append_attribute("Extension") = extension.c_str();
    node.append_attribute("ContentType") =
        extension == "model"  ? "application/vnd.ms-package.3dmanufacturing-3dmodel+xml"
        : extension == "rels" ? "application/vnd.openxmlformats-package.relationships+xml"
        : extension == "png"  ? "image/png"
        : extension == "xml"  ? "text/xml"
                              : "application/json";
  }
  if (auto text = part.Changed()) {
    changes_[kContentTypesName] = std::move(text);
  }
}

Package::Changes Updater::Run() {
  ReadRoot();
  PlanObjects();
  for (const std::vector<std::size_t>& plates : PlatesOf(scene_, index_)) {
    std::vector<ProjectIndex::Copy>& copies = copies_.emplace_back();
    for (const std::size_t plate : plates) {
      copies.push_back({plate, 0, {}});
    }
  }
  changed_plates_ = ChangedPlates(scene_, index_);
  plates_ = MatchPlates(scene_, index_);
  has_other_plates_ = scene_.plates.size() != index_.scene.plates.size();
  for (std::size_t i = 0; i < plates_.size(); ++i) {
    has_other_plates_ = has_other_plates_ || plates_[i] != i;
  }
  UpdateRoot();
  if (index_.has_settings) {
    UpdateSettings();
    UpdateSliceInfo(changed_plates_);
    UpdateFilamentColors();
    UpdatePlateNumbers();
    const auto elements = [](const EntriesByPlace& entries, const std::string&) {
      return ElementsToText(entries);
    };
    UpdatePlaces(kLayerHeights, &ObjectFileData::layer_heights, ParseLines, LinesToText);
    UpdatePlaces(kBrimEars, &ObjectFileData::brim_ears, ParseLines, LinesToText);
    UpdatePlaces(kLayerRanges, &ObjectFileData::layer_ranges, ParseElements, elements);
    UpdatePlaces(kCutInformation, &ObjectFileData::cut, ParseElements, elements);
  }
  UpdateOwnData();
  UpdateRelationships();
  UpdateContentTypes();
  return std::move(changes_);
}

ProjectIndexPtr Updater::NewIndex() {
  auto result = std::make_shared<ProjectIndex>();
  result->scene = scene_;
  result->scene.filaments = FilamentsOfFile();
  result->copies = std::move(copies_);
  result->root_name = index_.root_name;
  result->has_settings = index_.has_settings;
  result->meshes = std::move(meshes_);
  for (const Target& target : targets_) {
    result->objects.push_back(target.key);
  }
  result->components = index_.components;
  for (auto& [key, components] : components_) {
    result->components[key] = std::move(components);
  }
  result->largest_id = largest_id_;
  std::ranges::set_difference(index_.sliced_plates, changed_plates_,
                              std::inserter(result->sliced_plates, result->sliced_plates.end()));
  return result;
}

}  // namespace

std::variant<ProjectIndexPtr, SaveError> UpdateProject(const Scene& scene,
                                                       const ProjectIndex& index,
                                                       const std::filesystem::path& original,
                                                       const FileStamp& stamp,
                                                       const std::filesystem::path& destination) {
  try {
    const auto is_unchanged = [&] { return FileStamp::Of(original) == stamp; };
    if (!is_unchanged()) {
      return SaveError::kOriginalChanged;
    }
    std::variant<Package, PackageError> opened = Package::Open(original);
    if (!std::holds_alternative<Package>(opened)) {
      return SaveError::kCannotWrite;
    }
    auto& package = std::get<Package>(opened);
    const Scene written =
        index.has_settings ? WithHolesAfterParts(WithBedOfFile(scene, index)) : ForPlainFile(scene);
    Updater updater(written, index, package);
    const Package::Changes changes = updater.Run();
    ProjectIndexPtr new_index = updater.NewIndex();
    const std::optional<PackageError> error = package.WriteCopy(destination, changes, is_unchanged);
    if (error) {
      return *error == PackageError::kRefused ? SaveError::kOriginalChanged
                                              : SaveError::kCannotWrite;
    }
    return new_index;
  } catch (const SaveFailure& failure) {
    return failure.error();
  } catch (const std::bad_alloc&) {
    return SaveError::kOutOfMemory;
  } catch (const std::exception&) {
    return SaveError::kCannotWrite;
  }
}

}  // namespace mulciber
