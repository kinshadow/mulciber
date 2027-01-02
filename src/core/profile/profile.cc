#include "core/profile/profile.h"

#include <fast_float/fast_float.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <locale>
#include <map>
#include <optional>
#include <pugixml.hpp>
#include <sstream>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

#include "core/io/replacement_file.h"
#include "core/profile/command_line.h"

namespace mulciber {
namespace {

namespace fs = std::filesystem;

constexpr const char* kFileName = "profile.xml";
constexpr const char* kRoot = "mulciberProfile";
constexpr std::uintmax_t kMaxFileBytes = 16 << 20;

// The words for the values of an enumeration, in its order.
constexpr std::array<const char*, 3> NamesOf(Appearance) { return {"system", "light", "dark"}; }
constexpr std::array<const char*, 2> NamesOf(LengthUnit) { return {"mm", "in"}; }
constexpr std::array<const char*, 4> NamesOf(ViewStyle) {
  return {"shaded", "edges", "wireframe", "xray"};
}
constexpr std::array<const char*, 2> NamesOf(Shading) { return {"flat", "smooth"}; }
constexpr std::array<const char*, 2> NamesOf(Projection) { return {"perspective", "orthographic"}; }
constexpr std::array<const char*, 2> NamesOf(ViewMode) { return {"preview", "design"}; }
constexpr std::array<const char*, 2> NamesOf(GroundOrigin) { return {"corner", "middle"}; }
constexpr std::array<const char*, 3> NamesOf(CutSurfaces) {
  return {"object", "cutter", "filament"};
}
constexpr std::array<const char*, 3> NamesOf(OrbitCenter) {
  return {"selection-then-pointer", "pointer", "view"};
}
constexpr std::array<const char*, 3> NamesOf(CheckForUpdates) { return {"ask", "no", "yes"}; }
constexpr std::array<const char*, 2> NamesOf(UpdateChannel) { return {"stable", "preview"}; }
constexpr std::array<const char*, 3> NamesOf(SlicerFile) { return {"project", "3mf", "stl"}; }
constexpr std::array<const char*, 3> NamesOf(ScrollMeans) {
  return {"detect", "wheel", "trackpad"};
}

// Calls `visit` with the element, the attribute, and a function that finds the value in Settings,
// for everything except the inputs, the plugins, the commands of slicers and the sizes of plates.
// This is the only list of them.
template <typename Visit>
void ForEachSetting(const Visit& visit) {
  visit({"general"}, "appearance", [](auto& s) -> auto& { return s.appearance; });
  visit({"general"}, "units", [](auto& s) -> auto& { return s.units; });
  visit({"view"}, "showFaults", [](auto& s) -> auto& { return s.show_faults; });
  visit({"view"}, "showDimensions", [](auto& s) -> auto& { return s.show_dimensions; });
  visit({"view"}, "showCube", [](auto& s) -> auto& { return s.show_cube; });
  visit({"view"}, "showToolNames", [](auto& s) -> auto& { return s.show_tool_names; });
  visit({"view"}, "showTooltips", [](auto& s) -> auto& { return s.show_tooltips; });
  visit({"view"}, "listWidth", [](auto& s) -> auto& { return s.list_width; });
  visit({"view"}, "style", [](auto& s) -> auto& { return s.view_style; });
  visit({"view"}, "shading", [](auto& s) -> auto& { return s.shading; });
  visit({"view"}, "projection", [](auto& s) -> auto& { return s.projection; });
  visit({"view"}, "mode", [](auto& s) -> auto& { return s.view_mode; });
  visit({"view"}, "overhangAngle", [](auto& s) -> auto& { return s.overhang_angle; });
  visit({"view"}, "thinWall", [](auto& s) -> auto& { return s.thin_wall; });
  visit({"undo"}, "memoryMiB", [](auto& s) -> auto& { return s.undo_memory_mib; });
  visit({"repair"}, "memoryLimitMiB", [](auto& s) -> auto& { return s.repair.memory_limit; });
  visit({"repair"}, "warnAboutMemory", [](auto& s) -> auto& { return s.repair.warn_about_memory; });
  visit({"repair"}, "showProgress", [](auto& s) -> auto& { return s.repair.show_progress; });
  visit({"cutting"}, "keepPainting", [](auto& s) -> auto& { return s.cutting.keeps_painting; });
  visit({"cutting"}, "newSurfaces", [](auto& s) -> auto& { return s.cutting.surfaces; });
  visit({"cutting"}, "filament", [](auto& s) -> auto& { return s.cutting.filament; });
  visit({"colors"}, "list", [](auto& s) -> auto& { return s.colors; });
  for (std::size_t i = 0; i < kViewColorCount; ++i) {
    visit({"colors", "light"}, kViewColorIds.at(i),
          [i](auto& s) -> auto& { return s.view_colors.light.at(i); });
    visit({"colors", "dark"}, kViewColorIds.at(i),
          [i](auto& s) -> auto& { return s.view_colors.dark.at(i); });
  }
  visit({"snapping"}, "distance", [](auto& s) -> auto& { return s.snap_distance_mm; });
  visit({"snapping"}, "angle", [](auto& s) -> auto& { return s.snap_angle_degrees; });
  visit({"snapping"}, "toGrid", [](auto& s) -> auto& { return s.snaps_to_grid; });
  visit({"snapping"}, "toObjects", [](auto& s) -> auto& { return s.snaps_to_objects; });
  visit({"screwHoles"}, "allowance", [](auto& s) -> auto& { return s.hole_allowance; });
  visit({"plates"}, "margin", [](auto& s) -> auto& { return s.plates.margin; });
  visit({"plates"}, "gap", [](auto& s) -> auto& { return s.plates.gap; });
  visit({"plates"}, "addPlates", [](auto& s) -> auto& { return s.plates.add_plates; });
  visit({"plates"}, "showGrid", [](auto& s) -> auto& { return s.plates.show_grid; });
  visit({"plates"}, "gridStep", [](auto& s) -> auto& { return s.plates.grid_step; });
  visit({"plates"}, "showNames", [](auto& s) -> auto& { return s.plates.show_names; });
  visit({"plates"}, "showSize", [](auto& s) -> auto& { return s.plates.show_size; });
  visit({"plates"}, "showHeight", [](auto& s) -> auto& { return s.plates.show_height; });
  visit({"plates"}, "color", [](auto& s) -> auto& { return s.plates.color; });
  visit({"ground"}, "showGrid", [](auto& s) -> auto& { return s.ground.show_grid; });
  visit({"ground"}, "showAxes", [](auto& s) -> auto& { return s.ground.show_axes; });
  visit({"ground"}, "showLabels", [](auto& s) -> auto& { return s.ground.show_labels; });
  visit({"ground"}, "showOrigin", [](auto& s) -> auto& { return s.ground.show_origin; });
  visit({"ground"}, "step", [](auto& s) -> auto& { return s.ground.step; });
  visit({"ground"}, "showFrontGrid", [](auto& s) -> auto& { return s.ground.show_front_grid; });
  visit({"ground"}, "showSideGrid", [](auto& s) -> auto& { return s.ground.show_side_grid; });
  visit({"ground"}, "origin", [](auto& s) -> auto& { return s.ground.origin; });
  visit({"controls", "orbit"}, "center", [](auto& s) -> auto& { return s.controls.orbit_center; });
  visit({"controls", "orbit"}, "speed", [](auto& s) -> auto& { return s.controls.orbit_speed; });
  visit({"controls", "orbit"}, "reverseHorizontal",
        [](auto& s) -> auto& { return s.controls.reverse_orbit_horizontal; });
  visit({"controls", "orbit"}, "reverseVertical",
        [](auto& s) -> auto& { return s.controls.reverse_orbit_vertical; });
  visit({"controls", "pan"}, "speed", [](auto& s) -> auto& { return s.controls.pan_speed; });
  visit({"controls", "pan"}, "reverse", [](auto& s) -> auto& { return s.controls.reverse_pan; });
  visit({"controls", "zoom"}, "speed", [](auto& s) -> auto& { return s.controls.zoom_speed; });
  visit({"controls", "zoom"}, "reverse", [](auto& s) -> auto& { return s.controls.reverse_zoom; });
  visit({"controls", "scrolling"}, "means",
        [](auto& s) -> auto& { return s.controls.scroll_means; });
  visit({"updates"}, "check", [](auto& s) -> auto& { return s.updates.check; });
  visit({"updates"}, "channel", [](auto& s) -> auto& { return s.updates.channel; });
  visit({"updates"}, "download", [](auto& s) -> auto& { return s.updates.download; });
  visit({"updates"}, "skip", [](auto& s) -> auto& { return s.updates.skipped_version; });
  visit({"slicer"}, "use", [](auto& s) -> auto& { return s.slicer.use; });
  visit({"slicer"}, "name", [](auto& s) -> auto& { return s.slicer.own_name; });
}

using ElementPath = std::initializer_list<const char*>;

bool Parse(std::string_view text, bool& value) {
  if (text != "true" && text != "false") {
    return false;
  }
  value = text == "true";
  return true;
}

// The only text so far is the number of a version.
bool Parse(std::string_view text, std::string& value) {
  constexpr std::size_t kMaxLength = 20;
  if (text.size() > kMaxLength || text.find_first_not_of("0123456789.") != std::string_view::npos) {
    return false;
  }
  value = text;
  return true;
}

bool ParseWhole(std::string_view text, int minimum, int maximum, int& value) {
  int number = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
  if (error != std::errc() || end != text.data() + text.size() || number < minimum ||
      number > maximum) {
    return false;
  }
  value = number;
  return true;
}

// The only plain whole number so far is the memory for undo.
bool Parse(std::string_view text, int& value) {
  return ParseWhole(text, kMinimumUndoMemory, kMaximumUndoMemory, value);
}

bool Parse(std::string_view text, RepairMemory& memory) {
  return ParseWhole(text, 0, 0, memory.mib) ||
         ParseWhole(text, kMinimumRepairMemory, kMaximumRepairMemory, memory.mib);
}

bool Parse(std::string_view text, ListWidth& width) {
  return ParseWhole(text, 0, 0, width.pixels) ||
         ParseWhole(text, kMinimumListWidth, kMaximumListWidth, width.pixels);
}

bool Parse(std::string_view text, FilamentNumber& filament) {
  return ParseWhole(text, 1, kMaximumFilament, filament.number);
}

bool ParseNumber(std::string_view text, double minimum, double maximum, double& value) {
  double number = 0;
  const auto [end, error] = fast_float::from_chars(text.data(), text.data() + text.size(), number);
  if (error != std::errc() || end != text.data() + text.size() || !(number >= minimum) ||
      number > maximum) {
    return false;
  }
  value = number;
  return true;
}

// All plain numbers so far are speeds.
bool Parse(std::string_view text, double& value) {
  return ParseNumber(text, kMinimumSpeed, kMaximumSpeed, value);
}

bool Parse(std::string_view text, HoleAllowance& allowance) {
  return ParseNumber(text, 0, kMaximumHoleAllowance, allowance.value);
}

bool Parse(std::string_view text, OverhangAngle& angle) {
  return ParseNumber(text, kMinimumOverhangAngle, kMaximumOverhangAngle, angle.degrees);
}

bool Parse(std::string_view text, ThinWall& wall) {
  return ParseNumber(text, kMinimumThinWall, kMaximumThinWall, wall.mm);
}

bool Parse(std::string_view text, SnapStep& step) {
  return ParseNumber(text, 0, kMaximumSnapStep, step.value);
}

bool Parse(std::string_view text, PlateDistance& distance) {
  return ParseNumber(text, 0, kMaximumPlateDistance, distance.mm);
}

bool Parse(std::string_view text, GridStep& step) {
  return ParseNumber(text, kMinimumGridStep, kMaximumGridStep, step.mm);
}

bool Parse(std::string_view text, GroundStep& step) {
  return ParseNumber(text, 0, 0, step.mm) ||
         ParseNumber(text, kMinimumGroundStep, kMaximumGroundStep, step.mm);
}

// Also for the names of attributes, so nothing else can be in one.
bool IsPlainId(std::string_view text) {
  constexpr std::size_t kMaxLength = 64;
  return !text.empty() && text.size() <= kMaxLength && text.front() >= 'a' && text.front() <= 'z' &&
         std::ranges::all_of(text, [](char c) {
           return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
         });
}

// One that a later version knows is good too.
bool Parse(std::string_view text, SlicerId& id) {
  if (!text.empty() && !IsPlainId(text)) {
    return false;
  }
  id.text = text;
  return true;
}

bool Parse(std::string_view text, SlicerName& name) {
  constexpr std::size_t kMaxLength = 200;
  if (text.size() > kMaxLength) {
    return false;
  }
  name.text = text;
  return true;
}

bool Parse(std::string_view text, CustomColor& color) {
  if (!text.empty() &&
      (text.size() != 7 || text[0] != '#' ||
       text.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string_view::npos)) {
    return false;
  }
  color.text = text;
  return true;
}

// With spaces between them.
bool Parse(std::string_view text, ColorList& list) {
  std::vector<std::string> colors;
  while (!text.empty()) {
    const std::size_t end = std::min(text.find(' '), text.size());
    CustomColor color;
    if (end == 0 || colors.size() == kMaximumColors || !Parse(text.substr(0, end), color)) {
      return false;
    }
    colors.push_back(std::move(color.text));
    text.remove_prefix(std::min(end + 1, text.size()));
  }
  list.colors = std::move(colors);
  return true;
}

template <typename Enum>
bool Parse(std::string_view text, Enum& value) {
  const auto names = NamesOf(value);
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (text == names[i]) {
      value = static_cast<Enum>(i);
      return true;
    }
  }
  return false;
}

std::string ToText(bool value) { return value ? "true" : "false"; }

std::string ToText(const std::string& value) { return value; }

std::string ToText(int value) { return std::to_string(value); }

std::string ToText(double value) {
  std::ostringstream out;
  // With a decimal point in every language.
  out.imbue(std::locale::classic());
  out.precision(15);
  out << value;
  return out.str();
}

std::string ToText(const HoleAllowance& allowance) { return ToText(allowance.value); }
std::string ToText(const OverhangAngle& angle) { return ToText(angle.degrees); }
std::string ToText(const ThinWall& wall) { return ToText(wall.mm); }
std::string ToText(const SnapStep& step) { return ToText(step.value); }

std::string ToText(const PlateDistance& distance) { return ToText(distance.mm); }

std::string ToText(const SlicerId& id) { return id.text; }
std::string ToText(const SlicerName& name) { return name.text; }

std::string ToText(const GridStep& step) { return ToText(step.mm); }

std::string ToText(const GroundStep& step) { return ToText(step.mm); }

std::string ToText(const CustomColor& color) { return color.text; }

std::string ToText(const ColorList& list) {
  std::string result;
  for (const std::string& color : list.colors) {
    result += (result.empty() ? "" : " ") + color;
  }
  return result;
}

std::string ToText(const FilamentNumber& filament) { return ToText(filament.number); }

std::string ToText(const RepairMemory& memory) { return ToText(memory.mib); }
std::string ToText(const ListWidth& width) { return ToText(width.pixels); }

template <typename Enum>
std::string ToText(Enum value) {
  return NamesOf(value)[static_cast<std::size_t>(value)];
}

// An ID or an extension.
bool IsName(std::string_view text) {
  constexpr std::size_t kMaxLength = 200;
  return !text.empty() && text.size() <= kMaxLength &&
         std::ranges::all_of(text, [](char c) { return static_cast<unsigned char>(c) > ' '; });
}

bool ParseEntry(std::string_view text, bool& value) { return Parse(text, value); }

bool ParseEntry(std::string_view text, std::string& value) {
  value = text;
  return IsName(text);
}

// Calls `visit` with the element, the attributes with the key and the value, and a function that
// finds the map in PluginSettings.
template <typename Visit>
void ForEachPluginMap(const Visit& visit) {
  visit("plugin", "id", "enabled", [](auto& p) -> auto& { return p.enabled; });
  visit("open", "extension", "plugin", [](auto& p) -> auto& { return p.to_open; });
  visit("export", "extension", "plugin", [](auto& p) -> auto& { return p.to_export; });
}

// The attributes of a plate with its numbers.
constexpr std::array<std::pair<const char*, double Bed::*>, 3> kBedSizes = {
    {{"width", &Bed::width_mm}, {"depth", &Bed::depth_mm}, {"height", &Bed::height_mm}}};

// Nothing if it isn't a plate that a printer could have.
std::optional<Bed> ReadBed(const pugi::xml_node& node) {
  constexpr double kMost = 1e5;
  Bed bed;
  for (const auto& [name, member] : kBedSizes) {
    if (!ParseNumber(node.attribute(name).value(), 0, kMost, bed.*member)) {
      return std::nullopt;
    }
  }
  if (const pugi::xml_attribute round = node.attribute("round");
      round && !Parse(round.value(), bed.is_round)) {
    return std::nullopt;
  }
  for (const pugi::xml_node area : node.children("blocked")) {
    Vec3d corner;
    Vec3d size;
    if (!ParseNumber(area.attribute("left").value(), 0, kMost, corner.x) ||
        !ParseNumber(area.attribute("front").value(), 0, kMost, corner.y) ||
        !ParseNumber(area.attribute("width").value(), 0, kMost, size.x) ||
        !ParseNumber(area.attribute("depth").value(), 0, kMost, size.y)) {
      return std::nullopt;
    }
    bed.blocked.push_back({corner, corner + size});
  }
  return IsUsable(bed) ? std::optional(std::move(bed)) : std::nullopt;
}

void WriteBed(pugi::xml_node node, const Bed& bed) {
  const auto set = [](pugi::xml_node target, const char* name, const std::string& value) {
    const pugi::xml_attribute old = target.attribute(name);
    pugi::xml_attribute attribute = old ? old : target.append_attribute(name);
    attribute.set_value(value.c_str());
  };
  for (const auto& [name, member] : kBedSizes) {
    set(node, name, ToText(bed.*member));
  }
  set(node, "round", ToText(bed.is_round));
  while (node.remove_child("blocked")) {
  }
  for (const Bounds& area : bed.blocked) {
    const pugi::xml_node child = node.append_child("blocked");
    set(child, "left", ToText(area.minimum.x));
    set(child, "front", ToText(area.minimum.y));
    set(child, "width", ToText(area.size().x));
    set(child, "depth", ToText(area.size().y));
  }
}

// For telling the user.
std::vector<std::string> InShort(const Bed& bed) {
  std::vector<std::string> result = {ToText(bed.width_mm) + " × " + ToText(bed.depth_mm) + " × " +
                                     ToText(bed.height_mm) + " mm"};
  if (bed.is_round) {
    result.emplace_back("round");
  }
  if (!bed.blocked.empty()) {
    result.emplace_back("blocked");
  }
  return result;
}

// A name that the user may give to a plate or a script.
bool IsOwnName(std::string_view text) {
  constexpr std::size_t kMaxLength = 200;
  return !text.empty() && text.size() <= kMaxLength;
}

void ReadBeds(const pugi::xml_node& root, Profile& result) {
  const pugi::xml_node plates = root.child("plates");
  if (const pugi::xml_node node = plates.child("default")) {
    if (const auto bed = ReadBed(node)) {
      result.settings.plates.default_bed = *bed;
    } else {
      result.notes.push_back({"plates/default", {}});
    }
  }
  for (const pugi::xml_node node : plates.children("plate")) {
    const std::string name = node.attribute("name").value();
    if (const auto bed = ReadBed(node); bed && IsOwnName(name)) {
      result.settings.plates.own_beds.insert_or_assign(name, *bed);
    } else {
      result.notes.push_back({"plates/plate", name});
    }
  }
}

// Nothing if any of it is wrong, since a part of a script may do harm.
std::optional<RepairScript> ReadScript(const pugi::xml_node& node) {
  RepairScript script;
  for (const pugi::xml_node child : node.children("step")) {
    RepairStep step;
    for (const pugi::xml_attribute attribute : child.attributes()) {
      const std::string name = attribute.name();
      double number = 0;
      if (name == "operation") {
        step.operation = attribute.value();
        continue;
      }
      constexpr double kMost = 1e9;
      if (!IsPlainId(name) || !ParseNumber(attribute.value(), -kMost, kMost, number)) {
        return std::nullopt;
      }
      if (name == "version") {
        step.version = static_cast<int>(number);
      } else {
        step.settings.insert_or_assign(name, number);
      }
    }
    if (!IsPlainId(step.operation) || script.size() == kMaximumRepairSteps) {
      return std::nullopt;
    }
    script.push_back(std::move(step));
  }
  return script.empty() ? std::nullopt : std::optional(std::move(script));
}

void WriteScript(pugi::xml_node node, const RepairScript& script) {
  while (node.remove_child("step")) {
  }
  for (const RepairStep& step : script) {
    pugi::xml_node child = node.append_child("step");
    child.append_attribute("operation").set_value(step.operation.c_str());
    if (step.version > 0) {
      child.append_attribute("version").set_value(step.version);
    }
    for (const auto& [name, number] : step.settings) {
      child.append_attribute(name.c_str()).set_value(ToText(number).c_str());
    }
  }
}

// For telling the user.
std::vector<std::string> InShort(const RepairScript& script) {
  std::vector<std::string> result;
  for (const RepairStep& step : script) {
    std::string text = step.operation;
    for (const auto& [name, number] : step.settings) {
      text += " " + name + "=" + ToText(number);
    }
    result.push_back(std::move(text));
  }
  return result;
}

void ReadScripts(const pugi::xml_node& root, Profile& result) {
  for (const pugi::xml_node node : root.child("repair").children("script")) {
    const std::string name = node.attribute("name").value();
    if (const auto script = ReadScript(node); script && IsOwnName(name)) {
      result.settings.repair.scripts.insert_or_assign(name, *script);
    } else {
      result.notes.push_back({"repair/script", name});
    }
  }
}

pugi::xml_node ChildOrNew(pugi::xml_node parent, const char* name) {
  const pugi::xml_node child = parent.child(name);
  return child ? child : parent.append_child(name);
}

using SlicerCommands = decltype(SlicerSettings::commands);

void ReadSlicers(const pugi::xml_node& root, Profile& result) {
  const pugi::xml_node slicers = root.child("slicer");
  // Until 0.2.0, only the program could be chosen.
  for (const pugi::xml_node node : slicers.children("path")) {
    const std::string system = node.attribute("os").value();
    if (const std::string text = node.text().get(); !system.empty() && !text.empty()) {
      result.settings.slicer.commands.insert_or_assign({system, kOwnSlicer},
                                                       SlicerCommand{CommandLineFor(text)});
    }
  }
  for (const pugi::xml_node node : slicers.children("command")) {
    const std::string system = node.attribute("os").value();
    const std::string slicer = node.attribute("slicer").value();
    SlicerCommand command{node.text().get()};
    if (const pugi::xml_attribute send = node.attribute("send")) {
      SlicerFile file{};
      if (Parse(std::string_view(send.value()), file)) {
        command.file = file;
      } else {
        result.notes.push_back({"slicer/command send", send.value()});
      }
    }
    if (!IsPlainId(system) || !IsPlainId(slicer)) {
      result.notes.push_back({"slicer/command", std::string(system).append(" ").append(slicer)});
    } else if (command != SlicerCommand{}) {
      result.settings.slicer.commands.insert_or_assign({system, slicer}, command);
    }
  }
}

void WriteSlicers(pugi::xml_node root, const SlicerCommands& before, const SlicerCommands& after) {
  const auto node_of = [&root](const SlicerCommands::key_type& key) {
    return root.child("slicer").find_child([&key](const pugi::xml_node& node) {
      return std::string_view(node.name()) == "command" &&
             key.first == node.attribute("os").value() &&
             key.second == node.attribute("slicer").value();
    });
  };
  const auto remove = [&](const SlicerCommands::key_type& key) {
    pugi::xml_node slicers = root.child("slicer");
    slicers.remove_child(node_of(key));
    if (key.second == kOwnSlicer) {
      slicers.remove_child(slicers.find_child_by_attribute("path", "os", key.first.c_str()));
    }
  };
  for (const auto& [key, command] : before) {
    if (!after.contains(key)) {
      remove(key);
    }
  }
  for (const auto& [key, command] : after) {
    const auto old = before.find(key);
    if (old != before.end() && old->second == command) {
      continue;
    }
    remove(key);
    pugi::xml_node node = ChildOrNew(root, "slicer").append_child("command");
    node.append_attribute("os").set_value(key.first.c_str());
    node.append_attribute("slicer").set_value(key.second.c_str());
    if (command.file) {
      node.append_attribute("send").set_value(ToText(*command.file).c_str());
    }
    if (!command.line.empty()) {
      node.text().set(command.line.c_str());
    }
  }
}

// What the document has, and otherwise what `defaults` has.
Profile ReadSettings(const pugi::xml_document& document, const Settings& defaults = {}) {
  Profile result;
  result.settings = defaults;
  const pugi::xml_node root = document.child(kRoot);
  ForEachSetting([&](ElementPath path, const char* name, const auto& find) {
    pugi::xml_node node = root;
    std::string place;
    for (const char* element : path) {
      node = node.child(element);
      place += (place.empty() ? "" : "/") + std::string(element);
    }
    const pugi::xml_attribute attribute = node.attribute(name);
    if (attribute && !Parse(attribute.value(), find(result.settings))) {
      result.notes.push_back({place + " " + name, attribute.value()});
    }
  });
  for (const pugi::xml_node action : root.child("controls").children("action")) {
    const std::string id = action.attribute("id").value();
    std::vector<std::string>& inputs = result.settings.controls.inputs[id];
    inputs.clear();
    for (const pugi::xml_node input : action.children("input")) {
      if (auto normalized = NormalizeInput(input.text().get())) {
        inputs.push_back(*std::move(normalized));
      } else {
        result.notes.push_back({"controls/action " + id, input.text().get()});
      }
    }
    // Something was meant to be here, so this isn't the same as having no input.
    if (inputs.empty() && action.child("input")) {
      result.settings.controls.inputs.erase(id);
      if (const auto old = defaults.controls.inputs.find(id);
          old != defaults.controls.inputs.end()) {
        result.settings.controls.inputs.insert(*old);
      }
    }
  }
  ForEachPluginMap(
      [&](const char* element, const char* key_name, const char* value_name, const auto& find) {
        for (const pugi::xml_node node : root.child("plugins").children(element)) {
          const std::string key = node.attribute(key_name).value();
          const std::string text = node.attribute(value_name).value();
          auto& map = find(result.settings.plugins);
          typename std::decay_t<decltype(map)>::mapped_type value{};
          if (IsName(key) && ParseEntry(text, value)) {
            map.insert_or_assign(key, value);
          } else {
            result.notes.push_back({"plugins/" + std::string(element) + " " + key, text});
          }
        }
      });
  ReadBeds(root, result);
  ReadScripts(root, result);
  ReadSlicers(root, result);
  return result;
}

void SetAttribute(pugi::xml_node node, ElementPath path, const char* name,
                  const std::string& value) {
  for (const char* element : path) {
    node = ChildOrNew(node, element);
  }
  pugi::xml_attribute attribute = node.attribute(name);
  if (!attribute) {
    attribute = node.append_attribute(name);
  }
  attribute.set_value(value.c_str());
}

void WriteChanges(pugi::xml_document& document, const Settings& before, const Settings& after) {
  const pugi::xml_node root = document.child(kRoot);
  ForEachSetting([&](ElementPath path, const char* name, const auto& find) {
    if (find(before) != find(after)) {
      SetAttribute(root, path, name, ToText(find(after)));
    }
  });

  const CustomInputs& old_inputs = before.controls.inputs;
  const CustomInputs& new_inputs = after.controls.inputs;
  const auto action_node = [&root](const std::string& id) {
    return root.child("controls").find_child_by_attribute("action", "id", id.c_str());
  };
  for (const auto& [id, inputs] : old_inputs) {
    if (!new_inputs.contains(id)) {
      root.child("controls").remove_child(action_node(id));
    }
  }
  for (const auto& [id, inputs] : new_inputs) {
    const auto old = old_inputs.find(id);
    if (old != old_inputs.end() && old->second == inputs) {
      continue;
    }
    pugi::xml_node node = action_node(id);
    if (!node) {
      node = ChildOrNew(root, "controls").append_child("action");
      node.append_attribute("id").set_value(id.c_str());
    }
    while (node.remove_child("input")) {
    }
    for (const std::string& input : inputs) {
      node.append_child("input").text().set(input.c_str());
    }
  }

  ForEachPluginMap(
      [&](const char* element, const char* key_name, const char* value_name, const auto& find) {
        const auto& old_map = find(before.plugins);
        const auto& new_map = find(after.plugins);
        const auto node_for = [&](const std::string& key) {
          return root.child("plugins").find_child_by_attribute(element, key_name, key.c_str());
        };
        for (const auto& [key, value] : old_map) {
          if (!new_map.contains(key)) {
            root.child("plugins").remove_child(node_for(key));
          }
        }
        for (const auto& [key, value] : new_map) {
          const auto old = old_map.find(key);
          if (old != old_map.end() && old->second == value) {
            continue;
          }
          pugi::xml_node node = node_for(key);
          if (!node) {
            node = ChildOrNew(root, "plugins").append_child(element);
            node.append_attribute(key_name).set_value(key.c_str());
          }
          SetAttribute(node, {}, value_name, ToText(value));
        }
      });

  if (before.plates.default_bed != after.plates.default_bed) {
    WriteBed(ChildOrNew(ChildOrNew(root, "plates"), "default"), after.plates.default_bed);
  }
  const auto bed_node = [&root](const std::string& name) {
    return root.child("plates").find_child_by_attribute("plate", "name", name.c_str());
  };
  for (const auto& [name, bed] : before.plates.own_beds) {
    if (!after.plates.own_beds.contains(name)) {
      root.child("plates").remove_child(bed_node(name));
    }
  }
  for (const auto& [name, bed] : after.plates.own_beds) {
    const auto old = before.plates.own_beds.find(name);
    if (old != before.plates.own_beds.end() && old->second == bed) {
      continue;
    }
    pugi::xml_node node = bed_node(name);
    if (!node) {
      node = ChildOrNew(root, "plates").append_child("plate");
      node.append_attribute("name").set_value(name.c_str());
    }
    WriteBed(node, bed);
  }

  const auto script_node = [&root](const std::string& name) {
    return root.child("repair").find_child_by_attribute("script", "name", name.c_str());
  };
  for (const auto& [name, script] : before.repair.scripts) {
    if (!after.repair.scripts.contains(name)) {
      root.child("repair").remove_child(script_node(name));
    }
  }
  for (const auto& [name, script] : after.repair.scripts) {
    const auto old = before.repair.scripts.find(name);
    if (old != before.repair.scripts.end() && old->second == script) {
      continue;
    }
    pugi::xml_node node = script_node(name);
    if (!node) {
      node = ChildOrNew(root, "repair").append_child("script");
      node.append_attribute("name").set_value(name.c_str());
    }
    WriteScript(node, script);
  }

  WriteSlicers(root, before.slicer.commands, after.slicer.commands);
}

fs::path WithSuffix(fs::path path, const std::string& suffix) {
  path += suffix;
  return path;
}

enum class ReadResult { kGood, kMissing, kDamaged, kCannotRead };

bool Parse(std::string_view text, pugi::xml_document& document) {
  constexpr unsigned int kKeepEverything = pugi::parse_default | pugi::parse_comments |
                                           pugi::parse_declaration | pugi::parse_pi |
                                           pugi::parse_doctype;
  const bool parsed = static_cast<bool>(
      document.load_buffer(text.data(), text.size(), kKeepEverything, pugi::encoding_auto));
  // A document type could define entities, or point at other files.
  const bool has_doctype = std::ranges::any_of(document.children(), [](const pugi::xml_node& node) {
    return node.type() == pugi::node_doctype;
  });
  return parsed && !has_doctype && document.child(kRoot);
}

ReadResult ReadText(const fs::path& path, std::string& text) {
  std::error_code error;
  if (!fs::exists(path, error)) {
    return error ? ReadResult::kCannotRead : ReadResult::kMissing;
  }
  const std::uintmax_t size = fs::file_size(path, error);
  if (error) {
    return ReadResult::kCannotRead;
  }
  if (size > kMaxFileBytes) {
    return ReadResult::kDamaged;
  }
  std::ifstream file(path, std::ios::binary);
  text.assign(std::istreambuf_iterator<char>(file), {});
  if (!file.is_open() || file.bad() || text.size() != size) {
    return ReadResult::kCannotRead;
  }
  return ReadResult::kGood;
}

ReadResult ReadFile(const fs::path& path, pugi::xml_document& document) {
  std::string text;
  const ReadResult result = ReadText(path, text);
  return result == ReadResult::kGood && !Parse(text, document) ? ReadResult::kDamaged : result;
}

void MakeEmpty(pugi::xml_document& document) {
  document.reset();
  pugi::xml_node declaration = document.append_child(pugi::node_declaration);
  declaration.append_attribute("version").set_value("1.0");
  declaration.append_attribute("encoding").set_value("UTF-8");
  document.append_child(kRoot).append_attribute("version").set_value(1);
}

bool WriteFile(const fs::path& path, const pugi::xml_document& document) {
  ReplacementFile replacement(path);
  {
    std::ofstream file(replacement.path(), std::ios::binary | std::ios::trunc);
    document.save(file, "  ", pugi::format_default, pugi::encoding_utf8);
    if (!file.flush()) {
      return false;
    }
  }
  return replacement.Commit();
}

bool KeepCopy(const fs::path& path) {
  ReplacementFile replacement(WithSuffix(path, ".bak"));
  std::error_code error;
  fs::copy_file(path, replacement.path(), error);
  return !error && replacement.Commit();
}

// Replacing a file needs a new file beside it, so both the file and the folder count.
bool CanWrite(const fs::path& path) {
  std::error_code error;
  const fs::file_status status = fs::status(path, error);
  constexpr fs::perms kAnyWrite =
      fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write;
  if (fs::exists(status) && ((status.permissions() & kAnyWrite) == fs::perms::none ||
                             !std::ofstream(path, std::ios::binary | std::ios::app))) {
    return false;
  }
  const ReplacementFile probe(path);  // Removes it again.
  return static_cast<bool>(std::ofstream(probe.path()));
}

// Moves a damaged file out of the way. Nothing if that isn't possible.
std::optional<fs::path> MoveAway(const fs::path& path) {
  std::error_code error;
  fs::path target = WithSuffix(path, ".damaged");
  for (int i = 2; fs::exists(target, error); ++i) {
    target = WithSuffix(path, ".damaged" + std::to_string(i));
  }
  if (!CanWrite(path)) {
    return std::nullopt;
  }
  fs::rename(path, target, error);
  return error ? std::nullopt : std::optional(target);
}

// What is in the file, or else in the earlier copy, or else nothing.
struct Loaded {
  Profile profile;
  pugi::xml_document document;
  ReadResult file = ReadResult::kCannotRead;  // What happened to the file itself.
};

// Without `copy_if_missing`, a missing file is a new start: the user may have deleted it for that.
void Load(const fs::path& path, bool copy_if_missing, Loaded& result) {
  result.file = ReadFile(path, result.document);
  if (result.file == ReadResult::kCannotRead) {
    return;
  }
  std::optional<fs::path> damaged_file;
  if (result.file == ReadResult::kDamaged) {
    damaged_file = MoveAway(path);
  }
  const bool use_copy = result.file == ReadResult::kDamaged || copy_if_missing;
  if (result.file != ReadResult::kGood &&
      !(use_copy && ReadFile(WithSuffix(path, ".bak"), result.document) == ReadResult::kGood)) {
    MakeEmpty(result.document);
  }
  result.profile = ReadSettings(result.document);
  result.profile.was_damaged = result.file == ReadResult::kDamaged;
  result.profile.damaged_file = std::move(damaged_file);
  result.profile.is_read_only =
      result.profile.was_damaged ? !result.profile.damaged_file : !CanWrite(path);
}

struct SectionName {
  ProfileSection section;
  std::string_view name;  // In the "sections" attribute of an exported profile.
};
constexpr std::array kSections = {SectionName{ProfileSection::kGeneral, "general"},
                                  SectionName{ProfileSection::kView, "view"},
                                  SectionName{ProfileSection::kSnapping, "snapping"},
                                  SectionName{ProfileSection::kPlates, "plates"},
                                  SectionName{ProfileSection::kMovement, "movement"},
                                  SectionName{ProfileSection::kInputs, "inputs"},
                                  SectionName{ProfileSection::kPlugins, "plugins"},
                                  SectionName{ProfileSection::kSlicer, "slicer"},
                                  SectionName{ProfileSection::kRepairScripts, "repairScripts"}};

// Of a setting that is in an attribute.
ProfileSection SectionOf(ElementPath path) {
  const std::string_view first = *path.begin();
  if (first == "view") {
    return ProfileSection::kView;
  }
  if (first == "plates" || first == "ground") {
    return ProfileSection::kPlates;
  }
  if (first == "snapping") {
    return ProfileSection::kSnapping;
  }
  if (first == "slicer") {
    return ProfileSection::kSlicer;
  }
  return first == "controls" ? ProfileSection::kMovement : ProfileSection::kGeneral;
}

// Merges two maps by their keys.
template <typename Map>
Map MergeMaps(const Map& base, const Map& mine, Map theirs) {
  for (const auto& [key, value] : base) {
    if (!mine.contains(key)) {
      theirs.erase(key);
    }
  }
  for (const auto& [key, value] : mine) {
    const auto old = base.find(key);
    if (old == base.end() || old->second != value) {
      theirs.insert_or_assign(key, value);
    }
  }
  return theirs;
}

template <typename Function>
std::variant<Profile, ProfileError> WithoutThrowing(ProfileError error, const Function& function) {
  try {
    return function();
  } catch (const std::exception&) {
    return error;
  }
}

}  // namespace

