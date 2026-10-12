// The game's window: an OpenGL ES 3 context the game draws into, and what the player does in it.
// Positions are window pixels, from the top left.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace rr3::platform {

struct WindowEvent {
  enum class Kind : std::uint8_t { Quit, Press, Move, Release, Key, Resize };
  Kind kind = Kind::Quit;
  float x = 0;
  float y = 0;
  std::int32_t key = 0;  // Kind::Key: the key's code
  bool down = false;     // Kind::Key: pressed or released
  std::int32_t width = 0;
  std::int32_t height = 0;
};

class Window {
 public:
  virtual ~Window() = default;
  // the host's OpenGL ES function of this name, or null
  virtual void* glFunction(const std::string& name) = 0;
  // wait for the screen's refresh at each swap (on), or swap at once (off)
  virtual void vsync(bool on) = 0;
  virtual void swap() = 0;
  virtual std::vector<WindowEvent> events() = 0;
  virtual std::int32_t width() const = 0;
  virtual std::int32_t height() const = 0;
  // a message box over the window: the index of the button chosen, or -1 when closed
  virtual int ask(const std::string& title, const std::string& text,
                  const std::vector<std::string>& buttons) = 0;
};

// A window of this size with its context current on the calling thread, or null with the reason.
std::unique_ptr<Window> openWindow(const std::string& title, std::int32_t width,
                                   std::int32_t height, std::string& error);

}  // namespace rr3::platform
