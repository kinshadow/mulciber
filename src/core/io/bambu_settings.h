#ifndef MULCIBER_CORE_IO_BAMBU_SETTINGS_H_
#define MULCIBER_CORE_IO_BAMBU_SETTINGS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <pugixml.hpp>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/document/document.h"

namespace mulciber {

// The parts of a Bambu Studio project that describe objects and plates. See docs/file-formats.md.
inline constexpr std::string_view kModelSettings = "Metadata/model_settings.config";
inline constexpr std::string_view kProjectSettings = "Metadata/project_settings.config";
inline constexpr std::string_view kSliceInfo = "Metadata/slice_info.config";
// These refer to objects by their place in the list, counting from 1.
inline constexpr std::string_view kLayerHeights = "Metadata/layer_heights_profile.txt";
inline constexpr std::string_view kLayerRanges = "Metadata/layer_config_ranges.xml";
inline constexpr std::string_view kCustomLayers = "Metadata/custom_gcode_per_layer.xml";
// The order of filaments that slicing found, by plate.
inline constexpr std::string_view kFilamentSequence = "Metadata/filament_sequence.json";
inline constexpr std::string_view kBrimEars = "Metadata/brim_ear_points.txt";
inline constexpr std::string_view kCutInformation = "Metadata/cut_information.xml";

// The value of <metadata key="..." value="..."/> in `node`, or empty.
std::string_view Setting(const pugi::xml_node& node, const char* key);

// `node` as text, on one line.
std::string ToText(const pugi::xml_node& node);

std::string_view SubtypeOf(PartRole role);

// What model_settings.config says. Numbers of filaments and plates count from 1 there, and from 0
// here.
struct BambuSettings {
  struct Part {
    std::uint32_t id = 0;
    std::string name;
    PartRole role = PartRole::kNormal;
    std::optional<std::size_t> filament;
    std::string text;
  };
  struct Object {
    std::string name;
    std::optional<std::size_t> filament;
    std::vector<Part> parts;
    std::string text;                   // Without the parts.
    std::vector<std::string> assembly;  // Of single parts.

    // What fits the shape at `index` in the object, which has this ID, or null.
    const Part* Find(std::size_t index, std::uint32_t part_id) const;
  };
  struct Copy {
    std::optional<std::size_t> plate;
    std::string number;  // Its identify_id.
    std::string text;
    std::string assembly;
  };

  std::map<std::uint32_t, Object> objects;
  std::vector<Plate> plates;             // With their settings as file_data.
  std::vector<std::string> gcode_files;  // Of each plate. They may not exist.
  std::map<std::pair<std::uint32_t, std::size_t>, Copy> copies;  // By object and number.

  // Those whose G-code is among `part_names`.
  std::set<std::size_t> SlicedPlates(const std::vector<std::string>& part_names) const;
};

// Nothing if the text is damaged, or lists more plates than anyone needs.
std::optional<BambuSettings> ParseModelSettings(std::string_view text);

// Package parts that belong to a plate. The names may not exist in the package.
struct PlateFiles {
  std::vector<std::string> slicing;  // Results of slicing, with the G-code first.
  // Of the plate, as names and sizes in pixels.
  std::vector<std::pair<std::string, int>> pictures;
  std::vector<std::string> maps;  // Pictures that tell the printer where each object is.
};
// The settings that name such files.
inline constexpr std::array kPlateFileKeys = {"gcode_file",     "pattern_bbox_file",
                                              "top_file",       "pick_file",
                                              "thumbnail_file", "thumbnail_no_light_file"};
// `plate` is its element in kModelSettings, and `index` counts from 0.
PlateFiles FilesOf(const pugi::xml_node& plate, std::size_t index);

// The element of each plate in kCustomLayers, counting from 0.
std::map<std::size_t, std::string> ParseCustomLayers(std::string_view text);

// The entry of each object in one of the parts that go by place.
using EntriesByPlace = std::map<std::size_t, std::string>;

// For kLayerHeights and kBrimEars. Entries are lines without their start.
EntriesByPlace ParseLines(std::string_view text);
// `old_text` is what the part had until now, whose first line may say its version.
std::string LinesToText(const EntriesByPlace& entries, std::string_view old_text);

// For kLayerRanges and kCutInformation. Entries are elements.
EntriesByPlace ParseElements(std::string_view text);
std::string ElementsToText(const EntriesByPlace& entries);

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_BAMBU_SETTINGS_H_
