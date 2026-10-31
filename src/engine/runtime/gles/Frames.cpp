// The upscaling passes are AMD FidelityFX Super Resolution 1 (EASU and RCAS), after ffx_fsr1.h:
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved. MIT licence: permission is
// granted, free of charge, to deal in the software without restriction, provided the copyright notice
// and this permission notice are included; it is provided "as is", without warranty of any kind.
#include "engine/runtime/gles/Frames.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace rr3::engine::gles {
namespace {

using GLuint = std::uint32_t;
using GLint = std::int32_t;
using GLenum = std::uint32_t;

constexpr GLenum kFramebuffer = 0x8D40, kRead = 0x8CA8, kDraw = 0x8CA9, kColor0 = 0x8CE0, kRenderbuffer = 0x8D41;
constexpr GLenum kTexture2d = 0x0DE1, kScissor = 0x0C11;
constexpr int kMinW = 960, kMinH = 540, kMaxSide = 4096;

const char* const kVert = R"(#version 300 es
out vec2 uv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

// EASU: from 12 taps around the pixel, the local edge direction and length, then a Lanczos-2 like
// kernel stretched along the edge, clamped to the four nearest pixels (no ringing)
const char* const kEasu = R"(#version 300 es
precision highp float;
uniform sampler2D src;
uniform vec4 con;
out vec4 color;
ivec2 last;
vec3 tap(ivec2 p) { return texelFetch(src, clamp(p, ivec2(0), last), 0).rgb; }
float luma(vec3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }
void setf(inout vec2 dir, inout float len, float w, float lA, float lB, float lC, float lD, float lE) {
    float dc = lD - lC, cb = lC - lB;
    float lenX = max(abs(dc), abs(cb));
    lenX = lenX > 0.0 ? 1.0 / lenX : 0.0;
    float dirX = lD - lB;
    dir.x += dirX * w;
    lenX = clamp(abs(dirX) * lenX, 0.0, 1.0);
    len += lenX * lenX * w;
    float ec = lE - lC, ca = lC - lA;
    float lenY = max(abs(ec), abs(ca));
    lenY = lenY > 0.0 ? 1.0 / lenY : 0.0;
    float dirY = lE - lA;
    dir.y += dirY * w;
    lenY = clamp(abs(dirY) * lenY, 0.0, 1.0);
    len += lenY * lenY * w;
}
void tapf(inout vec3 aC, inout float aW, vec2 off, vec2 dir, vec2 len, float lob, float clp, vec3 c) {
    vec2 v = vec2(off.x * dir.x + off.y * dir.y, off.x * -dir.y + off.y * dir.x) * len;
    float d2 = min(v.x * v.x + v.y * v.y, clp);
    float wB = 2.0 / 5.0 * d2 - 1.0;
    float wA = lob * d2 - 1.0;
    wB *= wB;
    wA *= wA;
    wB = 25.0 / 16.0 * wB - (25.0 / 16.0 - 1.0);
    float w = wB * wA;
    aC += c * w;
    aW += w;
}
void main() {
    last = textureSize(src, 0) - 1;
    vec2 pp = floor(gl_FragCoord.xy) * con.xy + con.zw;
    vec2 fp = floor(pp);
    pp -= fp;
    ivec2 f0 = ivec2(fp);
    vec3 bC = tap(f0 + ivec2(0, -1)), cC = tap(f0 + ivec2(1, -1));
    vec3 eC = tap(f0 + ivec2(-1, 0)), fC = tap(f0), gC = tap(f0 + ivec2(1, 0)), hC = tap(f0 + ivec2(2, 0));
    vec3 iC = tap(f0 + ivec2(-1, 1)), jC = tap(f0 + ivec2(0, 1)), kC = tap(f0 + ivec2(1, 1)), lC = tap(f0 + ivec2(2, 1));
    vec3 nC = tap(f0 + ivec2(0, 2)), oC = tap(f0 + ivec2(1, 2));
    float bL = luma(bC), cL = luma(cC), eL = luma(eC), fL = luma(fC), gL = luma(gC), hL = luma(hC);
    float iL = luma(iC), jL = luma(jC), kL = luma(kC), lL = luma(lC), nL = luma(nC), oL = luma(oC);
    vec2 dir = vec2(0.0);
    float len = 0.0;
    setf(dir, len, (1.0 - pp.x) * (1.0 - pp.y), bL, eL, fL, gL, jL);
    setf(dir, len, pp.x * (1.0 - pp.y), cL, fL, gL, hL, kL);
    setf(dir, len, (1.0 - pp.x) * pp.y, fL, iL, jL, kL, nL);
    setf(dir, len, pp.x * pp.y, gL, jL, kL, lL, oL);
    vec2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < 1.0 / 32768.0;
    dirR = zro ? 1.0 : inversesqrt(dirR);
    dir.x = zro ? 1.0 : dir.x;
    dir *= dirR;
    len = len * 0.5;
    len *= len;
    float stretch = (dir.x * dir.x + dir.y * dir.y) / max(abs(dir.x), abs(dir.y));
    vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = 1.0 / lob;
    vec3 min4 = min(min(fC, gC), min(jC, kC));
    vec3 max4 = max(max(fC, gC), max(jC, kC));
    vec3 aC = vec3(0.0);
    float aW = 0.0;
    tapf(aC, aW, vec2(0.0, -1.0) - pp, dir, len2, lob, clp, bC);
    tapf(aC, aW, vec2(1.0, -1.0) - pp, dir, len2, lob, clp, cC);
    tapf(aC, aW, vec2(-1.0, 1.0) - pp, dir, len2, lob, clp, iC);
    tapf(aC, aW, vec2(0.0, 1.0) - pp, dir, len2, lob, clp, jC);
    tapf(aC, aW, vec2(0.0, 0.0) - pp, dir, len2, lob, clp, fC);
    tapf(aC, aW, vec2(-1.0, 0.0) - pp, dir, len2, lob, clp, eC);
    tapf(aC, aW, vec2(1.0, 1.0) - pp, dir, len2, lob, clp, kC);
    tapf(aC, aW, vec2(2.0, 1.0) - pp, dir, len2, lob, clp, lC);
    tapf(aC, aW, vec2(2.0, 0.0) - pp, dir, len2, lob, clp, hC);
    tapf(aC, aW, vec2(1.0, 0.0) - pp, dir, len2, lob, clp, gC);
    tapf(aC, aW, vec2(1.0, 2.0) - pp, dir, len2, lob, clp, oC);
    tapf(aC, aW, vec2(0.0, 2.0) - pp, dir, len2, lob, clp, nC);
    color = vec4(min(max4, max(min4, aC / aW)), 1.0);
}
)";

