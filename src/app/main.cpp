// rr3-client: the client of the Real Racing 3 restoration.
//   rr3-client check-game [folder]           checks the game folder (default: game)
//   rr3-client load-game [folder]            loads the game's libraries and lists the imports the
//                                            engine does not provide yet
//   rr3-client start-game [--trace] [folder] loads and starts the game without a window
//   rr3-client play [--trace] [folder]       plays the game in a window
// Exit code 0: done. 1: the game data is incomplete or the game stopped. 2: wrong use.
#include <cstdio>
#include <optional>
#include <tuple>
#include <algorithm>
#include <sstream>
#include <array>
#include <charconv>
#include <cmath>
#include <map>
#include <set>
#include <chrono>
#include <thread>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iostream>
#include <span>
#include <string_view>
#include <vector>

#include "app/Session.h"
#include "engine/application/LoadGame.h"
#include "engine/jni/classes/Classes.h"
#include "engine/runtime/Memo.h"
#include "gamefiles/application/CheckGame.h"
#include "gamefiles/infrastructure/FolderGame.h"
#include "platform/Memory.h"
#include "diagnostics/SessionLog.h"
#include "diagnostics/Telemetry.h"
#include "platform/Platform.h"
#include "platform/Window.h"

namespace {

constexpr std::string_view kUsage =
    "usage: rr3-client check-game|load-game|start-game|play [--trace] [--width W --height H] [--fullscreen] [folder]\n"
    "       rr3-client --version\n";

int checkGame(const std::filesystem::path& folder) {
  rr3::gamefiles::FolderGame game(folder);
  auto report = rr3::gamefiles::CheckGame(game).run();
  std::cout << rr3::gamefiles::CheckGame::describe(report);
  return report.complete() ? 0 : 1;
}

int loadGame(const std::filesystem::path& folder) {
  rr3::gamefiles::FolderGame game(folder);
  auto report = rr3::gamefiles::CheckGame(game).run();
  if (!report.complete()) {
    std::cout << rr3::gamefiles::CheckGame::describe(report);
    return 1;
  }
  auto memory = rr3::platform::memory();
  auto source = [&game](const std::string& name) { return game.apkEntry("lib/arm64-v8a/" + name); };
  auto none = [](const std::string&) { return std::uintptr_t{0}; };
  auto loaded = rr3::engine::LoadGame(*memory, source, none).run("libRealRacing3.so");
  for (const auto& name : loaded.order) {
    const auto& library = loaded.libraries.at(name);
    std::cout << name << ": " << library.exports.size() << " exports, "
              << library.initializers.size() << " initializers, " << library.unresolved.size()
              << " imports not provided\n";
    for (const auto& symbol : library.unresolved) {
      std::cout << "  " << symbol << "\n";
    }
  }
  for (const auto& error : loaded.errors) {
    std::cout << "error: " << error << "\n";
  }
  return loaded.errors.empty() ? 0 : 1;
}

// the running session's records (set while playing), closed with the outcome at the end
rr3::diagnostics::Telemetry* telemetry = nullptr;

// The game's own threads still run when it stops: end the process at once, as Android ends a
// stopped app, rather than tear the runtime down under them.
[[noreturn]] void end(bool ok) {
  if (telemetry != nullptr) telemetry->finish(ok ? 0 : 1);
  std::cout.flush();
  std::cerr.flush();
  std::_Exit(ok ? 0 : 1);
}

std::unique_ptr<rr3::diagnostics::SessionLog> sessionLog();

void startGame(const std::filesystem::path& folder, bool trace) {
  [[maybe_unused]] auto log = sessionLog();  // the session folder, kept until the end
  rr3::app::Session session(folder, trace);
  std::string why;
  if (!session.ready(why)) {
    std::cout << why;
    end(false);
  }
  if (!session.start()) {
    end(false);
  }
  std::cout << "UI queue: " << session.drainQueue() << " tasks ran\n";
  end(true);
}

#ifdef RR3_WINDOW
// screen orientation and rotation the game is told: landscape, turned 90 degrees
constexpr std::uint64_t kLandscape = 2;
constexpr std::uint64_t kRotation90 = 1;
constexpr std::uint64_t kAndroidBack = 4;  // KEYCODE_BACK
constexpr std::int32_t kWidth = 1280;
constexpr std::int32_t kHeight = 720;

// Test aid: with RR3_SHOTS=<folder>, the frame is saved there every 10 seconds as shot-<s>.ppm
class Shots {
 public:
  explicit Shots(rr3::platform::Window& window) : window_(window) {
    read_ = reinterpret_cast<ReadPixels>(window.glFunction("glReadPixels"));
    bind_ = reinterpret_cast<BindFramebuffer>(window.glFunction("glBindFramebuffer"));
    get_ = reinterpret_cast<GetIntegerv>(window.glFunction("glGetIntegerv"));
    auto folder = rr3::platform::current()->aid("RR3_SHOTS");
    if (!folder.empty()) {
      folder_ = folder;
      std::filesystem::create_directories(folder_);
    }
  }
  void frame() {
    if (folder_.empty()) return;
    auto seconds = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - start_).count();
    if (seconds < next_) return;
    next_ = seconds + kEvery;
    save(folder_ / ("shot-" + std::to_string(seconds) + ".ppm"));
  }
  // the frame as a picture (PPM)
  void save(const std::filesystem::path& file) {
    if (read_ == nullptr) return;
    int w = window_.width();
    int h = window_.height();
    std::vector<unsigned char> rgba(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    // the window itself (framebuffer 0), not the game's own picture when it is scaled
    int previous = 0;
    if (get_ != nullptr) get_(kReadBinding, &previous);
    if (bind_ != nullptr) bind_(kReadFramebuffer, 0);
    read_(0, 0, w, h, kRgba, kUnsignedByte, rgba.data());
    if (bind_ != nullptr) bind_(kReadFramebuffer, static_cast<unsigned>(previous));
    std::ofstream out(file, std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    for (int y = h - 1; y >= 0; --y) {
      for (int x = 0; x < w; ++x) {
        out.write(reinterpret_cast<const char*>(&rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4]), 3);
      }
    }
  }

 private:
  using Clock = std::chrono::steady_clock;
  using ReadPixels = void (*)(int, int, int, int, unsigned, unsigned, void*);
  using BindFramebuffer = void (*)(unsigned, unsigned);
  using GetIntegerv = void (*)(unsigned, int*);
  static constexpr unsigned kReadFramebuffer = 0x8CA8;
  static constexpr unsigned kReadBinding = 0x8CAA;
  static constexpr unsigned kRgba = 0x1908;
  static constexpr unsigned kUnsignedByte = 0x1401;
  static constexpr long kEvery = 10;
  rr3::platform::Window& window_;
  std::filesystem::path folder_;
  ReadPixels read_ = nullptr;
  BindFramebuffer bind_ = nullptr;
  GetIntegerv get_ = nullptr;
  Clock::time_point start_ = Clock::now();
  long next_ = 0;
};

// the frame rate, on the output every 10 seconds
class FrameRate {
 public:
  explicit FrameRate(rr3::diagnostics::SessionLog* log = nullptr, rr3::platform::Window* title = nullptr)
      : log_(log), title_(title) {}
  // true once a second (for what is refreshed less often than every frame)
  bool second() {
    auto now = Clock::now();
    if (std::chrono::duration<double>(now - lastSecond_).count() < 1.0) return false;
    lastSecond_ = now;
    return true;
  }
  // the time of one part of the frame (0 queue, 1 render, 2 swap), in seconds
  void part(int which, double seconds) { parts_.at(static_cast<std::size_t>(which)) += seconds; }
  void frame() {
    ++frames_;
    ++titleFrames_;
    auto now = Clock::now();
    // the frame rate in the window's title, every second (RR3_TITLE_FPS, on unless 0)
    auto titlePassed = std::chrono::duration<double>(now - titleSince_).count();
    if (title_ != nullptr && titlePassed >= 1.0) {
      title_->setTitle("Real Racing 3  ·  " + std::to_string(static_cast<int>(titleFrames_ / titlePassed)) + " fps");
      titleFrames_ = 0;
      titleSince_ = now;
    }
    auto passed = std::chrono::duration<double>(now - since_).count();
    if (passed < kEvery) return;
    auto ms = [this](std::size_t i) { return static_cast<int>(parts_.at(i) * 1000.0 / frames_); };
    std::cout << "fps " << static_cast<int>(frames_ / passed) << " (ms a frame: queue " << ms(0) << ", render "
              << ms(1) << ", swap " << ms(2) << ")\n" << std::flush;
    if (log_ != nullptr) log_->metrics(static_cast<int>(frames_ / passed), ms(0), ms(1), ms(2));
    frames_ = 0;
    parts_ = {};
    since_ = now;
  }

