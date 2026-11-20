// The game's timed content, in copies of its own data: championship rounds
// (data/championships.bin.nct, a FlatBuffer) and limited time series (the records at the end of
// data/events.dat.nct). EA's servers put up a new round, a new weekly time trial and the series of
// the week; without them the last round had ended and the game asked for an update. Here:
//   - a championship round runs every four weeks (the game's own rounds in turn), the rounds
//     after it run with it (their special events lend their cars), every round stays open,
//   - the weekly time trial of the week is one of the game's own,
//   - a series of earlier years (no round of its own) gets a card in the round in progress,
//   - a server's schedule comes first.
// Times are seconds since 1970.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gamefiles/domain/FlatTable.h"

namespace rr3::gamefiles {

constexpr std::int64_t kDay = 86400;

struct Window {
  std::int64_t start = 0;
  std::int64_t end = 0;
};

// when a round or a series runs; round: the round a series of earlier years runs in
struct Change {
  std::int64_t start = 0;
  double days = 0;
  std::string round;
  bool operator==(const Change&) const = default;
};

struct RoundDates {
  std::string season;  // the championship it belongs to, and its year
  std::string year;
  int number = 0;  // its place in the championship, from 1
  std::string id;
  std::int64_t start = 0;
  double days = 0;
  std::int64_t expiry = 0;
};

// every round of the championships, in the data's order
std::vector<RoundDates> championshipRounds(const Bytes& championships);
// the rounds at their new dates, every round kept open; the ids moved
std::vector<std::string> moveRounds(Bytes& championships,
                                    const std::map<std::string, Change>& rounds, std::int64_t now);

// a card in a round's hub; pictures: the large poster, the splash poster and the card background,
// none: the weekly time trial's
struct Card {
  std::uint32_t series = 0;
  double days = 0;
  std::optional<std::array<std::string, 3>> pictures;
};
// the championship data with more cards in these rounds' hubs
Bytes withCards(const Bytes& championships, const std::map<std::string, std::vector<Card>>& cards);

struct SeriesDates {
  std::uint32_t stream = 0;
  std::uint32_t kind = 0;  // 0 special event, 1 community event, 2 time trial
  std::uint32_t start = 0;
  std::uint32_t end = 0;
  std::size_t at = 0;  // where the record starts
  std::string folder;
  std::size_t gateAt = 0;  // 1 or 2 there: a time trial competition only a server switch showed
  std::uint32_t gate = 0;
  std::array<std::pair<std::size_t, std::size_t>, 6>
      texts{};        // place and size of the last six texts
  std::string round;  // the championship round it belongs to ("" for the series of earlier years)
  std::string vp;     // where a weekly time trial's points go
  std::string key;
  std::uint32_t series = 0;  // its series id (0 when not known)
  std::string about;         // the series' description text key
  std::string title;
  bool weekly = false;  // the weekly time trial (its own card), else a card in a round hub
};
// the limited time series records of the career data
std::vector<SeriesDates> limitedSeries(const Bytes& events);
// the series at their new dates; the streams moved
std::vector<std::uint32_t> moveSeries(Bytes& events, const std::map<std::uint32_t, Change>& series);

struct EventPlan {
  std::map<std::string, Change> rounds;
  std::map<std::uint32_t, Change> series;
  std::map<std::string, std::vector<Card>> cards;
};
// the pictures of a series' hub card, from its series id and title
using Posters =
    std::function<std::optional<std::array<std::string, 3>>(std::uint32_t, const std::string&)>;
// what runs at `now`: the server's rounds and series, else the round of the four weeks; the rounds
// after it, the weekly time trial, cards for the series of earlier years
EventPlan planEvents(const std::vector<RoundDates>& rounds, const std::vector<SeriesDates>& series,
                     const std::map<std::string, Change>& scheduledRounds,
                     const std::map<std::uint32_t, Change>& scheduledSeries, std::int64_t now,
                     const Posters& posters);

// the round of the four weeks of `now`: (round id, its dates)
std::optional<std::pair<std::string, Change>> roundRotation(const std::vector<RoundDates>& rounds,
                                                            std::int64_t now);
// the weekly time trial of the week of `now`: (stream, its dates)
std::optional<std::pair<std::uint32_t, Change>> weeklyTimeTrial(
    const std::vector<std::uint32_t>& streams, std::int64_t now);
// the series of earlier years: the streams that name no round (weekly time trials before 2021 too)
std::vector<std::uint32_t> seriesWithoutRound(const std::vector<SeriesDates>& series);

}  // namespace rr3::gamefiles
