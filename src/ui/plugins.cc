#include "plugins.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QFuture>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPromise>
#include <QSaveFile>
#include <QStringList>
#include <QThreadPool>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <system_error>
#include <utility>
#include <variant>

#include "core/input/input_map.h"
#include "user_settings.h"

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcPlugins, "mulciber.plugins")

using Unpacked = std::variant<UnpackedPlugin, PluginPackageError>;

QVariantMap Describe(const PluginInfo& plugin) {
  QStringList opens;
  QStringList exports;
  for (const PluginInfo::Format& format : plugin.formats) {
    if (plugin.imports) {
      opens.append(QString::fromStdString(format.name));
    }
    if (plugin.exports) {
      exports.append(QString::fromStdString(format.name));
    }
  }
  QStringList tools;
  for (const PluginInfo::Tool& tool : plugin.tools) {
    tools.append(QString::fromStdString(tool.name));
  }
  QStringList abilities;
  if (!opens.isEmpty()) {
    abilities.append(Plugins::tr("Opens %1").arg(opens.join(", ")));
  }
  if (!exports.isEmpty()) {
    abilities.append(Plugins::tr("Exports %1").arg(exports.join(", ")));
  }
  if (!tools.isEmpty()) {
    abilities.append(Plugins::tr("Tools: %1").arg(tools.join(", ")));
  }
  return {{"id", QString::fromStdString(plugin.id)},
          {"name", QString::fromStdString(plugin.name)},
          {"version", QString::fromStdString(plugin.version)},
          {"author", QString::fromStdString(plugin.author)},
          {"license", QString::fromStdString(plugin.license)},
          {"abilities", abilities.join(". ")},
          {"isIncluded", plugin.is_included},
          {"isEnabled", plugin.is_enabled},
          {"fits", plugin.fits}};
}

QString Describe(PluginPackageError error, const QString& file) {
  switch (error) {
    case PluginPackageError::kCannotRead:
      return Plugins::tr("“%1” can't be read. Check that you may open it.").arg(file);
    case PluginPackageError::kNotAPlugin:
      return Plugins::tr("“%1” isn't a plugin, or it is damaged.").arg(file);
    case PluginPackageError::kTooLarge:
      return Plugins::tr("“%1” is too large for a plugin.").arg(file);
    case PluginPackageError::kOtherInterface:
      return Plugins::tr(
                 "“%1” is for another version of Mulciber. Look for a version of the "
                 "plugin that fits yours.")
          .arg(file);
    case PluginPackageError::kOtherSystem:
      return Plugins::tr("“%1” has nothing for this operating system.").arg(file);
    case PluginPackageError::kIncluded:
      return Plugins::tr(
                 "“%1” has the ID of a plugin that comes with Mulciber, which can't be "
                 "replaced.")
          .arg(file);
    case PluginPackageError::kCannotWrite:
      break;
  }
  return Plugins::tr("“%1” can't be unpacked. Check that the disk has space.").arg(file);
}

}  // namespace

Plugins::Plugins(QObject* parent) : QObject(parent), list_(std::make_shared<const PluginList>()) {
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &Plugins::FollowSettings);
  connect(this, &Plugins::ran, this, &Plugins::HandleRun, Qt::QueuedConnection);
}

Plugins& Plugins::Instance() {
  static auto* const instance = new Plugins(QCoreApplication::instance());
  return *instance;
}

Plugins* Plugins::create(QQmlEngine* /*engine*/, QJSEngine* /*script_engine*/) {
  Plugins* const instance = &Instance();
  QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
  return instance;
}

void Plugins::Use(const PluginPlaces& places) {
  places_ = places;
  ReadCrashes();
  FindAgain();
}

void Plugins::FindAgain() {
  settings_ = UserSettings::Instance().settings().plugins;
  // Runs end on other threads. The application waits for those before it deletes this.
  const auto observe = [this](const std::string& id, bool crashed) {
    emit ran(QString::fromStdString(id), crashed);
  };
  list_ = std::make_shared<const PluginList>(places_, settings_, observe);
  emit changed();
}

void Plugins::FollowSettings() {
  if (UserSettings::Instance().settings().plugins != settings_) {
    FindAgain();
  }
}

const PluginInfo* Plugins::Find(const std::string& id) const {
  const auto found = std::ranges::find(list_->all(), id, &PluginInfo::id);
  return found != list_->all().end() ? &*found : nullptr;
}

