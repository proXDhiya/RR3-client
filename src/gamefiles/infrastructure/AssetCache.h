// The game's asset cache list (<depot>/asset_list_base.txtCache.txt: every game file with the MD5
// it holds) kept in step with asset_list_updates.txt, so the game never waits on a download from a
// server that is gone. For each file of the updates list that is on disk with exactly the listed
// MD5, its cache line is corrected or added in sorted place. A line whose file is missing or
// differs is never touched. The repaired list is written to the overlay: the game data stays as it
// is.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace rr3::gamefiles {

struct AssetCacheReport {
  std::vector<std::string> changed;  // "path: MD5 corrected" or "path: line added"
  std::string error;
};

// depot: the game's .depot folder; overlayDepot: the same folder in the overlay. The list is read
// from the overlay when a copy is there, else from the depot.
AssetCacheReport repairAssetCache(const std::filesystem::path& depot,
                                  const std::filesystem::path& overlayDepot);

inline constexpr const char* kAssetCache = "asset_list_base.txtCache.txt";
inline constexpr const char* kAssetUpdates = "asset_list_updates.txt";

}  // namespace rr3::gamefiles
