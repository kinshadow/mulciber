#ifndef MULCIBER_UI_REPAIR_SCRIPTS_H_
#define MULCIBER_UI_REPAIR_SCRIPTS_H_

#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QtQmlIntegration>
#include <functional>
#include <string>

#include "core/mesh_ops/runner/repair_script.h"

namespace mulciber {

// The repair scripts: the included ones, and those of the user, which can be changed here and are
// in the settings. One of them is chosen. Lengths are in millimeters.
class RepairScripts : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QStringList names READ names NOTIFY changed)
  Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY changed)
  Q_PROPERTY(QString name READ name NOTIFY changed)
  // Of the user, so that it can be changed.
  Q_PROPERTY(bool isOwn READ isOwn NOTIFY changed)
  // What an included one is for.
  Q_PROPERTY(QString purpose READ purpose NOTIFY changed)
  // Each has "name", "note", which may be empty, and "settings". Each of those has "id", "name",
  // "value", "isSwitch", "isLength" and "isWhole".
  Q_PROPERTY(QVariantList steps READ steps NOTIFY changed)
  // Whether this version of Mulciber has all steps.
  Q_PROPERTY(bool canRun READ canRun NOTIFY changed)
  // The steps that can be added.
  Q_PROPERTY(QStringList operations READ operations CONSTANT)

 public:
  explicit RepairScripts(QObject* parent = nullptr);

  QStringList names() const;
  int current() const;
  void setCurrent(int index);
  QString name() const;
  bool isOwn() const { return !own_.empty(); }
  QString purpose() const;
  QVariantList steps() const;
  bool canRun() const;
  static QStringList operations();

  // The chosen one.
  const RepairScript& script() const;
  bool is_standard() const { return own_.empty() && included_ == 1; }

  // Makes a copy that can be changed, and chooses it.
  Q_INVOKABLE void copy();
  // The others need one of the user. False if the name can't be used.
  Q_INVOKABLE bool rename(const QString& name);
  Q_INVOKABLE void remove();
  Q_INVOKABLE void addStep(int operation);
  Q_INVOKABLE void removeStep(int step);
  Q_INVOKABLE void moveStep(int step, int to);
  Q_INVOKABLE void set(int step, const QString& setting, double value);

  // Writes the chosen one, as a profile with nothing else in it.
  Q_INVOKABLE bool exportTo(const QUrl& file) const;
  // Adds all scripts of a profile, and chooses the last. Returns what to tell the user.
  Q_INVOKABLE QString importFrom(const QUrl& file);

 signals:
  void changed();

 private:
  void Change(const std::function<void(RepairScript&)>& change);

  int included_ = 1;  // The chosen one, unless it is of the user.
  std::string own_;   // The name of that, or nothing.
};

}  // namespace mulciber

#endif  // MULCIBER_UI_REPAIR_SCRIPTS_H_
