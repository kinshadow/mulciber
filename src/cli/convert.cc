#include "cli/convert.h"

#include <variant>

namespace mulciber {

std::optional<Failure> Convert(const PluginList& plugins, const ModelFiles& files,
                               LoadProgress& progress, std::vector<std::string>& warnings) {
  if (Is3mf(files.input) && Is3mf(files.output)) {
    return Failure{"Both files are 3MF, so there is nothing to convert."};
  }
  const auto read = ReadModel(plugins, files, progress, warnings);
  if (const auto* failure = std::get_if<Failure>(&read)) {
    return *failure;
  }
  const auto& input = std::get<InputModel>(read);
  return WriteModel(plugins, files, input, input.scene, progress, warnings);
}

}  // namespace mulciber
