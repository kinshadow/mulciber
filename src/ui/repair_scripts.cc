#include "repair_scripts.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <map>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/mesh_ops/runner/operations.h"
#include "core/profile/profile.h"
#include "user_settings.h"

namespace mulciber {
namespace {

using Scripts = std::map<std::string, RepairScript, std::less<>>;

const Scripts& Own() { return UserSettings::Instance().settings().repair.scripts; }

QString NameOfIncluded(std::size_t index) {
  switch (index) {
    case 0:
      return RepairScripts::tr("Simple");
    case 1:
      return RepairScripts::tr("Standard");
    default:
      return RepairScripts::tr("Rebuild");
  }
}

QString InWords(std::string_view text) {
  return QCoreApplication::translate("Operations", std::string(text).c_str());
}

std::filesystem::path ToPath(const QUrl& file) {
  return {QFileInfo(file.toLocalFile()).absoluteFilePath().toStdU16String()};
}

// Those that a script can have.
std::vector<const MeshOperation*> Choices() {
  std::vector<const MeshOperation*> result;
  for (const MeshOperation* operation : AllOperations()) {
    if (CanBeRepairStep(operation->info())) {
      result.push_back(operation);
    }
  }
  return result;
}

const MeshOperation* Find(const RepairStep& step) {
  const MeshOperation* const operation = FindOperation(step.operation);
  return operation != nullptr && CanBeRepairStep(operation->info()) ? operation : nullptr;
}

// Says everything, so that it stays as the user saw it.
RepairStep WithAllSettings(RepairStep step, const OperationInfo& info) {
  step.version = info.version;
  for (const SettingInfo& setting : info.settings) {
    step.settings.try_emplace(std::string(setting.id), setting.initial);
  }
  return step;
}

bool IsFree(const QString& name) {
  constexpr std::size_t kMaxLength = 100;
  const std::string text = name.toStdString();
  if (text.empty() || text.size() > kMaxLength || Own().contains(text)) {
    return false;
  }
  for (std::size_t i = 0; i < kIncludedRepairs.size(); ++i) {
    const auto id = QString::fromUtf8(kIncludedRepairs.at(i).data(),
                                      static_cast<qsizetype>(kIncludedRepairs.at(i).size()));
    if (name.compare(id, Qt::CaseInsensitive) == 0 ||
        name.compare(NameOfIncluded(i), Qt::CaseInsensitive) == 0) {
      return false;
    }
  }
  return true;
}

// `name`, or with a number if there is one already.
QString FreeName(const QString& name) {
  QString result = name;
  for (int number = 2; !IsFree(result) && number < 10'000; ++number) {
    result = RepairScripts::tr("%1 %2").arg(name.left(40)).arg(number);
  }
  return result;
}

}  // namespace

RepairScripts::RepairScripts(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::changed, this, [this] {
    // Another window may have removed it.
    if (isOwn() && !Own().contains(own_)) {
      own_.clear();
    }
    emit changed();
  });
}

QStringList RepairScripts::names() const {
  QStringList result;
  for (std::size_t i = 0; i < kIncludedRepairs.size(); ++i) {
    result.append(NameOfIncluded(i));
  }
  for (const auto& [name, script] : Own()) {
    result.append(QString::fromStdString(name));
  }
  return result;
}

int RepairScripts::current() const {
  if (!isOwn()) {
    return included_;
  }
  const auto place = std::distance(Own().begin(), Own().find(own_));
  return static_cast<int>(kIncludedRepairs.size()) + static_cast<int>(place);
}

void RepairScripts::setCurrent(int index) {
  const int included = static_cast<int>(kIncludedRepairs.size());
  if (index < 0 || index >= included + static_cast<int>(Own().size()) || index == current()) {
    return;
  }
  if (index < included) {
    included_ = index;
    own_.clear();
  } else {
    own_ = std::next(Own().begin(), index - included)->first;
  }
  emit changed();
}

QString RepairScripts::name() const {
  return isOwn() ? QString::fromStdString(own_)
                 : NameOfIncluded(static_cast<std::size_t>(included_));
}

QString RepairScripts::purpose() const {
  if (isOwn()) {
    return {};
  }
  switch (included_) {
    case 0:
      return tr("Closes the surface, and hardly changes the shape.");
    case 1:
      return tr(
          "What Repair does. Also separates what is joined wrongly, and merges what "
          "overlaps.");
    default:
      return tr(
          "Makes a new closed surface around everything, for what can't be repaired "
          "otherwise. Fine detail is lost.");
  }
}

QVariantList RepairScripts::steps() const {
  QVariantList result;
  for (const RepairStep& step : script()) {
    const MeshOperation* const operation = Find(step);
    if (operation == nullptr) {
      result.append(QVariantMap{{"name", QString::fromStdString(step.operation)},
                                {"note", tr("This version of Mulciber doesn't have this step.")},
                                {"settings", QVariantList()}});
      continue;
    }
    const OperationInfo& info = operation->info();
    QVariantList settings;
    for (const SettingInfo& setting : info.settings) {
      const auto given = step.settings.find(setting.id);
      settings.append(
          QVariantMap{{"id", QString::fromStdString(std::string(setting.id))},
                      {"name", InWords(setting.name)},
                      {"value", given != step.settings.end() ? given->second : setting.initial},
                      {"isSwitch", setting.is_switch},
                      {"isLength", setting.is_length},
                      {"isWhole", setting.is_whole}});
    }
    result.append(
        QVariantMap{{"name", InWords(info.name)},
                    {"note", step.version > 0 && step.version != info.version
                                 ? tr("Made with another version of this step, so the result may "
                                      "differ.")
                                 : QString()},
                    {"settings", settings}});
  }
  return result;
}

