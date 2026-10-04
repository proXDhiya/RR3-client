// CloudCell's message envelope (CC_Sync.php requests and replies). A message is a chain of layers,
// outermost first, each with an 8-byte header: int32 checksum of the rest, int32 mode.
//   mode 0: plain   mode 1: u32 original length, then zlib data   mode 2: a key byte k, then the next
//   layer XORed with k, k+3, k+6 ... (mod 256)
// The game wraps its payload as mode 2 around mode 1.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace rr3::offline {

using Bytes = std::vector<std::uint8_t>;

// over 4-byte groups of signed bytes: a*b*c/d (d left out when missing or 0, C integer division)
std::int32_t checksum(std::span<const std::uint8_t> data);
// the payload inside a message; none when a layer is unreadable or its checksum is wrong
std::optional<Bytes> unwrap(std::span<const std::uint8_t> message);
// a message as the game sends one, with this XOR key
Bytes wrap(std::span<const std::uint8_t> payload, std::uint8_t key);

}  // namespace rr3::offline
