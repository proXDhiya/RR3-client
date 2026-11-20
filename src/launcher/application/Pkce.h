// Proof Key for Code Exchange (RFC 7636): a random verifier the launcher keeps and its S256
// challenge sent with the sign-in, so a code caught by another program cannot be traded for tokens.
#pragma once

#include <string>

namespace rr3::launcher {

struct Pkce {
  std::string verifier;   // 43 to 128 characters of [A-Za-z0-9-._~]
  std::string challenge;  // BASE64URL(SHA256(verifier))
};

// the challenge of a known verifier
Pkce pkceOf(const std::string& verifier);
// a new verifier of 64 random bytes and its challenge
Pkce newPkce();
// bytes random from the system, as base64url text (the sign-in's state and nonce)
std::string randomText(int bytes);

}  // namespace rr3::launcher
