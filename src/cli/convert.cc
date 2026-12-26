#include "cli/convert.h"

#include <algorithm>
#include <system_error>
#include <utility>
#include <variant>

#include "core/document/document.h"
#include "core/io/project_writer.h"
#include "plugins/export_file.h"
#include "plugins/import_file.h"

namespace mulciber {
namespace {

bool Is3mf(const std::filesystem::path& path) {
  std::string extension = path.extension().string();
  std::ranges::transform(extension, extension.begin(), [](char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
  });
  return extension == ".3mf";
}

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

ConvertResult Failure(std::string error) { return {.error = std::move(error), .warnings = {}}; }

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

ConvertResult Convert(const PluginList& plugins, const ConvertOptions& options,
                      LoadProgress& progress) {
  const bool from_3mf = Is3mf(options.input);
  const bool to_3mf = Is3mf(options.output);
  if (from_3mf && to_3mf) {
    return Failure("Both files are 3MF, so there is nothing to convert.");
  }
  std::error_code error;
  if (std::filesystem::equivalent(options.input, options.output, error)) {
    return Failure("The output is the input.");
  }
  if (!options.overwrite) {
    const auto companions = CompanionsOf(plugins, options.output);
    if (Exists(options.output) || std::ranges::any_of(companions, Exists)) {
      return Failure(
          "The output, or a file that belongs to it, exists. Use --overwrite to replace it.");
    }
  }

  ConvertResult result;
  Scene scene;
  if (from_3mf) {
    auto loaded = LoadProject(options.input, progress);
    if (const auto* failure = std::get_if<LoadError>(&loaded)) {
      return Failure(Describe(*failure));
    }
    scene = std::move(std::get<LoadedProject>(loaded).scene);
    if (options.millimeters_per_unit || options.up != Up::kZ) {
      result.warnings.emplace_back(
          "A 3MF file says its unit and what is up, so --unit and --up were not used.");
    }
  } else {
    const auto imported = ImportFile(plugins, options.input, progress);
    if (const auto* failure = std::get_if<LoadError>(&imported)) {
      return Failure(Describe(*failure));
    }
    const auto& file = std::get<ImportedFile>(imported);
    if (file.NeedsUnit() && !options.millimeters_per_unit) {
      return Failure(
          "The input doesn't say its unit, and its size is unlikely in millimeters. Use --unit.");
    }
    scene = PlaceImported(
        file, options.millimeters_per_unit.value_or(file.millimeters_per_unit.value_or(1)),
        options.up);
    if (!to_3mf) {
      Restore(scene, file.scene.WorldBounds().value_or(Bounds{}), options.up);
    }
    result.warnings = file.warnings;
  }

  if (to_3mf) {
    if (progress.canceled) {
      return Failure("Canceled.");
    }
    if (const auto failure = WriteProject(scene, options.output, APP_VERSION)) {
      return Failure(*failure == SaveError::kOutOfMemory
                         ? "There isn't enough memory to write the output."
                         : "The output can't be written.");
    }
    return result;
  }
  const auto exported = ExportFile(plugins, scene, {}, options.output, progress);
  if (const auto* failure = std::get_if<ExportError>(&exported)) {
    return Failure(Describe(*failure));
  }
  const auto& report = std::get<ExportReport>(exported);
  if (report.left_out_parts) {
    result.warnings.emplace_back("Holes and other parts that aren't printed were left out.");
  }
  if (report.has_approximate_paint) {
    result.warnings.emplace_back("Painting is only as fine as the triangles.");
  }
  result.warnings.insert(result.warnings.end(), report.warnings.begin(), report.warnings.end());
  return result;
}

}  // namespace mulciber
