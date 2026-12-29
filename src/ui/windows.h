#ifndef MULCIBER_UI_WINDOWS_H_
#define MULCIBER_UI_WINDOWS_H_

#include <QJSValue>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QUrl>
#include <QVariantMap>
#include <QtQmlIntegration>
#include <optional>

namespace mulciber {

// The windows of the app (DO7). Each is a Main.qml and has one document.
class Windows : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  // The one that was used last. Whatever isn't about a certain document is shown there.
  Q_PROPERTY(QQuickWindow* current READ current NOTIFY currentChanged)

 public:
  // Needs an application, which owns it.
  static Windows& Instance();
  static Windows* create(QQmlEngine* qml_engine, QJSEngine* js_engine);

  QQuickWindow* current() const;

  void UseEngine(QQmlEngine* engine) { engine_ = engine; }
  // A new window with these properties of Main.qml. Null if that failed.
  QQuickWindow* Open(const QVariantMap& properties);
  // Must be called before the engine is gone.
  void DeleteAll();

  // A new window, with a file if there is one. `others` are added to it.
  Q_INVOKABLE QQuickWindow* open(const QUrl& file = {}, const QList<QUrl>& others = {});
  // Goes to the window that has this file open. Returns false if there is none but `except`.
  Q_INVOKABLE bool show(const QUrl& file, const QQuickWindow* except = nullptr);

  // Called by each window when it is there, and when it closes.
  Q_INVOKABLE void join(QQuickWindow* window);
  Q_INVOKABLE void leave(QQuickWindow* window);

  // Closes all but `window`, one after the other, as each may ask about its changes. Calls `next`
  // when they are gone.
  Q_INVOKABLE void closeOthers(QQuickWindow* window, const QJSValue& next);
  // The user doesn't want to close a window, so the others stay as well.
  Q_INVOKABLE void stay() { closing_.reset(); }

 signals:
  void currentChanged();

 private:
  struct Closing {
    QPointer<QQuickWindow> kept;
    QJSValue next;
  };

  explicit Windows(QObject* parent);
  void Forget(const QObject* window);
  void CloseNext();
  static void Raise(QQuickWindow& window);

  QPointer<QQmlEngine> engine_;
  QList<QQuickWindow*> windows_;           // The one that was used last is at the end.
  QList<QPointer<QQuickWindow>> created_;  // By this, which also deletes them.
  std::optional<Closing> closing_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_WINDOWS_H_
