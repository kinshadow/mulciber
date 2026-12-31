#ifndef MULCIBER_CLI_CONVERT_H_
#define MULCIBER_CLI_CONVERT_H_

#include <optional>
#include <string>
#include <vector>

#include "cli/model_files.h"
#include "core/io/project_reader.h"
#include "plugins/plugin_list.h"

namespace mulciber {

// Reads a model and writes it in another format. The warnings say what the output doesn't have.
[[nodiscard]] std::optional<Failure> Convert(const PluginList& plugins, const ModelFiles& files,
                                             LoadProgress& progress,
                                             std::vector<std::string>& warnings);

}  // namespace mulciber

#endif  // MULCIBER_CLI_CONVERT_H_
