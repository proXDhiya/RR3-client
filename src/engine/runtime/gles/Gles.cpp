#include <vector>
#include <string>
#include <mutex>
#include "engine/runtime/gles/Gles.h"

#include <array>
#include <atomic>
#include <cstring>
#include <map>
#include <memory>
#include <utility>

namespace rr3::engine::gles {
namespace {

// A function's shape: its integer arguments, its float arguments, what it answers.
//   v nothing, i a 32-bit integer (GLenum, GLint, GLuint), b a GLboolean, p a pointer
struct Shape {
  int integers;
  int floats;
  char result;
};

Shape shape(const char* kinds) {
  Shape s{0, 0, 'v'};
  const char* at = kinds;
  for (; *at != ':' && *at != '\0'; ++at) (*at == 'f' ? s.floats : s.integers) += 1;
  if (*at == ':') s.result = at[1];
  return s;
}

// OpenGL ES 2.0 (the Khronos API), then the extensions the game may ask eglGetProcAddress for
constexpr std::array<std::pair<const char*, const char*>, 142> kCore = {{
    {"glActiveTexture", "i"},
    {"glAttachShader", "ii"},
    {"glBindAttribLocation", "iii"},
    {"glBindBuffer", "ii"},
    {"glBindFramebuffer", "ii"},
    {"glBindRenderbuffer", "ii"},
    {"glBindTexture", "ii"},
    {"glBlendColor", "ffff"},
    {"glBlendEquation", "i"},
    {"glBlendEquationSeparate", "ii"},
    {"glBlendFunc", "ii"},
    {"glBlendFuncSeparate", "iiii"},
    {"glBufferData", "iiii"},
    {"glBufferSubData", "iiii"},
    {"glCheckFramebufferStatus", "i:i"},
    {"glClear", "i"},
    {"glClearColor", "ffff"},
    {"glClearDepthf", "f"},
    {"glClearStencil", "i"},
    {"glColorMask", "iiii"},
    {"glCompileShader", "i"},
    {"glCompressedTexImage2D", "iiiiiiii"},
    {"glCompressedTexSubImage2D", "iiiiiiiii"},
    {"glCopyTexImage2D", "iiiiiiii"},
    {"glCopyTexSubImage2D", "iiiiiiii"},
    {"glCreateProgram", ":i"},
    {"glCreateShader", "i:i"},
    {"glCullFace", "i"},
    {"glDeleteBuffers", "ii"},
    {"glDeleteFramebuffers", "ii"},
    {"glDeleteProgram", "i"},
    {"glDeleteRenderbuffers", "ii"},
    {"glDeleteShader", "i"},
    {"glDeleteTextures", "ii"},
    {"glDepthFunc", "i"},
    {"glDepthMask", "i"},
    {"glDepthRangef", "ff"},
    {"glDetachShader", "ii"},
    {"glDisable", "i"},
    {"glDisableVertexAttribArray", "i"},
    {"glDrawArrays", "iii"},
    {"glDrawElements", "iiii"},
    {"glEnable", "i"},
    {"glEnableVertexAttribArray", "i"},
    {"glFinish", ""},
    {"glFlush", ""},
    {"glFramebufferRenderbuffer", "iiii"},
    {"glFramebufferTexture2D", "iiiii"},
    {"glFrontFace", "i"},
    {"glGenBuffers", "ii"},
    {"glGenerateMipmap", "i"},
    {"glGenFramebuffers", "ii"},
    {"glGenRenderbuffers", "ii"},
    {"glGenTextures", "ii"},
    {"glGetActiveAttrib", "iiiiiii"},
    {"glGetActiveUniform", "iiiiiii"},
    {"glGetAttachedShaders", "iiii"},
    {"glGetAttribLocation", "ii:i"},
    {"glGetBooleanv", "ii"},
    {"glGetBufferParameteriv", "iii"},
    {"glGetError", ":i"},
    {"glGetFloatv", "ii"},
    {"glGetFramebufferAttachmentParameteriv", "iiii"},
    {"glGetIntegerv", "ii"},
    {"glGetProgramInfoLog", "iiii"},
    {"glGetProgramiv", "iii"},
    {"glGetRenderbufferParameteriv", "iii"},
    {"glGetShaderInfoLog", "iiii"},
    {"glGetShaderiv", "iii"},
    {"glGetShaderPrecisionFormat", "iiii"},
    {"glGetShaderSource", "iiii"},
    {"glGetString", "i:p"},
    {"glGetTexParameterfv", "iii"},
    {"glGetTexParameteriv", "iii"},
    {"glGetUniformfv", "iii"},
    {"glGetUniformiv", "iii"},
    {"glGetUniformLocation", "ii:i"},
    {"glGetVertexAttribfv", "iii"},
    {"glGetVertexAttribiv", "iii"},
    {"glGetVertexAttribPointerv", "iii"},
    {"glHint", "ii"},
    {"glIsBuffer", "i:b"},
    {"glIsEnabled", "i:b"},
    {"glIsFramebuffer", "i:b"},
    {"glIsProgram", "i:b"},
    {"glIsRenderbuffer", "i:b"},
    {"glIsShader", "i:b"},
    {"glIsTexture", "i:b"},
    {"glLineWidth", "f"},
    {"glLinkProgram", "i"},
    {"glPixelStorei", "ii"},
    {"glPolygonOffset", "ff"},
    {"glReadPixels", "iiiiiii"},
    {"glReleaseShaderCompiler", ""},
    {"glRenderbufferStorage", "iiii"},
    {"glSampleCoverage", "fi"},
    {"glScissor", "iiii"},
    {"glShaderBinary", "iiiii"},
    {"glShaderSource", "iiii"},
    {"glStencilFunc", "iii"},
    {"glStencilFuncSeparate", "iiii"},
    {"glStencilMask", "i"},
    {"glStencilMaskSeparate", "ii"},
    {"glStencilOp", "iii"},
    {"glStencilOpSeparate", "iiii"},
    {"glTexImage2D", "iiiiiiiii"},
    {"glTexParameterf", "iif"},
    {"glTexParameterfv", "iii"},
    {"glTexParameteri", "iii"},
    {"glTexParameteriv", "iii"},
    {"glTexSubImage2D", "iiiiiiiii"},
    {"glUniform1f", "if"},
    {"glUniform1fv", "iii"},
    {"glUniform1i", "ii"},
    {"glUniform1iv", "iii"},
    {"glUniform2f", "iff"},
    {"glUniform2fv", "iii"},
    {"glUniform2i", "iii"},
    {"glUniform2iv", "iii"},
    {"glUniform3f", "ifff"},
    {"glUniform3fv", "iii"},
    {"glUniform3i", "iiii"},
    {"glUniform3iv", "iii"},
    {"glUniform4f", "iffff"},
    {"glUniform4fv", "iii"},
    {"glUniform4i", "iiiii"},
    {"glUniform4iv", "iii"},
    {"glUniformMatrix2fv", "iiii"},
    {"glUniformMatrix3fv", "iiii"},
    {"glUniformMatrix4fv", "iiii"},
    {"glUseProgram", "i"},
    {"glValidateProgram", "i"},
    {"glVertexAttrib1f", "if"},
    {"glVertexAttrib1fv", "ii"},
    {"glVertexAttrib2f", "iff"},
    {"glVertexAttrib2fv", "ii"},
    {"glVertexAttrib3f", "ifff"},
    {"glVertexAttrib3fv", "ii"},
    {"glVertexAttrib4f", "iffff"},
    {"glVertexAttrib4fv", "ii"},
    {"glVertexAttribPointer", "iiiiii"},
    {"glViewport", "iiii"},
}};

constexpr std::array<std::pair<const char*, const char*>, 16> kExtensions = {{
    {"glDiscardFramebufferEXT", "iii"},
    {"glMapBufferOES", "ii:p"},
    {"glUnmapBufferOES", "i:b"},
    {"glGetBufferPointervOES", "iii"},
    {"glGenVertexArraysOES", "ii"},
    {"glBindVertexArrayOES", "i"},
    {"glDeleteVertexArraysOES", "ii"},
    {"glIsVertexArrayOES", "i:b"},
    {"glRenderbufferStorageMultisampleEXT", "iiiii"},
    {"glFramebufferTexture2DMultisampleEXT", "iiiiii"},
    {"glRenderbufferStorageMultisampleIMG", "iiiii"},
    {"glFramebufferTexture2DMultisampleIMG", "iiiiii"},
    {"glGetProgramBinaryOES", "iiiii"},
    {"glProgramBinaryOES", "iiii"},
    {"glInvalidateFramebuffer", "iii"},
    {"glDrawBuffers", "ii"},
}};

constexpr int kIntegerRegisters = 8;
constexpr int kMaxIntegers = 10;
constexpr int kMaxFloats = 4;

using Integers = std::array<std::uint64_t, kMaxIntegers>;
using Floats = std::array<float, kMaxFloats>;

template <std::size_t... I, std::size_t... F>
std::uint64_t callHost(void* function, const Integers& ints, const Floats& floats,
                       std::index_sequence<I...> /*integers*/,
                       std::index_sequence<F...> /*floats*/) {
  using Host = std::uint64_t (*)(decltype(I, std::uint64_t{})..., decltype(F, float{})...);
  return reinterpret_cast<Host>(function)(ints[I]..., floats[F]...);  // NOLINT
}

template <std::size_t N>
std::uint64_t withFloats(void* function, const Integers& ints, const Floats& floats, int count) {
  switch (count) {
    case 0:
      return callHost(function, ints, floats, std::make_index_sequence<N>{},
                      std::make_index_sequence<0>{});
    case 1:
      return callHost(function, ints, floats, std::make_index_sequence<N>{},
                      std::make_index_sequence<1>{});
    case 2:
      return callHost(function, ints, floats, std::make_index_sequence<N>{},
                      std::make_index_sequence<2>{});
    case 3:
      return callHost(function, ints, floats, std::make_index_sequence<N>{},
                      std::make_index_sequence<3>{});
    default:
      return callHost(function, ints, floats, std::make_index_sequence<N>{},
                      std::make_index_sequence<4>{});
  }
}

std::uint64_t dispatch(void* function, const Integers& ints, const Floats& floats, Shape s) {
  switch (s.integers) {
    case 0:
      return withFloats<0>(function, ints, floats, s.floats);
    case 1:
      return withFloats<1>(function, ints, floats, s.floats);
    case 2:
      return withFloats<2>(function, ints, floats, s.floats);
    case 3:
      return withFloats<3>(function, ints, floats, s.floats);
    case 4:
      return withFloats<4>(function, ints, floats, s.floats);
    case 5:
      return withFloats<5>(function, ints, floats, s.floats);
    case 6:
      return withFloats<6>(function, ints, floats, s.floats);
    case 7:
      return withFloats<7>(function, ints, floats, s.floats);
    case 8:
      return withFloats<8>(function, ints, floats, s.floats);
    case 9:
      return withFloats<9>(function, ints, floats, s.floats);
    default:
      return withFloats<10>(function, ints, floats, s.floats);
  }
}

// one GLES function: its shape and, once found, the host's function
struct Forward {
  std::string name;
  Shape shape;
  std::atomic<void*> host{nullptr};
};

HostFunction forwarder(const std::shared_ptr<Forward>& f, const ProcAddress& host) {
  return [f, host](Call& c) {
    void* function = f->host.load();
    if (function == nullptr) {
      function = host(f->name);
      if (function == nullptr) {
        c.stop("the game called " + f->name + " without an OpenGL ES context that has it");
        return;
      }
      f->host.store(function);
    }
    Integers ints{};
    Floats floats{};
    for (int i = 0; i < f->shape.integers; ++i) {
      if (i < kIntegerRegisters) {
        ints.at(static_cast<std::size_t>(i)) = c.u64(i);
      } else {
        auto slot = c.registers().sp() + static_cast<std::uint64_t>(i - kIntegerRegisters) * 8;
        // NOLINTNEXTLINE(performance-no-int-to-ptr): guest addresses are host addresses
        std::memcpy(&ints.at(static_cast<std::size_t>(i)), reinterpret_cast<const void*>(slot), 8);
      }
    }
    for (int i = 0; i < f->shape.floats; ++i) {
      floats.at(static_cast<std::size_t>(i)) = c.f(i);
    }
    auto result = dispatch(function, ints, floats, f->shape);
    if (f->shape.result == 'i')
      c.returns(result & 0xFFFFFFFFU);
    else if (f->shape.result == 'b')
      c.returns(result & 0xFFU);
    else if (f->shape.result == 'p')
      c.returns(result);
  };
}

}  // namespace

void install(Runtime& runtime, const ProcAddress& host, bool msaa) {
  for (const auto& [name, kinds] : kCore) {
    auto f = std::make_shared<Forward>();
    f->name = name;
    f->shape = shape(kinds);
    runtime.function(name, forwarder(f, host));
  }
  // glGetString as the reference answers it: only the extensions it stands behind (and the driver
  // has), vertex array objects always (ES 3 core); the version of the ES 2 context the game asked for
  runtime.function("glGetString", [host, msaa](Call& c) {
    static std::mutex lock;
    static std::map<std::uint32_t, std::string> answers;
    constexpr std::uint32_t kVersion = 0x1F02;
    constexpr std::uint32_t kExtensionsName = 0x1F03;
    static const std::vector<std::string> kWanted{
        "GL_OES_depth24", "GL_OES_depth_texture", "GL_OES_packed_depth_stencil", "GL_OES_element_index_uint",
        "GL_OES_rgb8_rgba8", "GL_OES_standard_derivatives", "GL_OES_texture_npot", "GL_OES_vertex_array_object",
        "GL_OES_texture_half_float", "GL_OES_texture_float", "GL_OES_texture_half_float_linear",
        "GL_OES_texture_float_linear", "GL_OES_compressed_ETC1_RGB8_texture", "GL_EXT_texture_filter_anisotropic",
        "GL_EXT_discard_framebuffer", "GL_EXT_texture_compression_s3tc", "GL_EXT_texture_compression_dxt1",
        "GL_EXT_blend_minmax", "GL_EXT_color_buffer_half_float", "GL_OES_fragment_precision_high",
        "GL_EXT_texture_format_BGRA8888", "GL_EXT_shader_texture_lod", "GL_KHR_texture_compression_astc_ldr",
        "GL_OES_texture_compression_astc"};
    auto name = c.u32(0);
    std::lock_guard guard(lock);
    auto found = answers.find(name);
    if (found == answers.end()) {
      using GetString = const char* (*)(std::uint32_t);
      auto get = reinterpret_cast<GetString>(host("glGetString"));
      const char* raw = get != nullptr ? get(name) : nullptr;
      if (raw == nullptr) return c.returns(std::uint64_t{0});
      std::string text = raw;
      if (name == kExtensionsName) {
        std::string offered;
        for (const auto& wanted : kWanted) {
          bool has = (" " + text + " ").find(" " + wanted + " ") != std::string::npos;
          if (has || wanted == "GL_OES_vertex_array_object") offered.append(offered.empty() ? "" : " ").append(wanted);
        }
        if (msaa) offered.append(offered.empty() ? "" : " ").append("GL_EXT_multisampled_render_to_texture");
        text = offered;
      } else if (name == kVersion) {
        text = "OpenGL ES 2.0 (" + text + ")";
      }
      found = answers.emplace(name, std::move(text)).first;
    }
    c.returns(found->second.c_str());
  });
  // extensions: a thunk of the runtime each, handed out by eglGetProcAddress
  auto extensions = std::make_shared<std::map<std::string, std::uintptr_t>>();
  for (const auto& [name, kinds] : kExtensions) {
    auto f = std::make_shared<Forward>();
    f->name = name;
    f->shape = shape(kinds);
    runtime.function(std::string("EXT.") + name, forwarder(f, host));
    (*extensions)[name] = runtime.resolve(std::string("EXT.") + name);
  }
  runtime.function("eglGetProcAddress", [extensions, host, msaa](Call& c) {
    std::string name = c.text(0) != nullptr ? c.text(0) : "";
    auto found = extensions->find(name);
    // an extension the host's driver has, through its thunk, or one the engine emulates; any other answers
    // NULL (not offered)
    bool emulated = msaa && name == "glFramebufferTexture2DMultisampleEXT";
    c.returns(found != extensions->end() && (emulated || host(name) != nullptr) ? found->second : 0);
  });
  // EGL is the client's own: the game asks only for its display and its strings
  runtime.function("eglGetDisplay", [](Call& c) { c.returns(std::uint64_t{1}); });
  runtime.function("eglQueryString", [](Call& c) {
    static const char* empty = "";
    c.returns(empty);
  });
}

}  // namespace rr3::engine::gles
