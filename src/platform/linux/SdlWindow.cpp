// The window on SDL2, with an OpenGL ES 3 context through the system's EGL.
#include <SDL.h>

#include <algorithm>
#include <map>
#include <optional>

#include "platform/Window.h"

namespace rr3::platform {
namespace {

constexpr int kEsMajor = 3;
constexpr int kEsMinor = 0;

Key keyOf(SDL_Keycode code) {
  switch (code) {
    case SDLK_UP: return Key::Up;
    case SDLK_DOWN: return Key::Down;
    case SDLK_LEFT: return Key::Left;
    case SDLK_RIGHT: return Key::Right;
    case SDLK_w: return Key::W;
    case SDLK_a: return Key::A;
    case SDLK_s: return Key::S;
    case SDLK_d: return Key::D;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return Key::Enter;
    case SDLK_BACKSPACE: return Key::Backspace;
    case SDLK_SPACE: return Key::Space;
    case SDLK_TAB: return Key::Tab;
    case SDLK_p: return Key::P;
    case SDLK_q: return Key::Q;
    case SDLK_e: return Key::E;
    case SDLK_ESCAPE: return Key::Escape;
    case SDLK_F11: return Key::F11;
    default: return Key::None;
  }
}

constexpr float kAxisFull = 32767.0F;

std::optional<PadButton> padButtonOf(std::uint8_t button) {
  switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return PadButton::A;
    case SDL_CONTROLLER_BUTTON_B: return PadButton::B;
    case SDL_CONTROLLER_BUTTON_X: return PadButton::X;
    case SDL_CONTROLLER_BUTTON_Y: return PadButton::Y;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return PadButton::LeftShoulder;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return PadButton::RightShoulder;
    case SDL_CONTROLLER_BUTTON_BACK: return PadButton::Back;
    case SDL_CONTROLLER_BUTTON_START: return PadButton::Start;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return PadButton::DpadLeft;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return PadButton::DpadRight;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return PadButton::DpadUp;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return PadButton::DpadDown;
    default: return std::nullopt;
  }
}

std::optional<PadAxis> padAxisOf(std::uint8_t axis) {
  switch (axis) {
    case SDL_CONTROLLER_AXIS_LEFTX: return PadAxis::LeftX;
    case SDL_CONTROLLER_AXIS_LEFTY: return PadAxis::LeftY;
    case SDL_CONTROLLER_AXIS_RIGHTX: return PadAxis::RightX;
    case SDL_CONTROLLER_AXIS_RIGHTY: return PadAxis::RightY;
    case SDL_CONTROLLER_AXIS_TRIGGERLEFT: return PadAxis::LeftTrigger;
    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: return PadAxis::RightTrigger;
    default: return std::nullopt;
  }
}

constexpr int kMinimumWidth = 960;
constexpr int kMinimumHeight = 540;

class SdlWindow final : public Window {
 public:
  SdlWindow(SDL_Window* window, SDL_GLContext context) : window_(window), context_(context) {}
  ~SdlWindow() override {
    for (auto& [id, pad] : pads_) SDL_GameControllerClose(pad);
    SDL_GL_DeleteContext(context_);
    SDL_DestroyWindow(window_);
    SDL_Quit();
  }
  SdlWindow(const SdlWindow&) = delete;
  SdlWindow& operator=(const SdlWindow&) = delete;

