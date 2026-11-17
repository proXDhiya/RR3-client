// The names the game may reach: addresses, this PC, and the multiplayer master as the career's server.
#include <gtest/gtest.h>

#include "engine/runtime/libc/Network.h"

namespace {

using rr3::engine::libc::Resolver;
using Bytes = std::array<std::uint8_t, 4>;

TEST(Resolver, AddressesStayThemselves) {
  Resolver r{"desk", "10.0.0.5"};
  EXPECT_EQ(r.lookup("192.168.1.20"), (Bytes{192, 168, 1, 20}));
  EXPECT_FALSE(r.lookup("300.1.1.1"));
  EXPECT_FALSE(r.lookup("1.2.3"));
}

TEST(Resolver, ThisPcIsTheLoopback) {
  Resolver r{"desk", "10.0.0.5"};
  EXPECT_EQ(r.lookup("localhost"), (Bytes{127, 0, 0, 1}));
  EXPECT_EQ(r.lookup("DESK"), (Bytes{127, 0, 0, 1}));
}

TEST(Resolver, MultiplayerMasterIsTheMultiplayerHost) {
  Resolver r{"desk", "10.0.0.5"};
  EXPECT_EQ(r.lookup("0037-mp6.cloudcell.com"), (Bytes{10, 0, 0, 5}));
  Resolver local{"desk", "localhost"};
  EXPECT_EQ(local.lookup("0037-mp6.cloudcell.com"), (Bytes{127, 0, 0, 1}));
}

TEST(Resolver, OfflineTheMultiplayerMasterHasNoAddress) {
  Resolver offline{"desk", ""};
  EXPECT_FALSE(offline.lookup("0037-mp6.cloudcell.com"));
  EXPECT_EQ(offline.lookup("localhost"), (Bytes{127, 0, 0, 1}));
}

TEST(Resolver, EveryOtherNameFails) {
  Resolver r{"desk", "10.0.0.5"};
  EXPECT_FALSE(r.lookup("0037-connect.cloudcell.com"));
  EXPECT_FALSE(r.lookup("example.com"));
}

}  // namespace
