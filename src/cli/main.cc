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
#include <variant>

#include "cli/convert.h"
#include "core/profile/profile.h"
#include "plugins/plugin_list.h"

namespace {

constexpr int kFailed = 1;
constexpr int kWrongUse = 2;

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
mulciber::PluginSettings PluginSettingsOfUser() {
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
  return found != nullptr ? found->settings.plugins : mulciber::PluginSettings{};
}

int Run(const QCoreApplication& app) {
  QCommandLineParser parser;
  parser.setApplicationDescription(
      "Works with 3D models without a window.\n\n"
      "convert: Writes a model in the format that the name of the output ends with.");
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
  parser.addPositionalArgument("command", "convert");
  parser.addPositionalArgument("input", "The file to read.");
  parser.addPositionalArgument("output", "The file to write.");
  parser.process(app);

  const QStringList arguments = parser.positionalArguments();
  if (arguments.size() != 3 || arguments[0] != "convert") {
    std::cerr << parser.helpText().toStdString();
    return kWrongUse;
  }
  mulciber::ConvertOptions options{.input = arguments[1].toStdU16String(),
                                   .output = arguments[2].toStdU16String(),
                                   .overwrite = parser.isSet(overwrite)};
  if (parser.isSet(unit)) {
    options.millimeters_per_unit = MillimetersOf(parser.value(unit));
    if (!options.millimeters_per_unit) {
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
    options.up = static_cast<mulciber::Up>(axis);
  }

  // Leaves no half-written file.
  std::signal(SIGINT, [](int) { progress.canceled = true; });
  const mulciber::PluginList plugins(mulciber::PluginPlaces::Standard(), PluginSettingsOfUser());
  const mulciber::ConvertResult result = mulciber::Convert(plugins, options, progress);
  for (const std::string& warning : result.warnings) {
    std::cerr << "Note: " << warning << '\n';
  }
  if (!result.error.empty()) {
    std::cerr << result.error << '\n';
    return kFailed;
  }
  return 0;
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
