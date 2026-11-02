// The game's timed content moved to the server's schedule, in copies of its own data: championship
// rounds (data/championships.bin.nct, a FlatBuffer) and limited time series (the records at the end of
// data/events.dat.nct). Every round is kept open (the game starts no event of a round past its expiry,
// and every round of earlier years had expired), as the reference does. Times are seconds since 1970.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace rr3::gamefiles {

using Bytes = std::vector<std::uint8_t>;

struct Window {
  std::int64_t start = 0;
  std::int64_t end = 0;
};

struct RoundDates {
  std::string season;  // the championship it belongs to, and its year
  std::string year;
  int number = 0;      // its place in the championship, from 1
  std::string id;
  std::int64_t start;
  double days;
  std::int64_t expiry;
};

// every round of the championships, with its dates
std::vector<RoundDates> championshipRounds(const Bytes& championships);
// the rounds of the schedule at their dates, every round kept open; the ids moved
std::vector<std::string> moveRounds(Bytes& championships, const std::map<std::string, Window>& rounds, std::int64_t now);

struct SeriesDates {
  std::uint32_t stream;
  std::uint32_t kind;  // 0 special event, 1 community event, 2 time trial
  std::uint32_t start;
  std::uint32_t end;
  std::size_t at;  // where the record starts
};
// the limited time series records of the career data
std::vector<SeriesDates> limitedSeries(const Bytes& events);
// the series of the schedule at their dates; the streams moved
std::vector<std::uint32_t> moveSeries(Bytes& events, const std::map<std::uint32_t, Window>& series);

}  // namespace rr3::gamefiles
