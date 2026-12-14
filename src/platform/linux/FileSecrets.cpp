// The file that stands in for a keyring: <folder>/tokens.json, mode 0600 from its first byte,
// written whole to a new file and renamed over the old one.
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fstream>
#include <mutex>
#include <nlohmann/json.hpp>

#include "platform/linux/LinuxSecrets.h"

namespace rr3::platform {
namespace {

constexpr mode_t kPlayerOnly = 0600;
constexpr mode_t kPlayerOnlyFolder = 0700;

class FileSecrets final : public Secrets {
 public:
  explicit FileSecrets(const std::filesystem::path& folder) : file_(folder / "tokens.json") {}

  bool store(const SecretKey& key, const std::string& secret) override {
    std::lock_guard guard(lock_);
    auto all = read();
    all[name(key)] = secret;
    return write(all);
  }

  std::optional<std::string> find(const SecretKey& key) const override {
    std::lock_guard guard(lock_);
    auto all = read();
    auto it = all.find(name(key));
    if (it == all.end() || !it->is_string()) return std::nullopt;
    return it->get<std::string>();
  }

  void erase(const SecretKey& key) override {
    std::lock_guard guard(lock_);
    auto all = read();
    if (all.erase(name(key)) > 0) write(all);
  }

  bool inKeyring() const override { return false; }

 private:
  std::filesystem::path file_;
  mutable std::mutex lock_;

  static std::string name(const SecretKey& key) { return key.career + " " + key.server; }

  nlohmann::json read() const {
    std::ifstream in(file_);
    auto data = nlohmann::json::parse(in, nullptr, false);
    return data.is_object() ? data : nlohmann::json::object();
  }

  bool write(const nlohmann::json& all) const {
    std::error_code error;
    std::filesystem::create_directories(file_.parent_path(), error);
    ::chmod(file_.parent_path().c_str(), kPlayerOnlyFolder);
    auto temporary = file_;
    temporary += ".tmp";
    int handle = ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, kPlayerOnly);
    if (handle < 0) return false;
    auto text = all.dump(1);
    bool written = ::write(handle, text.data(), text.size()) == static_cast<ssize_t>(text.size()) &&
                   ::fsync(handle) == 0;
    ::close(handle);
    if (!written) {
      std::filesystem::remove(temporary, error);
      return false;
    }
    std::filesystem::rename(temporary, file_, error);
    return !error;
  }
};

}  // namespace

std::unique_ptr<Secrets> fileSecrets(const std::filesystem::path& folder) {
  return std::make_unique<FileSecrets>(folder);
}

}  // namespace rr3::platform
