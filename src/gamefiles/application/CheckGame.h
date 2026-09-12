// Use case: check the player's game folder before the game starts.
#pragma once

#include <string>

#include "gamefiles/domain/GameCheck.h"

namespace rr3::gamefiles {

class CheckGame {
 public:
  explicit CheckGame(const GameFolder& folder) : folder_(folder) {}

  GameReport run() const { return check(folder_); }

  // The report as the player reads it: the version, or each missing file on its own line.
  static std::string describe(const GameReport& report);

 private:
  const GameFolder& folder_;
};

}  // namespace rr3::gamefiles
