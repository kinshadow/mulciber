#include "plugins/plugin_list.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <system_error>
#include <utility>

#include "mulciber_plugin.h"
#include "platform/shared_library.h"

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcPlugins, "mulciber.plugins")

std::filesystem::path ToPath(const QString& text) { return {text.toStdU16String()}; }

// Without characters that could make it look like something else, or fill the window.
std::string SafeText(QString text) {
  constexpr qsizetype kMaxLength = 200;
  for (QChar& c : text) {
    if (!c.isPrint()) {
      c = ' ';
    }
  }
  return text.simplified().left(kMaxLength).toStdString();
}

// Such as "io.github.example.foo". It is also the name of a folder, and the same on systems that
// ignore case.
bool IsId(std::string_view id) {
  constexpr std::size_t kMaxLength = 100;
  constexpr std::string_view kAllowed = "abcdefghijklmnopqrstuvwxyz0123456789-_.";
  return !id.empty() && id.size() <= kMaxLength &&
         id.find_first_not_of(kAllowed) == std::string_view::npos && !id.starts_with('.') &&
         !id.ends_with('.');
}

// It becomes part of the name of a file.
bool IsExtension(std::string_view extension) {
  constexpr std::size_t kMaxLength = 20;
  constexpr std::string_view kAllowed = "abcdefghijklmnopqrstuvwxyz0123456789-_+";
  return !extension.empty() && extension.size() <= kMaxLength &&
         extension.find_first_not_of(kAllowed) == std::string_view::npos;
}

// Such as "height_map". It is a part of Python code.
bool IsModuleName(std::string_view name) {
  constexpr std::string_view kAllowed = "abcdefghijklmnopqrstuvwxyz0123456789_";
  return !name.empty() && name.find_first_not_of(kAllowed) == std::string_view::npos &&
         (name.front() < '0' || name.front() > '9');
}

std::optional<PluginInfo::Format> ReadFormat(const QJsonObject& object) {
  PluginInfo::Format result;
  // Parentheses have a meaning in lists of formats.
  QString name = object.value(QLatin1StringView("name")).toString();
  result.name = SafeText(name.remove('(').remove(')'));
  for (const auto& [key, extensions] :
       {std::pair{"extensions", &result.extensions}, std::pair{"companions", &result.companions}}) {
    for (const auto& value : object.value(QLatin1StringView(key)).toArray()) {
      std::string extension = value.toString().toLower().toStdString();
      if (!IsExtension(extension)) {
        return std::nullopt;
      }
      extensions->push_back(std::move(extension));
    }
  }
  return result;
}

constexpr std::size_t kMaxTools = 50;
constexpr std::size_t kMaxSettings = 30;
constexpr std::size_t kMaxChoices = 100;

std::string ToText(double number) {
  constexpr int kDigits = 15;
  return QString::number(number, 'g', kDigits).toStdString();
}

// The ID and the name that tools, settings and choices have. False if they can't be used.
bool ReadNames(const QJsonObject& object, std::string& id, std::string& name) {
  id = object.value(QLatin1StringView("id")).toString().toStdString();
  name = SafeText(object.value(QLatin1StringView("name")).toString());
  return IsModuleName(id) && !name.empty();
}

bool ReadNumber(const QJsonObject& object, PluginInfo::Setting& setting) {
  constexpr double kFarthest = 1e9;
  setting.minimum = object.value(QLatin1StringView("minimum")).toDouble(0);
  setting.maximum = object.value(QLatin1StringView("maximum")).toDouble(kFarthest);
  setting.is_whole = object.value(QLatin1StringView("whole")).toBool();
  setting.unit = object.value(QLatin1StringView("unit")).toString().toStdString();
  constexpr std::array<std::string_view, 4> kUnits = {"", "mm", "deg", "%"};
  return setting.minimum <= setting.maximum && setting.minimum >= -kFarthest &&
         setting.maximum <= kFarthest && std::ranges::count(kUnits, setting.unit) == 1;
}