 private:
  using Clock = std::chrono::steady_clock;
  static constexpr double kEvery = 10.0;
  Clock::time_point since_ = Clock::now();
  int frames_ = 0;
  std::array<double, 3> parts_{};
  rr3::diagnostics::SessionLog* log_;
  rr3::platform::Window* title_;
  Clock::time_point titleSince_ = Clock::now();
  Clock::time_point lastSecond_ = Clock::now();
  int titleFrames_ = 0;
};

// Test aid: with RR3_TAPS="seconds:x,y;..." a tap (press, held 0.6 s, long enough for every button) at window
// coordinates once that many seconds have passed since the first frame
class Taps {
 public:
  Taps() {
    std::string spec = rr3::platform::current()->aid("RR3_TAPS");
    std::size_t at = 0;
    while (at < spec.size()) {
      auto end = spec.find(';', at);
      auto item = spec.substr(at, end == std::string::npos ? std::string::npos : end - at);
      double seconds = 0;
      float x = 0;
      float y = 0;
      if (std::sscanf(item.c_str(), "%lf:%f,%f", &seconds, &x, &y) == 3) taps_.push_back({seconds, x, y});  // NOLINT
      if (end == std::string::npos) break;
      at = end + 1;
    }
  }
  // a tap as soon as possible (the control folder)
  void now(float x, float y) {
    auto seconds = std::chrono::duration<double>(Clock::now() - start_).count();
    taps_.insert(taps_.begin() + static_cast<std::ptrdiff_t>(next_), Tap{seconds, x, y});
  }
  // the touches due now: (phase, x, y) with phase 0 press, 1 release
  std::vector<std::tuple<int, float, float>> due() {
    std::vector<std::tuple<int, float, float>> out;
    auto seconds = std::chrono::duration<double>(Clock::now() - start_).count();
    if (pressed_ && seconds >= releaseAt_) {
      out.emplace_back(1, pressed_->x, pressed_->y);
      pressed_.reset();
    }
    if (!pressed_ && next_ < taps_.size() && taps_[next_].seconds <= seconds) {
      pressed_ = taps_[next_++];
      releaseAt_ = seconds + kHold;
      out.emplace_back(0, pressed_->x, pressed_->y);
      std::cout << "tap " << pressed_->x << "," << pressed_->y << "\n";
    }
    return out;
  }