ProfileLocation FindProfile(const ProfilePlaces& places) {
  ProfileLocation result;
  std::error_code error;
  if (places.command_line) {
    result = {*places.command_line, ProfileSource::kCommandLine, std::nullopt};
  } else if (places.environment && !places.environment->empty()) {
    result = {*places.environment, ProfileSource::kEnvironment, std::nullopt};
  } else {
    fs::create_directories(places.standard_folder, error);
    result = {places.standard_folder, ProfileSource::kStandard, std::nullopt};
  }
  if (!result.path.is_absolute()) {
    result.error = ProfileError::kRelativePath;
  } else if (fs::is_directory(result.path, error)) {
    result.path /= kFileName;
  } else if (!fs::exists(result.path, error) &&
             !fs::is_directory(result.path.parent_path(), error)) {
    result.error = ProfileError::kNotReachable;
  }
  return result;
}

std::variant<Profile, ProfileError> OpenProfile(const fs::path& path) {
  return WithoutThrowing(ProfileError::kCannotRead, [&]() -> std::variant<Profile, ProfileError> {
    Loaded loaded;
    Load(path, false, loaded);
    if (loaded.file == ReadResult::kCannotRead) {
      return ProfileError::kCannotRead;
    }
    if (loaded.file != ReadResult::kGood && !loaded.profile.is_read_only &&
        !WriteFile(path, loaded.document)) {
      loaded.profile.is_read_only = true;
    }
    // A file that can't even be made is a wrong place, not a protected file.
    if (loaded.file == ReadResult::kMissing && loaded.profile.is_read_only) {
      return ProfileError::kCannotWrite;
    }
    return std::move(loaded.profile);
  });
}

