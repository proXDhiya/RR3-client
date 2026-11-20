// The loopback listener through Boost.Asio: 127.0.0.1 on a port the system chooses. Requests are
// waited for in short slices so cancel() from another thread stops a wait at once. A connection
// that sends nothing (a browser opens spare ones) is dropped after a few seconds.
#include <atomic>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>

#include "platform/Loopback.h"

namespace rr3::platform {
namespace {

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using tcp = asio::ip::tcp;
using Clock = std::chrono::steady_clock;

constexpr auto kSlice = std::chrono::milliseconds(100);
constexpr auto kRequestTime = std::chrono::seconds(3);
constexpr std::uint32_t kLargestHead = 8192;

class AsioLoopback final : public Loopback {
 public:
  AsioLoopback() : acceptor_(io_, tcp::endpoint(asio::ip::address_v4::loopback(), 0)) {}

  int port() const override { return acceptor_.local_endpoint().port(); }

  std::optional<std::string> next(std::chrono::milliseconds timeout) override {
    auto deadline = Clock::now() + timeout;
    stream_.reset();
    while (!cancelled_ && Clock::now() < deadline) {
      tcp::socket socket(io_);
      if (!accept(socket, deadline)) return std::nullopt;
      auto stream = std::make_unique<beast::tcp_stream>(std::move(socket));
      if (auto target = read(*stream)) {
        stream_ = std::move(stream);
        return target;
      }
    }
    return std::nullopt;
  }

  void answer(int status, const std::string& html) override {
    if (!stream_) return;
    http::response<http::string_body> reply{static_cast<http::status>(status), 11};
    reply.set(http::field::content_type, "text/html; charset=utf-8");
    reply.set(http::field::cache_control, "no-store");
    reply.set(http::field::connection, "close");
    reply.body() = html;
    reply.prepare_payload();
    stream_->expires_after(kRequestTime);
    beast::error_code result = asio::error::would_block;
    http::async_write(*stream_, reply, [&](beast::error_code e, std::size_t) { result = e; });
    drive(result);
    stream_->close();
    stream_.reset();
  }

  void cancel() override { cancelled_ = true; }

 private:
  asio::io_context io_;
  tcp::acceptor acceptor_;
  std::unique_ptr<beast::tcp_stream> stream_;
  std::atomic<bool> cancelled_{false};

  // runs the io until the operation is done, then lets its handler finish when it was stopped
  void drive(beast::error_code& result, Clock::time_point deadline = Clock::time_point::max()) {
    io_.restart();
    while (result == asio::error::would_block && !cancelled_ && Clock::now() < deadline)
      io_.run_for(kSlice);
  }

  // false when the time is up or the wait was cancelled
  bool accept(tcp::socket& socket, Clock::time_point deadline) {
    beast::error_code result = asio::error::would_block;
    acceptor_.async_accept(socket, [&](beast::error_code e) { result = e; });
    drive(result, deadline);
    if (result == asio::error::would_block) {
      acceptor_.cancel();
      io_.restart();
      io_.run();
      return false;
    }
    return true;  // a failed connection is skipped by read()
  }

  std::optional<std::string> read(beast::tcp_stream& stream) {
    beast::flat_buffer buffer;
    http::request_parser<http::empty_body> parser;
    parser.header_limit(kLargestHead);
    stream.expires_after(kRequestTime);
    beast::error_code result = asio::error::would_block;
    http::async_read(stream, buffer, parser, [&](beast::error_code e, std::size_t) { result = e; });
    drive(result);
    if (result == asio::error::would_block) {
      stream.cancel();
      io_.restart();
      io_.run();
      return std::nullopt;
    }
    if (result || parser.get().method() != http::verb::get) return std::nullopt;
    return std::string(parser.get().target());
  }
};

}  // namespace

std::unique_ptr<Loopback> loopback(std::string& why) {
  try {
    return std::make_unique<AsioLoopback>();
  } catch (const boost::system::system_error& e) {
    why = e.code().message();
    return nullptr;
  }
}

}  // namespace rr3::platform