 private:
  using Clock = std::chrono::steady_clock;
  struct Tap {
    double seconds;
    float x;
    float y;
  };
  std::vector<Tap> taps_;
  std::size_t next_ = 0;
  std::optional<Tap> pressed_;
  double releaseAt_ = 0;
  static constexpr double kHold = 0.6;
  Clock::time_point start_ = Clock::now();
};

// The keyboard as the game's gamepad (ControllerManager, what Android
// gamepads use): Left/Right or A/D steer (ramped like a stick), Up/W throttle, Down/S brake, Enter A,
// Backspace B, Space X, Tab Y, P Start, Q/E shoulders; arrows also move through menus.
class Controls {
 public:
  using Key = rr3::platform::Key;
  explicit Controls(rr3::app::Session& session) : session_(session) {}
  void connect() {
    // ControllerConnectedJNI(name, id, device, buttons it has)
    constexpr std::uint64_t kAllButtons = 1 | 2 | 8 | 16 | 64 | 128 | 256 | 512;
    session_.controllers("ControllerConnectedJNI", {session_.javaString("Keyboard"),
                                                   session_.javaString("rr3-client-keyboard"), kKeyboard,
                                                   kAllButtons});
  }
  void key(Key key, bool down) {
    if (down) {
      held_.insert(key);
    } else {
      held_.erase(key);
    }
    auto button = buttonOf(key);
    if (button >= 0) {
      session_.controllers("SetButtonValueJNI",
                           {kKeyboard, down ? 1U : 0U, static_cast<std::uint64_t>(button)});
    }
  }
  // a real gamepad: connected, its buttons and sticks as they are
  void padAdded(std::int32_t pad, const std::string& name) {
    constexpr std::uint64_t kAllButtons = 1 | 2 | 8 | 16 | 64 | 128 | 256 | 512;
    session_.controllers("ControllerConnectedJNI",
                         {session_.javaString(name), session_.javaString("rr3-client-" + std::to_string(pad)),
                          static_cast<std::uint64_t>(pad), kAllButtons});
    std::cout << "gamepad connected: " << name << "\n";
  }
  void padRemoved(std::int32_t pad) {
    session_.controllers("ControllerDisconnectedJNI", {static_cast<std::uint64_t>(pad)});
  }
  void padButton(std::int32_t pad, rr3::platform::PadButton button, bool down) {
    // the game's ControllerButtons in the order of PadButton: A B X Y L1 R1 SELECT START DPAD
    static constexpr std::array<int, 12> kGame{0, 1, 2, 3, 4, 5, 12, 13, 8, 9, 10, 11};
    session_.controllers("SetButtonValueJNI",
                         {static_cast<std::uint64_t>(pad), down ? 1U : 0U,
                          static_cast<std::uint64_t>(kGame.at(static_cast<std::size_t>(button)))});
  }
  void padAxis(std::int32_t pad, rr3::platform::PadAxis axis, float value) {
    // the game's axes in the order of PadAxis: LX LY RX RY LT RT
    session_.controllers("SetJoystickValueJNI",
                         {static_cast<std::uint64_t>(pad), static_cast<std::uint64_t>(axis)}, {value});
  }
  // per frame: steering ramps like a stick, throttle and brake are full triggers
  void frame(double seconds) {
    bool left = held_.contains(Key::Left) || held_.contains(Key::A);
    bool right = held_.contains(Key::Right) || held_.contains(Key::D);
    double target = (left ? -1.0 : 0.0) + (right ? 1.0 : 0.0);
    double rate = target != 0.0 ? kSteerRate : kCentreRate;
    steer_ = steer_ < target ? std::min(target, steer_ + rate * seconds) : std::max(target, steer_ - rate * seconds);
    axis(kLeftX, static_cast<float>(steer_));
    axis(kRightTrigger, held_.contains(Key::Up) || held_.contains(Key::W) ? 1.0F : 0.0F);
    axis(kLeftTrigger, held_.contains(Key::Down) || held_.contains(Key::S) ? 1.0F : 0.0F);
  }

