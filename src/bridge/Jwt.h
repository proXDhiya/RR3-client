// A claim of a JSON web token as the server's Keycloak issued it (iss, preferred_username, nonce).
// The signature is not checked: a token is read only after the client got it from the server
// itself.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace rr3::bridge {

// the bytes of base64url text (RFC 4648 section 5, without padding), none when it is not one
std::optional<std::string> fromBase64Url(std::string_view text);
// a string claim of the token's payload, empty when it has none
std::string claimOf(const std::string& token, const std::string& name);

}  // namespace rr3::bridge