bool ReadChoices(const QJsonObject& object, PluginInfo::Setting& setting) {
  const QJsonArray choices = object.value(QLatin1StringView("choices")).toArray();
  for (const auto& value : choices) {
    auto& [id, name] = setting.choices.emplace_back();
    if (!ReadNames(value.toObject(), id, name)) {
      return false;
    }
  }
  return !setting.choices.empty() && setting.choices.size() <= kMaxChoices;
}

std::optional<PluginInfo::Setting> ReadSetting(const QJsonObject& object) {
  using Setting = PluginInfo::Setting;
  Setting setting;
  const QString kind = object.value(QLatin1StringView("kind")).toString();
  const QJsonValue initial = object.value(QLatin1StringView("default"));
  std::string value = initial.toString().toStdString();
  bool is_fine = ReadNames(object, setting.id, setting.name);
  setting.about = SafeText(object.value(QLatin1StringView("about")).toString());
  if (kind == "number") {
    setting.kind = Setting::Kind::kNumber;
    is_fine = is_fine && ReadNumber(object, setting);
    setting.initial = ToText(setting.minimum);
    value = ToText(initial.toDouble(setting.minimum));
  } else if (kind == "switch") {
    setting.kind = Setting::Kind::kSwitch;
    setting.initial = "0";
    value = initial.toBool() ? "1" : "0";
  } else if (kind == "choice") {
    setting.kind = Setting::Kind::kChoice;
    is_fine = is_fine && ReadChoices(object, setting);
    setting.initial = is_fine ? setting.choices.front().first : std::string();
  } else if (kind == "text") {
    setting.kind = Setting::Kind::kText;
  } else if (kind == "color") {
    setting.kind = Setting::Kind::kColor;
    setting.initial = "#808080";
  } else if (kind == "filament") {
    setting.kind = Setting::Kind::kFilament;
  } else {
    is_fine = false;
  }
  if (!is_fine) {
    return std::nullopt;
  }
  setting.initial = CorrectedValue(setting, value);
  return setting;
}

std::optional<PluginInfo::Tool> ReadTool(const QJsonObject& object) {
  PluginInfo::Tool tool;
  if (!ReadNames(object, tool.id, tool.name)) {
    return std::nullopt;
  }
  tool.about = SafeText(object.value(QLatin1StringView("about")).toString());
  tool.needs_selection = object.value(QLatin1StringView("needs_selection")).toBool(true);
  for (const auto& value : object.value(QLatin1StringView("settings")).toArray()) {
    auto setting = ReadSetting(value.toObject());
    if (!setting || tool.settings.size() == kMaxSettings ||
        std::ranges::count(tool.settings, setting->id, &PluginInfo::Setting::id) > 0) {
      return std::nullopt;
    }
    tool.settings.push_back(*std::move(setting));
  }
  return tool;
}

// False if one can't be used.
bool ReadTools(const QJsonArray& array, std::vector<PluginInfo::Tool>& tools) {
  for (const auto& value : array) {
    auto tool = ReadTool(value.toObject());
    if (!tool || tools.size() == kMaxTools ||
        std::ranges::count(tools, tool->id, &PluginInfo::Tool::id) > 0) {
      return false;
    }
    tools.push_back(*std::move(tool));
  }
  return true;
}

// The chosen one first.
std::vector<const PluginInfo*> WithChosenFirst(
    std::vector<const PluginInfo*> plugins,
    const std::map<std::string, std::string, std::less<>>& choices, std::string_view extension) {
  if (const auto choice = choices.find(extension); choice != choices.end()) {
    std::ranges::stable_partition(
        plugins, [&choice](const PluginInfo* plugin) { return plugin->id == choice->second; });
  }
  return plugins;
}

}  // namespace