 private:
  static constexpr std::uint64_t kKeyboard = 1000;
  static constexpr int kLeftX = 0;
  static constexpr int kLeftTrigger = 4;
  static constexpr int kRightTrigger = 5;
  static constexpr double kSteerRate = 5.0;   // full lock in 0.2 s
  static constexpr double kCentreRate = 8.0;  // back to centre faster
  static int buttonOf(Key key) {
    // ControllerManager.ControllerButtons: A B X Y L1 R1 L2 R2 DPAD_LEFT DPAD_RIGHT DPAD_UP DPAD_DOWN
    // SELECT START
    switch (key) {
      case Key::Enter: return 0;
      case Key::Backspace: return 1;
      case Key::Space: return 2;
      case Key::Tab: return 3;
      case Key::Q: return 4;
      case Key::E: return 5;
      case Key::Left: return 8;
      case Key::Right: return 9;
      case Key::Up: return 10;
      case Key::Down: return 11;
      case Key::P: return 13;
      default: return -1;
    }
  }
  void axis(int which, float value) {
    auto& sent = sent_.at(static_cast<std::size_t>(which));
    if (std::abs(sent - value) < kSame) return;
    sent = value;
    session_.controllers("SetJoystickValueJNI", {kKeyboard, static_cast<std::uint64_t>(which)}, {value});
  }
  static constexpr float kSame = 1e-3F;
  rr3::app::Session& session_;
  std::set<Key> held_;
  double steer_ = 0;
  std::array<float, 8> sent_{99, 99, 99, 99, 99, 99, 99, 99};
};

// Test aid: with RR3_CONTROL=<folder>, command files dropped there while the game runs are read and
// removed: lines "tap X Y" (window pixels) and "shot NAME" (NAME.ppm in the same folder)
class Control {
 public:
  Control() : folder_(rr3::platform::current()->aid("RR3_CONTROL")) {
    if (!folder_.empty()) std::filesystem::create_directories(folder_);
  }
  void frame(Taps& taps, Shots& shots, Controls& controls, const std::function<void(bool)>& back,
             const std::function<void(rr3::engine::jni::TextEdit, const std::string&)>& edit) {
    if (folder_.empty() || ++frames_ % kEveryFrames != 0) return;
    std::error_code error;
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(folder_, error)) {
      if (entry.is_regular_file() && entry.path().extension() == ".cmd") files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
      std::ifstream in(file);
      for (std::string line; std::getline(in, line);) {
        std::istringstream words(line);
        std::string command;
        words >> command;
        if (command == "tap") {
          float x = 0;
          float y = 0;
          if (words >> x >> y) taps.now(x, y);
        } else if (command == "key") {
          std::string name;
          std::string state;
          if (words >> name >> state) {
            static const std::map<std::string, rr3::platform::Key> kNames{
                {"up", rr3::platform::Key::Up},       {"down", rr3::platform::Key::Down},
                {"left", rr3::platform::Key::Left},   {"right", rr3::platform::Key::Right},
                {"enter", rr3::platform::Key::Enter}, {"back", rr3::platform::Key::Backspace},
                {"p", rr3::platform::Key::P}};
            auto found = kNames.find(name);
            if (found != kNames.end()) controls.key(found->second, state == "down");
          }
        } else if (command == "type") {  // text typed into the game's open text field
          std::string text;
          std::getline(words >> std::ws, text);
          edit(rr3::engine::jni::TextEdit::Type, text);
        } else if (command == "done") {
          edit(rr3::engine::jni::TextEdit::Done, {});
        } else if (command == "escape") {  // Android's back, as the Escape key
          back(true);
          back(false);
        } else if (command == "shot") {
          std::string name;
          if (words >> name) shots.save(folder_ / (name + ".ppm"));
        }
      }
      in.close();
      std::filesystem::remove(file, error);
    }
  }

