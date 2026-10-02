// The stand-ins of the missing game files (gamefiles/domain/StandIns.h) copied into the overlay, once
// per asset list: the plan is kept in <overlay depot>/.repairs.json with the list's time.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

namespace rr3::gamefiles {

struct StandInReport {
  std::size_t written = 0;  // stand-ins copied this time
  std::size_t planned = 0;  // stand-ins in the plan
  std::string error;
};

StandInReport writeStandIns(const std::filesystem::path& depot, const std::filesystem::path& overlayDepot);

inline constexpr const char* kStandInPlan = ".repairs.json";

}  // namespace rr3::gamefiles