std::optional<PluginInfo> ReadPluginInfo(const std::filesystem::path& folder, bool is_included) {
  constexpr qint64 kMaxSize = 1 << 20;
  QFile file(folder / "plugin.json");
  if (!file.open(QIODevice::ReadOnly)) {
    return std::nullopt;
  }
  const QJsonObject root = QJsonDocument::fromJson(file.read(kMaxSize)).object();
  const auto text = [&root](const char* key) {
    return root.value(QLatin1StringView(key)).toString();
  };
  const std::string version =
      std::to_string(MULCIBER_INTERFACE_MAJOR) + "." + std::to_string(MULCIBER_INTERFACE_MINOR);
  const std::string entry = text("entry").toStdString();
  PluginInfo info{.id = text("id").toStdString(),
                  .name = SafeText(text("name")),
                  .version = SafeText(text("version")),
                  .author = SafeText(text("author")),
                  .license = SafeText(text("license")),
                  .formats = {},
                  .tools = {},
                  .imports = false,
                  .exports = false,
                  .folder = folder,
                  .entry = {},
                  .is_included = is_included};
  if (!IsId(info.id) || info.name.empty() || entry.empty() ||
      entry.find_first_of("/\\:.") != std::string::npos) {
    return std::nullopt;
  }
  info.fits = text("interface").toStdString() == version;
  if (text("kind") == "python") {
    if (!IsModuleName(entry)) {
      return std::nullopt;
    }
    info.kind = PluginInfo::Kind::kPython;
    info.entry = folder / "python" / entry / "__init__.py";
  } else {
    info.fits = info.fits && text("kind") == "native";
    const std::filesystem::path binaries = is_included ? folder : folder / "bin" / PluginSystem();
    info.entry = binaries / ToPath(QString::fromStdString(SharedLibraryName(entry)));
  }
  const QJsonArray provides = root.value(QLatin1StringView("provides")).toArray();
  info.imports = provides.contains(QLatin1StringView("importer"));
  info.exports = provides.contains(QLatin1StringView("exporter"));
  for (const auto& value : root.value(QLatin1StringView("formats")).toArray()) {
    auto format = ReadFormat(value.toObject());
    if (!format) {
      return std::nullopt;
    }
    info.formats.push_back(*std::move(format));
  }
  if (provides.contains(QLatin1StringView("tool")) &&
      !ReadTools(root.value(QLatin1StringView("tools")).toArray(), info.tools)) {
    return std::nullopt;
  }
  return info;
}

std::string CorrectedValue(const PluginInfo::Setting& setting, const std::string& value) {
  using Kind = PluginInfo::Setting::Kind;
  const QString text = QString::fromStdString(value);
  switch (setting.kind) {
    case Kind::kNumber: {
      bool is_number = false;
      double number = text.toDouble(&is_number);
      if (!is_number || !std::isfinite(number)) {
        return setting.initial;
      }
      if (setting.is_whole) {
        number = std::round(number);
      }
      return ToText(std::clamp(number, setting.minimum, setting.maximum));
    }
    case Kind::kSwitch:
      return value == "0" || value == "1" ? value : setting.initial;
    case Kind::kChoice:
      return std::ranges::any_of(setting.choices,
                                 [&value](const auto& choice) { return choice.first == value; })
                 ? value
                 : setting.initial;
    case Kind::kText: {
      QString safe = text;
      constexpr qsizetype kMaxLength = 1000;
      std::ranges::replace_if(safe, [](QChar c) { return c.unicode() < u' '; }, QChar(u' '));
      return safe.left(kMaxLength).toStdString();
    }
    case Kind::kColor: {
      static const QRegularExpression color("^#[0-9a-fA-F]{6}$");
      return color.match(text).hasMatch() ? text.toLower().toStdString() : setting.initial;
    }
    case Kind::kFilament: {
      bool is_number = false;
      const int number = text.toInt(&is_number);
      return is_number && number >= 1 ? std::to_string(number) : std::string("1");
    }
  }
  return setting.initial;
}

bool PluginInfo::Reads(std::string_view extension) const {
  return imports && std::ranges::any_of(formats, [extension](const Format& format) {
           return std::ranges::find(format.extensions, extension) != format.extensions.end();
         });
}

const PluginInfo::Format* PluginInfo::FormatToWrite(std::string_view extension) const {
  const auto found = std::ranges::find_if(formats, [extension](const Format& format) {
    return std::ranges::find(format.extensions, extension) != format.extensions.end();
  });
  return exports && found != formats.end() ? &*found : nullptr;
}

