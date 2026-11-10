#include "diagnostics/Telemetry.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <nlohmann/json.hpp>
#include <numeric>

#include "platform/Platform.h"
#include "platform/Process.h"

namespace rr3::diagnostics {
namespace {

std::string now() {
  auto t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::array<char, 32> text{};
  (void)std::strftime(text.data(), text.size(), "%Y-%m-%d %H:%M:%S", std::localtime(&t));  // NOLINT
  return text.data();
}

void writeJson(const std::filesystem::path& file, const nlohmann::json& data) {
  std::error_code error;
  std::filesystem::create_directories(file.parent_path(), error);
  auto temporary = file;
  temporary += ".tmp";
  {
    std::ofstream out(temporary);
    out << data.dump(1);
  }
  std::filesystem::rename(temporary, file, error);
}

double percentile(std::vector<double> values, double p) {
  if (values.empty()) return 0;
  std::sort(values.begin(), values.end());
  auto at = static_cast<std::size_t>(p * static_cast<double>(values.size() - 1));
  return values[at];
}

nlohmann::json settings() {
  nlohmann::json out = nlohmann::json::object();
  for (const char* name : {"RR3_FPS", "RR3_QUALITY_PROFILE", "RR3_VOLUME", "RR3_MUTE", "RR3_LOG_LEVEL", "RR3_VSYNC",
                           "RR3_TITLE_FPS", "RR3_UPSCALE", "RR3_MSAA", "RR3_PROFILE"}) {
    auto value = platform::current()->aid(name);
    if (!value.empty()) out[name] = value;
  }
  return out;
}

constexpr std::size_t kRecent = 600;
constexpr double kLiveEvery = 0.5;
constexpr double kRowEvery = 1.0;

}  // namespace

Telemetry::Telemetry(std::filesystem::path folder, std::filesystem::path live, std::vector<std::string> args,
                     std::string profile)
    : folder_(std::move(folder)), live_(std::move(live)), args_(std::move(args)), profile_(std::move(profile)) {
  id_ = folder_.filename().string();
  started_ = now();
  auto system = platform::systemStats();
  lastBusy_ = system.busySeconds;
  lastTotal_ = system.totalSeconds;
  lastCpu_ = platform::processStats().cpuSeconds;
  writeSession("running", 0);
}

void Telemetry::writeSession(const std::string& status, int code) {
  auto host = platform::hostSummary();
  nlohmann::json info = {{"id", id_},
                         {"pid", platform::processId()},
                         {"status", status},
                         {"started", started_},
                         {"args", args_},
                         {"settings", settings()},
                         {"save_slot", profile_},
                         {"save_slot_id", profile_},
                         {"host", {{"cpu", host.cpu}, {"cores", host.cores}, {"ram_mb", host.ramMb},
                                   {"kernel", host.kernel}, {"display", host.display}}}};
  if (status != "running") {
    auto seconds = std::chrono::duration<double>(Clock::now() - start_).count();
    info["exit_code"] = code;
    info["ended"] = now();
    info["duration_s"] = std::round(seconds * 10) / 10;
    info["warnings"] = warnings_;
    info["errors"] = errors_;
    info["last_error"] = lastError_;
    info["stats"] = {{"frames", frames_}, {"fps_avg", std::round(static_cast<double>(frames_) / std::max(seconds, 1e-6) * 10) / 10}};
  }
  writeJson(folder_ / "session.json", info);
}

void Telemetry::counts(int warnings, int errors, const std::string& lastError) {
  std::lock_guard guard(lock_);
  warnings_ = warnings;
  errors_ = errors;
  if (!lastError.empty()) lastError_ = lastError.substr(0, 300);
}

void Telemetry::frame(double frameMs, double gameMs, double swapMs) {
  std::lock_guard guard(lock_);
  ++frames_;
  ++windowFrames_;
  recent_.push_back(frameMs);
  if (recent_.size() > kRecent) recent_.pop_front();
  gameSum_ += gameMs;
  swapSum_ += swapMs;
  auto t = Clock::now();
  if (std::chrono::duration<double>(t - lastLive_).count() >= kLiveEvery) publish(t);
}

void Telemetry::publish(Clock::time_point t) {
  auto passed = std::chrono::duration<double>(t - windowStart_).count();
  double fps = windowFrames_ / std::max(passed, 1e-6);
  std::vector<double> walls(recent_.begin(), recent_.end());
  double avg = walls.empty() ? 0 : std::accumulate(walls.begin(), walls.end(), 0.0) / static_cast<double>(walls.size());
  double game = windowFrames_ > 0 ? gameSum_ / windowFrames_ : 0;
  double swap = windowFrames_ > 0 ? swapSum_ / windowFrames_ : 0;
  auto process = platform::processStats();
  auto system = platform::systemStats();
  double processPct = 100.0 * (process.cpuSeconds - lastCpu_) / std::max(passed, 1e-6) / std::max(1, system.cores);
  double systemPct = 100.0 * (system.busySeconds - lastBusy_) / std::max(system.totalSeconds - lastTotal_, 1e-6);
  lastCpu_ = process.cpuSeconds;
  lastBusy_ = system.busySeconds;
  lastTotal_ = system.totalSeconds;
  auto uptime = std::chrono::duration<double>(t - start_).count();
  std::vector<double> tail(walls.end() - static_cast<std::ptrdiff_t>(std::min<std::size_t>(240, walls.size())), walls.end());
  nlohmann::json data = {
      {"pid", platform::processId()},
      {"time", static_cast<double>(std::time(nullptr))},
      {"uptime_s", uptime},
      {"session", id_},
      {"frames", frames_},
      {"fps", fps},
      {"fps_avg", static_cast<double>(frames_) / std::max(uptime, 1e-6)},
      {"frame_ms", {{"avg", avg}, {"p50", percentile(walls, 0.5)}, {"p95", percentile(walls, 0.95)},
                    {"p99", percentile(walls, 0.99)}, {"max", percentile(walls, 1.0)}, {"min", percentile(walls, 0.0)}}},
      {"low1_fps", percentile(walls, 0.99) > 0 ? 1000.0 / percentile(walls, 0.99) : 0.0},
      {"breakdown_ms", {{"game", game}, {"swap", swap}, {"java", 0.0}, {"idle", std::max(0.0, avg - game - swap)}}},
      {"frame_times", tail},
      {"cpu", {{"process_pct", processPct}, {"system_pct", systemPct}, {"cores", system.cores}, {"threads", nlohmann::json::array()}}},
      {"memory", {{"rss_mb", process.rssMb}, {"vms_mb", process.vmsMb}, {"threads", process.threads},
                  {"system_total_mb", system.memTotalMb}, {"system_used_mb", system.memTotalMb - system.memAvailableMb}}},
      {"gpu", nlohmann::json::object()},
      {"runtime", nlohmann::json::object()},
      {"log", {{"warnings", warnings_}, {"errors", errors_}, {"last_error", lastError_}}}};
  writeJson(live_, data);
  if (std::chrono::duration<double>(t - lastRow_).count() >= kRowEvery) {
    lastRow_ = t;
    std::ofstream csv(folder_ / "metrics.csv", std::ios::app);
    if (!csvHeader_) {
      csv << "t,fps,frame_avg_ms,frame_p95_ms,frame_max_ms,game_ms,swap_ms,cpu_pct,rss_mb,gpu_pct,gpu_mem_mb,gpu_temp_c,"
             "draw_calls,host_calls_per_s,errors\n";
      csvHeader_ = true;
    }
    csv << std::round(uptime * 10) / 10 << ',' << std::round(fps * 10) / 10 << ',' << std::round(avg * 100) / 100 << ','
        << std::round(percentile(walls, 0.95) * 100) / 100 << ',' << std::round(percentile(walls, 1.0) * 100) / 100 << ','
        << std::round(game * 100) / 100 << ',' << std::round(swap * 100) / 100 << ',' << std::round(processPct * 10) / 10 << ','
        << std::round(process.rssMb * 10) / 10 << ",,0,,0,0," << errors_ << '\n';
  }
  lastLive_ = t;
  windowStart_ = t;
  windowFrames_ = 0;
  gameSum_ = swapSum_ = 0;
}

void Telemetry::finish(int code) {
  std::lock_guard guard(lock_);
  if (finished_) return;
  finished_ = true;
  writeSession(code == 0 ? "ok" : "error", code);
  std::ifstream in(live_);
  auto data = nlohmann::json::parse(in, nullptr, false);
  if (data.is_object()) {
    data["state"] = "exited";
    writeJson(live_, data);
  }
}

}  // namespace rr3::diagnostics
