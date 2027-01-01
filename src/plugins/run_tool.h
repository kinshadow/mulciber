#ifndef MULCIBER_PLUGINS_RUN_TOOL_H_
#define MULCIBER_PLUGINS_RUN_TOOL_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/changed_objects.h"
#include "core/document/document.h"
#include "core/geometry/solids.h"
#include "core/io/load_error.h"
#include "plugins/plugin_list.h"

namespace mulciber {

// The most objects that a tool may add.
inline constexpr std::uint64_t kMaxNewObjects = 10'000;

struct ToolRequest {
  std::string plugin;
  std::string tool;
  ToolValues values;  // Missing ones are as at first.
  // One copy of each object that the tool works on. It sees the object where this copy is, and all
  // copies change. May be empty if the tool doesn't need any.
  std::vector<InstanceId> objects;
  // Only this part of the single object is selected. The tool still sees the others.
  std::optional<std::size_t> part = {};
  // New objects get this ID and those after it, as many as kMaxNewObjects.
  ObjectId first_new_id{};
  // For new objects if the tool got none: about where they should be, in the world.
  Vec3d target = {};
  FreePlaceOptions place = {};
  std::uint64_t memory_limit = 0;  // In bytes, for the worker. 0 for half of the computer's memory.
};

struct ToolResult : ChangedObjects {
  std::size_t changed = 0;  // How many objects aren't as they were.
  std::size_t removed = 0;
  Selection added;  // New objects.
  std::vector<std::string> warnings;
};

// Runs a tool of a plugin in the worker, and checks everything that comes back. May take long, and
// can be called from any thread. Errors are as for ImportFile().
[[nodiscard]] std::variant<ToolResult, LoadError> RunTool(const PluginList& plugins,
                                                          const Scene& scene,
                                                          const ToolRequest& request,
                                                          SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_RUN_TOOL_H_
