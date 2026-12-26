#ifndef MULCIBER_PLUGINS_EXPORT_FILE_H_
#define MULCIBER_PLUGINS_EXPORT_FILE_H_

#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/io/project_reader.h"
#include "plugins/plugin_list.h"

namespace mulciber {

struct ExportError {
  enum class Kind {
    kUnknownFormat,
    kNothingToExport,
    kCannotWrite,
    kOutOfMemory,
    kCanceled,
    kNoWorker,       // Mulciber itself is incomplete.
    kBadPlugin,      // `detail` is its name.
    kPluginCrashed,  // The same.
    kFailed,         // `detail` says why, if the plugin did.
  };

  Kind kind = Kind::kCannotWrite;
  std::string detail;
};

// What the file doesn't have, although it was written.
struct ExportReport {
  bool left_out_parts = false;         // Holes and others that aren't printed.
  bool has_approximate_paint = false;  // Painting that divides triangles.
  std::vector<std::string> warnings;   // From the plugin.
};

// Writes the copies in `selection`, or all if it is empty, where they are in the world. The
// extension of `destination` tells the format. Runs a plugin in another program and waits for it,
// so don't call it from the main thread. Replaces existing files only once the new ones are
// complete. Never throws.
[[nodiscard]] std::variant<ExportReport, ExportError> ExportFile(
    const PluginList& plugins, const Scene& scene, const Selection& selection,
    const std::filesystem::path& destination, LoadProgress& progress);

// Files beside `destination` that the export may replace too.
std::vector<std::filesystem::path> CompanionsOf(const PluginList& plugins,
                                                const std::filesystem::path& destination);

// True if any of it has a color, which a companion may be needed for.
bool HasColors(const Scene& scene, const Selection& selection);

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_EXPORT_FILE_H_