std::variant<Profile, ProfileError> SaveProfile(const fs::path& path, const Settings& before,
                                                const Settings& after) {
  return WithoutThrowing(ProfileError::kCannotWrite, [&]() -> std::variant<Profile, ProfileError> {
    Loaded loaded;
    Load(path, true, loaded);
    if (loaded.file == ReadResult::kCannotRead) {
      return ProfileError::kCannotRead;
    }
    if (loaded.profile.is_read_only) {
      return ProfileError::kCannotWrite;
    }
    if (loaded.file == ReadResult::kGood) {
      if (!KeepCopy(path)) {
        return ProfileError::kCannotWrite;
      }
      WriteChanges(loaded.document, before, after);
    } else {
      // The file is gone, so what was in it has to come from here.
      WriteChanges(loaded.document, loaded.profile.settings, after);
    }
    if (!WriteFile(path, loaded.document)) {
      return ProfileError::kCannotWrite;
    }
    Profile result = ReadSettings(loaded.document);
    result.was_damaged = loaded.profile.was_damaged;
    result.damaged_file = loaded.profile.damaged_file;
    return result;
  });
}

std::variant<Profile, ProfileError> ReadProfile(const fs::path& path) {
  return WithoutThrowing(ProfileError::kCannotRead, [&]() -> std::variant<Profile, ProfileError> {
    pugi::xml_document document;
    switch (ReadFile(path, document)) {
      case ReadResult::kGood:
        return ReadSettings(document);
      case ReadResult::kDamaged:
        return ProfileError::kNotAProfile;
      case ReadResult::kMissing:
      case ReadResult::kCannotRead:
        break;
    }
    return ProfileError::kCannotRead;
  });
}

