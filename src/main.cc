#include <QCommandLineParser>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>
#include <chrono>
#include <iostream>
#include <memory>
#include <optional>

#include "platform/running_mark.h"
#include "plugins/plugin_list.h"
#include "ui/app_log.h"
#include "ui/document_model.h"
#include "ui/main_thread_watch.h"
#include "ui/open_requests.h"
#include "ui/plugins.h"
#include "ui/running_app.h"
#include "ui/scroll_input.h"
#include "ui/updates.h"
#include "ui/user_settings.h"
#include "ui/windows.h"

namespace {

// Quits with success once a frame has been drawn with the file that was given, if any, or with
// failure if that takes too long. Used to check that an installed package starts on each platform.
// Stores the graphics API that drew it.
void QuitAfterFirstFrame(const QQuickWindow& window, QString& graphics_api) {
  constexpr std::chrono::seconds kTimeout{20};

  QObject::connect(
      &window, &QQuickWindow::frameSwapped, &window,
      [&window, &graphics_api] {
        if (!window.property("isReady").toBool()) {
          return;
        }
        graphics_api = window.property("graphicsApi").toString();
        QCoreApplication::exit(0);
      },
      Qt::QueuedConnection);
  QTimer::singleShot(kTimeout, [] {
    std::cerr << "no frame was drawn\n";
    QCoreApplication::exit(1);
  });
}

}  // namespace

int main(int argc, char** argv) {
  // One style everywhere gives the same look and layout on every platform.
  QQuickStyle::setStyle("Fusion");

  const QGuiApplication app(argc, argv);
  QGuiApplication::setApplicationName("mulciber");
  QGuiApplication::setApplicationVersion(APP_VERSION);
  QGuiApplication::setOrganizationName("io.github.kinshadow");
  QGuiApplication::setDesktopFileName("io.github.kinshadow.mulciber");
  QGuiApplication::setWindowIcon(QIcon(":/icon/mulciber.png"));
  mulciber::MarkAsRunning();

  QCommandLineParser parser;
  parser.addHelpOption();
  parser.addVersionOption();
  const QCommandLineOption self_check("self-check",
                                      "Start, open the file, draw one frame and exit.");
  parser.addOption(self_check);
  const QCommandLineOption benchmark(
      "benchmark", "Measure how fast a sphere with this many triangles is drawn.", "triangles");
  parser.addOption(benchmark);
  const QCommandLineOption profile("profile", "Use this file, or folder, for the user's settings.",
                                   "path");
  parser.addOption(profile);
  parser.addPositionalArgument("files", "3D models to open, each in its own window.", "[files...]");
  parser.process(app);

  QList<QUrl> files;
  for (const QString& file : parser.positionalArguments()) {
    files.append(QUrl::fromLocalFile(QFileInfo(file).absoluteFilePath()));
  }

  std::unique_ptr<mulciber::RunningApp> running;
#ifndef Q_OS_MACOS  // There, the system does this.
  if (!parser.isSet(self_check) && !parser.isSet(benchmark)) {
    // Another copy of the app, or other settings, are the user's choice, so they start.
    running = std::make_unique<mulciber::RunningApp>(
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation),
        QCoreApplication::applicationFilePath() + '\n' + parser.value(profile) + '\n' +
            qEnvironmentVariable("MULCIBER_PROFILE"));
    constexpr std::chrono::seconds kPatience{10};
    if (running->HandOver(files, kPatience)) {
      return 0;
    }
  }
#endif

  // The self-check leaves no traces on the computer.
  if (!parser.isSet(self_check)) {
    mulciber::AppLog::Instance().Start();
  }
  if (!parser.isSet(self_check) && !parser.isSet(benchmark)) {
    const QString data = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    mulciber::DocumentModel::UseRecovery((data + "/recovery").toStdU16String());
  }
  mulciber::OpenRequests::Instance();
  mulciber::ScrollInput::Instance();
  mulciber::UserSettings::Instance().OpenAtStart(
      parser.isSet(profile) ? std::optional(parser.value(profile)) : std::nullopt);
  mulciber::Plugins::Instance().Use(mulciber::PluginPlaces::Standard());

  if (!parser.isSet(self_check) && !parser.isSet(benchmark)) {
    mulciber::Updates::Instance().Use(mulciber::Updates::StandardSetup(
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)));
  }

  QQmlEngine engine;
  mulciber::Windows& windows = mulciber::Windows::Instance();
  windows.UseEngine(&engine);
  QVariantMap properties;
  if (parser.isSet(benchmark)) {
    bool valid = false;
    const int triangles = parser.value(benchmark).toInt(&valid);
    if (!valid || triangles < 100 || triangles > 100'000'000) {
      std::cerr << "--benchmark needs a number from 100 to 100000000\n";
      return 2;
    }
    // Otherwise the screen's refresh rate would hide how fast it really is.
    qputenv("QSG_NO_VSYNC", "1");
    properties.insert("benchmarkTriangles", triangles);
  }
  if (!files.isEmpty()) {
    properties.insert("initialFile", files.constFirst());
  }
  const QQuickWindow* const window = windows.Open(properties);
  if (window == nullptr) {
    return 1;
  }

  const auto ask = [](const QList<QUrl>& asked) {
    for (const QUrl& file : asked) {
      mulciber::OpenRequests::Instance().Ask(file);
    }
  };
  ask(files.mid(1));
  if (running) {
    QObject::connect(running.get(), &mulciber::RunningApp::asked, &windows,
                     [&windows, ask](const QList<QUrl>& asked) {
                       if (asked.isEmpty()) {
                         windows.open();
                       }
                       ask(asked);
                     });
  }

  QString graphics_api;
  if (parser.isSet(self_check)) {
    QuitAfterFirstFrame(*window, graphics_api);
  }
#ifndef NDEBUG
  const mulciber::MainThreadWatch watch;
#endif
  const int exit_code = QGuiApplication::exec();
  if (running) {
    running->Stop();  // From now on, files need a new app.
  }
  // Documents remove their recovery copies.
  windows.DeleteAll();
  if (parser.isSet(self_check) && exit_code == 0) {
    std::cout << "started, " << graphics_api.toStdString() << '\n';
  }
  return exit_code;
}
