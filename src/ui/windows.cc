#include "windows.h"

#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QLoggingCategory>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTimer>
#include <QVariant>
#include <algorithm>
#include <utility>

#include "document_model.h"

Q_LOGGING_CATEGORY(lcWindows, "mulciber.windows")

namespace mulciber {

Windows::Windows(QObject* parent) : QObject(parent) {
  connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow* window) {
    const qsizetype index = windows_.indexOf(window);
    if (index >= 0 && index + 1 < windows_.size()) {
      windows_.move(index, windows_.size() - 1);
      emit currentChanged();
    }
  });
}

Windows& Windows::Instance() {
  static auto* const instance = new Windows(QCoreApplication::instance());
  return *instance;
}

Windows* Windows::create(QQmlEngine* qml_engine, QJSEngine* /*js_engine*/) {
  Windows* const instance = &Instance();
  instance->UseEngine(qml_engine);
  QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
  return instance;
}

QQuickWindow* Windows::current() const { return windows_.isEmpty() ? nullptr : windows_.last(); }

QQuickWindow* Windows::Open(const QVariantMap& properties) {
  if (!engine_) {
    return nullptr;
  }
  QQmlComponent component(engine_, "App", "Main");
  QObject* const object = component.createWithInitialProperties(properties);
  auto* const window = qobject_cast<QQuickWindow*>(object);
  if (window == nullptr) {
    qCCritical(lcWindows).noquote() << "no window was made:" << component.errorString();
    delete object;
    return nullptr;
  }
  QJSEngine::setObjectOwnership(window, QJSEngine::CppOwnership);
  created_.append(window);
  return window;
}

void Windows::DeleteAll() {
  for (const QPointer<QQuickWindow>& window : std::exchange(created_, {})) {
    delete window.data();
  }
}

QQuickWindow* Windows::open(const QUrl& file, const QList<QUrl>& others) {
  QQuickWindow* const window = Open({{"initialFile", file},
                                     {"otherFiles", QVariant::fromValue(others)},
                                     {"offersRecovery", false}});
  if (window != nullptr) {
    Raise(*window);
  }
  return window;
}

bool Windows::show(const QUrl& file, const QQuickWindow* except) {
  if (!file.isLocalFile()) {
    return false;
  }
  const QFileInfo wanted(file.toLocalFile());
  const auto found = std::ranges::find_if(windows_, [&wanted, except](const QQuickWindow* window) {
    const auto* const document = window->property("document").value<DocumentModel*>();
    if (window == except || document == nullptr) {
      return false;
    }
    const QUrl open = document->OpenedFile();
    return open.isLocalFile() && QFileInfo(open.toLocalFile()) == wanted;
  });
  if (found == windows_.end()) {
    return false;
  }
  Raise(**found);
  return true;
}

void Windows::join(QQuickWindow* window) {
  if (window == nullptr || windows_.contains(window)) {
    return;
  }
  windows_.append(window);
  connect(window, &QObject::destroyed, this, &Windows::Forget);
  emit currentChanged();
}

void Windows::leave(QQuickWindow* window) {
  Forget(window);
  if (created_.contains(window)) {
    window->deleteLater();
  }
  if (closing_) {
    // Not while this one is still closing.
    QTimer::singleShot(0, this, &Windows::CloseNext);
  }
}

void Windows::Forget(const QObject* window) {
  if (windows_.removeIf([window](const QQuickWindow* other) { return other == window; }) > 0) {
    emit currentChanged();
  }
}

void Windows::closeOthers(QQuickWindow* window, const QJSValue& next) {
  closing_ = {window, next};
  CloseNext();
}

void Windows::CloseNext() {
  if (!closing_) {
    return;
  }
  const QPointer<QQuickWindow> kept = closing_->kept;
  const auto other = std::find_if(windows_.rbegin(), windows_.rend(),
                                  [&kept](const QQuickWindow* window) { return window != kept; });
  if (other != windows_.rend()) {
    QQuickWindow* const window = *other;
    // It leaves, or asks. Then it must be seen.
    if (!window->close()) {
      Raise(*window);
    }
    return;
  }
  const QJSValue next = closing_->next;
  closing_.reset();
  if (kept) {
    Raise(*kept);
    next.call();
  }
}

void Windows::Raise(QQuickWindow& window) {
  if (window.visibility() == QWindow::Minimized) {
    window.showNormal();
  }
  window.raise();
  window.requestActivate();
}

}  // namespace mulciber
