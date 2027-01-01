#ifndef MULCIBER_UI_PLUGIN_TOOL_H_
#define MULCIBER_UI_PLUGIN_TOOL_H_

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration>
#include <map>
#include <string>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/vector.h"
#include "object_change_tool.h"
#include "plugins/plugin_list.h"

namespace mulciber {

// Runs the tools of plugins (PL5). What the user sets stays until the app ends.
class PluginTool : public ObjectChangeTool {
  Q_OBJECT
  QML_ELEMENT
  // The action of the tool that is chosen, as in Plugins::tools.
  Q_PROPERTY(QString action READ action NOTIFY toolChanged)
  Q_PROPERTY(QString title READ title NOTIFY toolChanged)
  Q_PROPERTY(QString about READ about NOTIFY toolChanged)
  // Its settings. Each has: id, name, about, kind (number, switch, choice, text, color or
  // filament), isWhole, unit, and for a choice the lists ids and names.
  Q_PROPERTY(QVariantList fields READ fields NOTIFY toolChanged)
  // By the IDs of the settings: numbers, booleans, and texts for all others. A filament counts from
  // 1.
  Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
  // The colors of the document's filaments.
  Q_PROPERTY(QStringList filaments READ filaments NOTIFY changed)
  // What the plugin says about the result, one in each line.
  Q_PROPERTY(QString warnings READ warnings NOTIFY changed)

 public:
  explicit PluginTool(QObject* parent = nullptr);

  // Another tool, which doesn't start it. False if there is none for this action.
  bool Choose(const QString& action);
  // Where new objects go if nothing is selected.
  void SetTarget(const Vec3d& target) { target_ = target; }

  QString action() const { return action_; }
  QString title() const { return QString::fromStdString(tool_.name); }
  QString about() const { return QString::fromStdString(tool_.about); }
  QVariantList fields() const;
  QVariantMap values() const;
  QStringList filaments() const;
  QString warnings() const;
  // How many objects change.
  QString summary() const override;

  // The nearest value that the tool can work with is used.
  Q_INVOKABLE void setValue(const QString& id, const QVariant& value);

 signals:
  void toolChanged();

 protected:
  Job MakeJob() const override;
  QString name() const override { return title(); }
  QString TextOf(ObjectChangeError error) const override;
  bool worksWithoutObjects() const override { return !tool_.needs_selection; }
  void Commit(const ChangedObjects& result) override;

 private:
  void FollowPlugins();
  // Those that the tool can work with now.
  ToolValues CurrentValues() const;

  QString action_;
  std::string plugin_;
  PluginInfo::Tool tool_;
  Vec3d target_;
  std::map<QString, ToolValues> chosen_;  // By action.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_PLUGIN_TOOL_H_
