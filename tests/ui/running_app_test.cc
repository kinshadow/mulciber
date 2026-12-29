#include "ui/running_app.h"

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QUrl>
#include <atomic>
#include <chrono>
#include <memory>

namespace mulciber {
namespace {

constexpr int kWait = 20'000;
constexpr std::chrono::seconds kPatience{15};

class RunningAppTest : public testing::Test {
 protected:
  // Starts the app again, in a thread in place of a process. Returns whether it handed over.
  bool StartAgain(const QList<QUrl>& files, std::chrono::milliseconds patience = kPatience) {
    std::atomic<bool> handed_over = false;
    const std::unique_ptr<QThread> thread(QThread::create([&] {
      RunningApp later(folder_.path(), key_);
      handed_over = later.HandOver(files, patience);
    }));
    thread->start();
    EXPECT_TRUE(QTest::qWaitFor([&] { return thread->isFinished(); }, kWait));
    thread->wait();
    return handed_over;
  }

  QTemporaryDir folder_;
  QString key_ = folder_.path();
};

TEST_F(RunningAppTest, TheFirstOneGetsTheFilesOfLaterOnes) {
  RunningApp first(folder_.path(), key_);
  const QSignalSpy asked(&first, &RunningApp::asked);
  EXPECT_FALSE(first.HandOver({}, kPatience));
  const QList<QUrl> files = {QUrl::fromLocalFile("/a b/klein é.3mf"),
                             QUrl::fromLocalFile("/c.stl")};
  EXPECT_TRUE(StartAgain(files));
  EXPECT_TRUE(StartAgain({}));
  ASSERT_EQ(asked.size(), 2);
  EXPECT_EQ(asked[0][0].value<QList<QUrl>>(), files);
  EXPECT_TRUE(asked[1][0].value<QList<QUrl>>().isEmpty());
}

TEST_F(RunningAppTest, AnotherCopyOfTheAppStartsOnItsOwn) {
  RunningApp first(folder_.path(), key_);
  EXPECT_FALSE(first.HandOver({}, kPatience));
  RunningApp other(folder_.path(), key_ + "other");
  EXPECT_FALSE(other.HandOver({}, kPatience));
}

TEST_F(RunningAppTest, StartsIfTheOtherOneDoesNotAnswer) {
  RunningApp first(folder_.path(), key_);
  EXPECT_FALSE(first.HandOver({}, kPatience));
  // This blocks the thread of the first one.
  RunningApp later(folder_.path(), key_);
  EXPECT_FALSE(later.HandOver({QUrl::fromLocalFile("/a.3mf")}, std::chrono::milliseconds(200)));
}

TEST_F(RunningAppTest, StartsAfterTheOtherOneHasEnded) {
  {
    RunningApp first(folder_.path(), key_);
    EXPECT_FALSE(first.HandOver({}, kPatience));
    first.Stop();
    EXPECT_FALSE(StartAgain({}));
  }
  RunningApp next(folder_.path(), key_);
  EXPECT_FALSE(next.HandOver({}, kPatience));
  EXPECT_TRUE(StartAgain({}));
}

}  // namespace
}  // namespace mulciber

int main(int argc, char** argv) {
  const QCoreApplication app(argc, argv);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
