#ifndef MULCIBER_UI_ABOUT_INFO_H_
#define MULCIBER_UI_ABOUT_INFO_H_

#include <QObject>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration>

namespace mulciber {

// The version of the app, and the licenses of everything in it.
class AboutInfo : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  Q_PROPERTY(QString version READ version CONSTANT)
  // The names of what has a license, the app itself first.
  Q_PROPERTY(QStringList licenses READ licenses CONSTANT)

 public:
  explicit AboutInfo(QObject* parent = nullptr) : QObject(parent) {}

  static QString version();
  static QStringList licenses();

  Q_INVOKABLE static QString licenseText(const QString& name);
};

}  // namespace mulciber

#endif  // MULCIBER_UI_ABOUT_INFO_H_
