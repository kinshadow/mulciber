#ifndef MULCIBER_CLI_MODEL_FILES_H_
#define MULCIBER_CLI_MODEL_FILES_H_

#include <filesystem>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/io/project_reader.h"
#include "core/io/project_writer.h"
#include "plugins/import_file.h"
#include "plugins/plugin_list.h"

namespace mulciber {

// What the commands have in common. All texts are in English, like everything on the command line.

struct ModelFiles {
  std::filesystem::path input;
  std::filesystem::path output;                     // Its extension tells the format.
  std::optional<double> millimeters_per_unit = {};  // Instead of what the input says.
  Up up = Up::kZ;                                   // What points up in the input.
  bool overwrite = false;
};

struct Failure {
  std::string text;
};

struct InputModel {
  Scene scene;  // The objects have IDs.
  // Of a 3MF file that has more than Mulciber knows. For writing it again.
  ProjectIndexPtr index;
  std::optional<FileStamp> stamp;
};

[[nodiscard]] bool Is3mf(const std::filesystem::path& path);

// Reads the input, after checking that the output can be written. Everything is where it was in the
// file, unless something other than a 3MF file is to become one, where it is in the middle of the
// plate, as when the app opens it.
[[nodiscard]] std::variant<InputModel, Failure> ReadModel(const PluginList& plugins,
                                                          const ModelFiles& files,
                                                          LoadProgress& progress,
                                                          std::vector<std::string>& warnings);

// Writes `scene`, which came from `input`. From one 3MF file to another, all that Mulciber doesn't
// know stays too.
[[nodiscard]] std::optional<Failure> WriteModel(const PluginList& plugins, const ModelFiles& files,
                                                const InputModel& input, const Scene& scene,
                                                LoadProgress& progress,
                                                std::vector<std::string>& warnings);

}  // namespace mulciber

#endif  // MULCIBER_CLI_MODEL_FILES_H_
