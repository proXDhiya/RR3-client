// OpenGL ES 2.0 and the extensions the game asks for, forwarded to the host's driver. A GLES
// function takes integers (enums, sizes, pointers) and floats; ARM64 and x86-64 both pass each
// kind in its own registers, in order, so one forwarder per shape calls the host's function.
#pragma once

#include <functional>
#include <string>

#include "engine/runtime/Runtime.h"

namespace rr3::engine::gles {

// The host's function of this name, from the current OpenGL ES context; null when there is none.
using ProcAddress = std::function<void*(const std::string& name)>;

// msaa: offer GL_EXT_multisampled_render_to_texture, emulated on ES 3 core (Frames.h)
void install(Runtime& runtime, const ProcAddress& host, bool msaa = true);

}  // namespace rr3::engine::gles
