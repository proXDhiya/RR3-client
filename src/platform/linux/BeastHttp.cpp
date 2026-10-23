// HTTP through Boost.Beast: one connection a request, with a deadline.
#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>

#include "platform/Http.h"

namespace rr3::platform {
namespace {

namespace beast = boost::beast;
namespace http = beast::http;
using tcp = boost::asio::ip::tcp;

struct Url {
  std::string host;
  std::string port = "80";
  std::string target = "/";
};

std::optional<Url> parse(const std::string& url, std::string& why) {
  const std::string scheme = "http://";
  if (url.starts_with("https://")) {
    why = "https needs the TLS library, not in this build yet";
    return std::nullopt;
  }
  if (!url.starts_with(scheme)) {
    why = "not an http address: " + url;
    return std::nullopt;
  }
  Url out;
  auto rest = url.substr(scheme.size());
  auto slash = rest.find('/');
  auto authority = rest.substr(0, slash);
  if (slash != std::string::npos) out.target = rest.substr(slash);
  auto colon = authority.rfind(':');
  out.host = colon == std::string::npos ? authority : authority.substr(0, colon);
  if (colon != std::string::npos) out.port = authority.substr(colon + 1);
  if (out.host.empty()) {
    why = "no host in " + url;
    return std::nullopt;
  }
  return out;
}

}  // namespace

std::optional<HttpReply> http(const HttpRequest& request, std::string& why) {
  auto url = parse(request.url, why);
  if (!url) return std::nullopt;
  try {
    boost::asio::io_context io;
    tcp::resolver resolver(io);
    beast::tcp_stream stream(io);
    stream.expires_after(request.timeout);
    stream.connect(resolver.resolve(url->host, url->port));
    http::request<http::vector_body<std::uint8_t>> out{http::string_to_verb(request.method), url->target, 11};
    out.set(http::field::host, url->host);
    out.set(http::field::user_agent, "rr3-client");
    for (const auto& [name, value] : request.headers) out.set(name, value);
    out.body() = request.body;
    out.prepare_payload();
    http::write(stream, out);
    beast::flat_buffer buffer;
    http::response_parser<http::vector_body<std::uint8_t>> parser;
    constexpr std::uint64_t kLargest = 64ULL << 20U;
    parser.body_limit(kLargest);
    http::read(stream, buffer, parser);
    auto& in = parser.get();
    HttpReply reply;
    reply.status = static_cast<int>(in.result_int());
    for (const auto& field : in) {
      reply.headers.emplace_back(std::string(field.name_string()), std::string(field.value()));
    }
    reply.body = std::move(in.body());
    beast::error_code ignored;
    (void)stream.socket().shutdown(tcp::socket::shutdown_both, ignored);
    return reply;
  } catch (const boost::system::system_error& e) {
    why = e.code().message();
    return std::nullopt;
  } catch (const std::exception& e) {
    why = e.what();
    return std::nullopt;
  }
}

}  // namespace rr3::platform
