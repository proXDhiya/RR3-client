#include "gamefiles/infrastructure/Tweaks.h"

#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>

namespace rr3::gamefiles {

std::string writeTweaks(const std::filesystem::path& depot,
                        const std::filesystem::path& overlayDepot) {
  std::ifstream in(depot / kCentralServices, std::ios::binary);
  if (!in) return {};
  auto settings = nlohmann::json::parse(std::istreambuf_iterator<char>(in),
                                        std::istreambuf_iterator<char>(), nullptr, false);
  if (settings.is_discarded() || !settings.is_object()) return {};
  settings["csdk"]["gluCentralServices"]["consent"]["timeoutMS"] = kConsentTimeoutMs;
  auto text = settings.dump(4);
  auto copy = overlayDepot / kCentralServices;
  std::ifstream old(copy, std::ios::binary);
  if (old &&
      std::string(std::istreambuf_iterator<char>(old), std::istreambuf_iterator<char>()) == text)
    return {};
  std::error_code error;
  std::filesystem::create_directories(overlayDepot, error);
  auto temporary = copy;
  temporary += ".tmp";
  {
    std::ofstream out(temporary, std::ios::binary);
    out << text;
    if (!out) return "could not write " + temporary.string();
  }
  std::filesystem::rename(temporary, copy, error);
  return error ? error.message() : std::string();
}

}  // namespace rr3::gamefiles
