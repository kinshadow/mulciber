#ifndef MULCIBER_UI_UPDATES_H_
#define MULCIBER_UI_UPDATES_H_

#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QtQmlIntegration>
#include <filesystem>
#include <memory>
#include <optional>

#include "update/update_fetcher.h"

class QJSEngine;
class QQmlEngine;

namespace mulciber {

// Looks for new versions as the user has set it, and says what to show about it. Never installs
// anything that the user hasn't asked for (UP3).
class Updates : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_SINGLETON
  Q_PROPERTY(Notice notice READ notice NOTIFY changed)
  // What the notice says, in words.
  Q_PROPERTY(QString text READ text NOTIFY changed)
  // The version that was found, or empty, and what is new in it, in Markdown.
  Q_PROPERTY(QString version READ version NOTIFY changed)
  Q_PROPERTY(QString notes READ notes NOTIFY changed)
  // Of the download, from 0 to 1.
  Q_PROPERTY(double progress READ progress NOTIFY changed)
  // False if this copy can only be replaced by hand.
  Q_PROPERTY(bool canInstall READ canInstall NOTIFY changed)
  // Why this copy doesn't look for updates, or empty.
  Q_PROPERTY(QString whyNot READ whyNot NOTIFY changed)

 public:
  // NOLINTBEGIN(readability-identifier-naming): QML needs them like this.
  enum Notice {
    None,
    Question,  // Whether to look for updates.
    Checking,  // Only if the user asked for it, as NothingNew and Failed.
    NothingNew,
    Found,
    Downloading,
    Ready,
    WhenClosed,  // It will be installed then.
    Failed,
    Unavailable,  // The user asked, but this copy can't look for updates.
  };
  // NOLINTEND(readability-identifier-naming)
  Q_ENUM(Notice)

  struct Setup {
    UpdateSource source;
    bool can_install = false;
    bool turned_off = false;           // By whoever installed the app.
    std::filesystem::path last_check;  // The file that holds when the last one was.
  };

  // Needs an application, which owns it. Does nothing until Use() is called.
  static Updates& Instance();
  // For the QML engine.
  static Updates* create(QQmlEngine* engine, QJSEngine* script_engine);

  // The one for this copy of the app, which keeps its files in the folder `data`.
  static Setup StandardSetup(const QString& data);
  void Use(Setup setup);

  Notice notice() const;
  QString text() const;
  QString version() const;
  QString notes() const;
  double progress() const { return fetcher_ ? fetcher_->progress() : 0; }
  bool canInstall() const { return setup_.can_install; }
  QString whyNot() const;

  // The user's answer to the question.
  Q_INVOKABLE void answer(bool check);
  // Looks now, because the user asked for it.
  Q_INVOKABLE void check();
  Q_INVOKABLE void download();
  Q_INVOKABLE void cancel();
  // Does again what failed.
  Q_INVOKABLE void retry();
  // Hides the notice until the next start.
  Q_INVOKABLE void later();
  // Never offers this version again, unless the user asks for updates.
  Q_INVOKABLE void skip();
  // Installs once the app has ended, which is up to the caller, and then starts it with `file`.
  // False if the download is no longer good.
  Q_INVOKABLE bool restart(const QUrl& file);
  Q_INVOKABLE void installWhenClosed();
  Q_INVOKABLE static void openDownloadPage();

 signals:
  void changed();

 private:
  explicit Updates(QObject* parent);

  bool IsAvailable() const { return fetcher_ != nullptr; }
  // What was found, or null.
  const Manifest* NewVersion() const;
  bool IsSkipped() const;
  // Looks if the user wants that and the last time was a day ago.
  void CheckIfDue();
  void StartCheck();
  void FetcherChanged();
  void InstallAtEnd();

  Setup setup_;
  std::unique_ptr<UpdateFetcher> fetcher_;
  QTimer timer_;
  UpdateFetcher::State last_state_ = UpdateFetcher::State::kIdle;
  bool checks_ = false;         // As the settings last said.
  bool was_asked_for_ = false;  // By the user. Otherwise only good news is shown.
  bool is_hidden_ = false;
  bool installs_at_end_ = false;
  bool starts_again_ = false;
  std::optional<std::filesystem::path> file_to_open_;
};

}  // namespace mulciber

#endif  // MULCIBER_UI_UPDATES_H_
