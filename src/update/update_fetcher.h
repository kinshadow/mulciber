#ifndef MULCIBER_UPDATE_UPDATE_FETCHER_H_
#define MULCIBER_UPDATE_UPDATE_FETCHER_H_

#include <QByteArray>
#include <QCryptographicHash>
#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "update/manifest.h"

class QNetworkReply;

namespace mulciber {

// Where updates come from, and what they are compared with.
struct UpdateSource {
  // Lists the releases, newest first or not, as GitHub's interface does.
  QUrl releases;
  // Has a folder for each release, named as its tag, such as "v1.2.3".
  QUrl downloads;
  // Has the files of the newest release that isn't a preview.
  QUrl latest;
  std::vector<PublicKey> keys;
  Version current;
  std::string system;  // As in UpdatePackage.
  QString folder;      // For downloads. Each running app has a folder of its own in it.
  // Gives up after this time without any progress.
  std::chrono::milliseconds timeout = std::chrono::seconds(30);

  // Of the real releases on GitHub.
  static UpdateSource Standard(const Version& current, const QString& folder);
};

// Looks for a newer version, and downloads its installer. This is the only class that uses the
// network (SC1), and only when Check() or Download() is called. Nothing about the user is sent.
class UpdateFetcher : public QObject {
  Q_OBJECT

 public:
  enum class State { kIdle, kChecking, kNothingNew, kFound, kDownloading, kReady, kFailed };
  enum class Error {
    kNone,
    kNoConnection,  // Or the server had a problem.
    kNotTrusted,    // It isn't signed by us, or isn't what was signed.
    kCannotSave,
  };

  explicit UpdateFetcher(UpdateSource source, QObject* parent = nullptr);
  ~UpdateFetcher() override;

  State state() const { return state_; }
  Error error() const { return error_; }
  // The newer version, from kFound on. Kept if the download fails, so that it can be tried again.
  const std::optional<Manifest>& found() const { return found_; }
  // From 0 to 1.
  double progress() const { return progress_; }

  void Check(bool with_previews);
  void Download();
  // Stops what is going on. Goes back to kFound after a download.
  void Cancel();
  // The installer that was downloaded, if it is still what was signed. Checks that again, because
  // the file may have been changed since.
  std::optional<QString> ReadyInstaller();

 signals:
  void changed();

 private:
  using Finished = std::function<void(const QByteArray& data)>;

  void Get(const QUrl& url, qint64 max_bytes, Finished finished);
  void GetManifest(const QUrl& folder, std::optional<Version> expected);
  void ReadReleases(const QByteArray& json);
  void ReadPart();
  void FinishDownload();
  void SetState(State state, Error error = Error::kNone);
  void Fail(Error error);
  void Stop();
  // Of the package for this system, or null.
  const UpdatePackage* Installer() const;
  QString PathOf(const UpdatePackage& package) const;

  UpdateSource source_;
  QNetworkAccessManager network_;
  QPointer<QNetworkReply> reply_;  // Null if nothing is going on.
  State state_ = State::kIdle;
  Error error_ = Error::kNone;
  std::optional<Manifest> found_;
  QFile file_;  // What is being downloaded.
  QCryptographicHash hash_{QCryptographicHash::Sha256};
  double progress_ = 0;
};

}  // namespace mulciber

#endif  // MULCIBER_UPDATE_UPDATE_FETCHER_H_