Settings Merge(const Settings& base, const Settings& mine, const Settings& theirs) {
  Settings result = theirs;
  ForEachSetting([&](ElementPath /*path*/, const char* /*name*/, const auto& find) {
    if (find(mine) != find(base)) {
      find(result) = find(mine);
    }
  });
  result.controls.inputs =
      MergeMaps(base.controls.inputs, mine.controls.inputs, theirs.controls.inputs);
  ForEachPluginMap([&](const char* /*element*/, const char* /*key*/, const char* /*value*/,
                       const auto& find) {
    find(result.plugins) = MergeMaps(find(base.plugins), find(mine.plugins), find(theirs.plugins));
  });
  if (mine.plates.default_bed != base.plates.default_bed) {
    result.plates.default_bed = mine.plates.default_bed;
  }
  result.plates.own_beds =
      MergeMaps(base.plates.own_beds, mine.plates.own_beds, theirs.plates.own_beds);
  result.repair.scripts =
      MergeMaps(base.repair.scripts, mine.repair.scripts, theirs.repair.scripts);
  result.slicer.commands =
      MergeMaps(base.slicer.commands, mine.slicer.commands, theirs.slicer.commands);
  return result;
}

const ProfileSections& AllProfileSections() {
  static const ProfileSections all = [] {
    ProfileSections result;
    for (const SectionName& section : kSections) {
      result.insert(section.section);
    }
    return result;
  }();
  return all;
}

