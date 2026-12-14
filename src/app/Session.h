// One run of the game: the player's game folder, a profile, the engine with its runtime and Java
// side, the libraries loaded and the activity started. Commands of the program build on it.
#pragma once

#include <deque>
#include <mutex>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/application/StartGame.h"
#include "engine/jni/Java.h"
#include "engine/jni/Jni.h"
#include "engine/runtime/AndroidPaths.h"
#include "engine/runtime/gles/Frames.h"
#include "engine/runtime/Runtime.h"
#include "gamefiles/infrastructure/FolderGame.h"
#include "bridge/ServerBridge.h"
#include "platform/Process.h"
#include "saves/application/SaveSync.h"
#include "offline/OfflineServer.h"
#include "platform/Files.h"
#include "platform/Memory.h"

namespace rr3::app {

class Session {
 public:
  // trace: every import the game calls, on the error output
  Session(const std::filesystem::path& gameFolder, bool trace);
  ~Session();
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;

  // false with the reason when the game data is incomplete
  bool ready(std::string& why) const;
  // the engine's GL functions, from the window once it exists
  void graphics(const std::function<void*(const std::string&)>& procAddress);
  // load the libraries and start the activity: onCreate, onStart, onResume
  bool start();
  // a native method of the activity, with integer and float arguments; empty when it returned
  std::string activity(const std::string& name, std::vector<std::uint64_t> integers = {},
                       const std::vector<float>& floats = {});

  // everything the UI thread has queued, in rounds (without a window: after the start)
  std::size_t drainQueue();
  // a native method of the game's ControllerManager (keyboard and gamepads), as activity()
  std::string controllers(const std::string& name, std::vector<std::uint64_t> integers = {},
                          const std::vector<float>& floats = {});
  // a report of the stop in the logs folder (reason, library + offset, missing calls, the last
  // game log lines); its file
  std::filesystem::path crashReport(const std::string& reason);
  // the progress to the server (nothing without one): while playing and at close
  saves::SaveSync::Upload uploadSave();
  // a Java string for a native's arguments
  std::uint64_t javaString(const std::string& text);
  // the UI thread's work, between two frames: at most the frame budget
  std::size_t frameQueue();
  // the window's size: the game's size follows (scaled by the render scale)
  void screen(int width, int height);
  std::pair<int, int> gameSize() const;
  // the game's picture to the window, before each swap
  void present();
  // how the game's dialogs are shown to the player
  void asker(engine::jni::Vm::Ask ask);

  const engine::StartReport& report() const { return report_; }

  static constexpr std::chrono::microseconds kQueueBudget{6000};  // 6 ms a frame
  static constexpr int kQueueRounds = 50;

 private:
  void keepOldProgress(bool existed);
  std::pair<std::string, std::vector<std::uint8_t>> driver() const;
  std::filesystem::path folder_;
  gamefiles::FolderGame game_;
  std::optional<std::string> version_;
  std::unique_ptr<platform::FileLock> lock_;  // first: held for the whole session
  std::unique_ptr<platform::Memory> memory_;
  std::unique_ptr<platform::Files> files_;
  std::filesystem::path profile_;
  std::unique_ptr<engine::AndroidPaths> paths_;
  std::unique_ptr<engine::Runtime> runtime_;
  std::unique_ptr<engine::jni::Vm> java_;
  std::unique_ptr<engine::jni::Jni> jni_;
  std::unique_ptr<engine::StartGame> start_;
  std::function<void*(const std::string&)> procAddress_;
  std::shared_ptr<engine::gles::Frames> frames_;
  int screenWidth_ = 0;
  int screenHeight_ = 0;
  std::shared_ptr<offline::OfflineServer> offline_;
  std::optional<bridge::ServerSettings> server_;
  std::shared_ptr<bridge::TokenSource> tokens_;
  std::shared_ptr<bridge::ServerBridge> bridge_;
  std::unique_ptr<saves::SaveSync> saves_;  // the window's GL, once it exists
  static void report(const std::string& name, const std::string& stopped);

  engine::StartReport report_;
  std::uint64_t activity_ = 0;
  std::uint64_t controllers_ = 0;
  static constexpr std::size_t kRecentLines = 200;
  std::mutex recentLock_;
  std::deque<std::string> recent_;
  void remember(const std::string& line);
  static std::string quality();
  // the career's server and its sign-in from the keyring, renewed once; nothing when signed out
  void connectServer(const std::string& career);
  std::string native(const std::string& className, std::uint64_t self, const std::string& name,
                     std::vector<std::uint64_t> integers, const std::vector<float>& floats);
};

}  // namespace rr3::app
