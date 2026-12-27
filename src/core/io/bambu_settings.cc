#include "core/io/bambu_settings.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <memory>
#include <sstream>
#include <system_error>

namespace mulciber {
namespace {

constexpr std::array<std::pair<std::string_view, PartRole>, 5> kSubtypes = {
    {{"normal_part", PartRole::kNormal},
     {"negative_part", PartRole::kNegative},
     {"modifier_part", PartRole::kModifier},
     {"support_blocker", PartRole::kSupportBlocker},
     {"support_enforcer", PartRole::kSupportEnforcer}}};

constexpr std::string_view kLineStart = "object_id=";

template <typename Number>
std::optional<Number> ToNumber(std::string_view text) {
  Number value{};
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  return error == std::errc() && end == text.data() + text.size() ? std::optional(value)
                                                                  : std::nullopt;
}

std::optional<std::size_t> FilamentSetting(const pugi::xml_node& node) {
  // 0 means that the slicer decides.
  const auto number = ToNumber<std::size_t>(Setting(node, "extruder"));
  return number && *number > 0 ? std::optional(*number - 1) : std::nullopt;
}

PartRole RoleFor(std::string_view subtype) {
  for (const auto& [name, role] : kSubtypes) {
    if (name == subtype) {
      return role;
    }
  }
  return PartRole::kNormal;
}

// Calls `function` with each line that isn't empty.
template <typename Function>
void ForEachLine(std::string_view text, Function function) {
  while (!text.empty()) {
    const std::size_t end = std::min(text.find('\n'), text.size());
    std::string_view line = text.substr(0, end);
    text.remove_prefix(std::min(end + 1, text.size()));
    if (line.ends_with('\r')) {
      line.remove_suffix(1);
    }
    if (!line.empty()) {
      function(line);
    }
  }
}

}  // namespace

std::string_view Setting(const pugi::xml_node& node, const char* key) {
  return node.find_child_by_attribute("metadata", "key", key).attribute("value").as_string();
}

std::string ToText(const pugi::xml_node& node) {
  std::ostringstream out;
  node.print(out, "", pugi::format_raw);
  return std::move(out).str();
}

std::string_view SubtypeOf(PartRole role) {
  return std::ranges::find(kSubtypes, role, &std::pair<std::string_view, PartRole>::second)->first;
}

const BambuSettings::Part* BambuSettings::Object::Find(std::size_t index,
                                                       std::uint32_t part_id) const {
  if (index < parts.size() && parts[index].id == part_id) {
    return &parts[index];
  }
  const auto found = std::ranges::find(parts, part_id, &Part::id);
  return found != parts.end() ? &*found : nullptr;
}

std::set<std::size_t> BambuSettings::SlicedPlates(
    const std::vector<std::string>& part_names) const {
  std::set<std::size_t> result;
  for (std::size_t i = 0; i < gcode_files.size(); ++i) {
    if (std::ranges::find(part_names, gcode_files[i]) != part_names.end()) {
      result.insert(i);
    }
  }
  return result;
}

std::optional<BambuSettings> ParseModelSettings(std::string_view text) {
  constexpr std::size_t kMaxPlates = 1'000;
  BambuSettings result;
  pugi::xml_document document;
  if (!document.load_buffer(text.data(), text.size())) {
    return std::nullopt;
  }
  const pugi::xml_node config = document.child("config");
  for (pugi::xml_node node : config.children("object")) {
    BambuSettings::Object& object = result.objects[node.attribute("id").as_uint()];
    object.name = Setting(node, "name");
    object.filament = FilamentSetting(node);
    object.parts.clear();
    for (const pugi::xml_node part : node.children("part")) {
      object.parts.push_back({part.attribute("id").as_uint(), std::string(Setting(part, "name")),
                              RoleFor(part.attribute("subtype").as_string()), FilamentSetting(part),
                              ToText(part)});
    }
    while (node.remove_child("part")) {
    }
    object.text = ToText(node);
  }
  for (pugi::xml_node node : config.children("plate")) {
    const std::size_t index = result.plates.size();
    if (index == kMaxPlates) {
      return std::nullopt;
    }
    const std::string name(Setting(node, "plater_name"));
    result.gcode_files.push_back(FilesOf(node, index).slicing.front());
    for (const pugi::xml_node copy : node.children("model_instance")) {
      const auto object = ToNumber<std::uint32_t>(Setting(copy, "object_id"));
      const auto number = ToNumber<std::size_t>(Setting(copy, "instance_id"));
      if (object && number) {
        BambuSettings::Copy& entry = result.copies[{*object, *number}];
        entry.plate = index;
        entry.number = Setting(copy, "identify_id");
        entry.text = ToText(copy);
      }
    }
    while (node.remove_child("model_instance")) {
    }
    for (const char* const key : kPlateFileKeys) {
      node.remove_child(node.find_child_by_attribute("metadata", "key", key));
    }
    PlateFileData data;
    data.settings = ToText(node);
    result.plates.push_back({name, std::make_shared<const PlateFileData>(std::move(data))});
  }
  for (const pugi::xml_node item : config.child("assemble").children("assemble_item")) {
    const std::uint32_t object = item.attribute("object_id").as_uint();
    if (item.attribute("volume_id")) {
      result.objects[object].assembly.push_back(ToText(item));
    } else {
      result.copies[{object, item.attribute("instance_id").as_uint()}].assembly = ToText(item);
    }
  }
  return result;
}

PlateFiles FilesOf(const pugi::xml_node& plate, std::size_t index) {
  const std::string number = std::to_string(index + 1);
  const auto name = [&plate](const char* key, const std::string& otherwise) {
    const std::string_view value = Setting(plate, key);
    return value.empty() ? otherwise
                         : std::string(value.starts_with('/') ? value.substr(1) : value);
  };
  const std::string gcode = name("gcode_file", "Metadata/plate_" + number + ".gcode");
  return {{gcode, gcode + ".md5", name("pattern_bbox_file", "Metadata/plate_" + number + ".json")},
          {{name("thumbnail_file", "Metadata/plate_" + number + ".png"), 512},
           {"Metadata/plate_" + number + "_small.png", 128},
           {name("thumbnail_no_light_file", "Metadata/plate_no_light_" + number + ".png"), 512}},
          {name("top_file", "Metadata/top_" + number + ".png"),
           name("pick_file", "Metadata/pick_" + number + ".png")}};
}

std::map<std::size_t, std::string> ParseCustomLayers(std::string_view text) {
  std::map<std::size_t, std::string> result;
  pugi::xml_document document;
  document.load_buffer(text.data(), text.size());
  for (const pugi::xml_node node : document.document_element().children("plate")) {
    if (const unsigned int id = node.child("plate_info").attribute("id").as_uint(); id > 0) {
      result.insert_or_assign(id - 1, ToText(node));
    }
  }
  return result;
}

EntriesByPlace ParseLines(std::string_view text) {
  EntriesByPlace result;
  ForEachLine(text, [&result](std::string_view line) {
    const std::size_t separator = line.find('|');
    if (line.starts_with(kLineStart) && separator != std::string_view::npos) {
      const auto place =
          ToNumber<std::size_t>(line.substr(kLineStart.size(), separator - kLineStart.size()));
      if (place) {
        result[*place] = line.substr(separator + 1);
      }
    }
  });
  return result;
}

std::string LinesToText(const EntriesByPlace& entries, std::string_view old_text) {
  std::string result;
  ForEachLine(old_text, [&result](std::string_view line) {
    if (result.empty() && !line.starts_with(kLineStart)) {
      result = std::string(line) + "\n";
    }
  });
  for (const auto& [place, entry] : entries) {
    result += std::string(kLineStart) + std::to_string(place) + "|" + entry + "\n";
  }
  return result;
}

EntriesByPlace ParseElements(std::string_view text) {
  EntriesByPlace result;
  pugi::xml_document document;
  if (document.load_buffer(text.data(), text.size())) {
    for (const pugi::xml_node node : document.child("objects").children("object")) {
      result[node.attribute("id").as_uint()] = ToText(node);
    }
  }
  return result;
}

std::string ElementsToText(const EntriesByPlace& entries) {
  pugi::xml_document document;
  pugi::xml_node objects = document.append_child("objects");
  for (const auto& [place, entry] : entries) {
    objects.append_buffer(entry.data(), entry.size());
    objects.last_child().attribute("id").set_value(std::to_string(place).c_str());
  }
  std::ostringstream out;
  document.save(out, " ", pugi::format_default, pugi::encoding_utf8);
  return std::move(out).str();
}

}  // namespace mulciber