std::vector<Plugins::FoundTool> Plugins::AllTools() const {
  std::vector<FoundTool> result;
  for (const PluginInfo& plugin : list_->plugins()) {
    for (const PluginInfo::Tool& tool : plugin.tools) {
      std::string action(kPluginPrefix);
      action.append(plugin.id).append(":").append(tool.id);
      result.push_back({std::move(action), &plugin, &tool});
    }
  }
  return result;
}

std::optional<Plugins::FoundTool> Plugins::FindTool(std::string_view action) const {
  std::vector<FoundTool> all = AllTools();
  const auto found = std::ranges::find(all, action, &FoundTool::action);
  return found != all.end() ? std::optional(std::move(*found)) : std::nullopt;
}

QVariantList Plugins::tools() const {
  QVariantList result;
  for (const FoundTool& found : AllTools()) {
    result.append(QVariantMap{{"actionId", QString::fromStdString(found.action)},
                              {"name", QString::fromStdString(found.tool->name)},
                              {"about", QString::fromStdString(found.tool->about)},
                              {"needsSelection", found.tool->needs_selection}});
  }
  return result;
}

QVariantList Plugins::items() const {
  QVariantList result;
  for (const PluginInfo& plugin : list_->all()) {
    result.append(Describe(plugin));
  }
  return result;
}

QVariantList Plugins::contests() const {
  QVariantList result;
  for (const PluginList::Contest& contest : list_->Contests()) {
    QStringList names;
    QStringList ids;
    for (const PluginInfo* const plugin : contest.plugins) {
      names.append(QString::fromStdString(plugin->name));
      ids.append(QString::fromStdString(plugin->id));
    }
    result.append(QVariantMap{{"isExport", contest.is_export},
                              {"extension", QString::fromStdString(contest.extension)},
                              {"names", names},
                              {"ids", ids}});
  }
  return result;
}

QVariantMap Plugins::offered() const {
  if (!offered_) {
    return {};
  }
  QVariantMap result = Describe(offered_->info());
  const PluginInfo* const earlier = Find(offered_->info().id);
  result.insert("earlierVersion",
                earlier != nullptr ? QString::fromStdString(earlier->version) : QString());
  return result;
}

void Plugins::setEnabled(const QString& id, bool enabled) {
  PluginSettings settings = UserSettings::Instance().settings().plugins;
  if (enabled) {
    settings.enabled.erase(id.toStdString());
    // It gets as many chances as a new one.
    if (crashes_.erase(id.toStdString()) > 0) {
      WriteCrashes();
    }
  } else {
    settings.enabled.insert_or_assign(id.toStdString(), false);
  }
  UserSettings::Instance().SetPlugins(settings);
}

void Plugins::choose(bool is_export, const QString& extension, const QString& id) {
  PluginSettings settings = UserSettings::Instance().settings().plugins;
  (is_export ? settings.to_export : settings.to_open)
      .insert_or_assign(extension.toStdString(), id.toStdString());
  UserSettings::Instance().SetPlugins(settings);
}

bool Plugins::isPackage(const QUrl& file) {
  return file.isLocalFile() &&
         QFileInfo(file.toLocalFile()).suffix().compare("mulciberplugin", Qt::CaseInsensitive) == 0;
}

void Plugins::lookAt(const QUrl& file) {
  if (is_unpacking_ || offered_) {
    return;
  }
  const QString name = QFileInfo(file.toLocalFile()).fileName();
  if (!file.isLocalFile()) {
    emit failed(tr("Plugins can only be installed from this computer."));
    return;
  }
  is_unpacking_ = true;
  emit isUnpackingChanged();
  const auto promise = std::make_shared<QPromise<Unpacked>>();
  promise->future().then(this, [this, name](QFuture<Unpacked> future) {
    is_unpacking_ = false;
    emit isUnpackingChanged();
    Unpacked result = future.takeResult();
    if (const auto* const error = std::get_if<PluginPackageError>(&result)) {
      qCWarning(lcPlugins) << "a plugin wasn't unpacked, error" << static_cast<int>(*error);
      emit failed(Describe(*error, name));
      return;
    }
    offered_ = std::get<UnpackedPlugin>(std::move(result));
    emit offeredChanged();
    emit offer();
  });
  const std::filesystem::path path = file.toLocalFile().toStdU16String();
  QThreadPool::globalInstance()->start([promise, path, places = places_] {
    promise->start();
    promise->addResult(UnpackedPlugin::Unpack(path, places));
    promise->finish();
  });
}