 private:
  static constexpr int kEveryFrames = 10;
  std::filesystem::path folder_;
  int frames_ = 0;
};

// The frame cap: RR3_FPS_CAP frames a second (30, 60, 120, 144; empty or 0: no cap), a fixed cadence
// held by sleeping, then spinning the last millisecond; RR3_VSYNC=1 waits for the screen instead
class Pacing {
 public:
  Pacing() {
    auto cap = rr3::platform::current()->aid("RR3_FPS");  // the launcher's name; RR3_FPS_CAP as well
    if (cap.empty()) cap = rr3::platform::current()->aid("RR3_FPS_CAP");
    int fps = 0;
    std::from_chars(cap.data(), cap.data() + cap.size(), fps);
    if (fps > 0) period_ = std::chrono::nanoseconds(1000000000LL / fps);
  }
  void frame() {
    if (period_.count() == 0) return;
    next_ += period_;
    auto now = Clock::now();
    if (next_ < now - period_) next_ = now;  // fell behind: start the cadence again
    constexpr auto kSpin = std::chrono::milliseconds(1);
    if (next_ - now > kSpin) std::this_thread::sleep_for(next_ - now - kSpin);
    while (Clock::now() < next_) {
    }
  }

 private:
  using Clock = std::chrono::steady_clock;
  std::chrono::nanoseconds period_{0};
  Clock::time_point next_ = Clock::now();
};