Settings WithSections(Settings base, const Settings& source, const ProfileSections& sections) {
  ForEachSetting([&](ElementPath path, const char* /*name*/, const auto& find) {
    if (sections.contains(SectionOf(path))) {
      find(base) = find(source);
    }
  });
  if (sections.contains(ProfileSection::kInputs)) {
    base.controls.inputs = source.controls.inputs;
  }
  if (sections.contains(ProfileSection::kPlates)) {
    base.plates.default_bed = source.plates.default_bed;
    base.plates.own_beds = source.plates.own_beds;
  }
  if (sections.contains(ProfileSection::kRepairScripts)) {
    base.repair.scripts = source.repair.scripts;
  }
  if (sections.contains(ProfileSection::kPlugins)) {
    base.plugins = source.plugins;
  }
  if (sections.contains(ProfileSection::kSlicer)) {
    base.slicer.commands = source.slicer.commands;
  }
  return base;
}

bool ExportProfile(const fs::path& path, const Settings& settings,
                   const ProfileSections& sections) {
  try {
    pugi::xml_document document;
    MakeEmpty(document);
    pugi::xml_node root = document.child(kRoot);
    std::string names;
    for (const SectionName& section : kSections) {
      if (sections.contains(section.section)) {
        names += (names.empty() ? "" : " ") + std::string(section.name);
      }
    }
    root.append_attribute("sections").set_value(names.c_str());
    ForEachSetting([&](ElementPath place, const char* name, const auto& find) {
      if (sections.contains(SectionOf(place))) {
        SetAttribute(root, place, name, ToText(find(settings)));
      }
    });
    // The rest of it.
    WriteChanges(document, {}, WithSections({}, settings, sections));
    return WriteFile(path, document);
  } catch (const std::exception&) {
    return false;
  }
}

