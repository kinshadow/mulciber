#ifndef MULCIBER_PLUGINS_ASSIMP_FORMAT_H_
#define MULCIBER_PLUGINS_ASSIMP_FORMAT_H_

#include <string_view>

namespace mulciber_plugins {

struct Format {
  std::string_view extension;
  // How large a unit is once Assimp has read it, or 0 if the file doesn't say.
  double millimeters = 0;
  // Assimp turns some formats so that y is up. The others stay as they are in the file.
  bool is_y_up = false;
  // If not, Assimp makes up a gray one.
  bool has_materials = true;
  // Colors of glTF files are linear, those of others are as on the screen.
  bool has_linear_colors = false;
};

struct Guess {
  const Format* format = nullptr;
  int score = 0;  // As for MulciberImporter::probe.
};

// Null if there is none for this extension.
const Format* FormatFor(std::string_view extension);

// Goes by the first bytes of a file, and by its extension only if they say nothing.
Guess GuessFormat(std::string_view head, std::string_view extension);

}  // namespace mulciber_plugins

#endif  // MULCIBER_PLUGINS_ASSIMP_FORMAT_H_
