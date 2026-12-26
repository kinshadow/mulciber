#include "platform/update_install.h"

#include <system_error>
#include <utility>

namespace mulciber {

namespace fs = std::filesystem;

std::string_view PackageSystem() {
#if defined(_WIN32)
  return "windows-x64";
#elif defined(__APPLE__)
  return "macos";
#else
  return "linux-x86_64";
#endif
}

bool CanInstallOver([[maybe_unused]] const fs::path& app_folder) {
#ifdef _WIN32
  // The app is in "bin", and the uninstaller above it.
  std::error_code error;
  return fs::exists(app_folder.parent_path() / "unins000.exe", error);
#else
  return false;
#endif
}

bool AreUpdatesTurnedOff(const fs::path& app_folder) {
  std::error_code error;
  return fs::exists(app_folder / "no-updates", error);
}

Command CommandToInstall(const fs::path& installer, bool restart,
                         const std::optional<fs::path>& file) {
  // See packaging/windows/mulciber.iss. It still shows its progress, and anything that goes wrong.
  Command result{.program = installer, .arguments = {"/SILENT", "/NORESTART", "/UPDATE=1"}};
  if (restart) {
    result.arguments.emplace_back("/STARTAPP=1");
    if (file) {
      fs::path argument = "/OPENFILE=";
      argument += *file;
      result.arguments.push_back(std::move(argument));
    }
  }
  return result;
}

}  // namespace mulciber
