#ifndef MULCIBER_PLUGINS_PLUGIN_PACKAGE_H_
#define MULCIBER_PLUGINS_PLUGIN_PACKAGE_H_

#include <filesystem>
#include <memory>
#include <variant>

#include "plugins/plugin_list.h"

class QTemporaryDir;

namespace mulciber {

enum class PluginPackageError {
  kCannotRead,
  kNotAPlugin,  // Or a damaged one.
  kTooLarge,
  kOtherInterface,  // For another version of the app.
  kOtherSystem,     // Has nothing for this one.
  kIncluded,        // Has the ID of a plugin that comes with the app.
  kCannotWrite,
};

// A plugin that was unpacked, so that it can be looked at, but isn't used until it is installed.
// Nothing remains of it otherwise.
class UnpackedPlugin {
 public:
  // Reads a .mulciberplugin file, which nobody has checked. Doesn't run anything in it. May take a
  // while.
  [[nodiscard]] static std::variant<UnpackedPlugin, PluginPackageError> Unpack(
      const std::filesystem::path& package, const PluginPlaces& places);

  UnpackedPlugin(UnpackedPlugin&& other) noexcept;
  UnpackedPlugin& operator=(UnpackedPlugin&& other) noexcept;
  UnpackedPlugin(const UnpackedPlugin&) = delete;
  UnpackedPlugin& operator=(const UnpackedPlugin&) = delete;
  ~UnpackedPlugin();

  const PluginInfo& info() const { return info_; }

  // Replaces an earlier version. If that fails, for example because it is in use, that one is still
  // there. Only once.
  [[nodiscard]] bool Install();

 private:
  UnpackedPlugin(std::unique_ptr<QTemporaryDir> folder, PluginInfo info,
                 std::filesystem::path destination);

  std::unique_ptr<QTemporaryDir> folder_;  // Beside the destination.
  PluginInfo info_;
  std::filesystem::path destination_;
};

// False if it is included, or in use.
[[nodiscard]] bool RemovePlugin(const PluginInfo& plugin);

}  // namespace mulciber

#endif  // MULCIBER_PLUGINS_PLUGIN_PACKAGE_H_
