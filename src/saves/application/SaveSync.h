// A profile's save kept in step with the server, the save's master. At sign-in, before the game starts,
// a newer revision on the server is put in place of the progress files. While the game runs and when it
// closes, the progress is uploaded based on the revision the profile holds. When the server refuses an
// upload as stale, the newer revision is downloaded and waits for the next start (a running game would
// write its own over it): the player is told, and nothing more is uploaded this session. There is no
// local backup, restore or switching of saves: the server keeps restore points.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "platform/Http.h"
#include "saves/domain/SaveSet.h"

namespace rr3::saves {

struct SaveServer {
  std::string url;  // http://host:port
  std::string apkVersion;
  std::string token;
  std::function<std::string()> currentToken;  // the token now, when it can be renewed
  std::function<bool()> renew;                // renews an expired token
};

class SaveSync {
 public:
  using Http = std::function<std::optional<platform::HttpReply>(const platform::HttpRequest&, std::string& why)>;
  using Log = std::function<void(const std::string&)>;
  SaveSync(std::filesystem::path profile, SaveServer server, Http http, Log log);

  // before the game starts: a pending newer save, else the server's when newer than the profile's
  void atStart();

  enum class Upload : std::uint8_t { Done, Unchanged, Stale, Failed, Stopped };
  Upload upload();

  std::int64_t revision() const { return revision_; }

 private:
  std::filesystem::path profile_;
  SaveServer server_;
  Http http_;
  Log log_;
  std::int64_t revision_ = 0;
  std::uint64_t lastUploaded_ = 0;  // hash of the last block uploaded or downloaded
  bool stopped_ = false;

  Files progress() const;
  void putInPlace(const Files& files);
  void remember() const;
  std::optional<platform::HttpReply> call(const std::string& method, const Bytes& body, std::int64_t base);
};

}  // namespace rr3::saves
