#include "cli/model_files.h"

#include <algorithm>
#include <cstdint>
#include <system_error>
#include <utility>

#include "core/io/project_updater.h"
#include "plugins/export_file.h"

namespace mulciber {
namespace {

std::string WithDetail(std::string text, const std::string& detail) {
  return detail.empty() ? text : std::move(text) + " " + detail;
}

std::string Describe(const LoadError& error) {
  using Kind = LoadError::Kind;
  switch (error.kind) {
    case Kind::kCannotOpen:
      return "The input can't be read. Check that it exists and that you may open it.";
    case Kind::kNoModel:
    case Kind::kNothingToShow:
      return "The input holds no objects.";
    case Kind::kOnlySliced:
      return "The input holds a print that is already sliced, and no model.";
    case Kind::kUnsupportedExtension:
      return "The input needs a 3MF extension that Mulciber doesn't support: " + error.detail;
    case Kind::kEncrypted:
      return "The input is encrypted.";
    case Kind::kTooLarge:
      return "The input is too large.";
    case Kind::kOutOfMemory:
      return "There isn't enough memory to read the input.";
    case Kind::kCanceled:
      return "Canceled.";
    case Kind::kUnknownFormat:
      return "Mulciber doesn't know the format of the input.";
    case Kind::kPluginCrashed:
      return "The plugin \"" + error.detail + "\" stopped while reading. The file may be damaged.";
    case Kind::kBadPlugin:
      return "The plugin \"" + error.detail + "\" can't be started.";
    case Kind::kNoWorker:
      return "A part of Mulciber is missing. Install it again.";
    case Kind::kNotAPackage:
    case Kind::kDamaged:
    case Kind::kImportFailed:
      break;
  }
  return WithDetail("The input can't be read. It may be damaged.", error.detail);
}

std::string Describe(const ExportError& error) {
  using Kind = ExportError::Kind;
  switch (error.kind) {
    case Kind::kUnknownFormat:
      return "Mulciber can't write files with the extension of the output.";
    case Kind::kNothingToExport:
      return "The input holds no objects.";
    case Kind::kOutOfMemory:
      return "There isn't enough memory to write the output.";
    case Kind::kCanceled:
      return "Canceled.";
    case Kind::kNoWorker:
      return "A part of Mulciber is missing. Install it again.";
    case Kind::kBadPlugin:
      return "The plugin \"" + error.detail + "\" can't be started.";
    case Kind::kPluginCrashed:
      return "The plugin \"" + error.detail + "\" stopped while writing.";
    case Kind::kCannotWrite:
    case Kind::kFailed:
      break;
  }
  return WithDetail("The output can't be written.", error.detail);
}

std::string Describe(SaveError error) {
  switch (error) {
    case SaveError::kOutOfMemory:
      return "There isn't enough memory to write the output.";
    case SaveError::kOriginalChanged:
      return "The input was changed while it was in use.";
    case SaveError::kCannotWrite:
      break;
  }
  return "The output can't be written.";
}

// Puts everything back to where it was in the file, apart from the direction that points up.
void Restore(Scene& scene, const Bounds& original, Up up) {
  const Bounds placed = scene.WorldBounds().value_or(Bounds{});
  const double size = Length(original.size());
  const double scale = size > 0 ? Length(placed.size()) / size : 1;
  const Matrix4 move =
      Matrix4::Translation(TurnUp(up).TransformPoint(original.center()) * scale - placed.center());
  for (Object& object : scene.objects) {
    for (Instance& instance : object.instances) {
      instance.transform = move * instance.transform;
    }
  }
}

bool Exists(const std::filesystem::path& path) {
  std::error_code error;
  return std::filesystem::exists(path, error);
}

}  // namespace

bool Is3mf(const std::filesystem::path& path) {
  std::string extension = path.extension().string();
  std::ranges::transform(extension, extension.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return extension == ".3mf";
}

std::variant<InputModel, Failure> ReadModel(const PluginList& plugins, const ModelFiles& files,
                                            LoadProgress& progress,
                                            std::vector<std::string>& warnings) {
  std::error_code error;
  if (std::filesystem::equivalent(files.input, files.output, error)) {
    return Failure{"The output is the input."};
  }
  if (!files.overwrite) {
    const auto companions = CompanionsOf(plugins, files.output);
    if (Exists(files.output) || std::ranges::any_of(companions, Exists)) {
      return Failure{
          "The output, or a file that belongs to it, exists. Use --overwrite to replace it."};
    }
  }

  InputModel result;
  if (Is3mf(files.input)) {
    auto loaded = LoadProject(files.input, progress);
    if (const auto* failure = std::get_if<LoadError>(&loaded)) {
      return Failure{Describe(*failure)};
    }
    auto& project = std::get<LoadedProject>(loaded);
    result.scene = std::move(project.scene);
    if (!project.is_own_project) {
      result.index = project.index;
      result.stamp = project.stamp;
    }
    if (files.millimeters_per_unit || files.up != Up::kZ) {
      warnings.emplace_back(
          "A 3MF file says its unit and what is up, so --unit and --up were not used.");
    }
  } else {
    const auto imported = ImportFile(plugins, files.input, progress);
    if (const auto* failure = std::get_if<LoadError>(&imported)) {
      return Failure{Describe(*failure)};
    }
    const auto& file = std::get<ImportedFile>(imported);
    if (file.NeedsUnit() && !files.millimeters_per_unit) {
      return Failure{
          "The input doesn't say its unit, and its size is unlikely in millimeters. Use --unit."};
    }
    result.scene = PlaceImported(
        file, files.millimeters_per_unit.value_or(file.millimeters_per_unit.value_or(1)), files.up);
    if (!Is3mf(files.output)) {
      Restore(result.scene, file.scene.WorldBounds().value_or(Bounds{}), files.up);
    }
    warnings.insert(warnings.end(), file.warnings.begin(), file.warnings.end());
  }
  std::uint64_t next_id = 1;
  for (Object& object : result.scene.objects) {
    object.id = ObjectId{next_id++};
  }
  return result;
}

std::optional<Failure> WriteModel(const PluginList& plugins, const ModelFiles& files,
                                  const InputModel& input, const Scene& scene,
                                  LoadProgress& progress, std::vector<std::string>& warnings) {
  if (Is3mf(files.output)) {
    if (progress.canceled) {
      return Failure{"Canceled."};
    }
    std::optional<SaveError> error;
    if (input.index && input.stamp) {
      const auto updated =
          UpdateProject(scene, *input.index, files.input, *input.stamp, files.output);
      if (const auto* failure = std::get_if<SaveError>(&updated)) {
        error = *failure;
      }
    } else {
      error = WriteProject(scene, files.output, APP_VERSION);
    }
    return error ? std::optional(Failure{Describe(*error)}) : std::nullopt;
  }
  const auto exported = ExportFile(plugins, scene, {}, files.output, progress);
  if (const auto* failure = std::get_if<ExportError>(&exported)) {
    return Failure{Describe(*failure)};
  }
  const auto& report = std::get<ExportReport>(exported);
  if (report.left_out_parts) {
    warnings.emplace_back("Holes and other parts that aren't printed were left out.");
  }
  if (report.has_approximate_paint) {
    warnings.emplace_back("Painting is only as fine as the triangles.");
  }
  warnings.insert(warnings.end(), report.warnings.begin(), report.warnings.end());
  return std::nullopt;
}

}  // namespace mulciber
