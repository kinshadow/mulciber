#include "updates.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QProcess>
#include <QQmlEngine>
#include <QStringList>
#include <chrono>
#include <utility>

#include "platform/update_install.h"
#include "update/public_keys.h"
#include "user_settings.h"

namespace mulciber {
namespace {

Q_LOGGING_CATEGORY(lcUpdates, "mulciber.updates")

constexpr std::chrono::hours kBetweenChecks{24};
constexpr std::chrono::minutes kBetweenLooks{30};

QString ToQString(const std::filesystem::path& path) {
  return QString::fromStdU16String(path.u16string());
}

// Nothing if there was none, or if the file is damaged.
QDateTime LastCheck(const std::filesystem::path& path) {
  QFile file(ToQString(path));
  return file.open(QIODevice::ReadOnly)
             ? QDateTime::fromString(QString::fromLatin1(file.readAll().trimmed()), Qt::ISODate)
             : QDateTime();
}

void RememberCheck(const std::filesystem::path& path) {
  QDir().mkpath(ToQString(path.parent_path()));
  if (QFile file(ToQString(path)); file.open(QIODevice::WriteOnly)) {
    file.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toLatin1());
  }
}

}  // namespace

Updates& Updates::Instance() {
  static auto* const instance = new Updates(QCoreApplication::instance());
  return *instance;
}

Updates* Updates::create(QQmlEngine* /*engine*/, QJSEngine* /*script_engine*/) {
  Updates& instance = Instance();
  QJSEngine::setObjectOwnership(&instance, QJSEngine::CppOwnership);
  return &instance;
}

Updates::Updates(QObject* parent) : QObject(parent) {
  connect(&timer_, &QTimer::timeout, this, &Updates::CheckIfDue);
  timer_.setInterval(kBetweenLooks);
  connect(&UserSettings::Instance(), &UserSettings::changed, this, [this] {
    const bool checks = UserSettings::Instance().checkForUpdates();
    if (checks != checks_) {
      checks_ = checks;
      CheckIfDue();
    }
    emit changed();
  });
  connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this,
          &Updates::InstallAtEnd);
}

Updates::Setup Updates::StandardSetup(const QString& data) {
  const Version current =
      ParseVersion(QCoreApplication::applicationVersion().toStdString()).value_or(Version{});
  const std::filesystem::path app = QCoreApplication::applicationDirPath().toStdU16String();
#ifdef MULCIBER_NO_UPDATES
  constexpr bool kLeftOut = true;
#else
  constexpr bool kLeftOut = false;
#endif
  Setup setup{.source = UpdateSource::Standard(current, data + "/updates"),
              .can_install = CanInstallOver(app),
              .turned_off = kLeftOut || AreUpdatesTurnedOff(app),
              .last_check = (data + "/last_update_check").toStdU16String()};
  setup.source.keys = UpdateKeys();
  setup.source.system = PackageSystem();
  return setup;
}

void Updates::Use(Setup setup) {
  setup_ = std::move(setup);
  fetcher_.reset();
  was_asked_for_ = false;
  is_hidden_ = false;
  installs_at_end_ = false;
  last_state_ = UpdateFetcher::State::kIdle;
  checks_ = UserSettings::Instance().checkForUpdates();
  timer_.stop();
  if (!setup_.turned_off && !setup_.source.keys.empty()) {
    fetcher_ = std::make_unique<UpdateFetcher>(setup_.source);
    connect(fetcher_.get(), &UpdateFetcher::changed, this, &Updates::FetcherChanged);
    timer_.start();
    CheckIfDue();
  }
  emit changed();
}

void Updates::CheckIfDue() {
  if (!IsAvailable() || !UserSettings::Instance().checkForUpdates() ||
      (fetcher_->state() != UpdateFetcher::State::kIdle &&
       fetcher_->state() != UpdateFetcher::State::kNothingNew &&
       fetcher_->state() != UpdateFetcher::State::kFailed)) {
    return;
  }
  const QDateTime last = LastCheck(setup_.last_check);
  const QDateTime now = QDateTime::currentDateTimeUtc();
  // One in the future means that the clock was wrong.
  if (!last.isValid() || last > now || now - last >= kBetweenChecks) {
    was_asked_for_ = false;
    StartCheck();
  }
}

void Updates::StartCheck() {
  is_hidden_ = false;
  fetcher_->Check(UserSettings::Instance().offerPreviews());
}

void Updates::FetcherChanged() {
  const UpdateFetcher::State state = fetcher_->state();
  const UpdateFetcher::State before = std::exchange(last_state_, state);
  // Without a connection, it tries again soon.
  if (before == UpdateFetcher::State::kChecking && state != UpdateFetcher::State::kChecking &&
      state != UpdateFetcher::State::kIdle &&
      fetcher_->error() != UpdateFetcher::Error::kNoConnection) {
    RememberCheck(setup_.last_check);
  }
  // Not after the user has canceled that.
  if (before == UpdateFetcher::State::kChecking && state == UpdateFetcher::State::kFound &&
      !IsSkipped() && setup_.can_install && UserSettings::Instance().downloadUpdates()) {
    fetcher_->Download();
    return;  // That tells everyone.
  }
  if (state != UpdateFetcher::State::kReady) {
    installs_at_end_ = false;
  }
  emit changed();
}

const Manifest* Updates::NewVersion() const {
  if (!fetcher_) {
    return nullptr;
  }
  const std::optional<Manifest>& found = fetcher_->found();
  return found ? &*found : nullptr;
}

bool Updates::IsSkipped() const {
  return !was_asked_for_ &&
         version().toStdString() == UserSettings::Instance().settings().updates.skipped_version;
}

