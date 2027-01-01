#include "plugins/slicer_file.h"

#include <algorithm>
#include <cstddef>
#include <new>
#include <optional>
#include <utility>

#include "core/document/combine.h"
#include "core/geometry/parallel.h"
#include "core/io/project_writer.h"
#include "plugins/worker_process.h"

namespace mulciber {
namespace {

using Kind = ExportError::Kind;

// Thrown and caught only in this file.
class Canceled : public std::exception {};

bool HasRole(const Object& object, PartRole role) {
  return std::ranges::any_of(object.parts, [role](const Part& part) { return part.role == role; });
}

// The scene with the holes of each object cut, if that can be done.
Scene WithHolesCut(const Scene& scene, LoadProgress& progress, double share,
                   SlicerFileReport& report) {
  std::vector<std::size_t> cut;
  for (std::size_t i = 0; i < scene.objects.size(); ++i) {
    if (HasRole(scene.objects[i], PartRole::kNegative) &&
        HasRole(scene.objects[i], PartRole::kNormal)) {
      cut.push_back(i);
    }
  }
  std::vector<std::optional<Object>> results(cut.size());
  SolidProgress solids;
  ForEachInParallel(
      cut.size(),
      [&](std::size_t i) {
        const auto result = CutHoles(scene, {.objects = {scene.objects[cut[i]].id}}, solids);
        if (const auto* const done = std::get_if<CombineResult>(&result)) {
          results[i] = done->scene.objects[cut[i]];
        }
      },
      [&](double done) {
        progress.fraction = share * done;
        if (progress.canceled) {
          solids.Cancel();
        }
      });
  if (progress.canceled) {
    throw Canceled();
  }
  Scene whole = scene;
  for (std::size_t i = 0; i < cut.size(); ++i) {
    if (std::optional<Object>& result = results[i]) {
      whole.objects[cut[i]] = *std::move(result);
    } else {
      report.uncut.push_back(scene.objects[cut[i]].name);
    }
  }
  return whole;
}

std::variant<SlicerFileReport, ExportError> Write(const PluginList& plugins, const Scene& scene,
                                                  const std::filesystem::path& destination,
                                                  std::string_view version,
                                                  LoadProgress& progress) {
  if (scene.objects.empty()) {
    return ExportError{Kind::kNothingToExport, {}};
  }
  constexpr double kCutting = 0.5;
  SlicerFileReport report;
  const Scene whole = WithHolesCut(scene, progress, kCutting, report);
  const Scene printed = ForPlainFile(whole);
  for (std::size_t i = 0; i < whole.objects.size(); ++i) {
    const auto dropped = [&](const Part& part) {
      return part.role != PartRole::kNormal && part.role != PartRole::kNegative;
    };
    report.left_out_parts = report.left_out_parts ||
                            (printed.objects[i].parts.size() != whole.objects[i].parts.size() &&
                             std::ranges::any_of(whole.objects[i].parts, dropped));
  }
  if (ExtensionOf(destination) != "3mf") {
    const auto result = ExportFile(plugins, printed, {}, destination, progress);
    if (const auto* const error = std::get_if<ExportError>(&result)) {
      return *error;
    }
    return report;
  }
  if (const auto error = WriteProject(printed, destination, version)) {
    return ExportError{*error == SaveError::kOutOfMemory ? Kind::kOutOfMemory : Kind::kCannotWrite,
                       {}};
  }
  progress.fraction = 1;
  return report;
}

}  // namespace

std::variant<SlicerFileReport, ExportError> WriteForSlicer(const PluginList& plugins,
                                                           const Scene& scene,
                                                           const std::filesystem::path& destination,
                                                           std::string_view version,
                                                           LoadProgress& progress) {
  try {
    return Write(plugins, scene, destination, version, progress);
  } catch (const Canceled&) {
    return ExportError{Kind::kCanceled, {}};
  } catch (const std::bad_alloc&) {
    return ExportError{Kind::kOutOfMemory, {}};
  } catch (const std::exception&) {
    return ExportError{Kind::kCannotWrite, {}};
  }
}

}  // namespace mulciber
