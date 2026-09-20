#include "gamefiles/application/CheckGame.h"

namespace rr3::gamefiles {

std::string CheckGame::describe(const GameReport& report) {
  if (report.complete() && report.version.has_value()) {
    return "Game data complete. APK version " + report.version->text() + ".\n";
  }
  std::string text = "Game data incomplete. The game cannot start. Missing:\n";
  for (const auto& missing : report.missing) {
    text += "  - " + missing + "\n";
  }
  return text;
}

}  // namespace rr3::gamefiles
