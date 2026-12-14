// The file that stands in for a keyring: only the player can read it, and the launcher can tell.
#include <gtest/gtest.h>

#include <filesystem>

#include "platform/linux/LinuxSecrets.h"

namespace {

TEST(Secrets, Stored) {
  auto folder = std::filesystem::temp_directory_path() / "rr3-secrets-file";
  std::filesystem::remove_all(folder);
  auto file = rr3::platform::fileSecrets(folder);
  EXPECT_FALSE(file->inKeyring());
  rr3::platform::SecretKey key{"http://s", "home"};
  EXPECT_FALSE(file->find(key));
  ASSERT_TRUE(file->store(key, "r1"));
  ASSERT_TRUE(file->store({"http://other", "home"}, "r2"));
  EXPECT_EQ(file->find(key), "r1");
  EXPECT_EQ(rr3::platform::fileSecrets(folder)->find({"http://other", "home"}), "r2");
  using std::filesystem::perms;
  auto mode = std::filesystem::status(folder / "tokens.json").permissions();
  EXPECT_EQ(mode & (perms::group_all | perms::others_all), perms::none);
  EXPECT_EQ(std::filesystem::status(folder).permissions() & (perms::group_all | perms::others_all),
            perms::none);
  file->erase(key);
  EXPECT_FALSE(file->find(key));
  EXPECT_EQ(file->find({"http://other", "home"}), "r2");
}

}  // namespace
