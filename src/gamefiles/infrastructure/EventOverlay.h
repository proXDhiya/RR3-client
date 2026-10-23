// The server's schedule put into the game: copies of the game's event data with the scheduled dates,
// written encrypted into the profile's overlay (the game reads them in place of its own; the game data
// stays as it is). Written only when the schedule changed.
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

// the server's schedule ({"rounds": [{roundId, start, end}], "series": [{stream, start, end}]}, times as
// ISO-8601 UTC); none when it is not one
std::optional<Schedule> parseSchedule(const std::string& json);
// seconds since 1970 of an ISO-8601 UTC time ("2026-12-01T00:00:00Z", fractions allowed)
std::optional<std::int64_t> isoSeconds(const std::string& text);

struct OverlayReport {
  std::vector<std::string> rounds;
  std::vector<std::uint32_t> series;
  bool written = false;
  std::string error;
};

// library: the bytes of libRealRacing3.so (the cipher); now: the game clock
OverlayReport writeEventOverlay(const std::filesystem::path& depot, const std::filesystem::path& overlayDepot,
                                const std::vector<std::uint8_t>& library, const Schedule& schedule, std::int64_t now);

}  // namespace rr3::gamefiles
