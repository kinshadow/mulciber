#include "plugin_tool.h"

#include <QColor>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <set>
#include <utility>
#include <variant>

#include "plugins.h"
#include "plugins/run_tool.h"

namespace mulciber {
namespace {

using Setting = PluginInfo::Setting;

QString NameOf(Setting::Kind kind) {
  switch (kind) {
    case Setting::Kind::kNumber:
      return "number";
    case Setting::Kind::kSwitch:
      return "switch";
    case Setting::Kind::kChoice:
      return "choice";
    case Setting::Kind::kText:
      return "text";
    case Setting::Kind::kColor:
      return "color";
    case Setting::Kind::kFilament:
      break;
  }
  return "filament";
}

QString Describe(const LoadError& error) {
  using Kind = LoadError::Kind;
  const QString detail = QString::fromStdString(error.detail);
  switch (error.kind) {
    case Kind::kImportFailed:
      return detail.isEmpty() ? PluginTool::tr("This didn't work.") : detail;
    case Kind::kPluginCrashed:
      return PluginTool::tr("The plugin “%1” stopped. Nothing was changed.").arg(detail);
    case Kind::kBadPlugin:
      return PluginTool::tr("The plugin “%1” can't be started.").arg(detail);
    case Kind::kNoWorker:
      return PluginTool::tr("A part of Mulciber is missing. Install Mulciber again.");
    case Kind::kOutOfMemory:
      return PluginTool::tr("There isn't enough memory for this.");
    case Kind::kUnknownFormat:
      return PluginTool::tr("The plugin isn't there any more.");
    case Kind::kCanceled:
      return PluginTool::tr("The plugin didn't finish.");
    default:
      return PluginTool::tr("The plugin made something that can't be used. Nothing was changed.");
  }
}

}  // namespace

PluginTool::PluginTool(QObject* parent) : ObjectChangeTool(parent) {
  connect(&Plugins::Instance(), &Plugins::changed, this, &PluginTool::FollowPlugins);
}

bool PluginTool::Choose(const QString& action) {
  const auto found = Plugins::Instance().FindTool(action.toStdString());
  if (!found) {
    return false;
  }
  setActive(false);
  action_ = action;
  plugin_ = found->plugin->id;
  tool_ = *found->tool;
  emit toolChanged();
  emit changed();
  return true;
}

void PluginTool::FollowPlugins() {
  // It may have been turned off, or replaced by another version.
  if (isActive() && !Choose(action_)) {
    setActive(false);
  }
}

QVariantList PluginTool::fields() const {
  QVariantList result;
  for (const Setting& setting : tool_.settings) {
    QStringList ids;
    QStringList names;
    for (const auto& [id, name] : setting.choices) {
      ids.append(QString::fromStdString(id));
      names.append(QString::fromStdString(name));
    }
    result.append(QVariantMap{{"id", QString::fromStdString(setting.id)},
                              {"name", QString::fromStdString(setting.name)},
                              {"about", QString::fromStdString(setting.about)},
                              {"kind", NameOf(setting.kind)},
                              {"isWhole", setting.is_whole},
                              {"unit", QString::fromStdString(setting.unit)},
                              {"ids", ids},
                              {"names", names}});
  }
  return result;
}

ToolValues PluginTool::CurrentValues() const {
  const auto chosen = chosen_.find(action_);
  ToolValues result;
  for (const Setting& setting : tool_.settings) {
    std::string value = setting.initial;
    if (chosen != chosen_.end()) {
      if (const auto found = chosen->second.find(setting.id); found != chosen->second.end()) {
        value = CorrectedValue(setting, found->second);
      }
    }
    if (setting.kind == Setting::Kind::kFilament) {
      // The document may have fewer than the one before.
      const auto count = static_cast<int>(filaments().size());
      value = std::to_string(std::min(std::max(QString::fromStdString(value).toInt(), 1), count));
    }
    result[setting.id] = value;
  }
  return result;
}

QVariantMap PluginTool::values() const {
  const ToolValues values = CurrentValues();
  QVariantMap result;
  for (const Setting& setting : tool_.settings) {
    const QString text = QString::fromStdString(values.at(setting.id));
    QVariant value = text;
    if (setting.kind == Setting::Kind::kNumber || setting.kind == Setting::Kind::kFilament) {
      value = text.toDouble();
    } else if (setting.kind == Setting::Kind::kSwitch) {
      value = text == "1";
    }
    result.insert(QString::fromStdString(setting.id), value);
  }
  return result;
}

QStringList PluginTool::filaments() const {
  QStringList result;
  if (document() != nullptr) {
    for (const Color& color : document()->scene()->filaments) {
      result.append(QColor(color.red, color.green, color.blue).name());
    }
  }
  return result;
}

void PluginTool::setValue(const QString& id, const QVariant& value) {
  const auto setting = std::ranges::find(tool_.settings, id.toStdString(), &Setting::id);
  if (setting == tool_.settings.end()) {
    return;
  }
  QString text = value.toString();
  if (setting->kind == Setting::Kind::kSwitch) {
    text = value.toBool() ? "1" : "0";
  } else if (setting->kind == Setting::Kind::kColor) {
    text = value.value<QColor>().name();
  }
  std::string corrected = CorrectedValue(*setting, text.toStdString());
  const ToolValues before = CurrentValues();
  chosen_[action_].insert_or_assign(setting->id, std::move(corrected));
  if (CurrentValues() != before) {
    Start();
  }
  // Also if it is the same, since something else may have been typed.
  emit changed();
}

ObjectChangeTool::Job PluginTool::MakeJob() const {
  ToolRequest request{.plugin = plugin_,
                      .tool = tool_.id,
                      .values = CurrentValues(),
                      .objects = {},
                      .part = document()->selected_part(),
                      .first_new_id = document()->NewObjectIds(kMaxNewObjects),
                      .target = target_,
                      .place = document()->PlaceOptions()};
  for (const InstanceId& copy : document()->selection()) {
    if (request.objects.empty() || request.objects.back().object != copy.object) {
      request.objects.push_back(copy);
    }
  }
  return [request = std::move(request), plugins = Plugins::Instance().list()](
             const Scene& scene, SolidProgress& progress) -> Result {
    auto done = RunTool(*plugins, scene, request, progress);
    if (const auto* error = std::get_if<LoadError>(&done)) {
      return Describe(*error);
    }
    return std::make_shared<const ToolResult>(std::get<ToolResult>(std::move(done)));
  };
}

// Only MakeJob() makes results, and never such an error.
QString PluginTool::TextOf(ObjectChangeError /*error*/) const { return tr("This didn't work."); }

QString PluginTool::summary() const {
  const auto* const now = static_cast<const ToolResult*>(result());
  if (now == nullptr) {
    return {};
  }
  if (!now->is_changed) {
    return tr("This changes nothing.");
  }
  std::set<ObjectId> added;
  for (const InstanceId& copy : now->added) {
    added.insert(copy.object);
  }
  QStringList parts;
  const auto add = [&parts](const QString& text, std::size_t count) {
    if (count > 0) {
      parts.append(text.arg(count));
    }
  };
  add(tr("Changed objects: %1."), now->changed);
  add(tr("New objects: %1."), added.size());
  add(tr("Removed objects: %1."), now->removed);
  return parts.join(' ');
}

QString PluginTool::warnings() const {
  const auto* const now = static_cast<const ToolResult*>(result());
  constexpr std::size_t kMost = 3;
  QStringList lines;
  if (now != nullptr) {
    const std::size_t shown = std::min(now->warnings.size(), kMost);
    for (std::size_t i = 0; i < shown; ++i) {
      lines.append(QString::fromStdString(now->warnings[i]));
    }
    if (now->warnings.size() > shown) {
      lines.append(tr("And %1 more.").arg(now->warnings.size() - shown));
    }
  }
  return lines.join('\n');
}

void PluginTool::Commit(const ChangedObjects& result) {
  const auto& done = static_cast<const ToolResult&>(result);
  if (done.added.empty()) {
    ObjectChangeTool::Commit(result);
  } else {
    document()->Apply(name(), done.scene, done.added);
  }
}

}  // namespace mulciber
