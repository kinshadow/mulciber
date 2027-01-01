#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QtQuickTest>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

#include "core/io/package.h"
#include "mulciber_plugin.h"
#include "platform/shared_library.h"
#include "plugins/plugin_list.h"
#include "ui/clipboard.h"
#include "ui/document_model.h"
#include "ui/plugins.h"
#include "ui/recovery_folder.h"
#include "ui/updates.h"
#include "ui/user_settings.h"
#include "update/test_server.h"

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
  Q_INVOKABLE QString readText(const QUrl& url) const { return QString::fromUtf8(read(url)); }
  // Makes its folder too.
  Q_INVOKABLE void write(const QUrl& url, const QByteArray& contents) const {
    QDir().mkpath(QFileInfo(url.toLocalFile()).path());
    QFile file(url.toLocalFile());
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size()) {
      qFatal("can't write a test file");
    }
  }

  // A program that stands for a slicer. See tests/ui/argument_writer.cc.
  Q_INVOKABLE static QString argumentWriter() {
    return QDir::toNativeSeparators(QStringLiteral(ARGUMENT_WRITER));
  }
  // A path as programs get it.
  Q_INVOKABLE static QString nativePath(const QUrl& url) {
    return QDir::toNativeSeparators(url.toLocalFile());
  }

  Q_INVOKABLE static QUrl localUrl(const QString& path) { return QUrl::fromLocalFile(path); }
  Q_INVOKABLE static void remove(const QUrl& url) { QFile::remove(url.toLocalFile()); }

  // What plugins of this build write as their "interface".
  Q_INVOKABLE static QString pluginInterface() {
    return QString("%1.%2").arg(MULCIBER_INTERFACE_MAJOR).arg(MULCIBER_INTERFACE_MINOR);
  }

  // Writes a plugin that behaves badly, to install. See tests/plugins/bad_plugin.c.
  Q_INVOKABLE void writePlugin(const QUrl& url, const QByteArray& manifest) const {
    const std::string library = SharedLibraryName("bad");
    const QByteArray contents =
        read(QUrl::fromLocalFile(QString(BAD_PLUGIN_DIR "/") + QString::fromStdString(library)));
    const auto failed = Package::Create(
        url.toLocalFile().toStdU16String(),
        {{"plugin.json", manifest.toStdString()},
         {"bin/" + std::string(PluginSystem()) + "/" + library, contents.toStdString()}});
    if (contents.isEmpty() || failed) {
      qFatal("can't write a plugin");
    }
  }

  // A package of one of the examples in Python.
  Q_INVOKABLE void writeExample(const QUrl& url, const QString& name) const {
    const QString folder = QString(EXAMPLE_DIR "/python/") + name;
    Package::NewParts parts;
    for (const QString& file : {QStringLiteral("plugin.json"), "python/" + name + "/__init__.py"}) {
      parts.emplace_back(file.toStdString(),
                         read(QUrl::fromLocalFile(folder + '/' + file)).toStdString());
    }
    if (Package::Create(url.toLocalFile().toStdU16String(), parts)) {
      qFatal("can't write a plugin");
    }
  }
  // A build with the sanitizer has no geometry for Python.
  Q_INVOKABLE static bool hasPythonSolids() { return HAS_PYTHON_SOLIDS != 0; }

  std::filesystem::path path(const QString& name) const {
    return folder_.filePath(name).toStdU16String();
  }

  Q_INVOKABLE static void emptyClipboard() { Clipboard::Shared()->Set({}); }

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

// A place with updates, on this computer.
class TestReleases : public QObject {
  Q_OBJECT

 public:
  // Lets the app use it, as if it had just started.
  Q_INVOKABLE void start(bool can_install) {
    // The first key among the samples of RFC 8032.
    const QByteArray key =
        QByteArray::fromHex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
    PublicKey public_key{};
    std::copy(key.begin(), key.end(), public_key.begin());
    server_.requests.clear();
    Updates::Instance().Use({.source = {.releases = server_.url("/releases"),
                                        .downloads = server_.url("/download"),
                                        .latest = server_.url("/latest"),
                                        .keys = {public_key},
                                        .current = {0, 1, 0},
                                        .system = "windows-x64",
                                        .folder = folder_.filePath("updates"),
                                        .timeout = std::chrono::seconds(30)},
                             .can_install = can_install,
                             .turned_off = false,
                             .last_check = LastCheck()});
  }
  // As in a copy that isn't meant to look for updates.
  Q_INVOKABLE void turnOff() const {
    Updates::Setup setup;
    setup.turned_off = true;
    Updates::Instance().Use(setup);
  }
  Q_INVOKABLE void publish(const QByteArray& installer) {
    const auto sample = [](const char* name) {
      QFile file(QString(TEST_DATA_DIR) + "/update/" + name);
      return TestServer::Answer{.body =
                                    file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray()};
    };
    server_.files["/releases"] = {
        .body = R"([{"tag_name": "v1.2.3", "assets": [{"name": "update.json.sig"}]}])"};
    server_.files["/download/v1.2.3/update.json"] = sample("update.json");
    server_.files["/download/v1.2.3/update.json.sig"] = sample("update.json.sig");
    server_.files["/download/v1.2.3/Mulciber-1.2.3-windows-x64.exe"] = {.body = installer};
  }
  Q_INVOKABLE void publishNothing() { server_.files = {{"/releases", {.body = "[]"}}}; }
  Q_INVOKABLE void goOffline() { server_.files = {{"/releases", {.body = "", .claimed_size = 9}}}; }
  Q_INVOKABLE int requestCount() const { return static_cast<int>(server_.requests.size()); }
  Q_INVOKABLE void setLastCheck(int hours_ago) const {
    QFile file(QString::fromStdU16String(LastCheck().u16string()));
    if (file.open(QIODevice::WriteOnly)) {
      file.write(QDateTime::currentDateTimeUtc()
                     .addSecs(-3600LL * hours_ago)
                     .toString(Qt::ISODate)
                     .toLatin1());
    }
  }

 private:
  std::filesystem::path LastCheck() const {
    return folder_.filePath("last_update_check").toStdU16String();
  }

  TestServer server_;
  QTemporaryDir folder_;
};

class Setup : public QObject {
  Q_OBJECT

 public slots:
  void applicationAvailable() {
    // The same as in the app. Windows and macOS would use their own.
    QQuickStyle::setStyle("Fusion");
    // Not the developer's own folders.
    QStandardPaths::setTestModeEnabled(true);
    Plugins::Instance().Use({WORKER_PATH, PLUGIN_DIR, files_.path("installed plugins"),
                             PythonIn(QString(PYTHON_DIR).toStdU16String())});
  }
  void qmlEngineAvailable(QQmlEngine* engine) {
    engine->rootContext()->setContextProperty("testFiles", &files_);
    // Its server works only once there is an application.
    if (!releases_) {
      releases_ = std::make_unique<TestReleases>();
    }
    engine->rootContext()->setContextProperty("testReleases", releases_.get());
  }

 private:
  TestFiles files_;
  std::unique_ptr<TestReleases> releases_;
};

}  // namespace
}  // namespace mulciber

QUICK_TEST_MAIN_WITH_SETUP(ui, mulciber::Setup)

#include "ui_test_main.moc"
