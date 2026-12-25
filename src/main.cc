#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <chrono>
#include <iostream>

namespace {

// Quits with success once a frame has been drawn, or with failure if that takes too long. Used to
// check that an installed package starts on each platform. Stores the graphics API that drew it.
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

  QCommandLineParser parser;
  parser.addHelpOption();
  parser.addVersionOption();
  const QCommandLineOption self_check("self-check", "Start, draw one frame and exit.");
  parser.addOption(self_check);
  parser.addPositionalArgument("file", "Media file to play.", "[file]");
  parser.process(app);

  QQmlApplicationEngine engine;
  const QStringList files = parser.positionalArguments();
  if (!files.isEmpty()) {
    engine.setInitialProperties(
        {{"initialFile",
          QUrl::fromUserInput(files.constFirst(), QDir::currentPath(), QUrl::AssumeLocalFile)}});
  }
  engine.loadFromModule("App", "Main");
  if (engine.rootObjects().isEmpty()) {
    return 1;
  }

  QString graphics_api;
  if (parser.isSet(self_check)) {
    QuitAfterFirstFrame(engine, graphics_api);
  }
  const int exit_code = QGuiApplication::exec();
  if (parser.isSet(self_check) && exit_code == 0) {
    std::cout << "started, " << graphics_api.toStdString() << '\n';
  }
  return exit_code;
}