std::variant<ImportedProfile, ProfileError> ReadProfileToImport(const fs::path& path) {
  try {
    ImportedProfile result;
    const ReadResult read = ReadText(path, result.text);
    pugi::xml_document document;
    if (read == ReadResult::kDamaged ||
        (read == ReadResult::kGood && !Parse(result.text, document))) {
      return ProfileError::kNotAProfile;
    }
    if (read != ReadResult::kGood) {
      return ProfileError::kCannotRead;
    }
    const pugi::xml_node root = document.child(kRoot);
    // An exported file says what it is about, since the defaults of inputs aren't in it.
    std::istringstream names(root.attribute("sections").value());
    for (std::string name; names >> name;) {
      const auto found = std::ranges::find(kSections, std::string_view(name), &SectionName::name);
      if (found != kSections.end()) {
        result.sections.insert(found->section);
      }
    }
    ForEachSetting([&](ElementPath place, const char* name, const auto& /*find*/) {
      pugi::xml_node node = root;
      for (const char* element : place) {
        node = node.child(element);
      }
      if (node.attribute(name)) {
        result.sections.insert(SectionOf(place));
      }
    });
    if (root.child("controls").child("action")) {
      result.sections.insert(ProfileSection::kInputs);
    }
    if (root.child("plates").first_child()) {
      result.sections.insert(ProfileSection::kPlates);
    }
    if (root.child("repair").child("script")) {
      result.sections.insert(ProfileSection::kRepairScripts);
    }
    if (root.child("plugins").first_child()) {
      result.sections.insert(ProfileSection::kPlugins);
    }
    if (root.child("slicer").first_child()) {
      result.sections.insert(ProfileSection::kSlicer);
    }
    result.notes = ReadSettings(document).notes;
    return result;
  } catch (const std::exception&) {
    return ProfileError::kCannotRead;
  }
}

