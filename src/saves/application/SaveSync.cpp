#include "saves/application/SaveSync.h"

#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <utility>

namespace rr3::saves {
namespace {

constexpr int kOk = 200;
constexpr int kNotFound = 404;
constexpr int kConflict = 409;
constexpr const char* kState = "save.json";
constexpr const char* kPending = "save-pending.bin";

// FNV-1a: tells whether the progress changed since the last upload
std::uint64_t hashOf(const Bytes& bytes) {
  std::uint64_t h = 1469598103934665603ULL;
  for (auto b : bytes) {
    h ^= b;
    h *= 1099511628211ULL;
  }
  return h;
}

Bytes readFile(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::optional<std::int64_t> header(const platform::HttpReply& reply, const std::string& name) {
  for (const auto& [key, value] : reply.headers) {
    if (key.size() == name.size() &&
        std::equal(key.begin(), key.end(), name.begin(), [](char a, char b) { return std::tolower(a) == std::tolower(b); })) {
      try {
        return std::stoll(value);
      } catch (...) {
        return std::nullopt;
      }
    }
  }
  return std::nullopt;
}

std::optional<std::int64_t> revisionIn(const platform::HttpReply& reply) {
  auto json = nlohmann::json::parse(reply.body.begin(), reply.body.end(), nullptr, false);
  if (!json.is_object() || !json.contains("revision")) return std::nullopt;
  return json["revision"].get<std::int64_t>();
}

}  // namespace

SaveSync::SaveSync(std::filesystem::path profile, SaveServer server, Http http, Log log)
    : profile_(std::move(profile)), server_(std::move(server)), http_(std::move(http)), log_(std::move(log)) {
  if (std::ifstream in(profile_ / kState); in) {
    auto state = nlohmann::json::parse(in, nullptr, false);
    if (state.is_object()) {
      revision_ = state.value("revision", std::int64_t{0});
      lastUploaded_ = state.value("hash", std::uint64_t{0});
    }
  }
}

Files SaveSync::progress() const {
  Files files;
  std::error_code error;
  for (auto it = std::filesystem::recursive_directory_iterator(profile_, error);
       !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
    if (!it->is_regular_file()) continue;
    auto relative = std::filesystem::relative(it->path(), profile_).generic_string();
    if (isProgress(relative)) files[relative] = readFile(it->path());
  }
  return files;
}

void SaveSync::putInPlace(const Files& files) {
  std::error_code error;
  for (const auto& [path, content] : progress()) {
    (void)content;
    std::filesystem::remove(profile_ / path, error);
  }
  for (const auto& [path, content] : files) {
    auto target = profile_ / path;
    std::filesystem::create_directories(target.parent_path(), error);
    std::ofstream out(target, std::ios::binary);
    out.write(reinterpret_cast<const char*>(content.data()), static_cast<std::streamsize>(content.size()));
  }
}

void SaveSync::remember() const {
  std::ofstream out(profile_ / kState);
  out << nlohmann::json{{"revision", revision_}, {"hash", lastUploaded_}}.dump(1);
}

std::optional<platform::HttpReply> SaveSync::call(const std::string& method, const Bytes& body, std::int64_t base) {
  platform::HttpRequest request;
  request.method = method;
  request.url = server_.url + "/" + server_.apkVersion + "/save";
  auto token = [this] { return server_.currentToken ? server_.currentToken() : server_.token; };
  request.headers = {{"Authorization", "Bearer " + token()}};
  if (method == "PUT") {
    request.headers.emplace_back("Content-Type", "application/octet-stream");
    request.headers.emplace_back("X-Base-Revision", std::to_string(base));
  }
  request.body = body;
  std::string why;
  auto reply = http_(request, why);
  constexpr int kUnauthorized = 401;
  if (reply && reply->status == kUnauthorized && server_.renew && server_.renew()) {  // expired: renewed once
    request.headers[0].second = "Bearer " + token();
    reply = http_(request, why);
  }
  if (!reply) log_("save: the server cannot be reached (" + why + ")");
  return reply;
}

void SaveSync::atStart() {
  auto pendingFile = profile_ / kPending;
  std::error_code error;
  if (std::filesystem::exists(pendingFile, error)) {
    auto block = readFile(pendingFile);
    auto files = unpack(block);
    auto state = nlohmann::json::parse(std::ifstream(profile_ / (std::string(kPending) + ".json")), nullptr, false);
    if (files && state.is_object()) {
      putInPlace(*files);
      revision_ = state.value("revision", revision_);
      lastUploaded_ = hashOf(pack(progress()));
      remember();
      log_("save: the server's newer revision " + std::to_string(revision_) + " is in place");
    }
    std::filesystem::remove(pendingFile, error);
    std::filesystem::remove(profile_ / (std::string(kPending) + ".json"), error);
  }
  auto reply = call("GET", {}, 0);
  if (!reply || reply->status == kNotFound) return;
  auto serverRevision = header(*reply, "X-Save-Revision");
  if (reply->status != kOk || !serverRevision) {
    log_("save: the server answered " + std::to_string(reply->status));
    return;
  }
  if (*serverRevision <= revision_) return;
  auto files = unpack(reply->body);
  if (!files) {
    log_("save: the server's revision " + std::to_string(*serverRevision) + " is not a save of this client");
    return;
  }
  putInPlace(*files);
  revision_ = *serverRevision;
  lastUploaded_ = hashOf(pack(progress()));
  remember();
  log_("save: revision " + std::to_string(revision_) + " downloaded and in place");
}

SaveSync::Upload SaveSync::upload() {
  if (stopped_) return Upload::Stopped;
  auto block = pack(progress());
  auto hash = hashOf(block);
  if (hash == lastUploaded_) return Upload::Unchanged;
  auto reply = call("PUT", block, revision_);
  if (!reply) return Upload::Failed;
  if (reply->status == kOk) {
    if (auto revision = revisionIn(*reply)) revision_ = *revision;
    lastUploaded_ = hash;
    remember();
    return Upload::Done;
  }
  if (reply->status == kConflict) {
    stopped_ = true;
    auto newer = call("GET", {}, 0);
    if (newer && newer->status == kOk) {
      std::ofstream(profile_ / kPending, std::ios::binary)
          .write(reinterpret_cast<const char*>(newer->body.data()), static_cast<std::streamsize>(newer->body.size()));
      std::ofstream(profile_ / (std::string(kPending) + ".json"))
          << nlohmann::json{{"revision", header(*newer, "X-Save-Revision").value_or(0)}}.dump();
    }
    log_("save: the server has a newer save (played elsewhere): it loads at the next start");
    return Upload::Stale;
  }
  log_("save: upload refused (" + std::to_string(reply->status) + ")");
  return Upload::Failed;
}

}  // namespace rr3::saves
