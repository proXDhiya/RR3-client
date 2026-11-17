// Stand-ins for game files this copy of the game data lacks. The game's asset list names every file
// with its MD5; a listed file that is missing showed as the game's "no texture" checks (a bridge, a
// set of wheels) or was silent. Each missing file of Tracks/, vehicles/ and audio/ gets a stand-in:
//   1. the very same file elsewhere (same MD5: tracks share buildings and bridges)
//   2. else the most alike file of the same kind in the same area, when it is alike enough
// The rule and its scores are fixed, so the same files stand in on every PC.
#pragma once

#include <functional>
#include <map>
#include <string>

namespace rr3::gamefiles {

// Python's difflib.SequenceMatcher(None, a, b).ratio() for short strings (no junk heuristic)
double similarity(const std::string& a, const std::string& b);

// {missing path: stand-in path} for the listed files ({path: MD5}) that exists() denies
std::map<std::string, std::string> planStandIns(const std::map<std::string, std::string>& listed,
                                                const std::function<bool(const std::string&)>& exists);

}  // namespace rr3::gamefiles