bool RepairScripts::canRun() const {
  return std::ranges::all_of(script(),
                             [](const RepairStep& step) { return Find(step) != nullptr; });
}

QStringList RepairScripts::operations() {
  QStringList result;
  for (const MeshOperation* operation : Choices()) {
    result.append(InWords(operation->info().name));
  }
  return result;
}

const RepairScript& RepairScripts::script() const {
  if (const auto own = Own().find(own_); own != Own().end()) {
    return own->second;
  }
  return *FindIncludedRepair(kIncludedRepairs.at(static_cast<std::size_t>(included_)));
}

void RepairScripts::copy() {
  RepairScript copied = script();
  for (RepairStep& step : copied) {
    if (const MeshOperation* const operation = Find(step); operation != nullptr && !isOwn()) {
      step = WithAllSettings(std::move(step), operation->info());
    }
  }
  const QString name = FreeName(tr("My %1").arg(this->name().left(40)));
  own_ = name.toStdString();
  Scripts scripts = Own();
  scripts.insert_or_assign(own_, std::move(copied));
  UserSettings::Instance().SetRepairScripts(scripts);
}

bool RepairScripts::rename(const QString& name) {
  const QString wanted = name.trimmed();
  if (!isOwn()) {
    return false;
  }
  if (wanted.toStdString() == own_) {
    return true;
  }
  if (!IsFree(wanted)) {
    return false;
  }
  Scripts scripts = Own();
  auto entry = scripts.extract(own_);
  own_ = wanted.toStdString();
  entry.key() = own_;
  scripts.insert(std::move(entry));
  UserSettings::Instance().SetRepairScripts(scripts);
  return true;
}

void RepairScripts::remove() {
  if (isOwn()) {
    Scripts scripts = Own();
    scripts.erase(std::exchange(own_, {}));
    UserSettings::Instance().SetRepairScripts(scripts);
  }
}

void RepairScripts::Change(const std::function<void(RepairScript&)>& change) {
  if (isOwn()) {
    Scripts scripts = Own();
    change(scripts[own_]);
    UserSettings::Instance().SetRepairScripts(scripts);
  }
}

void RepairScripts::addStep(int operation) {
  const std::vector<const MeshOperation*> choices = Choices();
  if (operation < 0 || operation >= static_cast<int>(choices.size())) {
    return;
  }
  const OperationInfo& info = choices[static_cast<std::size_t>(operation)]->info();
  Change([&info](RepairScript& script) {
    if (script.size() < kMaximumRepairSteps) {
      script.push_back(WithAllSettings({.operation = std::string(info.id)}, info));
    }
  });
}

void RepairScripts::removeStep(int step) {
  Change([step](RepairScript& script) {
    // One without steps does nothing, and isn't kept in the profile.
    if (step >= 0 && step < static_cast<int>(script.size()) && script.size() > 1) {
      script.erase(script.begin() + step);
    }
  });
}

void RepairScripts::moveStep(int step, int to) {
  Change([step, to](RepairScript& script) {
    const int count = static_cast<int>(script.size());
    if (step >= 0 && step < count && to >= 0 && to < count) {
      RepairStep moved = std::move(script[static_cast<std::size_t>(step)]);
      script.erase(script.begin() + step);
      script.insert(script.begin() + to, std::move(moved));
    }
  });
}

void RepairScripts::set(int step, const QString& setting, double value) {
  Change([&](RepairScript& script) {
    if (step < 0 || step >= static_cast<int>(script.size()) || !std::isfinite(value)) {
      return;
    }
    RepairStep& changed = script[static_cast<std::size_t>(step)];
    const MeshOperation* const operation = Find(changed);
    if (operation == nullptr) {
      return;
    }
    const OperationInfo& info = operation->info();
    const auto found = std::ranges::find(info.settings, setting.toStdString(), &SettingInfo::id);
    if (found != info.settings.end()) {
      changed.settings.insert_or_assign(
          std::string(found->id),
          std::clamp(found->is_whole ? std::round(value) : value, found->minimum, found->maximum));
    }
  });
}

bool RepairScripts::exportTo(const QUrl& file) const {
  Settings settings;
  settings.repair.scripts.emplace(name().toStdString(), script());
  return ExportProfile(ToPath(file), settings, {ProfileSection::kRepairScripts});
}

QString RepairScripts::importFrom(const QUrl& file) {
  const auto read = ReadProfileToImport(ToPath(file));
  const auto* const imported = std::get_if<ImportedProfile>(&read);
  if (imported == nullptr) {
    return tr("This file can't be read, or isn't one of Mulciber.");
  }
  const Scripts found = ImportInto({}, *imported, true).repair.scripts;
  if (found.empty()) {
    return tr("There is no repair script in this file.");
  }
  Scripts scripts = Own();
  QStringList added;
  for (const auto& [name, script] : found) {
    // The same one again, such as after a second click.
    if (const auto known = scripts.find(name); known != scripts.end() && known->second == script) {
      own_ = name;
      continue;
    }
    // Nothing of the user is replaced.
    QString free = QString::fromStdString(name).trimmed();
    for (int number = 2; !IsFree(free) || scripts.contains(free.toStdString()); ++number) {
      free = tr("%1 %2").arg(QString::fromStdString(name).trimmed().left(40)).arg(number);
    }
    own_ = free.toStdString();
    scripts.emplace(own_, script);
    added.append(free);
  }
  if (added.isEmpty()) {
    emit changed();
    return tr("You have this script already.");
  }
  UserSettings::Instance().SetRepairScripts(scripts);
  return tr("Added: %1").arg(added.join(", "));
}

}  // namespace mulciber