  void vsync(bool on) override { SDL_GL_SetSwapInterval(on ? 1 : 0); }
  void setFullscreen(bool on) override {
    SDL_SetWindowFullscreen(window_, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
  }
  bool fullscreen() const override {
    return (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP;
  }
  void setTitle(const std::string& title) override { SDL_SetWindowTitle(window_, title.c_str()); }
  void textInput(bool on) override {
    if (on) {
      SDL_StartTextInput();
    } else {
      SDL_StopTextInput();
    }
  }

  void* glFunction(const std::string& name) override { return SDL_GL_GetProcAddress(name.c_str()); }
  void swap() override { SDL_GL_SwapWindow(window_); }
  int ask(const std::string& title, const std::string& text,
          const std::vector<std::string>& buttons) override {
    std::vector<SDL_MessageBoxButtonData> data(buttons.size());
    for (std::size_t i = 0; i < buttons.size(); ++i) {
      data[i].flags = i == 0 ? static_cast<Uint32>(SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT) : 0U;
      data[i].buttonid = static_cast<int>(i);
      data[i].text = buttons[i].c_str();
    }
    SDL_MessageBoxData box{SDL_MESSAGEBOX_INFORMATION,    window_,     title.c_str(), text.c_str(),
                           static_cast<int>(data.size()), data.data(), nullptr};
    int hit = -1;
    return SDL_ShowMessageBox(&box, &hit) == 0 ? hit : -1;
  }
  std::int32_t width() const override {
    int w = 0;
    SDL_GL_GetDrawableSize(window_, &w, nullptr);
    return w;
  }
  std::int32_t height() const override {
    int h = 0;
    SDL_GL_GetDrawableSize(window_, nullptr, &h);
    return h;
  }

  std::vector<WindowEvent> events() override {
    std::vector<WindowEvent> out;
    SDL_Event e;
    while (SDL_PollEvent(&e) != 0) {
      switch (e.type) {
        case SDL_QUIT:
          out.push_back({WindowEvent::Kind::Quit});
          break;
        case SDL_MOUSEBUTTONDOWN:
          if (e.button.button == SDL_BUTTON_LEFT) {
            out.push_back({WindowEvent::Kind::Press, float(e.button.x), float(e.button.y)});
          }
          break;
        case SDL_MOUSEMOTION:
          if ((e.motion.state & SDL_BUTTON_LMASK) != 0) {
            out.push_back({WindowEvent::Kind::Move, float(e.motion.x), float(e.motion.y)});
          }
          break;
        case SDL_MOUSEBUTTONUP:
          if (e.button.button == SDL_BUTTON_LEFT) {
            out.push_back({WindowEvent::Kind::Release, float(e.button.x), float(e.button.y)});
          }
          break;
        case SDL_CONTROLLERDEVICEADDED:
          if (auto* pad = SDL_GameControllerOpen(e.cdevice.which); pad != nullptr) {
            WindowEvent added{WindowEvent::Kind::PadAdded};
            added.pad = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad));
            const char* name = SDL_GameControllerName(pad);
            added.text = name != nullptr ? name : "Gamepad";
            pads_[added.pad] = pad;
            out.push_back(added);
          }
          break;
        case SDL_CONTROLLERDEVICEREMOVED:
          if (auto found = pads_.find(e.cdevice.which); found != pads_.end()) {
            SDL_GameControllerClose(found->second);
            pads_.erase(found);
            WindowEvent removed{WindowEvent::Kind::PadRemoved};
            removed.pad = e.cdevice.which;
            out.push_back(removed);
          }
          break;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
          if (auto button = padButtonOf(e.cbutton.button)) {
            WindowEvent pressed{WindowEvent::Kind::PadButton};
            pressed.pad = e.cbutton.which;
            pressed.button = *button;
            pressed.down = e.type == SDL_CONTROLLERBUTTONDOWN;
            out.push_back(pressed);
          }
          break;
        case SDL_CONTROLLERAXISMOTION:
          if (auto axis = padAxisOf(e.caxis.axis)) {
            WindowEvent moved{WindowEvent::Kind::PadAxis};
            moved.pad = e.caxis.which;
            moved.axis = *axis;
            moved.value = std::clamp(static_cast<float>(e.caxis.value) / kAxisFull, -1.0F, 1.0F);
            out.push_back(moved);
          }
          break;
        case SDL_TEXTINPUT: {
          WindowEvent typed{WindowEvent::Kind::Text};
          typed.text = e.text.text;
          out.push_back(typed);
          break;
        }
        case SDL_KEYDOWN:
        case SDL_KEYUP: {
          if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_v && (e.key.keysym.mod & KMOD_CTRL) != 0 &&
              SDL_IsTextInputActive() == SDL_TRUE) {
            WindowEvent pasted{WindowEvent::Kind::Text};
            if (char* clip = SDL_GetClipboardText(); clip != nullptr) {
              pasted.text = clip;
              SDL_free(clip);
            }
            out.push_back(pasted);
            break;
          }
          // Backspace repeats while held in a text field, as on a phone's keyboard
          if (e.key.repeat != 0 && !(SDL_IsTextInputActive() == SDL_TRUE && e.key.keysym.sym == SDLK_BACKSPACE)) break;
          WindowEvent key{WindowEvent::Kind::Key};
          key.key = keyOf(e.key.keysym.sym);
          key.down = e.type == SDL_KEYDOWN;
          if (key.key != Key::None) out.push_back(key);
          break;
        }
        case SDL_WINDOWEVENT:
          if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
            WindowEvent resize{WindowEvent::Kind::Resize};
            resize.width = width();
            resize.height = height();
            out.push_back(resize);
          }
          break;
        default:
          break;
      }
    }
    return out;
  }

 private:
  std::map<SDL_JoystickID, SDL_GameController*> pads_;
  SDL_Window* window_;
  SDL_GLContext context_;
};

}  // namespace

std::unique_ptr<Window> openWindow(const std::string& title, std::int32_t width,
                                   std::int32_t height, std::string& error) {
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER) != 0) {
    error = SDL_GetError();
    return nullptr;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, kEsMajor);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, kEsMinor);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);   // NOLINT(cppcoreguidelines-avoid-magic-numbers)
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);  // NOLINT(cppcoreguidelines-avoid-magic-numbers)
  auto* window =
      SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height,
                       SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  if (window == nullptr) {
    error = SDL_GetError();
    SDL_Quit();
    return nullptr;
  }
  // smaller, the game's menus fall apart (and some of them crash)
  SDL_SetWindowMinimumSize(window, kMinimumWidth, kMinimumHeight);
  SDL_StopTextInput();  // on only while a text field of the game is open
  auto* context = SDL_GL_CreateContext(window);
  if (context == nullptr) {
    error = SDL_GetError();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return nullptr;
  }
  SDL_GL_SetSwapInterval(0);  // the frame cap paces the game (vsync is a setting)
  return std::make_unique<SdlWindow>(window, context);
}

}  // namespace rr3::platform
