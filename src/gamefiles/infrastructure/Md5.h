// MD5 (RFC 1321) of bytes or of a file, as lowercase hex: the game's asset lists name each file's
// MD5.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace rr3::gamefiles {

std::string md5Hex(std::span<const std::uint8_t> bytes);
// nothing when the file cannot be read
std::optional<std::string> md5File(const std::filesystem::path& file);

}  // namespace rr3::gamefiles
