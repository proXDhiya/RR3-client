#include "launcher/application/Pkce.h"

#include <openssl/rand.h>
#include <openssl/sha.h>

#include <array>
#include <stdexcept>
#include <vector>

namespace rr3::launcher {
namespace {

constexpr int kVerifierBytes = 64;

std::string base64Url(const unsigned char* data, std::size_t size) {
  static const char* const kAlphabet =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string out;
  unsigned bits = 0;
  int count = 0;
  for (std::size_t i = 0; i < size; ++i) {
    bits = (bits << 8U) | data[i];
    count += 8;
    while (count >= 6) {
      count -= 6;
      out.push_back(kAlphabet[(bits >> static_cast<unsigned>(count)) & 63U]);
    }
  }
  if (count > 0) out.push_back(kAlphabet[(bits << static_cast<unsigned>(6 - count)) & 63U]);
  return out;
}

}  // namespace

Pkce pkceOf(const std::string& verifier) {
  std::array<unsigned char, SHA256_DIGEST_LENGTH> digest{};
  SHA256(reinterpret_cast<const unsigned char*>(verifier.data()), verifier.size(), digest.data());
  return {verifier, base64Url(digest.data(), digest.size())};
}

std::string randomText(int bytes) {
  std::vector<unsigned char> data(static_cast<std::size_t>(bytes));
  if (RAND_bytes(data.data(), bytes) != 1)
    throw std::runtime_error("the system gave no random bytes");
  return base64Url(data.data(), data.size());
}

Pkce newPkce() { return pkceOf(randomText(kVerifierBytes)); }

}  // namespace rr3::launcher
