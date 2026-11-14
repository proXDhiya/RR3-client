// The game's event data, decrypted with the cipher read from the player's own library, read and moved as
// the reference does; values recorded from the reference on the same game data. Skipped without it.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>

#include "gamefiles/domain/EventDates.h"
#include "gamefiles/infrastructure/FolderGame.h"
#include "gamefiles/infrastructure/GameCipher.h"
#include "gamefiles/infrastructure/Md5.h"

namespace {

using namespace rr3::gamefiles;

Bytes readFile(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct GameData {
  std::filesystem::path depot;
  std::optional<GameCipher> cipher;
};

GameData load() {
  auto folder = std::filesystem::path(RR3_SOURCE_DIR) / "game";
  GameData d{folder / "files" / ".depot", std::nullopt};
  if (!std::filesystem::exists(d.depot / "data" / "championships.bin.nct")) return d;
  FolderGame game(folder);
  auto library = game.apkEntry("lib/arm64-v8a/libRealRacing3.so");
  std::string why;
  if (library) d.cipher = GameCipher::fromLibrary(*library, why);
  return d;
}

TEST(EventDates, SameAsTheReference) {
  auto d = load();
  if (!d.cipher) GTEST_SKIP() << "no game data";
  auto championships = d.cipher->apply(readFile(d.depot / "data" / "championships.bin.nct"));
  auto events = d.cipher->apply(readFile(d.depot / "data" / "events.dat.nct"));
  EXPECT_EQ(md5Hex(championships), "f9820253cf630aafb617d63ee08971cf");
  EXPECT_EQ(md5Hex(events), "d02e08ac8104ee2b63ed9344d5777688");
  auto rounds = championshipRounds(championships);
  ASSERT_EQ(rounds.size(), 39U);
  EXPECT_EQ(rounds.front().id, "2021_ROUND_1");
  EXPECT_EQ(rounds.front().start, 1609891200);
  EXPECT_EQ(rounds.back().id, "2025_ROUND_03");
  auto series = limitedSeries(events);
  ASSERT_EQ(series.size(), 805U);
  EXPECT_EQ(series.front().stream, 114U);
  EXPECT_EQ(series.front().start, 1457568000U);
  EXPECT_EQ(series.front().end, 1457913600U);
  EXPECT_EQ(series.back().stream, 1596U);
}

TEST(EventDates, MovedToTheSchedule) {
  auto d = load();
  if (!d.cipher) GTEST_SKIP() << "no game data";
  auto championships = d.cipher->apply(readFile(d.depot / "data" / "championships.bin.nct"));
  constexpr std::int64_t kNow = 1764547200;  // 2025-12-01
  auto moved = moveRounds(championships, {{"2025_ROUND_03", {kNow, kNow + 7 * 86400}}}, kNow);
  ASSERT_EQ(moved, std::vector<std::string>{"2025_ROUND_03"});
  for (const auto& r : championshipRounds(championships)) {
    if (r.expiry != 0) {  // 0: no expiry field, the round never expires
      EXPECT_GE(r.expiry, kNow + 1000LL * 86400) << r.id << " stays open";
    }
    if (r.id == "2025_ROUND_03") {
      EXPECT_EQ(r.start, kNow);
      EXPECT_DOUBLE_EQ(r.days, 7.0);
    }
  }
  auto events = d.cipher->apply(readFile(d.depot / "data" / "events.dat.nct"));
  EXPECT_EQ(moveSeries(events, {{1596U, {kNow, kNow + 86400}}}), std::vector<std::uint32_t>{1596U});
  EXPECT_EQ(limitedSeries(events).back().start, static_cast<std::uint32_t>(kNow));
  // the cipher both ways
  EXPECT_EQ(d.cipher->apply(d.cipher->apply(events)), events);
}

}  // namespace

#include "gamefiles/infrastructure/EventOverlay.h"

namespace {

TEST(Schedule, IsoTimes) {
  EXPECT_EQ(rr3::gamefiles::isoSeconds("1970-01-01T00:00:00Z"), 0);
  EXPECT_EQ(rr3::gamefiles::isoSeconds("2025-12-01T00:00:00Z"), 1764547200);
  EXPECT_EQ(rr3::gamefiles::isoSeconds("2025-12-01T00:00:00.250Z"), 1764547200);
  EXPECT_FALSE(rr3::gamefiles::isoSeconds("2025-12-01 00:00"));
}

TEST(Schedule, TheServersAnswer) {
  auto s = rr3::gamefiles::parseSchedule(
      R"({"rounds":[{"roundId":"2025_ROUND_03","start":"2025-12-01T00:00:00Z","end":"2025-12-08T00:00:00Z"}],)"
      R"("series":[{"stream":1596,"start":"2025-12-01T00:00:00Z","end":"2025-12-02T00:00:00Z"},)"
      R"({"stream":7,"start":"2025-12-02T00:00:00Z","end":"2025-12-01T00:00:00Z"}]})");
  ASSERT_TRUE(s);
  ASSERT_EQ(s->rounds.size(), 1U);
  EXPECT_EQ(s->rounds.at("2025_ROUND_03").end - s->rounds.at("2025_ROUND_03").start, 7 * 86400);
  EXPECT_EQ(s->series.size(), 1U) << "a window ending before it starts is left out";
  EXPECT_FALSE(rr3::gamefiles::parseSchedule("not json"));
}

TEST(EventOverlay, OriginalsUntouched) {
  auto d = load();
  if (!d.cipher) GTEST_SKIP() << "no game data";
  auto before = md5File(d.depot / "data" / "championships.bin.nct");
  auto overlay = std::filesystem::temp_directory_path() / "rr3-event-overlay";
  std::filesystem::remove_all(overlay);
  rr3::gamefiles::FolderGame game(std::filesystem::path(RR3_SOURCE_DIR) / "game");
  auto library = game.apkEntry("lib/arm64-v8a/libRealRacing3.so");
  rr3::gamefiles::Schedule schedule;
  schedule.rounds["2025_ROUND_03"] = {1764547200, 1764547200 + 7 * 86400};
  auto report = rr3::gamefiles::writeEventOverlay(d.depot, overlay, *library, schedule, 1764547200);
  EXPECT_TRUE(report.written) << report.error;
  EXPECT_EQ(report.rounds, std::vector<std::string>{"2025_ROUND_03"});
  EXPECT_EQ(md5File(d.depot / "data" / "championships.bin.nct"), before);
  auto copy = d.cipher->apply(readFile(overlay / "data" / "championships.bin.nct"));
  for (const auto& r : championshipRounds(copy)) {
    if (r.id == "2025_ROUND_03") {
      EXPECT_EQ(r.start, 1764547200);
    }
  }
  auto again = rr3::gamefiles::writeEventOverlay(d.depot, overlay, *library, schedule, 1764547200);
  EXPECT_FALSE(again.written) << "the same schedule: nothing written";
}

}  // namespace

namespace {

TEST(EventOverlay, OfflineEveryRoundStaysOpen) {
  auto d = load();
  if (!d.cipher) GTEST_SKIP() << "no game data";
  auto overlay = std::filesystem::temp_directory_path() / "rr3-event-overlay-offline";
  std::filesystem::remove_all(overlay);
  rr3::gamefiles::FolderGame game(std::filesystem::path(RR3_SOURCE_DIR) / "game");
  auto library = game.apkEntry("lib/arm64-v8a/libRealRacing3.so");
  constexpr std::int64_t kNow = 1764547200;
  auto report = rr3::gamefiles::writeEventOverlay(d.depot, overlay, *library, rr3::gamefiles::Schedule{}, kNow);
  EXPECT_TRUE(report.error.empty()) << report.error;
  auto copy = d.cipher->apply(readFile(overlay / "data" / "championships.bin.nct"));
  auto rounds = championshipRounds(copy);
  ASSERT_FALSE(rounds.empty());
  for (const auto& r : rounds) {
    if (r.expiry != 0) {
      EXPECT_GE(r.expiry, kNow + 1000LL * 86400) << r.id << " stays open";
    }
  }
  std::filesystem::remove_all(overlay);
}

}  // namespace
