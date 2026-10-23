// The cipher of the game's own data files (.nct tables): RC4 with a key and a starting permutation
// kept in the game library (EncryptedXMLWriter), 133 bytes dropped. Decrypting and encrypting are the
// same operation. The permutation is read from the player's own library, never shipped.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace rr3::gamefiles {

class GameCipher {
 public:
  // from the bytes of libRealRacing3.so; none when the library is not the expected one
  static std::optional<GameCipher> fromLibrary(const std::vector<std::uint8_t>& library, std::string& why);
  std::vector<std::uint8_t> apply(const std::vector<std::uint8_t>& data) const;

 private:
  std::uint32_t i_ = 0;
  std::uint32_t j_ = 0;
  std::vector<std::uint8_t> state_;
};

}  // namespace rr3::gamefiles
