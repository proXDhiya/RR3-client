// rr3-client: the client of the Real Racing 3 restoration.
//   rr3-client check-game [folder]   checks the game folder (default: game) and prints the report.
// Exit code 0: the game data is complete. 1: something is missing. 2: wrong use.
#include <filesystem>
#include <iostream>
#include <span>
#include <string_view>

#include "gamefiles/application/CheckGame.h"
#include "gamefiles/infrastructure/FolderGame.h"

namespace {

int checkGame(const std::filesystem::path& folder) {
  rr3::gamefiles::FolderGame game(folder);
  auto report = rr3::gamefiles::CheckGame(game).run();
  std::cout << rr3::gamefiles::CheckGame::describe(report);
  return report.complete() ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::span<char*> args(argv, static_cast<std::size_t>(argc));
  if (args.size() >= 2 && std::string_view(args[1]) == "check-game" && args.size() <= 3) {
    return checkGame(args.size() == 3 ? std::filesystem::path(args[2])
                                      : std::filesystem::path("game"));
  }
  std::cerr << "usage: rr3-client check-game [folder]\n";
  return 2;
}
