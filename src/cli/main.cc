// mulciber-cli: what can be done without a window. A program of its own, because on Windows one
// with windows can't write to the terminal that it was started from.
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <array>
#include <csignal>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "cli/convert.h"
#include "cli/model_files.h"
#include "cli/repair.h"
#include "core/profile/profile.h"
#include "plugins/plugin_list.h"

namespace {

constexpr int kFailed = 1;
constexpr int kWrongUse = 2;
constexpr int kFaultsLeft = 3;

mulciber::LoadProgress progress;

std::optional<double> MillimetersOf(const QString& unit) {
  struct Unit {
    QLatin1StringView name;
    double millimeters = 1;
  };
  constexpr std::array kUnits = {
      Unit{QLatin1StringView("um"), 0.001}, Unit{QLatin1StringView("mm"), 1},
      Unit{QLatin1StringView("cm"), 10},    Unit{QLatin1StringView("m"), 1000},
      Unit{QLatin1StringView("in"), 25.4},  Unit{QLatin1StringView("ft"), 304.8}};
  for (const Unit& known : kUnits) {
    if (unit == known.name) {
      return known.millimeters;
    }
  }
  return std::nullopt;
}

// As in the app, so that what is turned off there isn't used here. The defaults if they can't be
// read.
mulciber::Settings SettingsOfUser() {
  constexpr const char* kVariable = "MULCIBER_PROFILE";
  mulciber::ProfilePlaces places;
  if (qEnvironmentVariableIsSet(kVariable)) {
    places.environment = qEnvironmentVariable(kVariable).toStdU16String();
  }
  const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
  places.standard_folder =
      std::filesystem::path(folder.toStdU16String()) / "io.github.kinshadow" / "mulciber";
  const mulciber::ProfileLocation location = mulciber::FindProfile(places);
  const auto profile = mulciber::ReadProfile(location.path);
  const auto* const found = std::get_if<mulciber::Profile>(&profile);
  return found != nullptr ? found->settings : mulciber::Settings{};
}

int Run(const QCoreApplication& app) {
  QCommandLineParser parser;
  parser.setApplicationDescription(
      "Works with 3D models without a window.\n\n"
      "convert: Writes a model in the format that the name of the output ends with.\n"
      "repair: Repairs all objects of a model, and writes it. 3MF files keep their other "
      "settings.\n"
      "        The exit code is 3 if the output still has faults.");
  parser.addHelpOption();
  parser.addVersionOption();
  const QCommandLineOption unit(
      "unit", "The unit of the input, whatever the file says: um, mm, cm, m, in or ft.", "unit");
  parser.addOption(unit);
  const QCommandLineOption up(
      "up", "What points up in the input, if it lies on its side: x, y, z, -x, -y or -z.", "axis");
  parser.addOption(up);
  const QCommandLineOption overwrite("overwrite", "Replace the output if it exists.");
  parser.addOption(overwrite);
  const QCommandLineOption script(
      "script",
      "For repair: simple, standard, rebuild, or the name of one of your own. The usual one is "
      "standard.",
      "name", "standard");
  parser.addOption(script);
  const QCommandLineOption repair_memory(
      "repair-memory",
      "For repair: about how much memory it may use, in MB, or 0 for any amount. Usually what the "
      "settings of the app say.",
      "size");
  parser.addOption(repair_memory);
  parser.addPositionalArgument("command", "convert or repair");
  parser.addPositionalArgument("input", "The file to read.");
  parser.addPositionalArgument("output", "The file to write.");
  parser.process(app);

  const QStringList arguments = parser.positionalArguments();
  if (arguments.size() != 3 || (arguments[0] != "convert" && arguments[0] != "repair")) {
    std::cerr << parser.helpText().toStdString();
    return kWrongUse;
  }
  const bool is_repair = arguments[0] == "repair";
  if (!is_repair && (parser.isSet(script) || parser.isSet(repair_memory))) {
    std::cerr << "--script and --repair-memory are only for repair.\n";
    return kWrongUse;
  }
  mulciber::ModelFiles files{.input = arguments[1].toStdU16String(),
                             .output = arguments[2].toStdU16String(),
                             .overwrite = parser.isSet(overwrite)};
  if (parser.isSet(unit)) {
    files.millimeters_per_unit = MillimetersOf(parser.value(unit));
    if (!files.millimeters_per_unit) {
      std::cerr << "The unit must be um, mm, cm, m, in or ft.\n";
      return kWrongUse;
    }
  }

  if (parser.isSet(up)) {
    const QStringList axes = {"z", "y", "x", "-z", "-y", "-x"};  // As in mulciber::Up.
    const auto axis = axes.indexOf(parser.value(up));
    if (axis < 0) {
      std::cerr << "What points up must be x, y, z, -x, -y or -z.\n";
      return kWrongUse;
    }
    files.up = static_cast<mulciber::Up>(axis);
  }

  mulciber::Settings settings = SettingsOfUser();
  if (parser.isSet(repair_memory)) {
    bool is_number = false;
    const int size = parser.value(repair_memory).toInt(&is_number);
    if (!is_number || (size != 0 && (size < mulciber::kMinimumRepairMemory ||
                                     size > mulciber::kMaximumRepairMemory))) {
      std::cerr << "The memory for repairs must be 0, or from " << mulciber::kMinimumRepairMemory
                << " to " << mulciber::kMaximumRepairMemory << " MB.\n";
      return kWrongUse;
    }
    settings.repair.memory_limit = {size};
  }

  // Leaves no half-written file.
  std::signal(SIGINT, [](int) { progress.canceled = true; });
  const mulciber::PluginList plugins(mulciber::PluginPlaces::Standard(), settings.plugins);
  std::vector<std::string> warnings;
  std::optional<mulciber::Failure> failure;
  mulciber::RepairReport report;
  if (is_repair) {
    auto result = mulciber::Repair(plugins,
                                   {.files = std::move(files),
                                    .script = parser.value(script).toStdString(),
                                    .settings = settings.repair},
                                   progress, warnings);
    if (auto* const error = std::get_if<mulciber::Failure>(&result)) {
      failure = std::move(*error);
    } else {
      report = std::get<mulciber::RepairReport>(std::move(result));
    }
  } else {
    failure = mulciber::Convert(plugins, files, progress, warnings);
  }
  for (const std::string& warning : warnings) {
    std::cerr << "Note: " << warning << '\n';
  }
  if (failure) {
    std::cerr << failure->text << '\n';
    return kFailed;
  }
  for (const std::string& line : report.lines) {
    std::cout << line << '\n';
  }
  return report.faults_left > 0 ? kFaultsLeft : 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("mulciber-cli");
    QCoreApplication::setApplicationVersion(APP_VERSION);
    return Run(app);
  } catch (const std::exception& error) {
    std::fputs(error.what(), stderr);
    return kFailed;
  }
}
