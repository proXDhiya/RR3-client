// A play session's records, as the launcher reads them: session.json (written at the start and
// updated at the end with the outcome), metrics.csv (one row a second) and live.json (twice a second,
// for the launcher's live view). Frame times come from the play loop.
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace rr3::diagnostics {

class Telemetry {
 public:
  // folder: the session's folder; live: the live.json the launcher watches
  Telemetry(std::filesystem::path folder, std::filesystem::path live, std::vector<std::string> args, std::string profile);
  // one frame: its time in all, and the game's and the swap's parts, in milliseconds
  void frame(double frameMs, double gameMs, double swapMs);
  void counts(int warnings, int errors, const std::string& lastError);
  // the outcome: 0 ended normally
  void finish(int code);

 private:
  using Clock = std::chrono::steady_clock;
  std::filesystem::path folder_;
  std::filesystem::path live_;
  std::string id_;
  std::string started_;
  std::vector<std::string> args_;
  std::string profile_;
  Clock::time_point start_ = Clock::now();
  Clock::time_point lastLive_ = Clock::now();
  Clock::time_point lastRow_ = Clock::now();
  std::mutex lock_;
  std::deque<double> recent_;     // the last frame times
  double gameSum_ = 0, swapSum_ = 0;
  int windowFrames_ = 0;
  std::uint64_t frames_ = 0;
  Clock::time_point windowStart_ = Clock::now();
  double lastCpu_ = 0;
  double lastBusy_ = 0, lastTotal_ = 0;
  int warnings_ = 0, errors_ = 0;
  std::string lastError_;
  bool csvHeader_ = false;
  bool finished_ = false;

  void writeSession(const std::string& status, int code);
  void publish(Clock::time_point now);
};

}  // namespace rr3::diagnostics
