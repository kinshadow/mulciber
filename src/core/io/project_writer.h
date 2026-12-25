#ifndef MULCIBER_CORE_IO_PROJECT_WRITER_H_
#define MULCIBER_CORE_IO_PROJECT_WRITER_H_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/document/document.h"

namespace mulciber {

// Tells whether a file is still the one that was read.
struct FileStamp {
  std::uintmax_t size = 0;
  std::filesystem::file_time_type changed;

  // Nothing if the file can't be found.
  static std::optional<FileStamp> Of(const std::filesystem::path& path);

  friend bool operator==(const FileStamp&, const FileStamp&) = default;
};

enum class SaveError {
  kCannotWrite,
  kOriginalChanged,  // Or it is gone.
  kOutOfMemory,
};

// Both of these return nothing on success, replace an existing file only once the new one is
// complete, can be called from any thread, and never throw.

// Writes a new 3MF file. It has the shapes, names and places of the objects, which is all that an
// object made in Mulciber has so far. Colors, painting, part roles and plates are NOT written, so
// don't use this for a scene from another program's file. `version` is Mulciber's own.
[[nodiscard]] std::optional<SaveError> WriteProject(const Scene& scene,
                                                    const std::filesystem::path& destination,
                                                    std::string_view version);

// True if WriteProject() can write everything that `scene` has.
[[nodiscard]] bool CanWriteEverything(const Scene& scene);

// Copies a file that was read when it had `stamp`, byte for byte.
[[nodiscard]] std::optional<SaveError> CopyProject(const std::filesystem::path& original,
                                                   const FileStamp& stamp,
                                                   const std::filesystem::path& destination);

// True if WriteProject made a file with this Application entry and these package parts, so that
// writing it again loses nothing.
bool IsOwnProject(std::string_view application, const std::vector<std::string>& part_names);

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_PROJECT_WRITER_H_
