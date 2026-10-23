// A profile's save: the game's progress files, packed in one block the server keeps (it never reads it).
// Which files are progress follows the reference: everything of the game's doc folder, the career
// state files at the top of .depot, CloudCell's numbered caches, the player's liveries, and the app's
// internal folders. Game data never goes in a save. Paths are relative to the profile, "/" separated.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace rr3::saves {

using Bytes = std::vector<std::uint8_t>;
using Files = std::map<std::string, Bytes>;  // relative path -> content

bool isProgress(const std::string& path);

// "RR3S", version, then per file: path length, path, size, bytes; all zlib-compressed after the header
Bytes pack(const Files& files);
// none when the block is not a save of this format
std::optional<Files> unpack(const Bytes& block);

}  // namespace rr3::saves