PluginPlaces PluginPlaces::Standard() {
  const std::filesystem::path app = ToPath(QCoreApplication::applicationDirPath());
  std::filesystem::path worker = app / "mulciber_worker";
  worker += ToPath(QCoreApplication::applicationFilePath()).extension();
  // In a macOS app, only programs may be beside the app.
  std::error_code error;
  const std::filesystem::path in_bundle = app.parent_path() / "Resources" / "plugins";
  const bool is_in_bundle = std::filesystem::is_directory(in_bundle, error);
  const std::filesystem::path python =
      is_in_bundle ? app.parent_path() / "Resources" / "python" : app / "mulciber_python";
  // The same for every program of Mulciber, whatever its name is.
  const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  return {worker, is_in_bundle ? in_bundle : app / "mulciber_plugins",
          data.isEmpty() ? std::filesystem::path()
                         : ToPath(data) / "io.github.kinshadow" / "mulciber" / "plugins",
          PythonIn(python)};
}

PluginList::PluginList(const PluginPlaces& places, PluginSettings settings, Observer observer)
    : worker_(places.worker),
      python_(places.python),
      settings_(std::move(settings)),
      observer_(std::move(observer)) {
  for (const bool is_included : {true, false}) {
    const std::filesystem::path& root = is_included ? places.included : places.installed;
    std::error_code error;
    std::vector<PluginInfo> found;
    for (std::filesystem::directory_iterator entry(root, error), end; !error && entry != end;
         entry.increment(error)) {
      std::error_code type_error;
      // What is only being installed or removed begins with a dot.
      if (!entry->is_directory(type_error) ||
          entry->path().filename().u8string().starts_with(u8'.')) {
        continue;
      }
      auto info = ReadPluginInfo(entry->path(), is_included);
      if (!info) {
        qCWarning(lcPlugins) << "a plugin has no usable plugin.json";
      } else if (std::ranges::find(all_, info->id, &PluginInfo::id) != all_.end()) {
        // Otherwise it could pretend to be the included one.
        qCWarning(lcPlugins) << "a plugin has the ID of an included one";
      } else {
        const auto enabled = settings_.enabled.find(info->id);
        info->is_enabled = enabled == settings_.enabled.end() || enabled->second;
        found.push_back(*std::move(info));
      }
    }
    std::ranges::sort(found, {}, &PluginInfo::id);
    std::ranges::move(found, std::back_inserter(all_));
  }
  std::ranges::copy_if(all_, std::back_inserter(plugins_),
                       [](const PluginInfo& plugin) { return plugin.is_enabled && plugin.fits; });
  if (plugins_.empty()) {
    qCWarning(lcPlugins) << "no plugins were found";
  }
}

std::vector<const PluginInfo*> PluginList::Readers(std::string_view extension) const {
  std::vector<const PluginInfo*> result;
  for (const PluginInfo& plugin : plugins_) {
    if (plugin.Reads(extension)) {
      result.push_back(&plugin);
    }
  }
  return WithChosenFirst(std::move(result), settings_.to_open, extension);
}

std::vector<const PluginInfo*> PluginList::Writers(std::string_view extension) const {
  std::vector<const PluginInfo*> result;
  for (const PluginInfo& plugin : plugins_) {
    if (plugin.FormatToWrite(extension) != nullptr) {
      result.push_back(&plugin);
    }
  }
  return WithChosenFirst(std::move(result), settings_.to_export, extension);
}

std::vector<PluginList::Contest> PluginList::Contests() const {
  std::set<std::string> extensions;
  for (const PluginInfo& plugin : plugins_) {
    for (const PluginInfo::Format& format : plugin.formats) {
      extensions.insert(format.extensions.begin(), format.extensions.end());
    }
  }
  std::vector<Contest> result;
  for (const bool is_export : {false, true}) {
    for (const std::string& extension : extensions) {
      auto plugins = is_export ? Writers(extension) : Readers(extension);
      if (plugins.size() > 1) {
        result.push_back({is_export, extension, std::move(plugins)});
      }
    }
  }
  return result;
}

void PluginList::Report(const std::string& id, bool crashed) const {
  if (observer_) {
    observer_(id, crashed);
  }
}

}  // namespace mulciber