// supersampling: each window pixel averages its footprint in the larger picture (3 x 3 bilinear taps)
const char* const kDown = R"(#version 300 es
precision highp float;
uniform sampler2D src;
uniform vec2 ratio;
out vec4 color;
void main() {
    vec2 size = vec2(textureSize(src, 0));
    vec2 c = floor(gl_FragCoord.xy) * ratio + 0.5 * ratio;
    vec4 sum = vec4(0.0);
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            vec2 p = c + (vec2(float(i), float(j)) - 1.0) / 3.0 * ratio;
            sum += texture(src, p / size);
        }
    color = vec4(sum.rgb / 9.0, 1.0);
}
)";

// RCAS: sharpen within the local contrast so nothing clips or rings
const char* const kRcas = R"(#version 300 es
precision highp float;
uniform sampler2D src;
uniform float sharpness;
out vec4 color;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 last = textureSize(src, 0) - 1;
    vec3 b = texelFetch(src, clamp(p + ivec2(0, 1), ivec2(0), last), 0).rgb;
    vec3 d = texelFetch(src, clamp(p + ivec2(-1, 0), ivec2(0), last), 0).rgb;
    vec3 e = texelFetch(src, p, 0).rgb;
    vec3 f = texelFetch(src, clamp(p + ivec2(1, 0), ivec2(0), last), 0).rgb;
    vec3 h = texelFetch(src, clamp(p + ivec2(0, -1), ivec2(0), last), 0).rgb;
    vec3 mn4 = min(min(b, d), min(f, h));
    vec3 mx4 = max(max(b, d), max(f, h));
    vec3 hitMin = min(mn4, e) / (4.0 * mx4 + 1e-5);
    vec3 hitMax = (1.0 - max(mx4, e)) / (4.0 * mn4 - 4.0 - 1e-5);
    vec3 lobeRGB = max(-hitMin, hitMax);
    float lobe = max(-0.1875, min(max(lobeRGB.r, max(lobeRGB.g, lobeRGB.b)), 0.0)) * sharpness;
    color = vec4((lobe * (b + d + f + h) + e) / (4.0 * lobe + 1.0), 1.0);
}
)";

