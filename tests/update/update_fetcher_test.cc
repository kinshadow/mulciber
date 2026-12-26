#include "update/update_fetcher.h"

#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

#include "test_server.h"

namespace mulciber {
namespace {

using State = UpdateFetcher::State;
using Error = UpdateFetcher::Error;

constexpr PublicKey kKey = {0xd7, 0x5a, 0x98, 0x01, 0x82, 0xb1, 0x0a, 0xb7, 0xd5, 0x4b, 0xfe,
                            0xd3, 0xc9, 0x64, 0x07, 0x3a, 0x0e, 0xe1, 0x72, 0xf3, 0xda, 0xa6,
                            0x23, 0x25, 0xaf, 0x02, 0x1a, 0x68, 0xf7, 0x07, 0x51, 0x1a};
constexpr const char* kInstaller = "/download/v1.2.3/Mulciber-1.2.3-windows-x64.exe";
constexpr const char* kList = R"([
  {"tag_name": "v9.0.0", "draft": false, "assets": []},
  {"tag_name": "nightly", "assets": [{"name": "update.json.sig"}]},
  {"tag_name": "v0.9.0", "assets": [{"name": "update.json.sig"}]},
  {"tag_name": "v1.2.3", "prerelease": true, "assets": [{"name": "update.json.sig"}]}])";

