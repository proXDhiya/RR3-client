// The game's framebuffers on a desktop GL ES 3 driver, as the reference has them:
//  - GL_EXT_multisampled_render_to_texture on ES 3 core (MSAA): the game attaches a texture with
//    glFramebufferTexture2DMultisampleEXT; a hidden multisampled framebuffer takes the drawing while the
//    game's is bound, and is resolved into the texture when the game moves on, as a phone GPU does.
//  - Render scale: the game's "framebuffer 0" (the screen) is an off-screen picture at a scaled size; at
//    each present it goes to the window through AMD FidelityFX Super Resolution 1 (EASU, then RCAS) below
//    1, or a filtered downsample above 1 (supersampling).
#pragma once

#include <memory>
#include <string>
#include <utility>

#include "engine/runtime/Runtime.h"
#include "engine/runtime/gles/Gles.h"

namespace rr3::engine::gles {

// RR3_UPSCALE: off, ultra, quality, balanced, performance, ss15, ss2, or a scale from 0.34 to 2.0
double renderScale(const std::string& setting);
// the size the game draws at for a window of this size (never under 960 x 540, never over 4096)
std::pair<int, int> gameSize(int windowWidth, int windowHeight, double scale);

class Frames {
 public:
  virtual ~Frames() = default;
  // the game's picture to the window (resolve, scale); before each swap
  virtual void present() = 0;
  // a new window size; the size the game draws at now
  virtual std::pair<int, int> resize(int width, int height) = 0;
  virtual std::pair<int, int> gameSize() const = 0;
  virtual std::string describe() const = 0;
};

// msaa: offer the multisampled render to texture (RR3_MSAA=0: off)
std::shared_ptr<Frames> installFrames(Runtime& runtime, const ProcAddress& host, int width, int height,
                                      double scale, bool msaa);

}  // namespace rr3::engine::gles
