#ifndef MULCIBER_PLATFORM_UPDATE_INSTALL_H_
#define MULCIBER_PLATFORM_UPDATE_INSTALL_H_

#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace mulciber {

struct Command {
  std::filesystem::path program;
  std::vector<std::filesystem::path> arguments;
};

// The name of this system in update.json, such as "windows-x64".
std::string_view PackageSystem();

// Whether the copy of the app in this folder came from an installer, which can then also replace
// it. Not if it was unpacked by hand, and not yet on macOS and Linux.
bool CanInstallOver(const std::filesystem::path& app_folder);

// Whether whoever installed this copy wants to update it in another way. For package managers and
// administrators, who put an empty file named "no-updates" beside the app.
bool AreUpdatesTurnedOff(const std::filesystem::path& app_folder);

// Installs over the copy that `installer` finds, with the same choices as before, once this app has
// ended. If `restart`, the new version is then started, with `file` if there is one.
Command CommandToInstall(const std::filesystem::path& installer, bool restart,
                         const std::optional<std::filesystem::path>& file);

}  // namespace mulciber

#endif  // MULCIBER_PLATFORM_UPDATE_INSTALL_H_
