#ifndef MULCIBER_CLI_CONVERT_H_
#define MULCIBER_CLI_CONVERT_H_

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/io/project_reader.h"
#include "plugins/import_file.h"
#include "plugins/plugin_list.h"

namespace mulciber {

struct ConvertOptions {
  std::filesystem::path input;
  std::filesystem::path output;                     // Its extension tells the format.
  std::optional<double> millimeters_per_unit = {};  // Instead of what the input says.
  Up up = Up::kZ;                                   // What points up in the input.
  bool overwrite = false;
};

// In English, like everything on the command line.
struct ConvertResult {
  std::string error;                  // Empty if the output was written.
  std::vector<std::string> warnings;  // What the output doesn't have.
};

// Reads a model and writes it in another format. Between formats other than 3MF, everything stays
// where it was. In a new 3MF file, it is in the middle of the plate, as when the app opens it.
[[nodiscard]] ConvertResult Convert(const PluginList& plugins, const ConvertOptions& options,
                                    LoadProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CLI_CONVERT_H_
