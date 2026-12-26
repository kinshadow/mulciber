#include "update/update_fetcher.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <algorithm>
#include <utility>

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcUpdate, "mulciber.update")

constexpr qint64 kMaxManifestBytes = 1 << 20;
constexpr qint64 kMaxSignatureBytes = 1024;
constexpr qint64 kMaxReleaseListBytes = 8 << 20;

constexpr const char* kManifestName = "update.json";
constexpr const char* kSignatureName = "update.json.sig";

QUrl Inside(const QUrl& folder, const QString& name) {
  QUrl result = folder;
  result.setPath(folder.path() + "/" + name);
  return result;
}

QNetworkRequest RequestFor(const QUrl& url, std::chrono::milliseconds timeout) {
  QNetworkRequest request(url);
  // Without the version or the system, because nothing about the user is sent.
  request.setHeader(QNetworkRequest::UserAgentHeader, "Mulciber");
  // Otherwise Qt sends the language of the system.
  request.setRawHeader("Accept-Language", "en");
  // GitHub sends downloads on to another server. Never from HTTPS to HTTP.
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
  request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
  request.setTransferTimeout(timeout);
  return request;
}

std::optional<QByteArray> Sha256Of(const QString& path) {
  QFile file(path);
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) {
    return std::nullopt;
  }
  return hash.result().toHex();
}

// Used by now, or not wanted. A recent one may belong to another window that is open.
void RemoveOldDownloads(const QString& folder) {
  const QDateTime yesterday = QDateTime::currentDateTimeUtc().addDays(-1);
  QDirIterator folders(folder, QDir::Dirs | QDir::NoDotAndDotDot);
  while (folders.hasNext()) {
    if (const QFileInfo info = folders.nextFileInfo(); info.lastModified() < yesterday) {
      QDir(info.filePath()).removeRecursively();
    }
  }
}

}  // namespace

UpdateSource UpdateSource::Standard(const Version& current, const QString& folder) {
  return {.releases = QUrl("https://api.github.com/repos/kinshadow/mulciber/releases"),
          .downloads = QUrl("https://github.com/kinshadow/mulciber/releases/download"),
          .latest = QUrl("https://github.com/kinshadow/mulciber/releases/latest/download"),
          .keys = {},
          .current = current,
          .system = {},
          .folder = folder,
          .timeout = std::chrono::seconds(30)};
}

UpdateFetcher::UpdateFetcher(UpdateSource source, QObject* parent)
    : QObject(parent), source_(std::move(source)) {
  RemoveOldDownloads(source_.folder);
  source_.folder += "/" + QString::number(QCoreApplication::applicationPid());
}

UpdateFetcher::~UpdateFetcher() { Stop(); }

void UpdateFetcher::Check(bool with_previews) {
  Stop();
  found_.reset();
  SetState(State::kChecking);
  if (with_previews) {
    // "Latest" leaves previews out, so look at the list.
    Get(source_.releases, kMaxReleaseListBytes,
        [this](const QByteArray& data) { ReadReleases(data); });
  } else {
    GetManifest(source_.latest, std::nullopt);
  }
}

void UpdateFetcher::Get(const QUrl& url, qint64 max_bytes, Finished finished) {
  QNetworkReply* reply = network_.get(RequestFor(url, source_.timeout));
  reply_ = reply;
  connect(reply, &QNetworkReply::downloadProgress, reply, [reply, max_bytes](qint64 received) {
    if (received > max_bytes) {
      reply->abort();
    }
  });
  connect(reply, &QNetworkReply::finished, this, [this, reply, finished = std::move(finished)] {
    reply->deleteLater();
    if (reply != reply_) {
      return;  // Stopped.
    }
    reply_.clear();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (constexpr int kNotFound = 404; status == kNotFound) {
      qCInfo(lcUpdate, "there is no release to update to");
      SetState(State::kNothingNew);
    } else if (reply->error() != QNetworkReply::NoError) {
      qCWarning(lcUpdate, "looking for updates failed, error %d, status %d",
                static_cast<int>(reply->error()), status);
      Fail(Error::kNoConnection);
    } else {
      finished(reply->readAll());
    }
  });
}

void UpdateFetcher::ReadReleases(const QByteArray& json) {
  const QJsonDocument document = QJsonDocument::fromJson(json);
  if (!document.isArray()) {
    Fail(Error::kNoConnection);
    return;
  }
  std::optional<Version> newest;
  for (const QJsonValue release : document.array()) {
    const QString tag = release["tag_name"].toString();
    const std::optional<Version> version =
        tag.startsWith('v') ? ParseVersion(tag.sliced(1).toStdString()) : std::nullopt;
    const QJsonArray assets = release["assets"].toArray();
    // Releases from before there were updates have none.
    const bool is_signed = std::ranges::any_of(
        assets, [](const QJsonValue& asset) { return asset["name"].toString() == kSignatureName; });
    if (version && is_signed && !release["draft"].toBool() && (!newest || *version > *newest)) {
      newest = version;
    }
  }
  if (!newest || *newest <= source_.current) {
    SetState(State::kNothingNew);
    return;
  }
  // Only the number is taken from the list, never an address.
  GetManifest(Inside(source_.downloads, "v" + QString::fromStdString(ToText(*newest))), newest);
}

