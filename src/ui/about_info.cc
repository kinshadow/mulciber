#include "about_info.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace mulciber {

QString AboutInfo::version() { return QCoreApplication::applicationVersion(); }

QStringList AboutInfo::licenses() {
  const QString own = "Mulciber";
  QStringList result = {own};
  const QFileInfoList files =
      QDir(":/licenses").entryInfoList(QDir::Files, QDir::Name | QDir::IgnoreCase);
  for (const QFileInfo& file : files) {
    if (file.completeBaseName() != own) {
      result.append(file.completeBaseName());
    }
  }
  return result;
}

QString AboutInfo::licenseText(const QString& name) {
  QFile file(":/licenses/" + name + ".txt");
  return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

}  // namespace mulciber