// the host GL functions the layer uses
struct Gl {
  void (*BindFramebuffer)(GLenum, GLuint);
  void (*FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
  void (*DeleteFramebuffers)(GLint, const GLuint*);
  void (*GenFramebuffers)(GLint, GLuint*);
  void (*GenRenderbuffers)(GLint, GLuint*);
  void (*DeleteRenderbuffers)(GLint, const GLuint*);
  void (*BindRenderbuffer)(GLenum, GLuint);
  void (*RenderbufferStorageMultisample)(GLenum, GLint, GLenum, GLint, GLint);
  void (*RenderbufferStorage)(GLenum, GLenum, GLint, GLint);
  void (*FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
  void (*GetFramebufferAttachmentParameteriv)(GLenum, GLenum, GLenum, GLint*);
  void (*BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLuint, GLenum);
  void (*GetIntegerv)(GLenum, GLint*);
  void (*GetBooleanv)(GLenum, unsigned char*);
  void (*GetTexLevelParameteriv)(GLenum, GLint, GLenum, GLint*);
  void (*BindTexture)(GLenum, GLuint);
  void (*GenTextures)(GLint, GLuint*);
  void (*DeleteTextures)(GLint, const GLuint*);
  void (*TexImage2D)(GLenum, GLint, GLint, GLint, GLint, GLint, GLenum, GLenum, const void*);
  void (*TexParameteri)(GLenum, GLenum, GLint);
  unsigned char (*IsEnabled)(GLenum);
  void (*Enable)(GLenum);
  void (*Disable)(GLenum);
  GLenum (*CheckFramebufferStatus)(GLenum);
  GLuint (*CreateShader)(GLenum);
  void (*ShaderSource)(GLuint, GLint, const char* const*, const GLint*);
  void (*CompileShader)(GLuint);
  void (*GetShaderiv)(GLuint, GLenum, GLint*);
  GLuint (*CreateProgram)();
  void (*AttachShader)(GLuint, GLuint);
  void (*LinkProgram)(GLuint);
  void (*GetProgramiv)(GLuint, GLenum, GLint*);
  void (*UseProgram)(GLuint);
  GLint (*GetUniformLocation)(GLuint, const char*);
  void (*Uniform1i)(GLint, GLint);
  void (*Uniform1f)(GLint, float);
  void (*Uniform2f)(GLint, float, float);
  void (*Uniform4f)(GLint, float, float, float, float);
  void (*GenVertexArrays)(GLint, GLuint*);
  void (*BindVertexArray)(GLuint);
  void (*BindBuffer)(GLenum, GLuint);
  void (*BindSampler)(GLuint, GLuint);
  void (*ActiveTexture)(GLenum);
  void (*Viewport)(GLint, GLint, GLint, GLint);
  void (*ColorMask)(unsigned char, unsigned char, unsigned char, unsigned char);
  void (*DrawArrays)(GLenum, GLint, GLint);

  bool load(const ProcAddress& host) {
    bool ok = true;
    auto get = [&host, &ok](auto& f, const char* name) {
      f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(host(name));
      ok = ok && f != nullptr;
    };
    get(BindFramebuffer, "glBindFramebuffer");
    get(FramebufferTexture2D, "glFramebufferTexture2D");
    get(DeleteFramebuffers, "glDeleteFramebuffers");
    get(GenFramebuffers, "glGenFramebuffers");
    get(GenRenderbuffers, "glGenRenderbuffers");
    get(DeleteRenderbuffers, "glDeleteRenderbuffers");
    get(BindRenderbuffer, "glBindRenderbuffer");
    get(RenderbufferStorageMultisample, "glRenderbufferStorageMultisample");
    get(RenderbufferStorage, "glRenderbufferStorage");
    get(FramebufferRenderbuffer, "glFramebufferRenderbuffer");
    get(GetFramebufferAttachmentParameteriv, "glGetFramebufferAttachmentParameteriv");
    get(BlitFramebuffer, "glBlitFramebuffer");
    get(GetIntegerv, "glGetIntegerv");
    get(GetBooleanv, "glGetBooleanv");
    get(GetTexLevelParameteriv, "glGetTexLevelParameteriv");
    get(BindTexture, "glBindTexture");
    get(GenTextures, "glGenTextures");
    get(DeleteTextures, "glDeleteTextures");
    get(TexImage2D, "glTexImage2D");
    get(TexParameteri, "glTexParameteri");
    get(IsEnabled, "glIsEnabled");
    get(Enable, "glEnable");
    get(Disable, "glDisable");
    get(CheckFramebufferStatus, "glCheckFramebufferStatus");
    get(CreateShader, "glCreateShader");
    get(ShaderSource, "glShaderSource");
    get(CompileShader, "glCompileShader");
    get(GetShaderiv, "glGetShaderiv");
    get(CreateProgram, "glCreateProgram");
    get(AttachShader, "glAttachShader");
    get(LinkProgram, "glLinkProgram");
    get(GetProgramiv, "glGetProgramiv");
    get(UseProgram, "glUseProgram");
    get(GetUniformLocation, "glGetUniformLocation");
    get(Uniform1i, "glUniform1i");
    get(Uniform1f, "glUniform1f");
    get(Uniform2f, "glUniform2f");
    get(Uniform4f, "glUniform4f");
    get(GenVertexArrays, "glGenVertexArrays");
    get(BindVertexArray, "glBindVertexArray");
    get(BindBuffer, "glBindBuffer");
    get(BindSampler, "glBindSampler");
    get(ActiveTexture, "glActiveTexture");
    get(Viewport, "glViewport");
    get(ColorMask, "glColorMask");
    get(DrawArrays, "glDrawArrays");
    return ok;
  }
  GLint integer(GLenum name) const {
    GLint v = 0;
    GetIntegerv(name, &v);
    return v;
  }
};

class Layer final : public Frames {
 public:
  Layer(Gl gl, int width, int height, double scale) : gl_(gl), scale_(scale) {
    if (std::abs(scale_ - 1.0) > 1e-3) {
      easu_ = program(kEasu);
      down_ = program(kDown);
      rcas_ = program(kRcas);
      gl_.GenVertexArrays(1, &vao_);
    }
    resize(width, height);
  }

  // ---- the game's framebuffer calls
  void bindFramebuffer(GLenum target, GLuint fb) {
    std::lock_guard guard(lock_);
    auto back = back_.find(fb);
    if (back != back_.end()) fb = back->second;
    if (fb != current_) resolve();
    current_ = fb;
    auto found = ms_.find(fb);
    gl_.BindFramebuffer(target, found != ms_.end() ? found->second.m : (fb == 0 ? virtual0_ : fb));
    if (found != ms_.end()) dirty_ = true;
  }

  void framebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level) {
    std::lock_guard guard(lock_);
    if (ms_.contains(current_) && attachment == kColor0) {  // an ordinary texture again: no MSAA
      drop(current_, false);
      gl_.BindFramebuffer(kFramebuffer, current_);
    }
    gl_.FramebufferTexture2D(target, attachment, textarget, texture, level);
  }

  void framebufferTexture2DMultisample(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level,
                                       GLint samples) {
    if (current_ == 0 || attachment != kColor0 || samples <= 1 || texture == 0) {
      framebufferTexture2D(target, attachment, textarget, texture, level);
      return;
    }
    std::lock_guard guard(lock_);
    auto fb = current_;
    auto old = ms_.find(fb);
    if (old != ms_.end() && old->second.texture == texture && old->second.level == level &&
        old->second.samples == samples) {  // attached again (the game does): nothing to do
      gl_.BindFramebuffer(kFramebuffer, old->second.m);
      return;
    }
    gl_.BindFramebuffer(kFramebuffer, fb);
    gl_.FramebufferTexture2D(kFramebuffer, attachment, textarget, texture, level);
    // the texture's size and format
    auto previous = static_cast<GLuint>(gl_.integer(0x8069));
    gl_.BindTexture(kTexture2d, texture);
    GLint w = 0;
    GLint h = 0;
    GLint format = 0;
    gl_.GetTexLevelParameteriv(textarget, level, 0x1000, &w);
    gl_.GetTexLevelParameteriv(textarget, level, 0x1001, &h);
    gl_.GetTexLevelParameteriv(textarget, level, 0x1003, &format);
    gl_.BindTexture(kTexture2d, previous);
    if (format == 0x1908 || format == 0) format = 0x8058;  // RGBA -> RGBA8
    if (format == 0x1907) format = 0x8051;                  // RGB -> RGB8
    if (w == 0) w = width_;
    if (h == 0) h = height_;
    GLuint m = 0;
    GLuint rb = 0;
    gl_.GenFramebuffers(1, &m);
    gl_.GenRenderbuffers(1, &rb);
    auto previousRb = static_cast<GLuint>(gl_.integer(0x8CA7));
    gl_.BindRenderbuffer(kRenderbuffer, rb);
    gl_.RenderbufferStorageMultisample(kRenderbuffer, samples, static_cast<GLenum>(format), w, h);
    gl_.BindRenderbuffer(kRenderbuffer, previousRb);
    if (old != ms_.end()) drop(fb, false);
    auto keep = depthOf(fb);  // depth and stencil the game attached go with the drawing
    std::vector<std::pair<GLenum, GLuint>> none;
    for (const auto& [a, name] : keep) none.emplace_back(a, 0);
    attach(fb, none);
    gl_.BindFramebuffer(kFramebuffer, m);
    gl_.FramebufferRenderbuffer(kFramebuffer, kColor0, kRenderbuffer, rb);
    attach(m, keep);
    ms_[fb] = {m, rb, w, h, texture, level, samples};
    back_[m] = fb;
    dirty_ = true;
  }

  void deleteFramebuffers(GLint n, const GLuint* ids) {
    std::lock_guard guard(lock_);
    for (GLint i = 0; i < n; ++i) {
      if (ids[i] == current_) current_ = 0;  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
      drop(ids[i], true);                    // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    if (n > 0) gl_.DeleteFramebuffers(n, ids);
  }

  // ---- Frames
  void present() override {
    std::lock_guard guard(lock_);
    if (ms_.contains(current_)) resolve();
    if (fbo_ == 0) return;
    // the game's GL state, kept
    auto framebuffer = static_cast<GLuint>(gl_.integer(0x8CA6));
    auto readFramebuffer = static_cast<GLuint>(gl_.integer(0x8CAA));
    auto program = static_cast<GLuint>(gl_.integer(0x8B8D));
    auto activeTexture = static_cast<GLenum>(gl_.integer(0x84E0));
    auto vertexArray = static_cast<GLuint>(gl_.integer(0x85B5));
    auto arrayBuffer = static_cast<GLuint>(gl_.integer(0x8894));
    auto sampler = static_cast<GLuint>(gl_.integer(0x8919));
    std::array<GLint, 4> viewport{};
    gl_.GetIntegerv(0x0BA2, viewport.data());
    std::array<unsigned char, 4> mask{};
    gl_.GetBooleanv(0x0C23, mask.data());
    constexpr std::array<GLenum, 6> kCaps{0x0BE2, 0x0B71, kScissor, 0x0B44, 0x0B90, 0x8C89};
    std::array<bool, kCaps.size()> enabled{};
    for (std::size_t i = 0; i < kCaps.size(); ++i) {
      enabled.at(i) = gl_.IsEnabled(kCaps.at(i)) != 0;
      gl_.Disable(kCaps.at(i));
    }
    gl_.ActiveTexture(0x84C0);
    auto texture0 = static_cast<GLuint>(gl_.integer(0x8069));
    gl_.ColorMask(1, 1, 1, 1);
    gl_.BindSampler(0, 0);
    gl_.BindVertexArray(vao_);
    if (scale_ > 1.0) {  // supersampling: filtered down into the window
      gl_.BindFramebuffer(kFramebuffer, 0);
      gl_.Viewport(0, 0, width_, height_);
      gl_.UseProgram(down_);
      gl_.BindTexture(kTexture2d, texture_);
      gl_.Uniform1i(gl_.GetUniformLocation(down_, "src"), 0);
      gl_.Uniform2f(gl_.GetUniformLocation(down_, "ratio"), static_cast<float>(gameW_) / static_cast<float>(width_),
                    static_cast<float>(gameH_) / static_cast<float>(height_));
      gl_.DrawArrays(0x0004, 0, 3);
    } else {  // 1. enlarge along the edges into a window-sized picture, 2. sharpen into the window
      gl_.BindFramebuffer(kFramebuffer, midFbo_);
      gl_.Viewport(0, 0, width_, height_);
      gl_.UseProgram(easu_);
      gl_.BindTexture(kTexture2d, texture_);
      gl_.Uniform1i(gl_.GetUniformLocation(easu_, "src"), 0);
      auto sx = static_cast<float>(gameW_) / static_cast<float>(width_);
      auto sy = static_cast<float>(gameH_) / static_cast<float>(height_);
      gl_.Uniform4f(gl_.GetUniformLocation(easu_, "con"), sx, sy, 0.5F * sx - 0.5F, 0.5F * sy - 0.5F);
      gl_.DrawArrays(0x0004, 0, 3);
      gl_.BindFramebuffer(kFramebuffer, 0);
      gl_.UseProgram(rcas_);
      gl_.BindTexture(kTexture2d, midTexture_);
      gl_.Uniform1i(gl_.GetUniformLocation(rcas_, "src"), 0);
      gl_.Uniform1f(gl_.GetUniformLocation(rcas_, "sharpness"), kSharpness);
      gl_.DrawArrays(0x0004, 0, 3);
    }
    gl_.BindTexture(kTexture2d, texture0);
    gl_.ActiveTexture(activeTexture);
    gl_.BindSampler(0, sampler);
    gl_.BindVertexArray(vertexArray);
    gl_.BindBuffer(0x8892, arrayBuffer);
    gl_.UseProgram(program);
    gl_.Viewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    gl_.ColorMask(mask[0], mask[1], mask[2], mask[3]);
    for (std::size_t i = 0; i < kCaps.size(); ++i) {
      if (enabled.at(i)) gl_.Enable(kCaps.at(i));
    }
    gl_.BindFramebuffer(kDraw, framebuffer);
    gl_.BindFramebuffer(kRead, readFramebuffer);
  }

  std::pair<int, int> resize(int width, int height) override {
    std::lock_guard guard(lock_);
    width_ = width;
    height_ = height;
    std::tie(gameW_, gameH_) = engine::gles::gameSize(width, height, scale_);
    if (easu_ == 0) return {gameW_, gameH_};
    free();
    std::tie(fbo_, texture_, depth_) = target(gameW_, gameH_, true);
    std::tie(midFbo_, midTexture_, std::ignore) = target(scale_ < 1.0 ? width : 1, scale_ < 1.0 ? height : 1, false);
    virtual0_ = fbo_;
    auto found = ms_.find(current_);
    gl_.BindFramebuffer(kFramebuffer, found != ms_.end() ? found->second.m : (current_ == 0 ? virtual0_ : current_));
    return {gameW_, gameH_};
  }

  std::pair<int, int> gameSize() const override { return {gameW_, gameH_}; }

  std::string describe() const override {
    if (easu_ == 0) return "native size";
    return "the game draws " + std::to_string(gameW_) + "x" + std::to_string(gameH_) + ", the window is " +
           std::to_string(width_) + "x" + std::to_string(height_) +
           (scale_ > 1.0 ? " (supersampling)" : " (AMD FSR 1: EASU + RCAS)");
  }

 private:
  struct Multisampled {
    GLuint m, rb;
    GLint w, h;
    GLuint texture;
    GLint level, samples;
  };
  static constexpr float kSharpness = 0.870551F;  // FSR's 0.2 stops: 2^-0.2

  Gl gl_;
  double scale_;
  std::mutex lock_;
  int width_ = 0, height_ = 0, gameW_ = 0, gameH_ = 0;
  GLuint easu_ = 0, down_ = 0, rcas_ = 0, vao_ = 0;
  GLuint fbo_ = 0, texture_ = 0, depth_ = 0, midFbo_ = 0, midTexture_ = 0;
  GLuint virtual0_ = 0;  // the framebuffer the game's "0" really is
  GLuint current_ = 0;   // the framebuffer the game believes is bound
  bool dirty_ = false;
  std::map<GLuint, Multisampled> ms_;
  std::map<GLuint, GLuint> back_;

  GLuint program(const char* fragment) {
    auto shader = [this](GLenum kind, const char* source) {
      auto s = gl_.CreateShader(kind);
      gl_.ShaderSource(s, 1, &source, nullptr);
      gl_.CompileShader(s);
      GLint ok = 0;
      gl_.GetShaderiv(s, 0x8B81, &ok);
      if (ok == 0) throw std::runtime_error("an upscaling shader did not compile");
      return s;
    };
    auto p = gl_.CreateProgram();
    gl_.AttachShader(p, shader(0x8B31, kVert));
    gl_.AttachShader(p, shader(0x8B30, fragment));
    gl_.LinkProgram(p);
    GLint ok = 0;
    gl_.GetProgramiv(p, 0x8B82, &ok);
    if (ok == 0) throw std::runtime_error("an upscaling program did not link");
    return p;
  }

  std::tuple<GLuint, GLuint, GLuint> target(int w, int h, bool depth) {
    GLuint texture = 0;
    gl_.GenTextures(1, &texture);
    gl_.BindTexture(kTexture2d, texture);
    gl_.TexImage2D(kTexture2d, 0, 0x8058, w, h, 0, 0x1908, 0x1401, nullptr);
    for (auto [name, value] : {std::pair{0x2801U, 0x2601}, {0x2800U, 0x2601}, {0x2802U, 0x812F}, {0x2803U, 0x812F}}) {
      gl_.TexParameteri(kTexture2d, name, value);
    }
    GLuint fbo = 0;
    gl_.GenFramebuffers(1, &fbo);
    gl_.BindFramebuffer(kFramebuffer, fbo);
    gl_.FramebufferTexture2D(kFramebuffer, kColor0, kTexture2d, texture, 0);
    GLuint rb = 0;
    if (depth) {
      gl_.GenRenderbuffers(1, &rb);
      gl_.BindRenderbuffer(kRenderbuffer, rb);
      gl_.RenderbufferStorage(kRenderbuffer, 0x88F0, w, h);  // DEPTH24_STENCIL8
      gl_.FramebufferRenderbuffer(kFramebuffer, 0x821A, kRenderbuffer, rb);
    }
    if (gl_.CheckFramebufferStatus(kFramebuffer) != 0x8CD5) throw std::runtime_error("an upscaling framebuffer is incomplete");
    return {fbo, texture, rb};
  }

  void free() {
    for (GLuint* fbo : {&fbo_, &midFbo_}) {
      if (*fbo != 0) gl_.DeleteFramebuffers(1, fbo);
      *fbo = 0;
    }
    for (GLuint* texture : {&texture_, &midTexture_}) {
      if (*texture != 0) gl_.DeleteTextures(1, texture);
      *texture = 0;
    }
    if (depth_ != 0) gl_.DeleteRenderbuffers(1, &depth_);
    depth_ = 0;
  }

  void resolve() {
    auto found = ms_.find(current_);
    if (found == ms_.end() || !dirty_) return;
    const auto& f = found->second;
    gl_.BindFramebuffer(kRead, f.m);
    gl_.BindFramebuffer(kDraw, current_);
    bool scissor = gl_.IsEnabled(kScissor) != 0;  // the resolve is whole
    if (scissor) gl_.Disable(kScissor);
    gl_.BlitFramebuffer(0, 0, f.w, f.h, 0, 0, f.w, f.h, 0x4000, 0x2600);
    if (scissor) gl_.Enable(kScissor);
    gl_.BindFramebuffer(kFramebuffer, f.m);
    dirty_ = false;
  }

  std::vector<std::pair<GLenum, GLuint>> depthOf(GLuint fb) {
    std::vector<std::pair<GLenum, GLuint>> out;
    gl_.BindFramebuffer(kFramebuffer, fb);
    for (GLenum a : {0x8D00U, 0x8D20U}) {  // DEPTH, STENCIL
      GLint type = 0;
      gl_.GetFramebufferAttachmentParameteriv(kFramebuffer, a, 0x8CD0, &type);
      if (type == static_cast<GLint>(kRenderbuffer)) {
        GLint name = 0;
        gl_.GetFramebufferAttachmentParameteriv(kFramebuffer, a, 0x8CD1, &name);
        out.emplace_back(a, static_cast<GLuint>(name));
      }
    }
    return out;
  }

  void attach(GLuint fb, const std::vector<std::pair<GLenum, GLuint>>& renderbuffers) {
    gl_.BindFramebuffer(kFramebuffer, fb);
    for (const auto& [a, name] : renderbuffers) gl_.FramebufferRenderbuffer(kFramebuffer, a, kRenderbuffer, name);
  }

  void drop(GLuint fb, bool deleted) {
    auto found = ms_.find(fb);
    if (found == ms_.end()) return;
    auto f = found->second;
    ms_.erase(found);
    if (!deleted) attach(fb, depthOf(f.m));
    back_.erase(f.m);
    gl_.DeleteFramebuffers(1, &f.m);
    gl_.DeleteRenderbuffers(1, &f.rb);
  }
};

}  // namespace

double renderScale(const std::string& setting) {
  static const std::map<std::string, double> kModes{{"ultra", 0.77},  {"quality", 0.67}, {"balanced", 0.59},
                                                    {"performance", 0.5}, {"ss15", 1.5}, {"ss2", 2.0}};
  if (setting.empty() || setting == "off") return 1.0;
  auto found = kModes.find(setting);
  if (found != kModes.end()) return found->second;
  try {
    return std::clamp(std::stod(setting), 0.34, 2.0);
  } catch (...) {
    return 1.0;
  }
}

std::pair<int, int> gameSize(int w, int h, double scale) {
  if (std::abs(scale - 1.0) <= 1e-3) return {w, h};
  double s = scale;
  if (scale > 1.0) {
    s = std::min({scale, static_cast<double>(kMaxSide) / std::max(1, w), static_cast<double>(kMaxSide) / std::max(1, h)});
  } else {
    // never under 960 x 540: the game crashes loading its menus on a smaller screen
    s = std::max(scale, std::min(1.0, std::max(static_cast<double>(kMinW) / std::max(1, w),
                                               static_cast<double>(kMinH) / std::max(1, h))));
  }
  return {std::max(1, static_cast<int>(std::lround(w * s))), std::max(1, static_cast<int>(std::lround(h * s)))};
}

std::shared_ptr<Frames> installFrames(Runtime& runtime, const ProcAddress& host, int width, int height, double scale,
                                      bool msaa) {
  Gl gl{};
  if (!gl.load(host)) return nullptr;
  std::shared_ptr<Layer> layer;
  try {
    layer = std::make_shared<Layer>(gl, width, height, scale);
  } catch (const std::runtime_error&) {
    layer = std::make_shared<Layer>(gl, width, height, 1.0);  // no upscaling rather than no game
  }
  runtime.function("glBindFramebuffer", [layer](Call& c) { layer->bindFramebuffer(c.u32(0), c.u32(1)); });
  runtime.function("glFramebufferTexture2D", [layer](Call& c) {
    layer->framebufferTexture2D(c.u32(0), c.u32(1), c.u32(2), c.u32(3), c.i32(4));
  });
  runtime.function("glDeleteFramebuffers", [layer](Call& c) { layer->deleteFramebuffers(c.i32(0), c.pointer<GLuint>(1)); });
  if (msaa) {
    runtime.function("EXT.glFramebufferTexture2DMultisampleEXT", [layer](Call& c) {
      layer->framebufferTexture2DMultisample(c.u32(0), c.u32(1), c.u32(2), c.u32(3), c.i32(4), c.i32(5));
    });
  }
  return layer;
}

}  // namespace rr3::engine::gles