void UpdateFetcher::GetManifest(const QUrl& folder, std::optional<Version> expected) {
  Get(Inside(folder, kManifestName), kMaxManifestBytes,
      [this, folder, expected](const QByteArray& json) {
        Get(Inside(folder, kSignatureName), kMaxSignatureBytes,
            [this, json, expected](const QByteArray& signature) {
              std::optional<Manifest> manifest;
              if (IsSigned(json.toStdString(), signature.toStdString(), source_.keys)) {
                manifest = ParseManifest(json.toStdString());
              }
              if (!manifest || (expected && manifest->version != *expected)) {
                qCWarning(lcUpdate, "the description of the update isn't signed, or is damaged");
                Fail(Error::kNotTrusted);
              } else if (manifest->version <= source_.current) {
                SetState(State::kNothingNew);
              } else {
                found_ = std::move(manifest);
                SetState(State::kFound);
              }
            });
      });
}

const UpdatePackage* UpdateFetcher::Installer() const {
  if (!found_) {
    return nullptr;
  }
  const auto package = std::ranges::find_if(found_->packages, [this](const UpdatePackage& entry) {
    return entry.system == source_.system && entry.kind == "installer";
  });
  return package != found_->packages.end() ? &*package : nullptr;
}

QString UpdateFetcher::PathOf(const UpdatePackage& package) const {
  return QDir(source_.folder).filePath(QString::fromStdString(package.name));
}

void UpdateFetcher::Download() {
  const UpdatePackage* package = Installer();
  if (package == nullptr || state_ == State::kDownloading || state_ == State::kReady) {
    return;
  }
  Stop();
  hash_.reset();
  progress_ = 0;
  file_.setFileName(PathOf(*package) + ".part");
  if (!QDir().mkpath(source_.folder) || !file_.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    qCWarning(lcUpdate, "the update can't be saved, error %d", static_cast<int>(file_.error()));
    Fail(Error::kCannotSave);
    return;
  }
  const QUrl folder =
      Inside(source_.downloads, "v" + QString::fromStdString(ToText(found_->version)));
  reply_ = network_.get(
      RequestFor(Inside(folder, QString::fromStdString(package->name)), source_.timeout));
  connect(reply_, &QNetworkReply::readyRead, this, &UpdateFetcher::ReadPart);
  connect(reply_, &QNetworkReply::finished, this, &UpdateFetcher::FinishDownload);
  SetState(State::kDownloading);
}

void UpdateFetcher::ReadPart() {
  const UpdatePackage* package = Installer();
  if (reply_ == nullptr || sender() != reply_ || package == nullptr) {
    return;
  }
  const QByteArray data = reply_->readAll();
  const auto size = static_cast<qint64>(package->size);
  if (file_.pos() + data.size() > size) {
    qCWarning(lcUpdate, "the update is larger than it should be");
    Fail(Error::kNotTrusted);
    return;
  }
  hash_.addData(data);
  if (file_.write(data) != data.size()) {
    Fail(Error::kCannotSave);
    return;
  }
  progress_ = static_cast<double>(file_.pos()) / static_cast<double>(size);
  emit changed();
}

void UpdateFetcher::FinishDownload() {
  if (reply_ == nullptr || sender() != reply_) {
    return;
  }
  if (reply_->error() != QNetworkReply::NoError) {
    qCWarning(lcUpdate, "the download failed, error %d", static_cast<int>(reply_->error()));
    Fail(Error::kNoConnection);
    return;
  }
  ReadPart();
  const UpdatePackage* package = Installer();
  if (state_ != State::kDownloading || package == nullptr) {
    return;
  }
  const bool is_right = file_.pos() == static_cast<qint64>(package->size) &&
                        hash_.result().toHex().toStdString() == package->sha256;
  if (!is_right) {
    qCWarning(lcUpdate, "the update isn't what was signed");
    Fail(Error::kNotTrusted);
    return;
  }
  const bool is_written = file_.flush();
  file_.close();
  QFile::remove(PathOf(*package));
  if (!is_written || !file_.rename(PathOf(*package))) {
    Fail(Error::kCannotSave);
    return;
  }
  reply_->deleteLater();
  reply_.clear();
  SetState(State::kReady);
}

std::optional<QString> UpdateFetcher::ReadyInstaller() {
  const UpdatePackage* package = Installer();
  if (state_ != State::kReady || package == nullptr) {
    return std::nullopt;
  }
  QString path = PathOf(*package);
  const std::optional<QByteArray> sha256 = Sha256Of(path);
  if (!sha256 || sha256->toStdString() != package->sha256) {
    qCWarning(lcUpdate, "the downloaded update was changed or removed");
    Fail(Error::kNotTrusted);
    return std::nullopt;
  }
  return path;
}

void UpdateFetcher::Cancel() {
  const bool was_downloading = state_ == State::kDownloading;
  if (was_downloading || state_ == State::kChecking) {
    Stop();
    SetState(was_downloading ? State::kFound : State::kIdle);
  }
}

void UpdateFetcher::SetState(State state, Error error) {
  state_ = state;
  error_ = error;
  emit changed();
}

void UpdateFetcher::Fail(Error error) {
  Stop();
  SetState(State::kFailed, error);
}

void UpdateFetcher::Stop() {
  if (QNetworkReply* reply = reply_) {
    reply_.clear();  // So that nothing listens to its end.
    reply->abort();
    reply->deleteLater();
  }
  if (file_.isOpen()) {
    file_.close();
    file_.remove();
  }
}

}  // namespace mulciber
