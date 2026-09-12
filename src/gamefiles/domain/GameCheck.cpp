#include "gamefiles/domain/GameCheck.h"

namespace rr3::gamefiles {

GameReport check(const GameFolder& folder) {
  GameReport report;
  if (!folder.hasApk()) {
    report.missing.emplace_back("the game's APK (game/*.apk)");
    return report;
  }
  for (const auto& library : kRequiredLibraries) {
    if (!folder.apkHas(std::string(library))) {
      report.missing.push_back("APK: " + std::string(library));
    }
  }
  for (const auto& path : kRequiredData) {
    if (!folder.dataHas(std::string(path))) {
      report.missing.push_back("game data: files/" + std::string(path));
    }
  }
  auto name = folder.apkVersionName();
  if (name.has_value()) {
    report.version = ApkVersion::parse(*name);
  }
  if (!report.version.has_value()) {
    report.missing.emplace_back("APK: the version in AndroidManifest.xml");
  }
  return report;
}

}  // namespace rr3::gamefiles