Settings ImportInto(const Settings& current, const ImportedProfile& imported, bool resets_others) {
  pugi::xml_document document;
  if (!Parse(imported.text, document)) {
    return current;
  }
  const Settings only_file = ReadSettings(document).settings;
  if (resets_others) {
    return WithSections(current, only_file, imported.sections);
  }
  Settings result = ReadSettings(document, current).settings;
  const CustomInputs& given = only_file.controls.inputs;
  for (auto& [id, inputs] : result.controls.inputs) {
    if (!given.contains(id)) {
      std::erase_if(inputs, [&given](const std::string& input) {
        return std::ranges::any_of(given, [&input](const auto& action) {
          return std::ranges::find(action.second, input) != action.second.end();
        });
      });
    }
  }
  return result;
}

std::vector<SettingChange> Differences(const Settings& before, const Settings& after) {
  std::vector<SettingChange> result;
  ForEachSetting([&](ElementPath path, const char* name, const auto& find) {
    if (find(before) != find(after)) {
      std::string id;
      for (const char* element : path) {
        id += std::string(element) + "/";
      }
      result.push_back({SectionOf(path), id + name, {ToText(find(before))}, {ToText(find(after))}});
    }
  });
  const InputMap old_map(before.controls.inputs);
  const InputMap new_map(after.controls.inputs);
  const auto compare_inputs = [&](std::string_view action) {
    std::vector<std::string> old_inputs = old_map.InputsFor(action);
    std::vector<std::string> new_inputs = new_map.InputsFor(action);
    if (old_inputs != new_inputs) {
      result.push_back({ProfileSection::kInputs, std::string(action), std::move(old_inputs),
                        std::move(new_inputs)});
    }
  };
  for (const ActionInfo& action : AllActions()) {
    compare_inputs(action.id);
  }
  CustomInputs custom = before.controls.inputs;
  custom.insert(after.controls.inputs.begin(), after.controls.inputs.end());
  for (const auto& [action, inputs] : custom) {
    if (IsPluginTool(action)) {
      compare_inputs(action);
    }
  }
  ForEachPluginMap([&](const char* element, const char* /*key*/, const char* /*value*/,
                       const auto& find) {
    auto all = find(before.plugins);
    all.insert(find(after.plugins).begin(), find(after.plugins).end());
    const auto text_for = [](const auto& map, const std::string& key) {
      const auto found = map.find(key);
      return found != map.end() ? std::vector{ToText(found->second)} : std::vector<std::string>();
    };
    for (const auto& [key, value] : all) {
      SettingChange change{ProfileSection::kPlugins, std::string(element) + "/" + key,
                           text_for(find(before.plugins), key), text_for(find(after.plugins), key)};
      if (change.before != change.after) {
        result.push_back(std::move(change));
      }
    }
  });
  if (before.plates.default_bed != after.plates.default_bed) {
    result.push_back({ProfileSection::kPlates, "plate/default", InShort(before.plates.default_bed),
                      InShort(after.plates.default_bed)});
  }
  std::map<std::string, Bed, std::less<>> own_beds = before.plates.own_beds;
  own_beds.insert(after.plates.own_beds.begin(), after.plates.own_beds.end());
  const auto bed_for = [](const Settings& settings, const std::string& name) {
    const auto found = settings.plates.own_beds.find(name);
    return found != settings.plates.own_beds.end() ? std::optional(found->second) : std::nullopt;
  };
  for (const auto& [name, unused] : own_beds) {
    const std::optional<Bed> old_bed = bed_for(before, name);
    const std::optional<Bed> new_bed = bed_for(after, name);
    if (old_bed != new_bed) {
      const auto text = [](const std::optional<Bed>& bed) {
        return bed ? InShort(*bed) : std::vector<std::string>();
      };
      result.push_back(
          {ProfileSection::kPlates, "plate/own/" + name, text(old_bed), text(new_bed)});
    }
  }
  std::map<std::string, RepairScript, std::less<>> scripts = before.repair.scripts;
  scripts.insert(after.repair.scripts.begin(), after.repair.scripts.end());
  const auto steps_of = [](const Settings& settings, const std::string& name) {
    const auto found = settings.repair.scripts.find(name);
    return found != settings.repair.scripts.end() ? InShort(found->second)
                                                  : std::vector<std::string>();
  };
  for (const auto& [name, unused] : scripts) {
    SettingChange change{ProfileSection::kRepairScripts, "script/" + name, steps_of(before, name),
                         steps_of(after, name)};
    if (change.before != change.after) {
      result.push_back(std::move(change));
    }
  }
  const auto texts_of = [](const SlicerCommands& commands, const SlicerCommands::key_type& key) {
    std::vector<std::string> texts;
    if (const auto found = commands.find(key); found != commands.end()) {
      if (!found->second.line.empty()) {
        texts.push_back(found->second.line);
      }
      if (found->second.file) {
        texts.push_back(ToText(*found->second.file));
      }
    }
    return texts;
  };
  SlicerCommands commands = before.slicer.commands;
  commands.insert(after.slicer.commands.begin(), after.slicer.commands.end());
  for (const auto& [key, unused] : commands) {
    SettingChange change{ProfileSection::kSlicer, "slicer/" + key.first + "/" + key.second,
                         texts_of(before.slicer.commands, key),
                         texts_of(after.slicer.commands, key)};
    if (change.before != change.after) {
      result.push_back(std::move(change));
    }
  }
  return result;
}

}  // namespace mulciber
