// Every game start leaves a session folder; no secret ever reaches it.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

#include "diagnostics/SessionLog.h"

namespace {

using rr3::diagnostics::isError;
using rr3::diagnostics::masked;
using rr3::diagnostics::SessionLog;

std::string read(const std::filesystem::path& file) {
  std::ifstream in(file);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

TEST(SessionLog, NoSecrets) {
  EXPECT_EQ(masked("Authorization: Bearer eyJhbGciOi.abc-def_1"), "Authorization: Bearer [hidden]");
  EXPECT_EQ(masked("password=hunter2&user=x"), "password=[hidden]&user=x");
  EXPECT_EQ(masked(R"({"url":"http://x","token":"abc"})"), R"({"url":"http://x","token":"[hidden]"})");
  EXPECT_EQ(masked("fps 200"), "fps 200");
}

TEST(SessionLog, ErrorsSorted) {
  EXPECT_TRUE(isError("MainActivity.onViewRenderJNI stopped: x"));
  EXPECT_TRUE(isError("[game 6 CC Error] y"));
  EXPECT_FALSE(isError("[game 4 stdout] hello"));
}

TEST(SessionLog, FolderWithLogErrorsAndMetricsNewestKept) {
  auto logs = std::filesystem::temp_directory_path() / "rr3-session-logs";
  std::filesystem::remove_all(logs);
  std::filesystem::path folder;
  {
    SessionLog log(logs, 2);
    folder = log.folder();
    log.capture();
    std::cout << "hello token=abc\n" << "MainActivity.x stopped: y\n" << std::flush;
    log.metrics(200, 0, 4, 0);
  }
  EXPECT_EQ(read(folder / "console.log"), "hello token=[hidden]\nMainActivity.x stopped: y\n");
  EXPECT_EQ(read(folder / "errors.log"), "MainActivity.x stopped: y\n");
  EXPECT_NE(read(folder / "metrics.csv").find(",200,0,4,0"), std::string::npos);
  { SessionLog second(logs, 2); }
  { SessionLog third(logs, 2); }
  std::size_t count = 0;
  for ([[maybe_unused]] const auto& entry : std::filesystem::directory_iterator(logs / "sessions")) ++count;
  EXPECT_EQ(count, 2U);
}

}  // namespace
