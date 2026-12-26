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
#include <pugixml.hpp>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

#include "core/io/replacement_file.h"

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
constexpr std::array<const char*, 2> NamesOf(Projection) { return {"perspective", "orthographic"}; }
constexpr std::array<const char*, 3> NamesOf(OrbitCenter) {
  return {"selection-then-pointer", "pointer", "view"};
}
constexpr std::array<const char*, 3> NamesOf(ScrollMeans) {
  return {"detect", "wheel", "trackpad"};
}

// Calls `visit` with the element, the attribute, and a function that finds the value in Settings,
// for everything except the inputs. This is the only list of them.
template <typename Visit>
void ForEachSetting(const Visit& visit) {
  visit({"general"}, "appearance", [](auto& s) -> auto& { return s.appearance; });
  visit({"general"}, "units", [](auto& s) -> auto& { return s.units; });
  visit({"view"}, "showFaults", [](auto& s) -> auto& { return s.show_faults; });
  visit({"view"}, "style", [](auto& s) -> auto& { return s.view_style; });
  visit({"view"}, "projection", [](auto& s) -> auto& { return s.projection; });
  visit({"undo"}, "memoryMiB", [](auto& s) -> auto& { return s.undo_memory_mib; });
  visit({"snapping"}, "distance", [](auto& s) -> auto& { return s.snap_distance_mm; });
  visit({"snapping"}, "angle", [](auto& s) -> auto& { return s.snap_angle_degrees; });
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
}

using ElementPath = std::initializer_list<const char*>;

bool Parse(std::string_view text, bool& value) {
  if (text != "true" && text != "false") {
    return false;
  }
  value = text == "true";
  return true;
}

// The only whole number so far is the memory for undo.
bool Parse(std::string_view text, int& value) {
  int number = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
  if (error != std::errc() || end != text.data() + text.size() || number < kMinimumUndoMemory ||
      number > kMaximumUndoMemory) {
    return false;
  }
  value = number;
  return true;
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

bool Parse(std::string_view text, SnapStep& step) {
  return ParseNumber(text, 0, kMaximumSnapStep, step.value);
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

std::string ToText(int value) { return std::to_string(value); }

std::string ToText(double value) {
  std::ostringstream out;
  // With a decimal point in every language.
  out.imbue(std::locale::classic());
  out.precision(15);
  out << value;
  return out.str();
}

std::string ToText(const SnapStep& step) { return ToText(step.value); }

template <typename Enum>
std::string ToText(Enum value) {
  return NamesOf(value)[static_cast<std::size_t>(value)];
}

Profile ReadSettings(const pugi::xml_document& document) {
  Profile result;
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
    }
  }
  return result;
}

pugi::xml_node ChildOrNew(pugi::xml_node parent, const char* name) {
  const pugi::xml_node child = parent.child(name);
  return child ? child : parent.append_child(name);
}

void WriteChanges(pugi::xml_document& document, const Settings& before, const Settings& after) {
  const pugi::xml_node root = document.child(kRoot);
  ForEachSetting([&](ElementPath path, const char* name, const auto& find) {
    if (find(before) == find(after)) {
      return;
    }
    pugi::xml_node node = root;
    for (const char* element : path) {
      node = ChildOrNew(node, element);
    }
    pugi::xml_attribute attribute = node.attribute(name);
    if (!attribute) {
      attribute = node.append_attribute(name);
    }
    attribute.set_value(ToText(find(after)).c_str());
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
}

fs::path WithSuffix(fs::path path, const std::string& suffix) {
  path += suffix;
  return path;
}

enum class ReadResult { kGood, kMissing, kDamaged, kCannotRead };

ReadResult ReadFile(const fs::path& path, pugi::xml_document& document) {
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
  const std::string text{std::istreambuf_iterator<char>(file), {}};
  if (!file.is_open() || file.bad() || text.size() != size) {
    return ReadResult::kCannotRead;
  }
  constexpr unsigned int kKeepEverything = pugi::parse_default | pugi::parse_comments |
                                           pugi::parse_declaration | pugi::parse_pi |
                                           pugi::parse_doctype;
  const bool parsed = static_cast<bool>(
      document.load_buffer(text.data(), text.size(), kKeepEverything, pugi::encoding_auto));
  // A document type could define entities, or point at other files.
  const bool has_doctype = std::ranges::any_of(document.children(), [](const pugi::xml_node& node) {
    return node.type() == pugi::node_doctype;
  });
  return parsed && !has_doctype && document.child(kRoot) ? ReadResult::kGood : ReadResult::kDamaged;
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

}  // namespace mulciber
