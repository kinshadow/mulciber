#include "ui/app_log.h"

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <array>

#include "ui/main_thread_watch.h"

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

TEST(MainThreadWatchTest, ReportsWhenInputHadToWait) {
  int argc = 1;
  std::array<char, 5> name = {"test"};
  std::array<char*, 2> argv = {name.data(), nullptr};
  const QCoreApplication app(argc, argv.data());
  const QTemporaryDir files;
  AppLog& log = AppLog::Instance();
  log.Start(files.path(), 10'000);
  const QString path = log.file().toLocalFile();
  const MainThreadWatch watch;
  QTest::qSleep(4 * MainThreadWatch::kLimitMs);
  QCoreApplication::processEvents();
  log.Stop();
  EXPECT_EQ(Read(path).count("input had to wait for "), 1);
}

}  // namespace
}  // namespace mulciber
