// BSD sockets and name lookup for the game (see Network.cpp).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "engine/runtime/Runtime.h"
#include "platform/Memory.h"

namespace rr3::engine::libc {

class Descriptors;

// an IPv4 address in dotted form, as bytes
std::optional<std::array<std::uint8_t, 4>> numeric4(const std::string& text);

// The names the game may reach, by the reference's rule.
struct Resolver {
  std::string hostName;         // this PC's name, lower case
  std::string multiplayerHost;  // the multiplayer host's address (default this PC)
  std::optional<std::array<std::uint8_t, 4>> lookup(const std::string& name) const;
};

// socket and the rest on the descriptors' network; names through the resolver
void installNetwork(Runtime& runtime, Descriptors& descriptors, platform::Memory& memory, Resolver resolver);

}  // namespace rr3::engine::libc
