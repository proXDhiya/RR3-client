// HTTP through Boost.Beast: one connection a request, with a deadline.
#include <openssl/ssl.h>

#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>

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
  bool secure = false;
};

std::optional<Url> parse(const std::string& url, std::string& why) {
  Url out;
  out.secure = url.starts_with("https://");
  if (!out.secure && !url.starts_with("http://")) {
    why = "not an http or https address: " + url;
    return std::nullopt;
  }
  if (out.secure) out.port = "443";
  auto rest = url.substr(out.secure ? 8 : 7);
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

template <typename Stream>
HttpReply exchange(Stream& stream, const Url& url, const HttpRequest& request) {
  http::request<http::vector_body<std::uint8_t>> out{http::string_to_verb(request.method), url.target, 11};
  out.set(http::field::host, url.host);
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
  return reply;
}

std::optional<HttpReply> http(const HttpRequest& request, std::string& why) {
  auto url = parse(request.url, why);
  if (!url) return std::nullopt;
  try {
    boost::asio::io_context io;
    tcp::resolver resolver(io);
    auto endpoints = resolver.resolve(url->host, url->port);
    if (url->secure) {
      // the system's certificate authorities, the server's name checked
      boost::asio::ssl::context tls(boost::asio::ssl::context::tls_client);
      tls.set_default_verify_paths();
      tls.set_verify_mode(boost::asio::ssl::verify_peer);
      beast::ssl_stream<beast::tcp_stream> stream(io, tls);
      if (SSL_set_tlsext_host_name(stream.native_handle(), url->host.c_str()) != 1) {
        why = "the server name could not be set for TLS";
        return std::nullopt;
      }
      stream.set_verify_callback(boost::asio::ssl::host_name_verification(url->host));
      beast::get_lowest_layer(stream).expires_after(request.timeout);
      beast::get_lowest_layer(stream).connect(endpoints);
      stream.handshake(boost::asio::ssl::stream_base::client);
      auto reply = exchange(stream, *url, request);
      beast::error_code ignored;
      (void)stream.shutdown(ignored);
      return reply;
    }
    beast::tcp_stream stream(io);
    stream.expires_after(request.timeout);
    stream.connect(endpoints);
    auto reply = exchange(stream, *url, request);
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
