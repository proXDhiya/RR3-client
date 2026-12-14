// The Secret Service through libsecret (GNOME Keyring, KWallet): one item a token, of the schema
// org.rr3.client.Token with the attributes server and career, in the default collection.
#include <libsecret/secret.h>

#include "platform/linux/LinuxSecrets.h"

namespace rr3::platform {
namespace {

const SecretSchema* schema() {
  static const SecretSchema kSchema = {"org.rr3.client.Token",
                                       SECRET_SCHEMA_NONE,
                                       {{"server", SECRET_SCHEMA_ATTRIBUTE_STRING},
                                        {"career", SECRET_SCHEMA_ATTRIBUTE_STRING},
                                        {nullptr, {}}},
                                       0,
                                       nullptr,
                                       nullptr,
                                       nullptr,
                                       nullptr,
                                       nullptr,
                                       nullptr,
                                       nullptr};
  return &kSchema;
}

class Keyring final : public Secrets {
 public:
  bool store(const SecretKey& key, const std::string& secret) override {
    GError* error = nullptr;
    auto label = "Real Racing 3 sign-in: " + key.career + " on " + key.server;
    bool kept =
        secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, label.c_str(),
                                   secret.c_str(), nullptr, &error, "server", key.server.c_str(),
                                   "career", key.career.c_str(), nullptr) != 0;
    if (error != nullptr) g_error_free(error);
    return kept;
  }

  std::optional<std::string> find(const SecretKey& key) const override {
    GError* error = nullptr;
    gchar* secret =
        secret_password_lookup_sync(schema(), nullptr, &error, "server", key.server.c_str(),
                                    "career", key.career.c_str(), nullptr);
    if (error != nullptr) g_error_free(error);
    if (secret == nullptr) return std::nullopt;
    std::string out(secret);
    secret_password_free(secret);
    return out;
  }

  void erase(const SecretKey& key) override {
    GError* error = nullptr;
    secret_password_clear_sync(schema(), nullptr, &error, "server", key.server.c_str(), "career",
                               key.career.c_str(), nullptr);
    if (error != nullptr) g_error_free(error);
  }

  bool inKeyring() const override { return true; }
};

}  // namespace

std::unique_ptr<Secrets> secretService() {
  GError* error = nullptr;
  SecretService* service = secret_service_get_sync(SECRET_SERVICE_NONE, nullptr, &error);
  if (error != nullptr) g_error_free(error);
  if (service == nullptr) return nullptr;
  g_object_unref(service);
  return std::make_unique<Keyring>();
}

}  // namespace rr3::platform
