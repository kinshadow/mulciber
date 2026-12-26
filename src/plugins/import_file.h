#ifndef MULCIBER_PLUGINS_IMPORT_FILE_H_
#define MULCIBER_PLUGINS_IMPORT_FILE_H_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/io/load_error.h"
#include "core/io/project_reader.h"
#include "plugins/plugin_list.h"

namespace mulciber {

// What a plugin read from a file. In the units of the file, and where the file has it.
struct ImportedFile {
  Scene scene;  // The objects have no IDs yet. Has at least one object.
  std::optional<double> millimeters_per_unit;  // Nothing if the file doesn't say.
  std::vector<std::string> warnings;

  double LargestSide() const;
  // True if the file has no unit, and is unlikely to be in millimeters: smaller than 1, or larger
  // than 2000.
  bool NeedsUnit() const;
};

// The direction in a file that points up on the plate. Plugins turn what they read so that it is z,
// but some files are wrong about it, and others don't say.
enum class Up { kZ, kY, kX, kMinusZ, kMinusY, kMinusX };

// Turns a direction so that it points up.
Matrix4 TurnUp(Up up);

struct ImportOptions {
  // What the worker may use, and what the app accepts from it. By default, half of the computer's.
  std::uint64_t memory_limit = 0;
};

// Reads a file with the plugin that knows it, by its contents first and then by its extension. The
// plugin runs in another program. Waits for it, so don't call it from the main thread. Never
// throws.
[[nodiscard]] std::variant<ImportedFile, LoadError> ImportFile(const PluginList& plugins,
                                                               const std::filesystem::path& path,
                                                               LoadProgress& progress,
                                                               const ImportOptions& options = {});

// Turns everything into millimeters, and moves it onto the middle of the plate. If a unit is so
// large that positions can't be stored, keeps the size.
[[nodiscard]] Scene PlaceImported(const ImportedFile& file, double millimeters_per_unit,
                                  Up up = Up::kZ);

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_IMPORT_FILE_H_
