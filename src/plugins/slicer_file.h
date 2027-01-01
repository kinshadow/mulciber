#ifndef MULCIBER_PLUGINS_SLICER_FILE_H_
#define MULCIBER_PLUGINS_SLICER_FILE_H_

#include <filesystem>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/io/project_reader.h"
#include "plugins/export_file.h"
#include "plugins/plugin_list.h"

namespace mulciber {

// What a slicer that doesn't know the settings of Bambu Studio gets differently.
struct SlicerFileReport {
  std::vector<std::string> uncut;  // Names of objects that lost their holes, since cutting failed.
  bool left_out_parts = false;     // Modifiers and others that aren't printed.
};

// Writes all objects to a 3MF or an STL file, by the extension of `destination`, with their holes
// cut. `version` is Mulciber's own. Takes long, and never throws.
[[nodiscard]] std::variant<SlicerFileReport, ExportError> WriteForSlicer(
    const PluginList& plugins, const Scene& scene, const std::filesystem::path& destination,
    std::string_view version, LoadProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_SLICER_FILE_H_
