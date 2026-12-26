#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <chrono>
#include <iostream>
#include <memory>
#include <string>
#include <variant>

#include "core/io/project_reader.h"
#include "plugins/plugin_list.h"
#include "ui/document_model.h"

namespace mulciber {
namespace {

constexpr int kWait = 20'000;
constexpr const char* kCrashOption = "--change-and-wait";

void UseFolder(const QString& folder) {
  DocumentModel::UseRecovery(folder.toStdU16String(), std::chrono::milliseconds(5));
}

bool Open(DocumentModel& model, const QString& file) {
  const QSignalSpy opened(&model, &DocumentModel::opened);
  model.open(QUrl::fromLocalFile(file));
  return QTest::qWaitFor([&] { return !opened.isEmpty(); }, kWait);
}

void Move(DocumentModel& model) {
  model.selectAll();
  model.moveSelectionTo(0, model.selectionPosition().at(0) + 5);
}

int RecordsIn(const QString& folder) {
  int count = 0;
  for (QDirIterator it(folder, {"copy.json"}, QDir::Files, QDirIterator::Subdirectories);
       it.hasNext(); it.next()) {
    ++count;
  }
  return count;
}

bool WaitForCopy(const QString& folder) {
  return QTest::qWaitFor([&] { return RecordsIn(folder) == 1; }, kWait);
}

bool Save(DocumentModel& model) {
  const QSignalSpy saved(&model, &DocumentModel::saved);
  QObject::connect(&model, &DocumentModel::saveQuestion, &model,
                   [&model] { model.continueSaving(true); });
  model.save();
  return QTest::qWaitFor([&] { return !saved.isEmpty(); }, kWait);
}

bool IsBambuProject(const QString& file) {
  LoadProgress progress;
  const auto result = LoadProject(file.toStdU16String(), progress);
  const auto* const project = std::get_if<LoadedProject>(&result);
  return project != nullptr && project->is_bambu_project;
}

class RecoveryTest : public testing::Test {
 protected:
  RecoveryTest() {
    UseFolder(Recovery());
    QFile::copy(TEST_DATA_DIR "/sliced.3mf", File());
    QFile::setPermissions(File(), QFile::ReadOwner | QFile::WriteOwner);
  }

  QString File() const { return folder_.filePath("projekt é.3mf"); }
  QString Recovery() const { return folder_.filePath("recovery"); }

  // Another program writes a different project.
  void ReplaceFile() const {
    QFile::remove(File());
    QFile::copy(TEST_DATA_DIR "/two_plates.3mf", File());
    QFile::setPermissions(File(), QFile::ReadOwner | QFile::WriteOwner);
  }

  // Lets another process change the file, or a new document if there is none, and ends it.
  void Crash(const QString& file) const {
    QProcess process;
    process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    process.start(QCoreApplication::applicationFilePath(), {kCrashOption, Recovery(), file});
    ASSERT_TRUE(process.waitForStarted(kWait));
    ASSERT_TRUE(process.waitForReadyRead(kWait));
    ASSERT_EQ(process.readAllStandardOutput().trimmed(), "ready");
    // It is still running, so its copy is nobody else's.
    EXPECT_TRUE(DocumentModel().findRecoverable().isEmpty());
    process.kill();
    ASSERT_TRUE(process.waitForFinished(kWait));
  }

