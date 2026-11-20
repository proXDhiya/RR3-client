// The game's events running without EA's servers: copies of the game's event data (championship
// rounds, limited time series, the series layout table, car descriptions, old series screens)
// written encrypted into the profile's overlay. The game reads them in place of its own, the game
// data stays as it is. A server's schedule comes first. Written only when something changed.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gamefiles/domain/EventDates.h"

namespace rr3::gamefiles {

struct Schedule {
  std::map<std::string, Window> rounds;
  std::map<std::uint32_t, Window> series;
};

// the server's schedule ({"rounds": [{roundId, start, end}], "series": [{stream, start, end}]},
// times as ISO-8601 UTC); none when it is not one
std::optional<Schedule> parseSchedule(const std::string& json);
// seconds since 1970 of an ISO-8601 UTC time ("2026-12-01T00:00:00Z", fractions allowed)
std::optional<std::int64_t> isoSeconds(const std::string& text);

struct OverlayReport {
  std::vector<std::string> rounds;    // the rounds running at new dates
  std::vector<std::uint32_t> series;  // the series running at new dates
  int pictures = 0;                   // missing series pictures given one of the game's
  int cars = 0;                       // retired cars back
  int screens = 0;                    // old series screens replaced by the current ones
  bool written = false;
  std::string error;
};

// library: the bytes of libRealRacing3.so (the cipher); now: the game clock
OverlayReport writeEventOverlay(const std::filesystem::path& depot,
                                const std::filesystem::path& overlayDepot,
                                const std::vector<std::uint8_t>& library, const Schedule& schedule,
                                std::int64_t now);

}  // namespace rr3::gamefiles
