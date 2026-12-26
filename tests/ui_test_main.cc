#include <QCoreApplication>
#include <QFile>
#include <QFileOpenEvent>
#include <QObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QUrl>
#include <QtQuickTest>
#include <filesystem>
#include <memory>
#include <optional>

#include "plugins/plugin_list.h"
#include "ui/document_model.h"
#include "ui/recovery_folder.h"
#include "ui/user_settings.h"

namespace mulciber {
namespace {

// Gives the tests a folder of their own, and a way to look at files in it.
class TestFiles : public QObject {
  Q_OBJECT

 public:
  Q_INVOKABLE QUrl url(const QString& name) const {
    return QUrl::fromLocalFile(folder_.filePath(name));
  }
  Q_INVOKABLE QByteArray read(const QUrl& url) const {
    QFile file(url.toLocalFile());
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
  }
  Q_INVOKABLE void write(const QUrl& url, const QByteArray& contents) const {
    QFile file(url.toLocalFile());
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size()) {
      qFatal("can't write a test file");
    }
  }

  // Another program puts `source` in place of a file.
  Q_INVOKABLE void replace(const QUrl& url, const QUrl& source) const { write(url, read(source)); }

  // As after a crash: unsaved work on `file`, which now looks like `copy`.
  Q_INVOKABLE void leaveUnsaved(const QUrl& file, const QUrl& copy) const {
    const std::filesystem::path root = folder_.filePath("recovery").toStdU16String();
    DocumentModel::UseRecovery(root);
    const auto folder = RecoveryFolder::Create(root);
    if (!folder) {
      qFatal("can't make a recovery folder");
    }
    const std::filesystem::path path = folder->NextFile({});
    write(QUrl::fromLocalFile(QString::fromStdU16String(path.u16string())), read(copy));
    folder->SetCopy(path, {file.toLocalFile().toStdU16String(), {}, {}}, {});
  }
  Q_INVOKABLE void stopRecovery() const { DocumentModel::UseRecovery({}); }

  // Does what macOS does when a file is opened in the Finder.
  Q_INVOKABLE void openFromSystem(const QUrl& url) const {
    QFileOpenEvent event(url);
    QCoreApplication::sendEvent(QCoreApplication::instance(), &event);
  }

  // Opens a profile, as the app does when it starts.
  Q_INVOKABLE void openProfile(const QUrl& url) const {
    UserSettings::Instance().Open(
        {.command_line = std::filesystem::path(url.toLocalFile().toStdU16String()),
         .environment = std::nullopt,
         .standard_folder = {}});
  }

 private:
  QTemporaryDir folder_;
};

class Setup : public QObject {
  Q_OBJECT

 public slots:
  void applicationAvailable() {
    DocumentModel::UsePlugins(
        std::make_shared<const PluginList>(PluginPlaces{WORKER_PATH, PLUGIN_DIR}));
  }
  void qmlEngineAvailable(QQmlEngine* engine) {
    engine->rootContext()->setContextProperty("testFiles", &files_);
  }

 private:
  TestFiles files_;
};

}  // namespace
}  // namespace mulciber

QUICK_TEST_MAIN_WITH_SETUP(ui, mulciber::Setup)

#include "ui_test_main.moc"
