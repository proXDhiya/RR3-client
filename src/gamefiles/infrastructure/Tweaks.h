// The settings copies the client gives the game in the overlay, from the game's own files so every
// other setting stays: the Glu consent dialog's wait cut to 500 ms (the service behind it is gone,
// and the game would wait its full timeout at every start).
#pragma once

#include <filesystem>
#include <string>

namespace rr3::gamefiles {

inline constexpr const char* kCentralServices = "GluCentralServicesConfigProd.json";
inline constexpr int kConsentTimeoutMs = 500;

// Writes the copy when it is missing or differs. Empty when it worked or when the game's file does
// not parse (then the game keeps its own); else why it failed.
std::string writeTweaks(const std::filesystem::path& depot,
                        const std::filesystem::path& overlayDepot);

}  // namespace rr3::gamefiles