void Plugins::install() {
  if (!offered_) {
    return;
  }
  const std::string id = offered_->info().id;
  const QString name = QString::fromStdString(offered_->info().name);
  const bool is_installed = offered_->Install();
  refuse();
  if (!is_installed) {
    emit failed(tr("“%1” can't be installed. If an earlier version of it is just reading or "
                   "writing a file, wait and try again.")
                    .arg(name));
    return;
  }
  if (crashes_.erase(id) > 0) {
    WriteCrashes();
  }
  // Someone who installs it wants to use it.
  PluginSettings settings = UserSettings::Instance().settings().plugins;
  settings.enabled.erase(id);
  UserSettings::Instance().SetPlugins(settings);
  FindAgain();
  emit installed(name);
}

void Plugins::refuse() {
  offered_.reset();
  emit offeredChanged();
}

void Plugins::remove(const QString& id) {
  const PluginInfo* const plugin = Find(id.toStdString());
  if (plugin == nullptr) {
    return;
  }
  if (!RemovePlugin(*plugin)) {
    emit failed(tr("“%1” can't be removed. If it is just reading or writing a file, wait and try "
                   "again.")
                    .arg(QString::fromStdString(plugin->name)));
    return;
  }
  Forget(id.toStdString());
  FindAgain();
}

void Plugins::Forget(const std::string& id) {
  if (crashes_.erase(id) > 0) {
    WriteCrashes();
  }
  PluginSettings settings = UserSettings::Instance().settings().plugins;
  settings.enabled.erase(id);
  const auto is_for_it = [&id](const auto& choice) { return choice.second == id; };
  std::erase_if(settings.to_open, is_for_it);
  std::erase_if(settings.to_export, is_for_it);
  UserSettings::Instance().SetPlugins(settings);
  // Otherwise nothing would show why these keys do nothing.
  CustomInputs inputs = UserSettings::Instance().settings().controls.inputs;
  const std::string start = std::string(kPluginPrefix) + id + ":";
  if (std::erase_if(inputs,
                    [&start](const auto& entry) { return entry.first.starts_with(start); }) > 0) {
    UserSettings::Instance().SetInputs(inputs);
  }
}

void Plugins::HandleRun(const QString& plugin_id, bool crashed) {
  const std::string id = plugin_id.toStdString();
  constexpr int kMaxCrashes = 3;
  if (!crashed) {
    if (crashes_.erase(id) > 0) {
      WriteCrashes();
    }
    return;
  }
  const int count = ++crashes_[id];
  qCWarning(lcPlugins) << "a plugin crashed, times in a row:" << count;
  WriteCrashes();
  const PluginInfo* const plugin = Find(id);
  if (count < kMaxCrashes || plugin == nullptr || !plugin->is_enabled) {
    return;
  }
  const QString name = QString::fromStdString(plugin->name);
  setEnabled(plugin_id, false);
  emit turnedOff(name);
}

void Plugins::ReadCrashes() {
  constexpr qint64 kMaxSize = 1 << 20;
  crashes_.clear();
  QFile file(places_.installed / ".crashes.json");
  if (places_.installed.empty() || !file.open(QIODevice::ReadOnly)) {
    return;
  }
  const QJsonObject root = QJsonDocument::fromJson(file.read(kMaxSize)).object();
  for (auto entry = root.begin(); entry != root.end(); ++entry) {
    if (const int count = entry.value().toInt(); count > 0) {
      crashes_[entry.key().toStdString()] = count;
    }
  }
}

void Plugins::WriteCrashes() const {
  if (places_.installed.empty()) {
    return;
  }
  std::error_code error;
  std::filesystem::create_directories(places_.installed, error);
  QJsonObject root;
  for (const auto& [id, count] : crashes_) {
    root.insert(QString::fromStdString(id), count);
  }
  QSaveFile file(QString::fromStdU16String((places_.installed / ".crashes.json").u16string()));
  // Without it, a plugin gets a few more chances.
  if (file.open(QIODevice::WriteOnly)) {
    file.write(QJsonDocument(root).toJson());
    file.commit();
  }
}

}  // namespace mulciber