// the session folder of this start (logs, errors, metrics), the newest RR3_SESSIONS_KEPT (20) kept
std::unique_ptr<rr3::diagnostics::SessionLog> sessionLog() {
  auto kept = rr3::platform::current()->aid("RR3_SESSIONS_KEPT");
  std::size_t keep = 20;
  if (!kept.empty()) std::from_chars(kept.data(), kept.data() + kept.size(), keep);
  auto level = rr3::platform::current()->aid("RR3_LOG_LEVEL");
  auto log = std::make_unique<rr3::diagnostics::SessionLog>(rr3::platform::current()->folders().logs,
                                                            std::max<std::size_t>(keep, 1), level.empty() ? "INFO" : level);
  log->capture();
  std::cout << "session log: " << log->folder().string() << "\n";
  return log;
}

// how the game's window opens: --width, --height, --fullscreen (the launcher's settings)
struct WindowOptions {
  std::int32_t width = kWidth;
  std::int32_t height = kHeight;
  bool fullscreen = false;
};
WindowOptions windowOptions;

std::vector<std::string> playArguments;

void play(const std::filesystem::path& folder, bool trace) {
  auto log = sessionLog();
  rr3::diagnostics::Telemetry records(log->folder(), rr3::platform::current()->folders().logs.parent_path() / "live.json",
                                      playArguments, rr3::platform::current()->aid("RR3_PROFILE"));
  telemetry = &records;
  rr3::app::Session session(folder, trace);
  std::string why;
  if (!session.ready(why)) {
    std::cout << why;
    end(false);
  }
  auto window = rr3::platform::openWindow("Real Racing 3", windowOptions.width, windowOptions.height, why);
  if (!window) {
    std::cout << "no window: " << why << "\n";
    end(false);
  }
  if (windowOptions.fullscreen) window->setFullscreen(true);
  session.screen(window->width(), window->height());
  session.graphics([&window](const std::string& name) { return window->glFunction(name); });
  session.screen(window->width(), window->height());
  session.asker([&window](const std::string& title, const std::string& text,
                          const std::vector<std::string>& buttons) {
    return window->ask(title, text, buttons);
  });
  if (!session.start()) {
    end(false);
  }
  auto step = [&session](const std::string& name, std::vector<std::uint64_t> ints = {},
                         const std::vector<float>& floats = {}) {
    auto stopped = session.activity(name, std::move(ints), floats);
    if (!stopped.empty()) {
      std::cout << "MainActivity." << name << " stopped: " << stopped << "\n";
      std::cout << "crash report: " << session.crashReport("MainActivity." + name + ": " + stopped).string()
                << "\n";
      end(false);
    }
  };
  // the window's close and the game's own Exit end the same way: the game pauses (and saves), the
  // save goes to the server, the client exits with 0
  auto close = [&step, &session]() -> void {
    std::cout << "closing\n";
    step("onPauseJNI");
    session.uploadSave();
    end(true);
  };
  // what was typed into the game's text field goes back to it
  auto sendText = [&step, &session](const rr3::engine::jni::TextFieldChange& change) {
    step(change.done ? "onKeyboardInputDone" : "onKeyboardInputUpdate",
         {session.javaString(change.text), static_cast<std::uint64_t>(change.field)});
  };
  step("onViewCreatedJNI");
  auto [gameW, gameH] = session.gameSize();
  step("onViewChangedJNI", {static_cast<std::uint64_t>(gameW), static_cast<std::uint64_t>(gameH), kLandscape, kRotation90});
  // window pixels to the game's (the render scale)
  auto toGame = [&session, &window](float x, float y) {
    auto [w, h] = session.gameSize();
    return std::pair{x * static_cast<float>(w) / static_cast<float>(std::max(1, window->width())),
                     y * static_cast<float>(h) / static_cast<float>(std::max(1, window->height()))};
  };
  step("onWindowFocusChangedJNI", {1});
  std::cout << "playing\n";
  Shots shots(*window);
  FrameRate rate(log.get(), rr3::platform::current()->aid("RR3_TITLE_FPS") == "0" ? nullptr : window.get());
  Pacing pacing;
  window->vsync(rr3::platform::current()->aid("RR3_VSYNC") == "1");
  Taps taps;
  Control control;
  Controls controls(session);
  controls.connect();
  auto lastFrame = std::chrono::steady_clock::now();
  auto lastUpload = lastFrame;
  constexpr auto kUploadEvery = std::chrono::minutes(5);
  for (;;) {
    for (const auto& event : window->events()) {
      using Kind = rr3::platform::WindowEvent::Kind;
      switch (event.kind) {
        case Kind::Quit:
          close();
          break;
        case Kind::Press:
          step("onTouchBeginJNI", {0}, {toGame(event.x, event.y).first, toGame(event.x, event.y).second});
          break;
        case Kind::Move:
          step("onTouchMoveJNI", {0}, {toGame(event.x, event.y).first, toGame(event.x, event.y).second});
          break;
        case Kind::Release:
          step("onTouchEndJNI", {0, 1}, {toGame(event.x, event.y).first, toGame(event.x, event.y).second});
          break;
        case Kind::Resize:
          session.screen(event.width, event.height);
          rr3::engine::flushTextMeasures();  // text sizes measured for the old size
          step("onViewChangedJNI", {static_cast<std::uint64_t>(session.gameSize().first),
                                    static_cast<std::uint64_t>(session.gameSize().second), kLandscape, kRotation90});
          break;
        case Kind::PadAdded:
          controls.padAdded(event.pad, event.text);
          break;
        case Kind::PadRemoved:
          controls.padRemoved(event.pad);
          break;
        case Kind::PadButton:
          controls.padButton(event.pad, event.button, event.down);
          break;
        case Kind::PadAxis:
          controls.padAxis(event.pad, event.axis, event.value);
          break;
        case Kind::Text:
          if (auto change = rr3::engine::jni::editTextField(rr3::engine::jni::TextEdit::Type, event.text)) {
            sendText(*change);
          }
          break;
        case Kind::Key:
          if (event.down && rr3::engine::jni::textFieldOpen()) {
            using rr3::engine::jni::TextEdit;
            using rr3::platform::Key;
            auto edit = event.key == Key::Backspace ? std::optional(TextEdit::Erase)
                        : event.key == Key::Enter   ? std::optional(TextEdit::Done)
                        : event.key == Key::Escape  ? std::optional(TextEdit::Cancel)
                                                    : std::nullopt;
            if (edit) {
              if (auto change = rr3::engine::jni::editTextField(*edit)) sendText(*change);
            }
            break;  // keys typed into a field never reach the controls
          }
          if (rr3::engine::jni::textFieldOpen()) break;
          if (event.key == rr3::platform::Key::F11) {
            if (event.down) window->setFullscreen(!window->fullscreen());
          } else if (event.key == rr3::platform::Key::Escape) {
            step(event.down ? "onKeyPressed" : "onKeyReleased", {kAndroidBack});
          } else {
            controls.key(event.key, event.down);
          }
          break;
      }
    }
    control.frame(
        taps, shots, controls,
        [&step](bool down) { step(down ? "onKeyPressed" : "onKeyReleased", {kAndroidBack}); },
        [&sendText](rr3::engine::jni::TextEdit edit, const std::string& text) {
          if (auto change = rr3::engine::jni::editTextField(edit, text)) sendText(*change);
        });
    if (std::chrono::steady_clock::now() - lastUpload > kUploadEvery) {
      lastUpload = std::chrono::steady_clock::now();
      if (session.uploadSave() == rr3::saves::SaveSync::Upload::Stale) {
        window->ask("Real Racing 3",
                    "This career was played on another PC since this one started. The newer save "
                    "loads at the next start; progress made here from now on is not kept.",
                    {"OK"});
      }
    }
    {
      auto now = std::chrono::steady_clock::now();
      controls.frame(std::chrono::duration<double>(now - lastFrame).count());
      lastFrame = now;
    }
    for (auto [phase, x, y] : taps.due()) {
      if (phase == 0) {
        step("onTouchBeginJNI", {0}, {toGame(x, y).first, toGame(x, y).second});
      } else {
        step("onTouchEndJNI", {0, 1}, {toGame(x, y).first, toGame(x, y).second});
      }
    }
    using Clock = std::chrono::steady_clock;
    auto seconds = [](Clock::time_point from) { return std::chrono::duration<double>(Clock::now() - from).count(); };
    auto frameStart = Clock::now();
    auto t = frameStart;
    session.frameQueue();
    rate.part(0, seconds(t));
    t = Clock::now();
    step("onViewRenderJNI", {kLandscape, kRotation90});
    if (rr3::engine::jni::takeExitRequest()) close();
    if (auto on = rr3::engine::jni::takeTextInputChange()) window->textInput(*on);
    auto gameMs = seconds(t) * 1000.0;
    rate.part(1, seconds(t));
    session.present();
    shots.frame();
    t = Clock::now();
    window->swap();
    rate.part(2, seconds(t));
    records.frame(seconds(frameStart) * 1000.0, gameMs, seconds(t) * 1000.0);
    if (rate.second()) records.counts(log->warnings(), log->errors(), log->lastError());
    pacing.frame();
    rate.frame();
  }
}
#endif

}  // namespace

