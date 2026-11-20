// Each repair of the game's event data on small made-up data: a championship FlatBuffer, limited
// time series records, the series layout table, a car description and screens.
#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

#include "gamefiles/domain/EventArt.h"
#include "gamefiles/domain/EventDates.h"

namespace {

using namespace rr3::gamefiles;

// ---------------------------------------------------------------------------- a FlatBuffer builder
// Tables written front to back: a table's vtable right before it, what it points to after it.
struct Field {
  enum Kind : std::uint8_t { kU32, kU64, kString, kTable, kTables } kind;
  std::uint64_t number = 0;
  std::string text;
  std::vector<struct Node> children;
};
struct Node {
  std::map<std::size_t, Field> fields;
};

class Builder {
 public:
  Bytes build(const Node& root) {
    out_.assign(8, 0);
    auto at = table(root);
    putAt<std::uint32_t>(out_, 0, static_cast<std::uint32_t>(at));
    return out_;
  }

 private:
  Bytes out_;
  void align(std::size_t by) {
    while (out_.size() % by != 0) out_.push_back(0);
  }
  std::size_t word(std::uint32_t v) {
    align(4);
    auto at = out_.size();
    out_.resize(at + 4);
    putAt<std::uint32_t>(out_, at, v);
    return at;
  }
  std::size_t table(const Node& node) {
    std::size_t count = node.fields.empty() ? 0 : node.fields.rbegin()->first + 1;
    // the table's layout: soffset, then each field in 8 bytes
    std::map<std::size_t, std::uint16_t> place;
    std::uint16_t size = 8;
    for (const auto& [i, f] : node.fields) {
      place[i] = size;
      size = static_cast<std::uint16_t>(size + 8);
    }
    align(8);
    // vtable then padding so the table starts on 8
    std::vector<std::uint16_t> vt = {static_cast<std::uint16_t>(4 + 2 * count), size};
    for (std::size_t i = 0; i < count; ++i) vt.push_back(place.count(i) != 0 ? place[i] : 0);
    if (vt.size() % 2 != 0) vt.push_back(0);
    auto vtAt = out_.size();
    for (auto v : vt) {
      out_.resize(out_.size() + 2);
      putAt<std::uint16_t>(out_, out_.size() - 2, v);
    }
    align(8);
    auto pos = out_.size();
    out_.resize(pos + size, 0);
    putAt<std::int32_t>(out_, pos, static_cast<std::int32_t>(pos - vtAt));
    for (const auto& [i, f] : node.fields) {
      auto at = pos + place[i];
      switch (f.kind) {
        case Field::kU32:
          putAt<std::uint32_t>(out_, at, static_cast<std::uint32_t>(f.number));
          break;
        case Field::kU64:
          putAt<std::uint64_t>(out_, at, f.number);
          break;
        case Field::kString: {
          auto s = word(static_cast<std::uint32_t>(f.text.size()));
          out_.insert(out_.end(), f.text.begin(), f.text.end());
          out_.push_back(0);
          putAt<std::uint32_t>(out_, at, static_cast<std::uint32_t>(s - at));
          break;
        }
        case Field::kTable: {
          auto t = table(f.children.front());
          putAt<std::uint32_t>(out_, at, static_cast<std::uint32_t>(t - at));
          break;
        }
        case Field::kTables: {
          auto list = word(static_cast<std::uint32_t>(f.children.size()));
          for (std::size_t k = 0; k < f.children.size(); ++k) word(0);
          putAt<std::uint32_t>(out_, at, static_cast<std::uint32_t>(list - at));
          for (std::size_t k = 0; k < f.children.size(); ++k) {
            auto t = table(f.children[k]);
            auto slot = list + 4 + 4 * k;
            putAt<std::uint32_t>(out_, slot, static_cast<std::uint32_t>(t - slot));
          }
          break;
        }
      }
    }
    return pos;
  }
};

Field u32(std::uint64_t v) { return {Field::kU32, v, {}, {}}; }
Field u64(std::uint64_t v) { return {Field::kU64, v, {}, {}}; }
Field str(const std::string& v) { return {Field::kString, 0, v, {}}; }
Field one(const Node& n) { return {Field::kTable, 0, {}, {n}}; }
Field many(const std::vector<Node>& n) { return {Field::kTables, 0, {}, n}; }

Node card(std::uint32_t series) {
  return {{{0, u32(series)},
           {4, many({})},
           {5, u32(0)},
           {6, str("large.png")},
           {7, str("splash.png")},
           {8, str("card.png")},
           {9, u32(0xff)}}};
}
Node round(const std::string& id, std::uint64_t start, std::uint32_t days,
           const std::vector<Node>& cards) {
  return {{{0, str(id)},
           {4, u64(start)},
           {5, u32(std::uint64_t{days} * 86400U)},
           {6, many(cards)},
           {9, u32(1000)}}};
}

constexpr std::int64_t kMonday = 1356912000;
constexpr std::int64_t kNow =
    kMonday + (std::int64_t{3} * 28 * kDay) + (5 * kDay);  // in the fourth period of four weeks

Bytes championships() {
  Node fallback{{{0, str("tt_large.png")}, {1, str("tt_card.png")}}};
  Node season2021{
      {{0, str("S2021")},
       {4, str("2021")},
       {6, many({round("2021_ROUND_1", 1000, 14, {card(500)}), round("2021_ROUND_2", 2000, 14, {}),
                 round("2021_ROUND_ROOKIE_1", 3000, 14, {})})}}};
  Node season2022{
      {{0, str("S2022")},
       {4, str("2022")},
       {6, many({round("2022_ROUND_1", 4000, 14, {}), round("2022_ROUND_2", 5000, 14, {})})}}};
  return Builder().build({{{0, many({season2021, season2022})}, {1, one(fallback)}}});
}

// ---------------------------------------------------------------------------- limited time series
// data
struct Record {
  std::uint32_t stream, kind, start, end;
  std::string folder;
  std::uint32_t gate;
  std::array<std::string, 6> texts;
};

void put32(Bytes& b, std::uint32_t v) {
  b.resize(b.size() + 4);
  putAt<std::uint32_t>(b, b.size() - 4, v);
}
void putText(Bytes& b, const std::string& t) {
  put32(b, static_cast<std::uint32_t>(t.size()));
  b.insert(b.end(), t.begin(), t.end());
}

// the series table (id, title key, type 7, description key) then the records
Bytes careerData(const std::vector<std::pair<std::uint32_t, std::string>>& names,
                 const std::vector<Record>& records) {
  Bytes b(16, 0xEE);
  for (const auto& [id, title] : names) {
    put32(b, id);
    putText(b, title);
    put32(b, 7);
    putText(b, "SERIES_DESC_" + std::to_string(id));
    b.insert(b.end(), 8, 0xEE);
  }
  put32(b, static_cast<std::uint32_t>(records.size()));
  for (const auto& r : records) {
    put32(b, r.stream);
    put32(b, r.kind);
    put32(b, r.start);
    put32(b, r.end);
    b.push_back(0);
    put32(b, 0);
    putText(b, r.folder);
    putText(b, "rewards");
    putText(b, "");
    put32(b, r.gate);
    b.insert(b.end(), 3, 0);
    for (const auto& t : r.texts) putText(b, t);
  }
  return b;
}

Bytes sampleCareer() {
  return careerData(
      {{135, "SERIES_TITLE_LTS_SEASON_1"},
       {300, "WTT_EVENT_NAME"},
       {301, "WTT_EVENT_NAME"},
       {244, "SERIES_TITLE_FORMULA_E_TTC"},
       {600, "SERIES_TITLE_NEW_ONE"}},
      {{114, 0, 10, 20, "limited_time_series", 0xFFFFFFFF, {"", "", "", "", "", ""}},
       {900, 2, 10, 20, "", 0, {"vp:1000:2022_ROUND_1:regular", "", "", "", "", ""}},
       {901, 2, 10, 20, "", 0, {"", "", "", "", "", ""}},
       {213, 2, 10, 20, "limited_time_series/formulae_tt", 1, {"", "", "", "", "", ""}},
       {700, 0, 10, 20, "ltd/new", 0xFFFFFFFF, {"", "", "", "2022_ROUND_2", "", ""}}});
}

// ---------------------------------------------------------------------------- championship rounds
TEST(EventRepairs, ARoundRunsEveryFourWeeksInTurn) {
  auto rounds = championshipRounds(championships());
  ASSERT_EQ(rounds.size(), 5U);
  auto r = roundRotation(rounds, kNow);
  ASSERT_TRUE(r);
  // the fourth period, rookie rounds left out: 2021_ROUND_1, 2021_ROUND_2, 2022_ROUND_1,
  // 2022_ROUND_2
  EXPECT_EQ(r->first, "2022_ROUND_2");
  EXPECT_EQ(r->second.start, kMonday + (std::int64_t{3} * 28 * kDay));
  EXPECT_DOUBLE_EQ(r->second.days, 28.0);
  EXPECT_EQ(roundRotation(rounds, kNow + 28 * kDay)->first, "2021_ROUND_1")
      << "then from the start again";
}

TEST(EventRepairs, OfflineTheCurrentRoundAndTheLaterOnesRunNoUpdateAsked) {
  auto data = championships();
  auto rounds = championshipRounds(data);
  auto plan = planEvents(rounds, {}, {}, {}, kMonday + 28 * kDay + kDay, nullptr);  // second period
  ASSERT_EQ(plan.rounds.count("2021_ROUND_2"), 1U);
  EXPECT_EQ(plan.rounds.count("2021_ROUND_1"), 0U) << "earlier rounds stay as they are";
  for (const auto* later : {"2021_ROUND_ROOKIE_1", "2022_ROUND_1", "2022_ROUND_2"}) {
    ASSERT_EQ(plan.rounds.count(later), 1U) << later << " runs with the current round";
    const auto& c = plan.rounds.at(later);
    EXPECT_LT(c.start, plan.rounds.at("2021_ROUND_2").start) << "starts before it";
    EXPECT_LT(c.start + c.days * kDay, plan.rounds.at("2021_ROUND_2").start + 28.0 * kDay)
        << "ends before it";
  }
  auto now = kMonday + 28 * kDay + kDay;
  auto moved = moveRounds(data, plan.rounds, now);
  EXPECT_EQ(moved.size(), 4U);
  for (const auto& r : championshipRounds(data)) {
    EXPECT_GE(r.expiry, now + 3000 * kDay) << r.id << ": past rounds open";
    if (r.id == "2021_ROUND_2") {
      EXPECT_LE(r.start, now);
      EXPECT_GT(r.start + static_cast<std::int64_t>(r.days * kDay), now)
          << "the current round is live";
    }
  }
}

TEST(EventRepairs, TheServersRoundsComeFirst) {
  auto rounds = championshipRounds(championships());
  std::map<std::string, Change> server = {{"2021_ROUND_1", {kNow - kDay, 7.0, {}}}};
  auto plan = planEvents(rounds, {}, server, {}, kNow, nullptr);
  EXPECT_EQ(plan.rounds.at("2021_ROUND_1"), server.at("2021_ROUND_1"));
  EXPECT_EQ(plan.rounds.count("2022_ROUND_2"), 1U) << "later rounds run with it";
}

TEST(EventRepairs, ACardForASeriesOfEarlierYears) {
  auto data = championships();
  auto more =
      withCards(data, {{"2021_ROUND_2",
                        {Card{135, 7.0, std::array<std::string, 3>{"a.png", "b.png", "c.png"}},
                         Card{244, 0.0, std::nullopt}}}});
  ASSERT_GT(more.size(), data.size());
  auto root = FlatTable::root(more);
  auto seasons = root.tables(0);
  ASSERT_EQ(seasons.size(), 2U);
  auto list = seasons[0].tables(6);
  ASSERT_EQ(list.size(), 3U);
  auto cards = list[1].tables(6);
  ASSERT_EQ(cards.size(), 2U);
  EXPECT_EQ(getAt<std::uint32_t>(more, *cards[0].offset(0)), 135U);
  EXPECT_EQ(getAt<std::uint32_t>(more, *cards[0].offset(5)), 7U * 86400U);
  EXPECT_EQ(cards[0].string(6), "a.png");
  EXPECT_EQ(cards[0].string(8), "c.png");
  EXPECT_EQ(cards[1].string(6), "tt_large.png") << "no pictures of its own: the time trial's";
  EXPECT_EQ(cards[1].string(8), "tt_card.png");
  // everything else as it was
  EXPECT_EQ(list[0].tables(6).size(), 1U);
  EXPECT_EQ(list[0].string(0), "2021_ROUND_1");
  EXPECT_EQ(seasons[1].tables(6)[1].string(0), "2022_ROUND_2");
  auto before = championshipRounds(data);
  auto after = championshipRounds(more);
  ASSERT_EQ(after.size(), before.size());
  for (std::size_t i = 0; i < after.size(); ++i) EXPECT_EQ(after[i].start, before[i].start);
  EXPECT_EQ(withCards(data, {}), data) << "no card: the data as it is";
}

// ---------------------------------------------------------------------------- limited time series
TEST(EventRepairs, SeriesRecordsAndTheirKinds) {
  auto series = limitedSeries(sampleCareer());
  ASSERT_EQ(series.size(), 5U);
  EXPECT_EQ(series[0].series, 135U);
  EXPECT_EQ(series[0].title, "Season 1");
  EXPECT_EQ(series[0].about, "SERIES_DESC_135");
  EXPECT_TRUE(series[1].weekly);
  EXPECT_EQ(series[1].vp, "vp:1000:2022_ROUND_1:regular");
  EXPECT_TRUE(series[2].weekly) << "a weekly time trial of before 2021";
  EXPECT_FALSE(series[3].weekly) << "a time trial competition";
  EXPECT_EQ(series[4].round, "2022_ROUND_2");
  EXPECT_EQ(seriesWithoutRound(series), (std::vector<std::uint32_t>{114U, 901U, 213U}));
}

TEST(EventRepairs, TheWeeklyTimeTrialOfTheWeek) {
  auto series = limitedSeries(sampleCareer());
  auto rounds = championshipRounds(championships());
  auto plan = planEvents(rounds, series, {}, {}, kNow, nullptr);
  ASSERT_EQ(plan.series.count(900U), 1U) << "the one weekly time trial that gives points";
  EXPECT_LE(plan.series.at(900U).start, kNow);
  EXPECT_DOUBLE_EQ(plan.series.at(900U).days, 7.0);
  auto own = planEvents(rounds, series, {}, {{901U, {kNow - 60, 7.0, {}}}}, kNow, nullptr);
  EXPECT_EQ(own.series.count(900U), 0U) << "the server's weekly time trial takes its place";
}

TEST(EventRepairs, AnOldSeriesRunsInTheRoundInProgress) {
  auto series = limitedSeries(sampleCareer());
  auto rounds = championshipRounds(championships());
  int asked = 0;
  auto posters = [&asked](std::uint32_t, const std::string&) {
    ++asked;
    return std::optional<std::array<std::string, 3>>{{"l.png", "s.png", "c.png"}};
  };
  auto plan =
      planEvents(rounds, series, {}, {{114U, {kNow - 60, 7.0, {}}}, {213U, {kNow - 60, 7.0, {}}}},
                 kNow, posters);
  EXPECT_EQ(plan.series.at(114U).round, "2022_ROUND_2");
  ASSERT_EQ(plan.cards.at("2022_ROUND_2").size(), 2U);
  EXPECT_EQ(plan.cards.at("2022_ROUND_2")[0].series, 135U);
  EXPECT_DOUBLE_EQ(plan.cards.at("2022_ROUND_2")[0].days, 7.0);
  EXPECT_DOUBLE_EQ(plan.cards.at("2022_ROUND_2")[1].days, 0.0) << "a time trial competition";
  EXPECT_EQ(asked, 2);

  auto data = sampleCareer();
  auto moved = moveSeries(data, plan.series);
  EXPECT_EQ(moved, (std::vector<std::uint32_t>{114U, 900U, 213U}));
  auto after = limitedSeries(data);
  ASSERT_EQ(after.size(), 5U);
  EXPECT_EQ(after[0].round, "2022_ROUND_2") << "its record names the round";
  EXPECT_EQ(after[0].start, static_cast<std::uint32_t>(kNow - 60));
  EXPECT_EQ(after[0].end, static_cast<std::uint32_t>(kNow - 60 + 7 * kDay));
  EXPECT_EQ(after[3].gate, 0xFFFFFFFFU) << "the time trial competition only a server showed opens";
  EXPECT_EQ(after[4].stream, 700U) << "the records after it still read";
}

TEST(EventRepairs, AnOldWeeklyTimeTrialGivesPointsToTheRound) {
  auto series = limitedSeries(sampleCareer());
  auto rounds = championshipRounds(championships());
  auto plan = planEvents(rounds, series, {}, {{901U, {kNow - 60, 7.0, {}}}}, kNow, nullptr);
  EXPECT_TRUE(plan.cards.empty()) << "the weekly time trial has its own card";
  auto data = sampleCareer();
  moveSeries(data, plan.series);
  EXPECT_EQ(limitedSeries(data)[2].vp, "vp:1000:2022_ROUND_2:regular");
}

// ---------------------------------------------------------------------------- pictures
Pictures samplePictures() {
  return Pictures({"car_sales/cars/car_sales_car_42.png",
                   "ltd_timed_series/flag_porsche_962c_2020/lts_bg.png",
                   "ltd_timed_series/flag_porsche_962c_2020/large/poster.png",
                   "ltd_timed_series/flag_porsche_962c_2020/splash/splash.png",
                   "ltd_timed_series/flag_porsche_962c_2020/card/card_bg.png",
                   "ltd_timed_series/newer/flagracing_logo.png",
                   "ltd_timed_series/weekly_time_trial/lts_bg.png",
                   "ltd_timed_series/nascar_daytona_2021_ttc/nascar_bg.png"});
}

TEST(EventRepairs, MissingSeriesPicturesFromTheGamesOwn) {
  auto pictures = samplePictures();
  EXPECT_EQ(pictures.standIn("car_image", "ltd_timed_series/old/car_sales_car_42.png"),
            "car_sales/cars/car_sales_car_42.png");
  EXPECT_EQ(pictures.standIn("sponsor_image", "ltd_timed_series/old/flagracing_logo.png"),
            "ltd_timed_series/newer/flagracing_logo.png");
  EXPECT_EQ(pictures.standIn("background_image", "ltd_timed_series/flag_porsche_962c/lts_bg.png"),
            "ltd_timed_series/flag_porsche_962c_2020/lts_bg.png")
      << "the same car's";
  EXPECT_EQ(pictures.standIn("background_image", "ltd_timed_series/nascar_ford_fusion/bg.png"),
            "ltd_timed_series/nascar_daytona_2021_ttc/nascar_bg.png")
      << "the kind of racing's";
  EXPECT_EQ(pictures.standIn("background_image", "ltd_timed_series/samsung_2/bg.png"),
            "ltd_timed_series/weekly_time_trial/lts_bg.png")
      << "else the plain one";
  auto posters = pictures.posters("limited_time_series/flag_porsche_962c");
  ASSERT_TRUE(posters);
  EXPECT_EQ((*posters)[0], "ltd_timed_series/flag_porsche_962c_2020/large/poster.png");
  EXPECT_EQ((*posters)[2], "ltd_timed_series/flag_porsche_962c_2020/card/card_bg.png");
  EXPECT_FALSE(pictures.posters("limited_time_series/samsung_2"));
}

TEST(EventRepairs, TheSeriesLayoutTableRepaired) {
  SeriesLayouts table{3,
                      {{165,
                        "limited_time_series/samsung_2",
                        {{"background_image", "ltd_timed_series\\samsung_2\\bg.png"},
                         {"car_image", "ltd_timed_series/old/car_sales_car_42.png"},
                         {"title", "SERIES_TITLE_X"}}}}};
  auto bytes = writeSeriesLayouts(table);
  auto read = readSeriesLayouts(bytes);
  ASSERT_TRUE(read);
  EXPECT_EQ(read->entries[0].values[2].second, "SERIES_TITLE_X");
  EXPECT_EQ(repairPictures(*read, samplePictures()), 2);
  EXPECT_EQ(read->entries[0].values[0].second, "ltd_timed_series/weekly_time_trial/lts_bg.png");
  EXPECT_EQ(read->entries[0].values[1].second, "car_sales/cars/car_sales_car_42.png");
  bytes.push_back(0);
  EXPECT_FALSE(readSeriesLayouts(bytes)) << "another format";
  EXPECT_EQ(atlasImages(R"(<atlas><image name="a.png" width="2" height="3"><pos/></image>)"
                        R"(<image name="b.png"></image></atlas>)"),
            std::vector<std::string>{"a.png"});
}

// ---------------------------------------------------------------------------- cars and screens
TEST(EventRepairs, ARetiredCarIsFound) {
  Bytes desc(40, 0xAB);
  put32(desc, 1);                // flag
  desc.resize(desc.size() + 8);  // released
  putAt<std::int64_t>(desc, desc.size() - 8, 1500000000);
  put32(desc, 0);
  putText(desc, "NASCAR");
  auto at = desc.size();
  desc.resize(desc.size() + 16);
  putAt<std::int64_t>(desc, at, 1700000000);      // retired
  putAt<std::int64_t>(desc, at + 8, 1690000000);  // warning
  put32(desc, 100);
  put32(desc, 200);
  put32(desc, 300);
  desc.insert(desc.end(), 40, 0xAB);
  EXPECT_EQ(retirementAt(desc), at);
  Bytes kept(desc);
  putAt<std::int64_t>(kept, at, 0);
  EXPECT_FALSE(retirementAt(kept)) << "no retirement time any more";
  Bytes list;
  putText(list, "1_car_a.bin");
  putText(list, "2_car_b.bin");
  EXPECT_EQ(carFiles(list), (std::vector<std::string>{"1_car_a.bin", "2_car_b.bin"}));
}

TEST(EventRepairs, AnOldScreenWithoutTheRewardCardStack) {
  auto current = screenParts(R"(<a id_string="TITLE"/><b id_string="REWARD_CARD_STACK"/>)");
  EXPECT_EQ(current.size(), 2U);
  EXPECT_TRUE(lacksCardStack(current, screenParts(R"(<a id_string="TITLE"/>)")));
  EXPECT_FALSE(lacksCardStack(current, current));
  EXPECT_FALSE(lacksCardStack(screenParts(R"(<a id_string="TITLE"/>)"), {}))
      << "only the card stack counts";
}

}  // namespace
