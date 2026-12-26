#include "assimp/format.h"

#include <algorithm>
#include <array>

namespace mulciber_plugins {
namespace {

constexpr std::array kFormats = {
    Format{.extension = "ply", .has_materials = false},
    Format{.extension = "off", .has_materials = false},
    Format{.extension = "gltf", .millimeters = 1000, .is_y_up = true, .has_linear_colors = true},
    Format{.extension = "glb", .millimeters = 1000, .is_y_up = true, .has_linear_colors = true},
    Format{.extension = "dae", .millimeters = 1000, .is_y_up = true},
    Format{.extension = "fbx", .millimeters = 10, .is_y_up = true},
    Format{.extension = "3ds", .is_y_up = true},
};

// Without what may come before the first word of a text file.
std::string_view SkipSpace(std::string_view text) {
  constexpr std::string_view kByteOrderMark = "\xEF\xBB\xBF";
  if (text.starts_with(kByteOrderMark)) {
    text.remove_prefix(kByteOrderMark.size());
  }
  return text.substr(std::min(text.find_first_not_of(" \t\r\n"), text.size()));
}

bool Has(std::string_view text, std::string_view part) {
  return text.find(part) != std::string_view::npos;
}

bool IsOff(std::string_view text) {
  const std::string_view word = text.substr(0, text.find_first_of(" \t\r\n#"));
  // Before "OFF" come letters for what else each corner has.
  return word.size() < text.size() && word.ends_with("OFF") &&
         word.find_first_not_of("STCN4nOF") == std::string_view::npos;
}

// Begins with a block that spans the whole file.
bool Is3ds(std::string_view head) {
  return head.size() > 16 && head.starts_with("MM") && head[5] == '\0' &&
         (head.substr(6, 2) == std::string_view("\x02\0", 2) ||
          head.substr(6, 2) == std::string_view("\x3D\x3D", 2));
}

}  // namespace

const Format* FormatFor(std::string_view extension) {
  // Iterators of arrays aren't pointers in every library.
  for (const Format& format : kFormats) {
    if (format.extension == extension) {
      return &format;
    }
  }
  return nullptr;
}

Guess GuessFormat(std::string_view head, std::string_view extension) {
  const std::string_view text = SkipSpace(head);
  if (head.starts_with("ply\n") || head.starts_with("ply\r")) {
    return {FormatFor("ply"), 100};
  }
  if (head.starts_with("glTF")) {
    return {FormatFor("glb"), 100};
  }
  if (head.starts_with("Kaydara FBX Binary")) {
    return {FormatFor("fbx"), 100};
  }
  if (Is3ds(head)) {
    return {FormatFor("3ds"), 90};
  }
  if (text.starts_with('<') && Has(text, "<COLLADA")) {
    return {FormatFor("dae"), 100};
  }
  if (IsOff(text)) {
    return {FormatFor("off"), 90};
  }
  if (Has(text, "FBXHeaderExtension")) {
    return {FormatFor("fbx"), 90};
  }
  if (text.starts_with('{') &&
      (extension == "gltf" || (Has(text, "\"asset\"") && Has(text, "\"version\"")))) {
    return {FormatFor("gltf"), 80};
  }
  const Format* format = FormatFor(extension);
  return {format, format != nullptr ? 20 : 0};
}

}  // namespace mulciber_plugins
