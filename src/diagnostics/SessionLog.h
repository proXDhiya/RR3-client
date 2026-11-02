// Every game start leaves a record: a session folder under the logs folder with the whole output
// (console.log), the stops, crashes and errors (errors.log) and the frame times (metrics.csv). No
// token, password or save content is ever written: secrets in a line are masked before it reaches a
// file. The newest sessions are kept, the others removed.
#pragma once

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <ostream>
#include <string>

namespace rr3::diagnostics {

// a line with its secrets masked: bearer tokens, password=, token= and "token"/"password" JSON values
std::string masked(const std::string& line);

// whether a line tells of a stop, a crash or an error
bool isError(const std::string& line);

class SessionLog {
 public:
  // a new session folder under logs; keep: how many sessions stay
  // level: DEBUG, INFO (everything), WARNING (warnings and errors of the game), ERROR (errors only);
  // errors.log always has every error
  SessionLog(const std::filesystem::path& logs, std::size_t keep, std::string level = "INFO");
  ~SessionLog();
  SessionLog(const SessionLog&) = delete;
  SessionLog& operator=(const SessionLog&) = delete;

  // std::cout goes to the console and to the session's files from now on, until destroyed
  void capture();
  void metrics(int fps, int queueMs, int renderMs, int swapMs);
  const std::filesystem::path& folder() const { return folder_; }
  int warnings() const { return warningCount_; }
  int errors() const { return errorCount_; }
  std::string lastError() const;

  void line(const std::string& text);  // one output line (masked, then to the files)
  void flush();

 private:
  std::filesystem::path folder_;
  std::string level_;
  int warningCount_ = 0;
  int errorCount_ = 0;
  std::string lastError_;
  std::mutex lock_;
  std::ofstream console_;
  std::ofstream errors_;
  std::ofstream metrics_;
  std::unique_ptr<std::streambuf> tee_;
  std::streambuf* original_ = nullptr;
};

}  // namespace rr3::diagnostics
