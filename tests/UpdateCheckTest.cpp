#include "UpdateCheck.h"

#include <gtest/gtest.h>

// Newer by each dotted number in turn, a leading v ignored, a prerelease before its release
TEST(UpdateCheckTest, VersionsCompareByEachNumber) {
  EXPECT_EQ(UpdateCheck::compareVersions("0.1.5", "0.1.4"), 1);
  EXPECT_EQ(UpdateCheck::compareVersions("0.1.4", "0.1.4"), 0);
  EXPECT_EQ(UpdateCheck::compareVersions("v0.1.4", "0.1.4"), 0);
  EXPECT_EQ(UpdateCheck::compareVersions("0.1.10", "0.1.9"), 1);
  EXPECT_EQ(UpdateCheck::compareVersions("0.2", "0.1.9"), 1);
  EXPECT_EQ(UpdateCheck::compareVersions("1.0", "1.0.0"), 0);
  EXPECT_EQ(UpdateCheck::compareVersions("0.1.3", "0.1.4"), -1);
  EXPECT_EQ(UpdateCheck::compareVersions("0.2.0-rc1", "0.2.0"), -1);
  EXPECT_EQ(UpdateCheck::compareVersions("0.2.0-rc1", "0.1.9"), 1);
  EXPECT_EQ(UpdateCheck::compareVersions("unknown", "0.1.4"), -1);
}

// GitHub's /releases/latest: the tag without its v, the title, and the page; its error for
// a repository without releases
TEST(UpdateCheckTest, TheLatestReleaseIsReadFromGitHubsReply) {
  const UpdateCheck::Release release = UpdateCheck::parseLatestRelease(R"({
    "url": "https://api.github.com/repos/owner/STORM/releases/1",
    "html_url": "https://github.com/owner/STORM/releases/tag/v0.1.5",
    "tag_name": "v0.1.5", "name": "STORM 0.1.5", "draft": false, "prerelease": false,
    "assets": [
      { "name": "storm-0.1.5-windows-x86_64-setup.exe", "size": 512000000,
        "browser_download_url": "https://github.com/owner/STORM/releases/download/v0.1.5/storm-0.1.5-windows-x86_64-setup.exe" },
      { "name": "SHA256SUMS-windows.txt", "size": 104,
        "browser_download_url": "https://github.com/owner/STORM/releases/download/v0.1.5/SHA256SUMS-windows.txt" },
      { "name": "no-url" } ] })");
  EXPECT_TRUE(release.error.isEmpty());
  EXPECT_EQ(release.version, QStringLiteral("0.1.5"));
  EXPECT_EQ(release.name, QStringLiteral("STORM 0.1.5"));
  EXPECT_EQ(release.url, QStringLiteral("https://github.com/owner/STORM/releases/tag/v0.1.5"));
  // Its files, with where to download them; one without a URL is left out
  ASSERT_EQ(release.assets.size(), 2);
  const UpdateCheck::Asset *installer = UpdateCheck::findAsset(release, "storm-0.1.5-windows-x86_64-setup.exe");
  ASSERT_NE(installer, nullptr);
  EXPECT_EQ(installer->size, 512000000);
  EXPECT_EQ(installer->url, QStringLiteral("https://github.com/owner/STORM/releases/download/v0.1.5/storm-0.1.5-windows-x86_64-setup.exe"));
  EXPECT_EQ(UpdateCheck::findAsset(release, "no-url"), nullptr);

  const UpdateCheck::Release none = UpdateCheck::parseLatestRelease(R"({"message": "Not Found", "status": "404"})");
  EXPECT_TRUE(none.version.isEmpty());
  EXPECT_TRUE(none.error.contains("Not Found"));
  EXPECT_FALSE(UpdateCheck::parseLatestRelease("<html>rate limited</html>").error.isEmpty());
}

// The repository is the build's (CMake's STORM_GITHUB_REPOSITORY), and the URLs follow it
TEST(UpdateCheckTest, TheRepositoryIsTheBuildsAndTheUrlsFollowIt) {
  EXPECT_EQ(UpdateCheck::repository(), QStringLiteral(STORM_GITHUB_REPOSITORY));
  EXPECT_TRUE(UpdateCheck::repository().contains('/'));
  EXPECT_EQ(UpdateCheck::latestReleaseApi("someone/fork"), QStringLiteral("https://api.github.com/repos/someone/fork/releases/latest"));
  EXPECT_EQ(UpdateCheck::releasesPage("someone/fork"), QStringLiteral("https://github.com/someone/fork/releases"));
}