 private:
  QTemporaryDir folder_;
};

TEST_F(RecoveryTest, UnsavedWorkIsThereAfterACrash) {
  ASSERT_NO_FATAL_FAILURE(Crash(File()));
  DocumentModel original;
  ASSERT_TRUE(Open(original, File()));
  original.selectAll();
  const double before = original.selectionPosition().at(0);

  DocumentModel model;
  const QVariantList found = model.findRecoverable();
  ASSERT_EQ(found.size(), 1);
  EXPECT_EQ(found[0].toMap()["name"].toString(), "projekt é.3mf");
  const QSignalSpy opened(&model, &DocumentModel::opened);
  model.recover(found[0].toMap()["id"].toString());
  ASSERT_TRUE(QTest::qWaitFor([&] { return !opened.isEmpty(); }, kWait));
  EXPECT_EQ(model.fileUrl(), QUrl::fromLocalFile(File()));
  EXPECT_TRUE(model.hasChanges());
  EXPECT_FALSE(model.wasChangedOutside());
  model.selectAll();
  EXPECT_NEAR(model.selectionPosition().at(0), before + 5, 1e-3);

  // The copy stays until the document is saved.
  Move(model);
  model.undo();
  EXPECT_EQ(RecordsIn(Recovery()), 1);
  ASSERT_TRUE(Save(model));
  EXPECT_FALSE(model.hasChanges());
  EXPECT_EQ(RecordsIn(Recovery()), 0);
  EXPECT_TRUE(IsBambuProject(File()));
  DocumentModel again;
  ASSERT_TRUE(Open(again, File()));
  again.selectAll();
  EXPECT_NEAR(again.selectionPosition().at(0), before + 5, 1e-3);
}

TEST_F(RecoveryTest, ADocumentWithoutAFileIsRecoveredToo) {
  ASSERT_NO_FATAL_FAILURE(Crash({}));
  DocumentModel model;
  const QVariantList found = model.findRecoverable();
  ASSERT_EQ(found.size(), 1);
  const QSignalSpy opened(&model, &DocumentModel::opened);
  model.recover(found[0].toMap()["id"].toString());
  ASSERT_TRUE(QTest::qWaitFor([&] { return !opened.isEmpty(); }, kWait));
  EXPECT_EQ(model.objectCount(), 1);
  EXPECT_TRUE(model.fileUrl().isEmpty());
  EXPECT_TRUE(model.hasChanges());
}

TEST_F(RecoveryTest, CopiesCanBeLeftForLaterOrDeleted) {
  ASSERT_NO_FATAL_FAILURE(Crash(File()));
  DocumentModel model;
  EXPECT_EQ(model.findRecoverable().size(), 1);
  model.leaveRecoverable();
  const QVariantList found = model.findRecoverable();
  ASSERT_EQ(found.size(), 1);
  model.deleteRecoverable(found[0].toMap()["id"].toString());
  EXPECT_TRUE(QDir(Recovery()).isEmpty());
}

TEST_F(RecoveryTest, NothingIsLeftWithoutACrash) {
  {
    DocumentModel model;
    ASSERT_TRUE(Open(model, File()));
    Move(model);
    ASSERT_TRUE(WaitForCopy(Recovery()));
    // Back to what the file has.
    model.undo();
    EXPECT_EQ(RecordsIn(Recovery()), 0);
    model.redo();
    ASSERT_TRUE(WaitForCopy(Recovery()));
  }
  EXPECT_TRUE(QDir(Recovery()).isEmpty());
}

TEST_F(RecoveryTest, LeavesAloneWhatIsNotItsOwn) {
  QDir().mkpath(Recovery() + "/mine");
  const QString folder = Recovery() + "/6f1c1b1e-57f1-4d6c-9d0e-0d5b2a4f7a11";
  QDir().mkpath(folder);
  for (const QString& path : {Recovery() + "/mine/1.3mf", folder + "/notes.txt"}) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  }
  EXPECT_TRUE(DocumentModel().findRecoverable().isEmpty());
  EXPECT_TRUE(QFile::exists(Recovery() + "/mine/1.3mf"));
  EXPECT_TRUE(QFile::exists(folder + "/notes.txt"));
}

TEST_F(RecoveryTest, NoticesThatAnotherProgramChangedTheFile) {
  DocumentModel model;
  ASSERT_TRUE(Open(model, File()));
  const auto check = [&model] {
    model.checkFile();
    QTest::qWait(100);
  };
  check();
  check();
  EXPECT_FALSE(model.wasChangedOutside());
  ReplaceFile();
  // It may still be writing.
  check();
  EXPECT_FALSE(model.wasChangedOutside());
  EXPECT_TRUE(QTest::qWaitFor(
      [&] {
        model.checkFile();
        return model.wasChangedOutside();
      },
      kWait));
  // Asks only once about this change.
  model.keepVersion();
  check();
  check();
  EXPECT_FALSE(model.wasChangedOutside());
  ASSERT_TRUE(Open(model, File()));
  EXPECT_EQ(model.plateCount(), 2);
  EXPECT_FALSE(model.hasChanges());
}

TEST_F(RecoveryTest, OurVersionCanReplaceTheOtherWithItsSettings) {
  DocumentModel model;
  ASSERT_TRUE(Open(model, File()));
  Move(model);
  ASSERT_TRUE(WaitForCopy(Recovery()));
  ReplaceFile();
  const QSignalSpy conflict(&model, &DocumentModel::saveConflict);
  const QSignalSpy question(&model, &DocumentModel::saveQuestion);
  const QSignalSpy saved(&model, &DocumentModel::saved);
  model.save();
  ASSERT_EQ(conflict.count(), 1);
  model.replaceFile();
  if (!question.isEmpty()) {
    model.continueSaving(true);
  }
  ASSERT_TRUE(QTest::qWaitFor([&] { return !saved.isEmpty(); }, kWait));
  EXPECT_TRUE(IsBambuProject(File()));
  DocumentModel again;
  ASSERT_TRUE(Open(again, File()));
  EXPECT_EQ(again.plateCount(), model.plateCount());

  // It can be saved again as usual.
  Move(model);
  EXPECT_TRUE(Save(model));
  EXPECT_EQ(conflict.count(), 1);
}

TEST_F(RecoveryTest, SavingWritesAFileThatWasRemovedAgain) {
  DocumentModel model;
  ASSERT_TRUE(Open(model, File()));
  Move(model);
  ASSERT_TRUE(Save(model));
  QFile::remove(File());
  ASSERT_TRUE(Save(model));
  EXPECT_TRUE(QFile::exists(File()));
}

TEST_F(RecoveryTest, TellsWhatIsLostIfThereIsNoCopyOfTheOriginal) {
  UseFolder({});
  DocumentModel model;
  ASSERT_TRUE(Open(model, File()));
  Move(model);
  ReplaceFile();
  const QSignalSpy question(&model, &DocumentModel::saveQuestion);
  const QSignalSpy saved(&model, &DocumentModel::saved);
  model.replaceFile();
  ASSERT_EQ(question.count(), 1);
  EXPECT_TRUE(question[0][0].toStringList()[0].contains("print settings"));
  // Nothing was written yet.
  EXPECT_TRUE(IsBambuProject(File()));
  model.continueSaving(true);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !saved.isEmpty(); }, kWait));
  EXPECT_FALSE(IsBambuProject(File()));
  EXPECT_FALSE(model.hasChanges());
}

// What the process does that Crash() ends.
int ChangeAndWait(const QString& recovery, const QString& file) {
  UseFolder(recovery);
  DocumentModel model;
  if (file.isEmpty()) {
    model.addBox();
  } else if (Open(model, file)) {
    Move(model);
  }
  if (!WaitForCopy(recovery)) {
    return 1;
  }
  std::cout << "ready\n" << std::flush;
  return QCoreApplication::exec();
}

}  // namespace
}  // namespace mulciber

int main(int argc, char** argv) {
  const QCoreApplication app(argc, argv);
  const QStringList arguments = QCoreApplication::arguments();
  mulciber::DocumentModel::UsePlugins(
      std::make_shared<const mulciber::PluginList>(mulciber::PluginPlaces{}));
  if (arguments.size() == 4 && arguments[1] == mulciber::kCrashOption) {
    // On macOS, QProcess divides letters such as "é" into two characters.
    const auto normal = [](const QString& path) {
      return path.normalized(QString::NormalizationForm_C);
    };
    return mulciber::ChangeAndWait(normal(arguments[2]), normal(arguments[3]));
  }
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
