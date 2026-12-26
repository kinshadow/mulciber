#ifndef MULCIBER_PLATFORM_SLICER_H_
#define MULCIBER_PLATFORM_SLICER_H_

#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace mulciber {

// "windows", "macos" or "linux".
std::string_view SystemName();

// Where Bambu Studio is installed, or nothing. On macOS, that is its .app folder.
std::optional<std::filesystem::path> FindBambuStudio();

struct Command {
  std::filesystem::path program;
  std::vector<std::filesystem::path> arguments;
};

// Starts `program`, as FindBambuStudio() gives it or as the user chose it, with a file to open.
Command CommandToOpen(const std::filesystem::path& program, const std::filesystem::path& file);

}  // namespace mulciber

#endif  // MULCIBER_PLATFORM_SLICER_H_
