#ifndef MULCIBER_CLI_REPAIR_H_
#define MULCIBER_CLI_REPAIR_H_

#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "cli/model_files.h"
#include "core/io/project_reader.h"
#include "core/profile/settings.h"
#include "plugins/plugin_list.h"

namespace mulciber {

struct RepairOptions {
  ModelFiles files;
  std::string script = "standard";
  RepairSettings settings;  // With the scripts and the memory limit of the user.
};

struct RepairReport {
  std::vector<std::string> lines;
  std::size_t faults_left = 0;
};

// The one with this name: an included one, or else one of the user. Null if there is none.
[[nodiscard]] const RepairScript* FindScript(const RepairSettings& settings,
                                             const std::string& name);

// Reads a model, repairs all of its objects with a script, and writes it. Writes nothing if the
// repair fails.
[[nodiscard]] std::variant<RepairReport, Failure> Repair(const PluginList& plugins,
                                                         const RepairOptions& options,
                                                         LoadProgress& progress,
                                                         std::vector<std::string>& warnings);

}  // namespace mulciber

#endif  // MULCIBER_CLI_REPAIR_H_