Updates::Notice Updates::notice() const {
  if (is_hidden_) {
    return None;
  }
  if (!IsAvailable()) {
    return was_asked_for_ ? Unavailable : None;
  }
  switch (fetcher_->state()) {
    case UpdateFetcher::State::kIdle:
      return UserSettings::Instance().saidWhetherToCheck() ? None : Question;
    case UpdateFetcher::State::kChecking:
      return was_asked_for_ ? Checking : None;
    case UpdateFetcher::State::kNothingNew:
      return was_asked_for_ ? NothingNew : None;
    case UpdateFetcher::State::kFound:
      return IsSkipped() ? None : Found;
    case UpdateFetcher::State::kDownloading:
      return Downloading;
    case UpdateFetcher::State::kReady:
      return installs_at_end_ ? WhenClosed : Ready;
    case UpdateFetcher::State::kFailed:
      // Being offline is no news, unless something was asked for.
      return was_asked_for_ || fetcher_->found() ? Failed : None;
  }
  return None;
}

QString Updates::whyNot() const {
  if (setup_.turned_off) {
    return tr("Whoever installed Mulciber on this computer has turned off looking for updates.");
  }
  return IsAvailable() ? QString() : tr("This copy of Mulciber can't look for updates by itself.");
}

QString Updates::text() const {
  switch (notice()) {
    case None:
      return {};
    case Question:
      return tr(
          "Look for updates? Mulciber would ask GitHub once a day whether there is a new "
          "version. Nothing about you or your files is sent.");
    case Checking:
      return tr("Looking for updates…");
    case NothingNew:
      return tr("You have the newest version.");
    case Found:
      return canInstall()
                 ? tr("Mulciber %1 is available.").arg(version())
                 : tr("Mulciber %1 is available. This copy can't replace itself, so please "
                      "download it.")
                       .arg(version());
    case Downloading:
      return tr("Downloading Mulciber %1…").arg(version());
    case Ready:
      return tr("Mulciber %1 is ready to install.").arg(version());
    case WhenClosed:
      return tr("Mulciber %1 will be installed when you close Mulciber.").arg(version());
    case Failed:
      switch (fetcher_->error()) {
        case UpdateFetcher::Error::kNotTrusted:
          return tr(
              "The update was refused, because it isn't exactly what Mulciber's makers "
              "released. The version you have still works. Try again later.");
        case UpdateFetcher::Error::kCannotSave:
          return tr("The update couldn't be saved. Check that the disk isn't full, and try again.");
        case UpdateFetcher::Error::kNoConnection:
        case UpdateFetcher::Error::kNone:
          return tr("GitHub couldn't be reached. Check the internet connection, and try again.");
      }
      return {};
    case Unavailable:
      return whyNot();
  }
  return {};
}

QString Updates::version() const {
  const Manifest* manifest = NewVersion();
  return manifest != nullptr ? QString::fromStdString(ToText(manifest->version)) : QString();
}

QString Updates::notes() const {
  const Manifest* manifest = NewVersion();
  return manifest != nullptr ? QString::fromStdString(manifest->notes) : QString();
}

void Updates::answer(bool check) {
  // Changes the settings, which then starts the first check.
  UserSettings::Instance().setCheckForUpdates(check);
}

void Updates::check() {
  is_hidden_ = false;
  was_asked_for_ = true;
  if (IsAvailable() && fetcher_->state() != UpdateFetcher::State::kDownloading &&
      fetcher_->state() != UpdateFetcher::State::kReady) {
    StartCheck();
  }
  emit changed();
}

void Updates::download() {
  if (IsAvailable() && setup_.can_install) {
    fetcher_->Download();
  }
}

void Updates::cancel() {
  if (IsAvailable()) {
    fetcher_->Cancel();
  }
}

void Updates::retry() {
  if (IsAvailable() && fetcher_->found()) {
    fetcher_->Download();
  } else {
    check();
  }
}

void Updates::later() {
  is_hidden_ = true;
  emit changed();
}

void Updates::skip() {
  UserSettings::Instance().SetSkippedVersion(version().toStdString());
  later();
}

bool Updates::restart(const QUrl& file) {
  if (!IsAvailable() || !setup_.can_install || !fetcher_->ReadyInstaller()) {
    return false;
  }
  installs_at_end_ = true;
  starts_again_ = true;
  file_to_open_.reset();
  if (file.isLocalFile()) {
    file_to_open_ = file.toLocalFile().toStdU16String();
  }
  return true;
}

void Updates::installWhenClosed() {
  if (IsAvailable() && setup_.can_install && fetcher_->ReadyInstaller()) {
    installs_at_end_ = true;
    starts_again_ = false;
    emit changed();
  }
}

void Updates::InstallAtEnd() {
  if (!installs_at_end_ || !IsAvailable()) {
    return;
  }
  // Checked again, because hours may have passed.
  const std::optional<QString> installer = fetcher_->ReadyInstaller();
  if (!installer) {
    return;
  }
  const Command command =
      CommandToInstall(installer->toStdU16String(), starts_again_, file_to_open_);
  QStringList arguments;
  for (const std::filesystem::path& argument : command.arguments) {
    arguments.append(ToQString(argument));
  }
  const bool started = QProcess::startDetached(ToQString(command.program), arguments);
  qCInfo(lcUpdates, "the installer of the update was %s", started ? "started" : "not started");
}

void Updates::openDownloadPage() {
  QDesktopServices::openUrl(QUrl("https://github.com/kinshadow/mulciber/releases"));
}

}  // namespace mulciber
