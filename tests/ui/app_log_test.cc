#include "ui/app_log.h"

#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>

namespace mulciber {
namespace {

QByteArray Read(const QString& path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

TEST(AppLogTest, KeepsMessagesAndLimitsItsSize) {
  constexpr qint64 kMaxSize = 10'000;
  const QTemporaryDir files;
  const QString folder = files.filePath("new/logs");
  AppLog& log = AppLog::Instance();
  EXPECT_TRUE(log.file().isEmpty());

  log.Start(folder, kMaxSize);
  const QString path = log.file().toLocalFile();
  EXPECT_EQ(QFileInfo(path).dir(), QDir(folder));
  qWarning("something is wrong");
  EXPECT_TRUE(Read(path).contains(" warning default: something is wrong\n"));

  for (int i = 0; i < 1'000; ++i) {
    qInfo("message %d", i);
  }
  log.Stop();
  EXPECT_TRUE(Read(path).contains("message 999\n"));
  EXPECT_FALSE(Read(path).contains("something is wrong"));
  EXPECT_LE(QFileInfo(path).size(), kMaxSize);
  EXPECT_LE(QFileInfo(path + ".old").size(), kMaxSize);
  EXPECT_EQ(QDir(folder).entryList(QDir::Files).size(), 2);

  // Goes on in the same file.
  const qint64 size = QFileInfo(path).size();
  log.Start(folder, kMaxSize);
  log.Stop();
  EXPECT_EQ(QFileInfo(path).size(), size);
}

}  // namespace
}  // namespace mulciber
