#ifndef MULCIBER_CORE_IO_PROJECT_READER_H_
#define MULCIBER_CORE_IO_PROJECT_READER_H_

#include <atomic>
#include <filesystem>
#include <variant>

#include "core/document/document.h"
#include "core/io/load_error.h"

namespace mulciber {

// Shared between the thread that loads and the one that waits.
struct LoadProgress {
  std::atomic<bool> canceled = false;
  std::atomic<double> fraction = 0;  // From 0 to 1.
};

struct LoadedProject {
  Scene scene;  // The objects have no IDs yet. Has at least one object.
  bool is_bambu_project = false;
  // Things that the user should know about.
  bool is_from_newer_version = false;  // Of Bambu Studio than Mulciber was tested with.
  bool has_painting = false;           // Isn't shown yet.
  bool has_triangle_colors = false;    // Aren't shown yet.
};

// Reads a 3MF file, with the names, roles, filaments and plates of a Bambu Studio project if it is
// one. Can be called from any thread. Never throws.
[[nodiscard]] std::variant<LoadedProject, LoadError> LoadProject(const std::filesystem::path& path,
                                                                 LoadProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_PROJECT_READER_H_
