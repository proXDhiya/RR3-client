#include "diagnostics/SessionLog.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <iostream>
#include <utility>
#include <regex>
#include <vector>

namespace rr3::diagnostics {
namespace {

// copies what is written to the console, line by line, into the session's files
class Tee final : public std::streambuf {
 public:
  Tee(std::streambuf* console, SessionLog& log) : console_(console), log_(log) {}

 protected:
  int overflow(int ch) override {
    if (ch == traits_type::eof()) return traits_type::not_eof(ch);
    auto c = static_cast<char>(ch);
    console_->sputc(c);
    if (c == '\n') {
      log_.line(pending_);
      pending_.clear();
    } else {
      pending_.push_back(c);
    }
    return ch;
  }
  int sync() override {
    log_.flush();
    return console_->pubsync();
  }

 private:
  std::streambuf* console_;
  SessionLog& log_;
  std::string pending_;
};

}  // namespace

std::string masked(const std::string& line) {
  static const std::array<std::regex, 3> kSecrets{
      std::regex(R"((Bearer\s+)[A-Za-z0-9\-_.~+/=]+)", std::regex::icase),
      std::regex(R"(((?:token|password|secret)\s*[=:]\s*)[^\s&,"]+)", std::regex::icase),
      std::regex(R"re(("(?:token|password|secret|access_token|refresh_token)"\s*:\s*")[^"]*)re", std::regex::icase)};
  auto out = line;
  for (const auto& secret : kSecrets) out = std::regex_replace(out, secret, "$1[hidden]");
  return out;
}

bool isError(const std::string& line) {
  for (const char* sign : {" stopped", "crash report", "[game 6 ", "[game 7 ", "Unhandled", "cannot be reached",
                           "refused", "not provided yet", "does not provide"}) {
    if (line.find(sign) != std::string::npos) return true;
  }
  return false;
}

SessionLog::SessionLog(const std::filesystem::path& logs, std::size_t keep, std::string level)
    : level_(std::move(level)) {
  auto sessions = logs / "sessions";
  std::error_code error;
  std::filesystem::create_directories(sessions, error);
  auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::array<char, 32> name{};
  (void)std::strftime(name.data(), name.size(), "%Y%m%d-%H%M%S", std::localtime(&now));  // NOLINT
  folder_ = sessions / name.data();
  for (int n = 2; std::filesystem::exists(folder_, error); ++n) folder_ = sessions / (std::string(name.data()) + "-" + std::to_string(n));
  std::filesystem::create_directories(folder_, error);
  console_.open(folder_ / "console.log");
  errors_.open(folder_ / "errors.log");
  metrics_.open(folder_ / "metrics.csv");
  metrics_ << "time,fps,queue_ms,render_ms,swap_ms\n";
  // the newest sessions stay
  std::vector<std::filesystem::path> all;
  for (const auto& entry : std::filesystem::directory_iterator(sessions, error)) {
    if (entry.is_directory()) all.push_back(entry.path());
  }
  std::sort(all.begin(), all.end());
  for (std::size_t k = 0; k + keep < all.size(); ++k) std::filesystem::remove_all(all[k], error);
}

SessionLog::~SessionLog() {
  if (original_ != nullptr) std::cout.rdbuf(original_);
}

void SessionLog::capture() {
  original_ = std::cout.rdbuf();
  tee_ = std::make_unique<Tee>(original_, *this);
  std::cout.rdbuf(tee_.get());
}

void SessionLog::line(const std::string& text) {
  auto clean = masked(text);
  std::lock_guard guard(lock_);
  bool error = isError(clean);
  bool warning = clean.starts_with("[game 5 ");
  bool keep = level_ == "ERROR" ? error : level_ == "WARNING" ? (error || warning || !clean.starts_with("[game ")) : true;
  if (keep) console_ << clean << '\n';
  if (warning) ++warningCount_;
  if (error) {
    ++errorCount_;
    lastError_ = clean;
    errors_ << clean << '\n';
    errors_.flush();
  }
}

std::string SessionLog::lastError() const {
  std::lock_guard guard(const_cast<std::mutex&>(lock_));  // NOLINT(cppcoreguidelines-pro-type-const-cast)
  return lastError_;
}

void SessionLog::flush() {
  std::lock_guard guard(lock_);
  console_.flush();
  errors_.flush();
}

void SessionLog::metrics(int fps, int queueMs, int renderMs, int swapMs) {
  auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  std::lock_guard guard(lock_);
  metrics_ << now << ',' << fps << ',' << queueMs << ',' << renderMs << ',' << swapMs << '\n';
  metrics_.flush();
  console_.flush();
}

}  // namespace rr3::diagnostics
