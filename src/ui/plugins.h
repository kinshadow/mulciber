#ifndef MULCIBER_UI_PLUGINS_H_
#define MULCIBER_UI_PLUGINS_H_

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/profile/settings.h"
#include "plugins/plugin_list.h"
#include "plugins/plugin_package.h"

class QJSEngine;
class QQmlEngine;

namespace mulciber {

// The plugins in use, for QML and for the rest of ui/. There are none until Use() is called.
class Plugins : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  // Each has: id, name, version, author, license, abilities, isIncluded, isEnabled, fits.
  Q_PROPERTY(QVariantList items READ items NOTIFY changed)
  // What several plugins can do. Each has: isExport, extension, names, ids. The first is in use.
  Q_PROPERTY(QVariantList contests READ contests NOTIFY changed)
  // The tools of those in use. Each has: actionId, name, about, needsSelection.
  Q_PROPERTY(QVariantList tools READ tools NOTIFY changed)
  // What the user is asked about, as in `items`, and also: earlierVersion.
  Q_PROPERTY(QVariantMap offered READ offered NOTIFY offeredChanged)
  // True while a file is looked at.
  Q_PROPERTY(bool isUnpacking READ isUnpacking NOTIFY isUnpackingChanged)

 public:
  // A tool, and the action that starts it.
  struct FoundTool {
    std::string action;
    const PluginInfo* plugin = nullptr;
    const PluginInfo::Tool* tool = nullptr;
  };

  static Plugins& Instance();
  static Plugins* create(QQmlEngine* engine, QJSEngine* script_engine);

  void Use(const PluginPlaces& places);
  // Never null. Threads may keep it.
  const PluginListPtr& list() const { return list_; }

  // Of the plugins in use. Good until changed().
  std::vector<FoundTool> AllTools() const;
  std::optional<FoundTool> FindTool(std::string_view action) const;

  QVariantList items() const;
  QVariantList tools() const;
  QVariantList contests() const;
  QVariantMap offered() const;
  bool isUnpacking() const { return is_unpacking_; }

  Q_INVOKABLE void setEnabled(const QString& id, bool enabled);
  Q_INVOKABLE static void choose(bool is_export, const QString& extension, const QString& id);

  Q_INVOKABLE static bool isPackage(const QUrl& file);
  // Looks at a file, and then emits offer() or failed().
  Q_INVOKABLE void lookAt(const QUrl& file);
  // Answers the offer.
  Q_INVOKABLE void install();
  Q_INVOKABLE void refuse();
  Q_INVOKABLE void remove(const QString& id);

 signals:
  void changed();
  void offeredChanged();
  void isUnpackingChanged();
  void offer();
  void installed(const QString& name);
  void failed(const QString& message);
  // Only for this class.
  void ran(const QString& id, bool crashed);
  // After it crashed too often.
  void turnedOff(const QString& name);

 private:
  explicit Plugins(QObject* parent);

  void FindAgain();
  void FollowSettings();
  void HandleRun(const QString& plugin_id, bool crashed);
  void Forget(const std::string& id);
  const PluginInfo* Find(const std::string& id) const;
  // How often each plugin crashed since it last worked. On this computer only.
  void ReadCrashes();
  void WriteCrashes() const;

  PluginPlaces places_;
  PluginSettings settings_;
  PluginListPtr list_;
  std::optional<UnpackedPlugin> offered_;
  bool is_unpacking_ = false;
  std::map<std::string, int> crashes_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_PLUGINS_H_