int main(int argc, char** argv) {
  std::span<char*> all(argv, static_cast<std::size_t>(argc));
  std::vector<std::string_view> args(all.begin(), all.end());
  if (args.size() == 2 && args[1] == "--version") {
    std::cout << "rr3-client " << RR3_VERSION << "\n";
    return 0;
  }
  for (std::size_t i = 1; i < args.size(); ++i) playArguments.emplace_back(args[i]);
  bool trace = std::erase(args, std::string_view("--trace")) > 0;
#ifdef RR3_WINDOW
  windowOptions.fullscreen = std::erase(args, std::string_view("--fullscreen")) > 0;
  for (auto [flag, target] : {std::pair{std::string_view("--width"), &windowOptions.width},
                              std::pair{std::string_view("--height"), &windowOptions.height}}) {
    auto at = std::find(args.begin(), args.end(), flag);
    if (at == args.end()) continue;
    if (at + 1 == args.end()) {
      std::cerr << kUsage;
      return 2;
    }
    auto text = *(at + 1);
    std::from_chars(text.data(), text.data() + text.size(), *target);
    args.erase(at, at + 2);
  }
  constexpr std::int32_t kSmallest = 640;
  windowOptions.width = std::max(windowOptions.width, kSmallest);
  windowOptions.height = std::max(windowOptions.height, kSmallest * 9 / 16);
#endif
  if (args.size() < 2 || args.size() > 3) {
    std::cerr << kUsage;
    return 2;
  }
  auto command = args[1];
  auto folder = args.size() == 3 ? std::filesystem::path(args[2]) : std::filesystem::path("game");
  if (command == "check-game") {
    return checkGame(folder);
  }
  if (command == "load-game") {
    return loadGame(folder);
  }
  if (command == "start-game") {
    startGame(folder, trace);
  }
#ifdef RR3_WINDOW
  if (command == "play") {
    play(folder, trace);
  }
#else
  if (command == "play") {
    std::cerr << "this client was built without its game window (see the README)\n";
    return 2;
  }
#endif
  std::cerr << kUsage;
  return 2;
}
