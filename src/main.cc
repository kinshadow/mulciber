#include <QCommandLineParser>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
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
#include "ui/scroll_input.h"
#include "ui/updates.h"
#include "ui/user_settings.h"

namespace {

// Quits with success once a frame has been drawn with the file that was given, if any, or with
// failure if that takes too long. Used to check that an installed package starts on each platform.
// Stores the graphics API that drew it.
void QuitAfterFirstFrame(const QQmlApplicationEngine& engine, QString& graphics_api) {
  constexpr std::chrono::seconds kTimeout{20};

  const auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
  if (window == nullptr) {
    QTimer::singleShot(0, [] { QCoreApplication::exit(1); });
    return;
  }
  QObject::connect(
      window, &QQuickWindow::frameSwapped, window,
      [window, &graphics_api] {
        if (!window->property("isReady").toBool()) {
          return;
        }
        graphics_api = window->property("graphicsApi").toString();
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
  parser.addPositionalArgument("file", "3D model to open.", "[file]");
  parser.process(app);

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
  mulciber::DocumentModel::UsePlugins(
      std::make_shared<const mulciber::PluginList>(mulciber::PluginPlaces::Standard()));
  mulciber::UserSettings::Instance().OpenAtStart(
      parser.isSet(profile) ? std::optional(parser.value(profile)) : std::nullopt);

  if (!parser.isSet(self_check) && !parser.isSet(benchmark)) {
    mulciber::Updates::Instance().Use(mulciber::Updates::StandardSetup(
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)));
  }

  QQmlApplicationEngine engine;
  if (parser.isSet(benchmark)) {
    bool valid = false;
    const int triangles = parser.value(benchmark).toInt(&valid);
    if (!valid || triangles < 100 || triangles > 100'000'000) {
      std::cerr << "--benchmark needs a number from 100 to 100000000\n";
      return 2;
    }
    // Otherwise the screen's refresh rate would hide how fast it really is.
    qputenv("QSG_NO_VSYNC", "1");
    engine.setInitialProperties({{"benchmarkTriangles", triangles}});
  }
  const QStringList files = parser.positionalArguments();
  if (!files.isEmpty()) {
    engine.setInitialProperties(
        {{"initialFile", QUrl::fromLocalFile(QFileInfo(files.constFirst()).absoluteFilePath())}});
  }
  engine.loadFromModule("App", "Main");
  if (engine.rootObjects().isEmpty()) {
    return 1;
  }

  QString graphics_api;
  if (parser.isSet(self_check)) {
    QuitAfterFirstFrame(engine, graphics_api);
  }
#ifndef NDEBUG
  const mulciber::MainThreadWatch watch;
#endif
  const int exit_code = QGuiApplication::exec();
  if (parser.isSet(self_check) && exit_code == 0) {
    std::cout << "started, " << graphics_api.toStdString() << '\n';
  }
  return exit_code;
}
