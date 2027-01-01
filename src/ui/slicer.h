#ifndef MULCIBER_UI_SLICER_H_
#define MULCIBER_UI_SLICER_H_

#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QtQmlIntegration>

#include "core/profile/settings.h"

namespace mulciber {

// The program that a finished model is opened in: one from a list, or the user's own.
class Slicer : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  // Of the one in use, such as "Bambu Studio".
  Q_PROPERTY(QString name READ name NOTIFY changed)
  // The list to choose from, which says what wasn't found. The last one is the user's own.
  Q_PROPERTY(QStringList choices READ choices NOTIFY changed)
  // The number in it.
  Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY changed)
  Q_PROPERTY(bool isOwn READ isOwn NOTIFY changed)
  // What the user called their own, or empty.
  Q_PROPERTY(QString ownName READ ownName WRITE setOwnName NOTIFY changed)
  // What starts it. Empty if it wasn't found and nothing was typed.
  Q_PROPERTY(QString commandLine READ commandLine WRITE setCommandLine NOTIFY changed)
  // Why it can't be started, or empty.
  Q_PROPERTY(QString problem READ problem NOTIFY changed)
  Q_PROPERTY(mulciber::Slicer::File file READ file WRITE setFile NOTIFY changed)
  // What is good to know about that file, or empty.
  Q_PROPERTY(QString fileNote READ fileNote NOTIFY changed)
  // The command line or the file isn't the usual one.
  Q_PROPERTY(bool isChanged READ isChanged NOTIFY changed)

 public:
  // In the order of SlicerFile.
  enum File {
    Project,   // NOLINT(readability-identifier-naming)
    Plain3mf,  // NOLINT(readability-identifier-naming)
    Stl,       // NOLINT(readability-identifier-naming)
  };
  Q_ENUM(File)

  explicit Slicer(QObject* parent = nullptr);

  static QString name();
  static QStringList choices();
  static int current();
  static void setCurrent(int index);
  static bool isOwn();
  static QString ownName();
  static void setOwnName(const QString& name);
  static QString commandLine();
  static void setCommandLine(const QString& line);
  static QString problem();
  static File file();
  static void setFile(File file);
  static QString fileNote();
  static bool isChanged();

  // Makes the command line for a program that the user picked.
  Q_INVOKABLE static void chooseProgram(const QUrl& program);
  // Goes back to the usual command line and file.
  Q_INVOKABLE static void reset();
  // Looks again which programs there are.
  Q_INVOKABLE void refresh() { emit changed(); }
  // False if it can't be started.
  Q_INVOKABLE static bool open(const QUrl& file);

 signals:
  void changed();
};

}  // namespace mulciber

#endif  // MULCIBER_UI_SLICER_H_
