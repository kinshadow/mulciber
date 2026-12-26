#ifndef MULCIBER_CORE_IO_PROJECT_UPDATER_H_
#define MULCIBER_CORE_IO_PROJECT_UPDATER_H_

#include <filesystem>
#include <variant>

#include "core/document/document.h"
#include "core/io/project_index.h"
#include "core/io/project_writer.h"

namespace mulciber {

// Saves `scene` to `destination` as a changed copy of `original`, which `index` is about and which
// had `stamp` when it was read. What the changes don't affect stays the same: package parts as
// they are, and elements and attributes that Mulciber doesn't know in those that are written
// again. See docs/file-formats.md for the rules.
//
// `destination` may be `original`. An existing file is replaced only once the new one is complete.
// Returns the index of the new file. Can be called from any thread, and never throws.
[[nodiscard]] std::variant<ProjectIndexPtr, SaveError> UpdateProject(
    const Scene& scene, const ProjectIndex& index, const std::filesystem::path& original,
    const FileStamp& stamp, const std::filesystem::path& destination);

}  // namespace mulciber

#endif  // MULCIBER_CORE_IO_PROJECT_UPDATER_H_
