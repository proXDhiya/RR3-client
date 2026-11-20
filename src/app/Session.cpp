#include "app/Session.h"

#include <nlohmann/json.hpp>

#include <array>
#include <bit>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <thread>

#include "engine/jni/classes/Classes.h"
#include "engine/runtime/Android.h"
#include "engine/runtime/gles/Frames.h"
#include "engine/runtime/gles/Gles.h"
#include "gamefiles/application/CheckGame.h"
#include "gamefiles/infrastructure/AssetCache.h"
#include "gamefiles/infrastructure/EventOverlay.h"
#include "gamefiles/infrastructure/StandInFiles.h"
#include "engine/runtime/Memo.h"
#include "offline/OfflineServer.h"
#include "platform/Http.h"
#include "gamefiles/infrastructure/Tweaks.h"
#include "gamefiles/infrastructure/UnpackResources.h"
#include "platform/Platform.h"
#include "platform/Process.h"
#include "saves/domain/SaveSet.h"

namespace rr3::app {
namespace {

constexpr std::string_view kGameLibrary = "libRealRacing3.so";
constexpr std::string_view kActivity = "com/firemint/realracing/MainActivity";
constexpr std::string_view kControllers = "com/firemint/realracing/ControllerManager";
constexpr std::string_view kLibraryFolder = "lib/arm64-v8a/";
constexpr std::size_t kDeviceIdLength = 16;

// a random id for the game's "device", made once and kept in the profile
std::string deviceId(const std::filesystem::path& profile) {
  auto file = profile / "device-id";
  std::ifstream in(file);
  std::string id;
  if (in >> id && id.size() == kDeviceIdLength) {
    return id;
  }
  std::random_device random;
  const std::string hex = "0123456789abcdef";
  id.clear();
  for (std::size_t i = 0; i < kDeviceIdLength; ++i) {
    id.push_back(hex[random() % hex.size()]);
  }
  std::ofstream(file) << id << "\n";
  return id;
}

// a renewed refresh token written over the old one in server.json, whole or not at all
void keepRefreshToken(const std::filesystem::path& file, const std::string& refresh) {
  std::ifstream in(file);
  auto saved = nlohmann::json::parse(in, nullptr, false);
  if (!saved.is_object()) return;
  saved["refresh"] = refresh;
  auto temporary = file;
  temporary += ".tmp";
  {
    std::ofstream out(temporary);
    out << saved.dump(1);
    if (!out.flush()) return;
  }
  std::error_code error;
  std::filesystem::permissions(temporary, std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                               std::filesystem::perm_options::replace, error);
  std::filesystem::rename(temporary, file, error);
}

}  // namespace

Session::Session(const std::filesystem::path& gameFolder, bool trace)
    : folder_(gameFolder), game_(gameFolder) {
  auto check = gamefiles::CheckGame(game_).run();
  if (check.complete() && check.version.has_value()) {
    version_ = check.version->text();
  }
  platform::keepFreedMemoryMapped();
  memory_ = platform::memory();
  files_ = platform::files();
  // the profile: one account on one server, its own save and overlay (the launcher chooses it;
  // RR3_PROFILE names one, "test" unless set)
  auto chosen = platform::current()->aid("RR3_PROFILE");
  if (chosen.empty() || chosen.find_first_of("/\\.") != std::string::npos) chosen = "test";
  profile_ = platform::current()->folders().data / "profiles" / chosen;
  bool existed = std::filesystem::exists(profile_);
  std::filesystem::create_directories(profile_);
  // one game at a time on a career: a second one would write over the first one's progress
  lock_ = platform::lockFile(profile_ / "playing.lock");
  if (lock_) keepOldProgress(existed);
  paths_ = std::make_unique<engine::AndroidPaths>(
      engine::AndroidFolders{folder_ / "files", profile_, game_.apkPath(), quality(), saves::isProgress});
  // the chosen server (task 5 writes it at sign-in): none, the offline server answers the game
  if (std::ifstream in(profile_ / "server.json"); in) {
    auto saved = nlohmann::json::parse(in, nullptr, false);
    if (saved.is_object() && saved.contains("url") && saved.contains("token")) {
      server_ = bridge::ServerSettings{saved.value("url", ""), version_.value_or(""), saved.value("token", ""),
                                       saved.value("refresh", "")};
      while (!server_->url.empty() && server_->url.back() == '/') server_->url.pop_back();
    }
  }
  runtime_ = engine::androidRuntime(
      *memory_, *files_, *paths_,
      [this](int priority, const std::string& tag, const std::string& text) {
        std::cout << "[game " << priority << " " << tag << "] " << text << "\n";
        remember("[" + tag + "] " + text);
      },
      server_ ? bridge::hostOf(server_->url) : std::string());
  if (trace) {
    runtime_->trace([](const std::string& name) {
      std::cerr << "call " << name << " thread " << std::this_thread::get_id() << '\n'
                << std::flush;
    });
  }
  java_ = std::make_unique<engine::jni::Vm>(
      [](const std::string& text) { std::cout << "[java] " << text << "\n"; });
  engine::jni::installLanguage(*java_);
  engine::jni::installGame(*java_, {deviceId(profile_), version_.value_or("")});
  engine::jni::installCollections(*java_);
  // rewarded videos are on by default, until the server bridge brings the setting
  engine::jni::Services services{deviceId(profile_), version_.value_or(""),
                                 profile_ / "internal" / "shared_prefs", true,
                                 [this](const std::string& name) -> std::optional<std::string> {
                                   auto bytes = game_.apkEntry("assets/" + name);
                                   if (!bytes) return std::nullopt;
                                   return std::string(bytes->begin(), bytes->end());
                                 }};
  engine::jni::installGlu(*java_, services);
  engine::jni::installNimble(*java_, services);
  // offline play: the game's online services answered on this PC (the server bridge, task 4, puts a
  // chosen RR3-server in front of it)
  offline_ = std::make_shared<offline::OfflineServer>(
      profile_ / "achievements.json", [] {
        return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
      });
  if (server_) {
    tokens_ = std::make_shared<bridge::TokenSource>(
        server_->url, server_->token, server_->refresh, &platform::http,
        [file = profile_ / "server.json"](const std::string& refresh) { keepRefreshToken(file, refresh); });
    saves_ = std::make_unique<saves::SaveSync>(
        profile_,
        saves::SaveServer{server_->url, server_->apkVersion, server_->token,
                          [tokens = tokens_] { return tokens->access(); }, [tokens = tokens_] { return tokens->renew(); }},
        &platform::http, [](const std::string& text) { std::cout << "[save] " << text << "\n"; });
    bridge_ = std::make_shared<bridge::ServerBridge>(
        *server_, &platform::http, *offline_, [](const std::string& text) { std::cout << "[bridge] " << text << "\n"; },
        tokens_);
    std::cout << "server: " << server_->url << "\n";
  }
  auto [driverName, driverPicture] = driver();
  engine::jni::installCloudCell(
      *java_, {deviceId(profile_), driverName, deviceId(profile_), driverPicture,
               [server = offline_, through = bridge_](
                   const std::string& method, const std::string& url, const std::vector<std::pair<std::string, std::string>>&,
                   const std::vector<std::uint8_t>& body) -> std::optional<engine::jni::HttpResponse> {
                 auto r = through ? through->handle(method, url, body) : server->handle(method, url, body);
                 if (!r) return std::nullopt;
                 return engine::jni::HttpResponse{r->status, std::move(r->headers), std::move(r->body)};
               }});
  engine::jni::installText(
      *java_, {[this](const std::string& guest) { return paths_->host(guest, false); },
               [this](const std::string& name) { return procAddress_ ? procAddress_(name) : nullptr; }});
  jni_ = std::make_unique<engine::jni::Jni>(*runtime_, *memory_, *java_);
  jni_->traceJava(platform::current()->aid("RR3_JAVA_TRACE") == "1");
  auto source = [this](const std::string& name) {
    return game_.apkEntry(std::string(kLibraryFolder) + name);
  };
  start_ = std::make_unique<engine::StartGame>(*memory_, source, *runtime_, jni_->javaVm());
}

Session::~Session() = default;

std::string Session::quality() {
  // the launcher's graphics setting: one of the game's own device-tier profiles
  auto chosen = platform::current()->aid("RR3_QUALITY_PROFILE");
  for (const char* known : {"AndroidLow", "AndroidMid", "AndroidHigh", "AndroidXtraHigh"}) {
    if (chosen == known) return chosen;
  }
  return {};
}

bool Session::ready(std::string& why) const {
  if (!lock_) {
    why = "This career is already being played by another game. Close that game first.\n";
    return false;
  }
  if (version_) {
    return true;
  }
  auto check = gamefiles::CheckGame(game_).run();
  why = gamefiles::CheckGame::describe(check);
  return false;
}

void Session::graphics(const std::function<void*(const std::string&)>& procAddress) {
  procAddress_ = procAddress;
  // the launcher's settings: anti-aliasing (RR3_MSAA=0 turns it off) and the render scale (RR3_UPSCALE)
  bool msaa = platform::current()->aid("RR3_MSAA") != "0";
  engine::gles::install(*runtime_, procAddress, msaa);
  frames_ = engine::gles::installFrames(*runtime_, procAddress, screenWidth_, screenHeight_,
                                        engine::gles::renderScale(platform::current()->aid("RR3_UPSCALE")), msaa);
  if (frames_) std::cout << "render scale: " << frames_->describe() << "\n";
}

bool Session::start() {
  // the save first: a newer revision on the server is in place before the game reads its files
  if (saves_) saves_->atStart();
  // as UnpackAssetsActivity does before the game: the APK's base resources, into the overlay of
  // <external files>/apk (the game reads them from there)
  auto unpacked = gamefiles::UnpackResources(game_).run(profile_ / "overlay" / "apk");
  if (!unpacked.error.empty()) {
    std::cout << "base resources: " << unpacked.error << "\n";
    return false;
  }
  if (unpacked.unpacked) {
    std::cout << "base resources unpacked: " << unpacked.files << " files\n";
  }
  // what every start prepares: the settings copies, then the asset cache list
  auto depot = folder_ / "files" / ".depot";
  auto overlayDepot = profile_ / "overlay" / ".depot";
  auto tweaked = gamefiles::writeTweaks(depot, overlayDepot);
  if (!tweaked.empty()) {
    std::cout << "settings copies: " << tweaked << "\n";
  }
  auto cache = gamefiles::repairAssetCache(depot, overlayDepot);
  for (const auto& change : cache.changed) {
    std::cout << "asset cache list: " << change << "\n";
  }
  if (!cache.error.empty()) {
    std::cout << "asset cache list: " << cache.error << "\n";
  }
  // copies of the game's event data: the round of the four weeks, the later rounds and the weekly
  // time trial running, every round open, old series repaired; a server's schedule comes first
  {
    gamefiles::Schedule schedule;
    if (server_) {
      platform::HttpRequest request;
      request.url = server_->url + "/" + server_->apkVersion + "/events/schedule";
      request.headers = {{"Authorization", "Bearer " + server_->token}};
      std::string why;
      auto reply = platform::http(request, why);
      if (reply && reply->status == 200) {
        if (auto parsed = gamefiles::parseSchedule(std::string(reply->body.begin(), reply->body.end()))) {
          schedule = *parsed;
        }
      } else {
        std::cout << "events: the server's schedule is not available (" << (reply ? std::to_string(reply->status) : why)
                  << ")\n";
      }
    }
    auto library = game_.apkEntry(std::string(kLibraryFolder) + std::string(kGameLibrary));
    auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    auto events = gamefiles::writeEventOverlay(depot, overlayDepot, library.value_or(std::vector<std::uint8_t>{}),
                                               schedule, now);
    if (events.written) {
      std::cout << "events: " << events.rounds.size() << " rounds and " << events.series.size()
                << " series running, every round open, " << events.pictures << " series pictures, " << events.cars
                << " retired cars, " << events.screens << " old screens\n";
    }
    if (!events.error.empty()) std::cout << "events: " << events.error << "\n";
  }
  // stand-ins for the files this copy of the game lacks
  auto standIns = gamefiles::writeStandIns(depot, overlayDepot);
  if (standIns.written > 0 || !standIns.error.empty()) {
    std::cout << "stand-ins: " << standIns.written << " written of " << standIns.planned << " "
              << standIns.error << "\n";
  }
  // the app's own folders, as Android makes them at install
  std::error_code ignored;
  for (const char* folder : {"files", "cache", "shared_prefs"}) {
    std::filesystem::create_directories(profile_ / "internal" / folder, ignored);
  }
  report_ = start_->run(std::string(kGameLibrary));
  std::cout << "initializers run: " << report_.initializersRun << " of " << report_.initializers
            << "\n";
  for (const auto& name : report_.javaLoaded) {
    std::cout << "JNI_OnLoad of " << name << " ran\n";
  }
  // the performance memo hooks, for this exact game library
  if (report_.game.libraries.contains(std::string(kGameLibrary))) {
    for (const auto& name : engine::installMemoHooks(*runtime_, *memory_,
                                                     report_.game.libraries.at(std::string(kGameLibrary)).base,
                                                     engine::memoHooks())) {
      std::cout << "performance hook: " << name << "\n";
    }
  }
  // where each library sits: a stop's pc reads as library + offset from these
  for (const auto& name : report_.game.order) {
    const auto& library = report_.game.libraries.at(name);
    std::cout << "library " << name << " at 0x" << std::hex << library.base << std::dec << ", "
              << library.size << " bytes\n";
  }
  if (!report_.stoppedIn.empty()) {
    std::cout << "stopped in " << report_.stoppedIn << ": " << report_.reason << "\n";
    for (const auto& name : report_.game.order) {
      const auto& library = report_.game.libraries.at(name);
      std::cout << "  " << name << " at " << library.base << ", " << library.size << " bytes\n";
    }
  }
  for (const auto& error : report_.game.errors) {
    std::cout << "error: " << error << "\n";
  }
  if (!report_.stoppedIn.empty() || !report_.game.errors.empty()) {
    return false;
  }
  activity_ = java_->make({std::string(kActivity), {}, {}});
  controllers_ = java_->make({std::string(kControllers), {}, {}});
  java_->setStatic(std::string(kActivity), "instance", engine::jni::Value::handle(activity_));
  java_->natives([this](const std::string& className, const std::string& name, std::uint64_t self,
                        std::vector<std::uint64_t> integers) -> std::string {
    auto native = jni_->native(className, name);
    if (!native) {
      return "the game has no native method " + className + "." + name;
    }
    return start_->callNative(*native, jni_->env(), self, integers);
  });
  jni_->exports([this](const std::string& symbol) -> std::uintptr_t {
    for (const auto& [name, library] : report_.game.libraries) {
      auto found = library.exports.find(symbol);
      if (found != library.exports.end()) return found->second;
    }
    return 0;
  });
  for (const auto& [name, arguments] :
       std::vector<std::pair<std::string, std::vector<std::uint64_t>>>{
           {"SetRunningOnAndroidTv", {0}},
           {"onCreateJNI", {}},
           {"onStartJNI", {}},
           {"onResumeJNI", {}}}) {
    auto stopped = activity(name, arguments);
    if (!stopped.empty()) {
      std::cout << "MainActivity." << name << " stopped: " << stopped << "\n";
      return false;
    }
    std::cout << "MainActivity." << name << " ran\n";
    if (name == "onCreateJNI") {
      // onCreate starts Firebase tasks: offline they finish unsuccessfully, on the UI thread
      java_->post([this] { report("onFirebaseRemoteConfigFetched", activity("onFirebaseRemoteConfigFetched", {0})); });
      java_->post([this] {
        report("onFirebaseAuthTokenFetched", activity("onFirebaseAuthTokenFetched", {java_->string("")}));
      });
    }
  }
  // what the start queued for the UI thread runs between frames, from the first frame on, as on
  // a device: the Firebase answers reach the game once its view exists
  return true;
}

void Session::report(const std::string& name, const std::string& stopped) {
  std::cout << "MainActivity." << name << (stopped.empty() ? " ran" : " stopped: " + stopped) << "\n";
}

std::size_t Session::drainQueue() {
  std::size_t total = 0;
  // a task may queue more: run rounds until nothing is left, as many frames would
  for (int round = 0; round < kQueueRounds && java_->queued() > 0; ++round) {
    total += java_->runQueue(kQueueBudget);
  }
  return total;
}

void Session::screen(int width, int height) {
  screenWidth_ = width;
  screenHeight_ = height;
  auto [w, h] = frames_ ? frames_->resize(width, height) : std::pair{width, height};
  java_->screen(w, h);
}

std::pair<int, int> Session::gameSize() const {
  return frames_ ? frames_->gameSize() : std::pair{screenWidth_, screenHeight_};
}

void Session::present() {
  if (frames_) frames_->present();
}

void Session::asker(engine::jni::Vm::Ask ask) { java_->asker(std::move(ask)); }

std::size_t Session::frameQueue() { return java_->runQueue(kQueueBudget); }

std::string Session::controllers(const std::string& name, std::vector<std::uint64_t> integers,
                                 const std::vector<float>& floats) {
  return native(std::string(kControllers), controllers_, name, std::move(integers), floats);
}

void Session::remember(const std::string& line) {
  std::lock_guard guard(recentLock_);
  recent_.push_back(line);
  if (recent_.size() > kRecentLines) recent_.pop_front();
}

std::filesystem::path Session::crashReport(const std::string& reason) {
  // the stop's pc as library + offset
  std::string where = "unknown";
  auto at = reason.rfind("(pc ");
  if (at != std::string::npos) {
    auto pc = std::strtoull(reason.c_str() + at + 4, nullptr, 10);
    for (const auto& [name, library] : report_.game.libraries) {
      if (pc >= library.base && pc < library.base + library.size) {
        std::ostringstream text;
        text << name << "+0x" << std::hex << (pc - library.base);
        where = text.str();
      }
    }
  }
  auto stamp = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::array<char, 32> name{};
  (void)std::strftime(name.data(), name.size(), "crash-%Y%m%d-%H%M%S.txt", std::localtime(&stamp));  // NOLINT
  auto folder = platform::current()->folders().logs;
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  auto file = folder / name.data();
  std::ofstream out(file);
  out << "rr3-client crash report\n"
      << "game version: " << version_.value_or("?") << "\n"
      << "stopped: " << reason << "\n"
      << "where: " << where << "\n"
      << "calls the engine does not provide yet:";
  for (const auto& missing : runtime_->missingCalls()) out << " " << missing;
  out << "\n\nlast game log lines:\n";
  std::lock_guard guard(recentLock_);
  for (const auto& line : recent_) out << line << "\n";
  return file;
}

saves::SaveSync::Upload Session::uploadSave() {
  return saves_ ? saves_->upload() : saves::SaveSync::Upload::Stopped;
}

std::uint64_t Session::javaString(const std::string& text) { return java_->string(text); }

std::string Session::activity(const std::string& name, std::vector<std::uint64_t> integers,
                              const std::vector<float>& floats) {
  return native(std::string(kActivity), activity_, name, std::move(integers), floats);
}

std::string Session::native(const std::string& className, std::uint64_t self, const std::string& name,
                            std::vector<std::uint64_t> integers, const std::vector<float>& floats) {
  auto native = jni_->native(className, name);
  if (!native) {
    return "the game has no native method " + name;
  }
  std::vector<std::uint64_t> vectors;
  vectors.reserve(floats.size());
  for (float f : floats) {
    vectors.push_back(std::bit_cast<std::uint32_t>(f));
  }
  return start_->callNative(*native, jni_->env(), self, integers, vectors);
}

// The career's driver (Careers, Driver in the launcher): the name, and the picture as PNG bytes.
std::pair<std::string, std::vector<std::uint8_t>> Session::driver() const {
  std::string name;
  if (std::ifstream in(profile_ / "profile.json"); in) {
    auto meta = nlohmann::json::parse(in, nullptr, false);
    if (meta.is_object()) name = meta.value("driver", "");
  }
  std::vector<std::uint8_t> picture;
  if (std::ifstream in(profile_ / "driver.png", std::ios::binary); in && !name.empty()) {
    picture.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  if (!name.empty()) std::cout << "driver: " << name << (picture.empty() ? "" : " with a picture") << "\n";
  return {name, picture};
}

// A career made before careers kept their own progress played the saves of the game data: they are
// copied into it once, so it goes on where it was. A new career never takes them.
void Session::keepOldProgress(bool existed) {
  auto marker = profile_ / "own-progress";
  std::error_code error;
  if (std::filesystem::exists(marker, error)) return;
  if (existed) {
    auto data = folder_ / "files";
    for (auto it = std::filesystem::recursive_directory_iterator(data, error);
         !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
      if (!it->is_regular_file()) continue;
      auto relative = "overlay/" + std::filesystem::relative(it->path(), data).generic_string();
      auto target = profile_ / relative;
      if (!saves::isProgress(relative) || std::filesystem::exists(target)) continue;
      std::filesystem::create_directories(target.parent_path(), error);
      std::filesystem::copy_file(it->path(), target, error);
      std::cout << "career: kept " << relative << "\n";
    }
  }
  std::ofstream(marker).flush();
}

}  // namespace rr3::app
