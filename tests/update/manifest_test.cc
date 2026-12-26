#include "update/manifest.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace mulciber {
namespace {

// Signed by tools/sign_update.py with the first key among the samples of RFC 8032.
constexpr PublicKey kKey = {0xd7, 0x5a, 0x98, 0x01, 0x82, 0xb1, 0x0a, 0xb7, 0xd5, 0x4b, 0xfe,
                            0xd3, 0xc9, 0x64, 0x07, 0x3a, 0x0e, 0xe1, 0x72, 0xf3, 0xda, 0xa6,
                            0x23, 0x25, 0xaf, 0x02, 0x1a, 0x68, 0xf7, 0x07, 0x51, 0x1a};

std::string Read(const char* name) {
  std::ifstream file(std::filesystem::path(TEST_DATA_DIR) / "update" / name, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

std::string With(std::string text, const std::string& from, const std::string& to) {
  return text.replace(text.find(from), from.size(), to);
}

TEST(VersionTest, ComparesNumbersAndNotText) {
  EXPECT_LT(ParseVersion("0.9.10"), ParseVersion("0.10.0"));
  EXPECT_LT(ParseVersion("1.2.3"), ParseVersion("1.2.4"));
  EXPECT_EQ(ToText(ParseVersion("1.20.300").value_or(Version{})), "1.20.300");
}

TEST(VersionTest, RefusesAnythingElse) {
  for (const char* text : {"", "1", "1.2", "1.2.3.4", "1.2.x", "v1.2.3", "1..3", "1.2.3-rc1",
                           "-1.2.3", "1.2.9999999999", " 1.2.3", "1.2.3\n"}) {
    EXPECT_FALSE(ParseVersion(text)) << text;
  }
}

TEST(ManifestTest, ReadsWhatOurToolWrites) {
  const Manifest manifest = ParseManifest(Read("update.json")).value_or(Manifest{});
  EXPECT_EQ(manifest.version, (Version{1, 2, 3}));
  EXPECT_EQ(manifest.notes, "**Größer** and better");
  ASSERT_EQ(manifest.packages.size(), 1U);
  EXPECT_EQ(manifest.packages[0].system, "windows-x64");
  EXPECT_EQ(manifest.packages[0].name, "Mulciber-1.2.3-windows-x64.exe");
  EXPECT_EQ(manifest.packages[0].size, 9U);
}

TEST(ManifestTest, RefusesWhatIsNotAsExpected) {
  const std::string good = Read("update.json");
  EXPECT_FALSE(ParseManifest(""));
  EXPECT_FALSE(ParseManifest("[]"));
  EXPECT_FALSE(ParseManifest(good.substr(0, good.size() / 2)));
  EXPECT_FALSE(ParseManifest(With(good, "\"format\": 1", "\"format\": 2")));
  EXPECT_FALSE(ParseManifest(With(good, "\"1.2.3\"", "\"newest\"")));
  EXPECT_FALSE(ParseManifest(With(good, "\"size\": 9", "\"size\": 0")));
  EXPECT_FALSE(ParseManifest(With(good, "\"size\": 9", "\"size\": \"9\"")));
  EXPECT_FALSE(ParseManifest(With(good, "\"sha256\": \"", "\"sha256\": \"x")));
  // A name must not lead to another folder.
  EXPECT_FALSE(ParseManifest(With(good, "Mulciber-1.2.3-windows-x64.exe", "../evil.exe")));
  EXPECT_FALSE(ParseManifest(With(good, "Mulciber-1.2.3-windows-x64.exe", "C:evil.exe")));
}

TEST(SignatureTest, FitsOnlyWhatWasSignedWithOurKey) {
  const std::string text = Read("update.json");
  const std::string signature = Read("update.json.sig");
  const std::vector<PublicKey> keys = {PublicKey{}, kKey};
  EXPECT_TRUE(IsSigned(text, signature, keys));
  EXPECT_FALSE(IsSigned(With(text, "1.2.3", "1.2.4"), signature, keys));
  EXPECT_FALSE(IsSigned(text, signature.substr(1), keys));
  EXPECT_FALSE(IsSigned(text, "", keys));
  EXPECT_FALSE(IsSigned(text, With(signature, signature.substr(0, 1), "x"), keys));
  EXPECT_FALSE(IsSigned(text, signature, {}));
  PublicKey other = kKey;
  other[0] ^= 1;
  EXPECT_FALSE(IsSigned(text, signature, std::vector<PublicKey>{other}));
}

// Bytes that are all zero must not pass as a signature, with any key.
TEST(SignatureTest, RefusesZeros) {
  const std::vector<PublicKey> keys = {kKey};
  EXPECT_FALSE(IsSigned("", std::string(64, '\0'), keys));
}

}  // namespace
}  // namespace mulciber
