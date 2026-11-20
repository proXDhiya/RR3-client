// A listener on this PC's loopback address (127.0.0.1, a free port) for the browser coming back
// from the server's sign-in page (RFC 8252). It reads one request head at a time and answers it
// with a small page. Nothing outside this PC can reach it.
#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>

namespace rr3::platform {

class Loopback {
 public:
  virtual ~Loopback() = default;
  virtual int port() const = 0;
  // the target (path and query) of the next request, none when the time is up or it was cancelled
  virtual std::optional<std::string> next(std::chrono::milliseconds timeout) = 0;
  // the answer to the request next() returned, a page of HTML
  virtual void answer(int status, const std::string& html) = 0;
  // stops a waiting next(); safe from any thread
  virtual void cancel() = 0;
};

// a listener on a free port, or none with the reason
std::unique_ptr<Loopback> loopback(std::string& why);

}  // namespace rr3::platform
