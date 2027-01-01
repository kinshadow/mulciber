#ifndef MULCIBER_PLATFORM_SLICER_H_
#define MULCIBER_PLATFORM_SLICER_H_

#include <filesystem>
#include <optional>
#include <span>
#include <string_view>

namespace mulciber {

// "windows", "macos" or "linux".
std::string_view SystemName();

enum class KnownSlicer { kBambuStudio, kOrcaSlicer, kPrusaSlicer, kCura };

// Where it is installed, or nothing. On macOS, that is its .app folder.
std::optional<std::filesystem::path> FindSlicer(KnownSlicer slicer);

// The one of `names` that is in the folder with the highest version, among the folders in `parent`
// with names such as "<prefix>5.10.2". Nothing if there is none.
std::optional<std::filesystem::path> FindNewestVersion(const std::filesystem::path& parent,
                                                       std::string_view prefix,
                                                       std::span<const std::string_view> names);

}  // namespace mulciber

#endif  // MULCIBER_PLATFORM_SLICER_H_
