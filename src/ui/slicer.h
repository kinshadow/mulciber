#ifndef MULCIBER_UI_SLICER_H_
#define MULCIBER_UI_SLICER_H_

#include <QObject>
#include <QString>
#include <QUrl>
#include <QtQmlIntegration>
#include <filesystem>
#include <optional>

namespace mulciber {

// The program that a finished model is opened in: Bambu Studio, or what the user chose.
class Slicer : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  // Such as "Bambu Studio".
  Q_PROPERTY(QString name READ name NOTIFY changed)
  // What the user chose, or empty.
  Q_PROPERTY(QString chosenPath READ chosenPath NOTIFY changed)
  // The one in use, or empty if there is none.
  Q_PROPERTY(QString path READ path NOTIFY changed)

 public:
  explicit Slicer(QObject* parent = nullptr);

  QString name() const;
  static QString chosenPath();
  QString path() const;

  Q_INVOKABLE static void choose(const QUrl& program);
  // Goes back to Bambu Studio.
  Q_INVOKABLE static void reset();
  // False if the program can't be started.
  Q_INVOKABLE bool open(const QUrl& file) const;

 signals:
  void changed();
};

}  // namespace mulciber

#endif  // MULCIBER_UI_SLICER_H_
