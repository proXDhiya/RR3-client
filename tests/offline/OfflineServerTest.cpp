// The offline server: CloudCell's envelope as the reference reads and writes it, /time and CC_Sync.php.
#include <gtest/gtest.h>

#include <filesystem>
#include <string>

#include "offline/Envelope.h"
#include "offline/OfflineServer.h"

namespace {

using namespace rr3::offline;

Bytes hex(const std::string& h) {
  Bytes out;
  for (std::size_t i = 0; i + 1 < h.size(); i += 2) out.push_back(static_cast<std::uint8_t>(std::stoul(h.substr(i, 2), nullptr, 16)));
  return out;
}

// recorded from the reference's envelope code
const std::string kMessage = "ef130000020000000ecfe6ebe81b1d20230e292c2f4aef2b5a7e414a63bc401d5542595c4b6d6476";
const std::string kPayload = "140000000000000000000000080000000000000000000000d8290000000000000000000000000000";

TEST(Envelope, ChecksumAsTheReference) {
  Bytes data;
  for (int b = 200; b < 256; ++b) data.push_back(static_cast<std::uint8_t>(b));
  for (char ch : std::string("abc")) data.push_back(static_cast<std::uint8_t>(ch));
  EXPECT_EQ(checksum(data), 957369);
}

TEST(Envelope, ReadsTheReferencesMessage) {
  auto payload = unwrap(hex(kMessage));
  ASSERT_TRUE(payload);
  EXPECT_EQ(*payload, hex(kPayload));
}

TEST(Envelope, WrapThenUnwrap) {
  auto payload = hex(kPayload);
  EXPECT_EQ(unwrap(wrap(payload, 0x91)), payload);
  auto broken = wrap(payload, 0x91);
  broken.back() ^= 1U;
  EXPECT_FALSE(unwrap(broken));
}

TEST(OfflineServer, TimeIsThePcsClock) {
  OfflineServer server(std::filesystem::temp_directory_path() / "rr3-offline-time.json", [] { return 1700000000.25; });
  auto r = server.handle("POST", "https://0037-connect.cloudcell.com:443/time", {});
  ASSERT_TRUE(r);
  EXPECT_EQ(r->status, 200);
  bool found = false;
  for (const auto& [k, v] : r->headers) found |= k == "X-Request-Start" && v == "1700000000.250000";
  EXPECT_TRUE(found);
}

TEST(OfflineServer, SyncAnswersLoginAndEverySubSync) {
  auto file = std::filesystem::temp_directory_path() / "rr3-offline-ach.json";
  std::filesystem::remove(file);
  OfflineServer server(file, [] { return 1700000000.0; });
  // sub-sync 20 with one achievement 36937, then 10712
  Bytes payload = hex("14000000000000000000000010000000" "00000000010000004990000001000000" "d8290000000000000000000000000000");
  auto r = server.handle("POST", "https://0037-connect.cloudcell.com:443/CC_Sync.php", wrap(payload, 7));
  ASSERT_TRUE(r);
  auto reply = unwrap(r->body);
  ASSERT_TRUE(reply);
  // login block (7 words), then 20: length 12 (0, 1, 36937), then 10712: length 0
  ASSERT_EQ(reply->size(), 28U + 4U + 12U + 4U);
  EXPECT_EQ((*reply)[0], 1);
  EXPECT_EQ((*reply)[28], 12);
  EXPECT_EQ((*reply)[28 + 8], 1);
  EXPECT_EQ((*reply)[28 + 12], 0x49);
  EXPECT_TRUE(std::filesystem::exists(file));
}

TEST(OfflineServer, EverythingElseUnreachable) {
  OfflineServer server(std::filesystem::temp_directory_path() / "rr3-offline-x.json", [] { return 0.0; });
  EXPECT_FALSE(server.handle("POST", "https://0037-assets.cloudcell.com:443//assetman/assetManDownloadPackHash.php", {}));
  EXPECT_FALSE(server.handle("POST", "https://0037-connect.cloudcell.com:443/CC_Sync.php", hex("00")));
}

}  // namespace