QByteArray Read(const QString& path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QByteArray Sample(const QString& name) { return Read(QString(TEST_DATA_DIR) + "/update/" + name); }

class UpdateFetcherTest : public testing::Test {
 protected:
  UpdateFetcherTest() {
    for (const char* place : {"/latest/", "/download/v1.2.3/"}) {
      server_.files[QString(place) + "update.json"] = {.body = Sample("update.json")};
      server_.files[QString(place) + "update.json.sig"] = {.body = Sample("update.json.sig")};
    }
    server_.files["/releases"] = {.body = kList};
    // GitHub does the same.
    server_.files[kInstaller] = {.redirect = "/elsewhere"};
    server_.files["/elsewhere"] = {.body = "installer"};
  }

  UpdateFetcher& Make(const Version& current = {1, 0, 0}, std::vector<PublicKey> keys = {kKey}) {
    fetcher_ = std::make_unique<UpdateFetcher>(UpdateSource{.releases = server_.url("/releases"),
                                                            .downloads = server_.url("/download"),
                                                            .latest = server_.url("/latest"),
                                                            .keys = std::move(keys),
                                                            .current = current,
                                                            .system = "windows-x64",
                                                            .folder = folder_.filePath("updates"),
                                                            .timeout = std::chrono::seconds(2)});
    return *fetcher_;
  }

  // Waits until it is no longer busy.
  State Wait() const {
    const bool done = QTest::qWaitFor(
        [this] {
          return fetcher_->state() != State::kChecking && fetcher_->state() != State::kDownloading;
        },
        10'000);
    EXPECT_TRUE(done);
    return fetcher_->state();
  }

  State CheckNow(bool with_previews = true) {
    fetcher_->Check(with_previews);
    return Wait();
  }

  State DownloadNow() {
    fetcher_->Download();
    return Wait();
  }

  QStringList SavedFiles() const {
    const QString mine =
        folder_.filePath("updates/") + QString::number(QCoreApplication::applicationPid());
    return QDir(mine).entryList(QDir::Files);
  }

  TestServer server_;
  QTemporaryDir folder_;
  std::unique_ptr<UpdateFetcher> fetcher_;
};

TEST_F(UpdateFetcherTest, AsksForNothingByItself) {
  Make();
  QTest::qWait(100);
  EXPECT_TRUE(server_.requests.isEmpty());
}

TEST_F(UpdateFetcherTest, FindsDownloadsAndChecksANewVersion) {
  Make();
  ASSERT_EQ(CheckNow(), State::kFound);
  EXPECT_EQ(fetcher_->found().value_or(Manifest{}).version, (Version{1, 2, 3}));
  EXPECT_FALSE(fetcher_->ReadyInstaller());
  ASSERT_EQ(DownloadNow(), State::kReady);
  EXPECT_EQ(fetcher_->progress(), 1);
  const QString installer = fetcher_->ReadyInstaller().value_or(QString());
  EXPECT_EQ(Read(installer), "installer");
}

TEST_F(UpdateFetcherTest, SendsNothingAboutTheUser) {
  Make();
  CheckNow();
  DownloadNow();
  ASSERT_EQ(server_.requests.size(), 5);
  for (const QByteArray& request : server_.requests) {
    EXPECT_TRUE(request.startsWith("GET "));
    QStringList names;
    for (const QByteArray& line : request.trimmed().split('\n').sliced(1)) {
      names.append(QString::fromLatin1(line.split(':').first()).toLower());
    }
    names.sort();
    EXPECT_EQ(names.join(' ').toStdString(),
              "accept-encoding accept-language connection host user-agent");
    EXPECT_TRUE(request.toLower().contains("user-agent: mulciber\r\n"));
    EXPECT_TRUE(request.toLower().contains("accept-language: en\r\n")) << request.toStdString();
  }
}

TEST_F(UpdateFetcherTest, TheStableChannelSeesOnlyTheLatestRelease) {
  Make();
  EXPECT_EQ(CheckNow(false), State::kFound);
  EXPECT_TRUE(server_.requests.first().startsWith("GET /latest/update.json "));
  server_.files.remove("/latest/update.json");
  EXPECT_EQ(CheckNow(false), State::kNothingNew);
}

TEST_F(UpdateFetcherTest, NeverOffersTheSameOrAnOlderVersion) {
  for (const Version& current : {Version{1, 2, 3}, Version{1, 2, 4}, Version{2, 0, 0}}) {
    Make(current);
    EXPECT_EQ(CheckNow(true), State::kNothingNew);
    EXPECT_EQ(CheckNow(false), State::kNothingNew);
    EXPECT_FALSE(fetcher_->found());
  }
}

// Somebody who can change the releases could offer an old version under a new number.
TEST_F(UpdateFetcherTest, RefusesAnotherVersionThanTheReleaseSays) {
  server_.files["/releases"] = {
      .body = R"([{"tag_name": "v1.3.0", "assets": [{"name": "update.json.sig"}]}])"};
  server_.files["/download/v1.3.0/update.json"] = server_.files["/latest/update.json"];
  server_.files["/download/v1.3.0/update.json.sig"] = server_.files["/latest/update.json.sig"];
  Make();
  EXPECT_EQ(CheckNow(), State::kFailed);
  EXPECT_EQ(fetcher_->error(), Error::kNotTrusted);
}

TEST_F(UpdateFetcherTest, RefusesADescriptionThatWasChanged) {
  Make();
  server_.files["/latest/update.json"].body.replace("1.2.3", "1.2.4");
  EXPECT_EQ(CheckNow(false), State::kFailed);
  EXPECT_EQ(fetcher_->error(), Error::kNotTrusted);
  EXPECT_FALSE(fetcher_->found());
}

TEST_F(UpdateFetcherTest, RefusesAnotherKey) {
  PublicKey other = kKey;
  other[3] ^= 1;
  Make({1, 0, 0}, {other});
  EXPECT_EQ(CheckNow(), State::kFailed);
  EXPECT_EQ(fetcher_->error(), Error::kNotTrusted);
}

TEST_F(UpdateFetcherTest, RefusesAnInstallerThatWasChanged) {
  Make();
  for (const char* body : {"Installer", "installer and more", "short"}) {
    CheckNow();
    server_.files["/elsewhere"] = {.body = body};
    EXPECT_EQ(DownloadNow(), State::kFailed) << body;
    EXPECT_EQ(fetcher_->error(), Error::kNotTrusted) << body;
    EXPECT_TRUE(SavedFiles().isEmpty()) << body;
  }
}

TEST_F(UpdateFetcherTest, CanTryAgainAfterADownloadWasCutOff) {
  Make();
  CheckNow();
  server_.files["/elsewhere"] = {.body = "inst", .claimed_size = 9};
  EXPECT_EQ(DownloadNow(), State::kFailed);
  EXPECT_EQ(fetcher_->error(), Error::kNoConnection);
  EXPECT_TRUE(SavedFiles().isEmpty());
  server_.files["/elsewhere"] = {.body = "installer"};
  EXPECT_EQ(DownloadNow(), State::kReady);
}

TEST_F(UpdateFetcherTest, CanBeCanceled) {
  Make();
  CheckNow();
  server_.files["/elsewhere"] = {.body = "inst", .stays_open = true};
  fetcher_->Download();
  ASSERT_TRUE(QTest::qWaitFor([this] { return fetcher_->progress() > 0; }));
  fetcher_->Cancel();
  EXPECT_EQ(fetcher_->state(), State::kFound);
  EXPECT_TRUE(SavedFiles().isEmpty());
  fetcher_->Check(true);
  fetcher_->Cancel();
  EXPECT_EQ(fetcher_->state(), State::kIdle);
  QTest::qWait(100);
  EXPECT_EQ(fetcher_->state(), State::kIdle);
}

// Some systems refuse this at once. A Mac was seen to say nothing.
TEST_F(UpdateFetcherTest, SaysThatThereIsNoConnection) {
  Make();
  server_.Stop();
  EXPECT_EQ(CheckNow(), State::kFailed);
  EXPECT_EQ(fetcher_->error(), Error::kNoConnection);
}

TEST_F(UpdateFetcherTest, GivesUpIfTheServerIsSilent) {
  Make();
  server_.files["/releases"] = {.is_silent = true};
  EXPECT_EQ(CheckNow(), State::kFailed);
  EXPECT_EQ(fetcher_->error(), Error::kNoConnection);
}

TEST_F(UpdateFetcherTest, RefusesADownloadThatIsChangedLater) {
  Make();
  CheckNow();
  DownloadNow();
  const QString path = fetcher_->ReadyInstaller().value_or(QString());
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::Append));
  file.write("!");
  file.close();
  EXPECT_FALSE(fetcher_->ReadyInstaller());
  EXPECT_EQ(fetcher_->state(), State::kFailed);
}

TEST_F(UpdateFetcherTest, RemovesOnlyOldDownloads) {
  const QDir updates(folder_.filePath("updates"));
  for (const char* name : {"old", "recent"}) {
    ASSERT_TRUE(updates.mkpath(name));
    QFile file(updates.filePath(QString(name) + "/installer.exe"));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  }
  const auto two_days_ago = std::filesystem::file_time_type::clock::now() - std::chrono::hours(48);
  std::filesystem::last_write_time(updates.filePath("old").toStdU16String(), two_days_ago);
  Make();
  EXPECT_FALSE(updates.exists("old"));
  EXPECT_TRUE(updates.exists("recent/installer.exe"));
}

}  // namespace
}  // namespace mulciber

int main(int argc, char** argv) {
  const QCoreApplication app(argc, argv);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
