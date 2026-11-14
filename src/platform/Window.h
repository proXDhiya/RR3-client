// The game's window: an OpenGL ES 3 context the game draws into, and what the player does in it.
// Positions are window pixels, from the top left.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace rr3::platform {

// the keys the game uses, whatever the system calls them
enum class Key : std::uint8_t {
  None, Up, Down, Left, Right, W, A, S, D, Enter, Backspace, Space, Tab, P, Q, E, Escape, F11
};

// a gamepad's buttons and axes, by their place on an Xbox-style pad
enum class PadButton : std::uint8_t {
  A, B, X, Y, LeftShoulder, RightShoulder, Back, Start, DpadLeft, DpadRight, DpadUp, DpadDown
};
enum class PadAxis : std::uint8_t { LeftX, LeftY, RightX, RightY, LeftTrigger, RightTrigger };

struct WindowEvent {
  enum class Kind : std::uint8_t {
    Quit, Press, Move, Release, Key, Resize, Text, PadAdded, PadRemoved, PadButton, PadAxis
  };
  Kind kind = Kind::Quit;
  float x = 0;
  float y = 0;
  Key key = Key::None;   // Kind::Key: the key (repeats are not sent)
  bool down = false;     // Kind::Key: pressed or released
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::string text = {};  // Kind::Text: typed or pasted (Ctrl+V) text, UTF-8; PadAdded: the pad's name
  std::int32_t pad = 0;   // Pad*: the gamepad, the same number from its PadAdded to its PadRemoved
  PadButton button = PadButton::A;  // PadButton (pressed or released: down)
  PadAxis axis = PadAxis::LeftX;    // PadAxis: the stick or trigger, value -1..1 (triggers 0..1)
  float value = 0;
};

class Window {
 public:
  virtual ~Window() = default;
  // the host's OpenGL ES function of this name, or null
  virtual void* glFunction(const std::string& name) = 0;
  // wait for the screen's refresh at each swap (on), or swap at once (off)
  virtual void vsync(bool on) = 0;
  // the whole screen (on) or a window (off); fullscreen() tells which
  virtual void setFullscreen(bool on) = 0;
  virtual bool fullscreen() const = 0;
  virtual void setTitle(const std::string& title) = 0;
  // typed text arrives as Kind::Text events while on (a text field of the game is open)
  virtual void textInput(bool on) = 0;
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
