#include "slicer.h"

#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcess>
#include <QStringList>
#include <string>

#include "platform/slicer.h"
#include "user_settings.h"

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcSlicer, "mulciber.slicer")

QString ToQString(const std::filesystem::path& path) {
  return QString::fromStdU16String(path.u16string());
}

}  // namespace

Slicer::Slicer(QObject* parent) : QObject(parent) {
  connect(&UserSettings::Instance(), &UserSettings::changed, this, &Slicer::changed);
}

QString Slicer::name() const {
  const QString chosen = chosenPath();
  return !chosen.isEmpty() && path() == chosen ? QFileInfo(chosen).completeBaseName()
                                               : tr("Bambu Studio");
}

QString Slicer::chosenPath() {
  const auto& paths = UserSettings::Instance().settings().slicer_paths;
  const auto found = paths.find(std::string(SystemName()));
  return found != paths.end() ? QString::fromStdString(found->second) : QString();
}

QString Slicer::path() const {
  // The user may have removed it since.
  if (const QString chosen = chosenPath(); !chosen.isEmpty() && QFileInfo::exists(chosen)) {
    return chosen;
  }
  const auto found = FindBambuStudio();
  return found ? QDir::toNativeSeparators(ToQString(*found)) : QString();
}

void Slicer::choose(const QUrl& program) {
  if (program.isLocalFile()) {
    QString path = program.toLocalFile();
    // A folder, such as an app on macOS, may end with a separator.
    while (path.size() > 1 && path.endsWith('/')) {
      path.chop(1);
    }
    UserSettings::Instance().SetSlicerPath(QDir::toNativeSeparators(path));
  }
}

void Slicer::reset() { UserSettings::Instance().SetSlicerPath({}); }

bool Slicer::open(const QUrl& file) const {
  const QString program = path();
  if (program.isEmpty() || !file.isLocalFile()) {
    return false;
  }
  const Command command =
      CommandToOpen(program.toStdU16String(), file.toLocalFile().toStdU16String());
  QStringList arguments;
  for (const std::filesystem::path& argument : command.arguments) {
    arguments.append(QDir::toNativeSeparators(ToQString(argument)));
  }
  const bool is_started = QProcess::startDetached(ToQString(command.program), arguments);
  qCInfo(lcSlicer) << "opened the file in the slicer, started" << is_started;
  return is_started;
}

}  // namespace mulciber
