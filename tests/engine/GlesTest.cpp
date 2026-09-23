// Task 3, engine: the game's OpenGL ES calls reach the host's driver with their arguments.
#include <gtest/gtest.h>

#include <bit>
#include <map>
#include <vector>

#include "engine/FakeRegisters.h"
#include "engine/runtime/gles/Gles.h"
#include "platform/Memory.h"

namespace rr3::engine {
namespace {

std::vector<double> seen;  // what the host functions received, in order

void clearColor(float r, float g, float b, float a) { seen = {r, g, b, a}; }
void texImage(std::uint32_t target, std::int32_t level, std::int32_t internal, std::int32_t width,
              std::int32_t height, std::int32_t border, std::uint32_t format, std::uint32_t type,
              const void* pixels) {
  seen = {double(target), double(level),  double(internal),
          double(width),  double(height), double(border),
          double(format), double(type),   double(reinterpret_cast<std::uintptr_t>(pixels))};
}
void uniform4f(std::int32_t location, float x, float y, float z, float w) {
  seen = {double(location), x, y, z, w};
}
std::uint64_t isTexture(std::uint32_t texture) { return 0xABCDEF00U | (texture == 7 ? 1U : 0U); }

class Gles : public ::testing::Test {
 protected:
  void SetUp() override {
    hosts = {{"glClearColor", reinterpret_cast<void*>(&clearColor)},
             {"glTexImage2D", reinterpret_cast<void*>(&texImage)},
             {"glUniform4f", reinterpret_cast<void*>(&uniform4f)},
             {"glIsTexture", reinterpret_cast<void*>(&isTexture)},
             {"glDiscardFramebufferEXT", reinterpret_cast<void*>(&isTexture)}};
    gles::install(runtime, [this](const std::string& name) -> void* {
      auto found = hosts.find(name);
      return found == hosts.end() ? nullptr : found->second;
    });
  }
  void floats(std::initializer_list<float> values) {
    int i = 0;
    for (float v : values) r.vs.at(static_cast<std::size_t>(i++)) = std::bit_cast<std::uint32_t>(v);
  }
  std::unique_ptr<platform::Memory> memory = platform::memory();
  Runtime runtime{*memory};
  std::map<std::string, void*> hosts;
  FakeRegisters r;
};

TEST_F(Gles, FloatsGoInTheirOrder) {
  floats({0.25F, 0.5F, 0.75F, 1.0F});
  ASSERT_TRUE(runtime.invoke("glClearColor", r));
  EXPECT_EQ(seen, (std::vector<double>{0.25, 0.5, 0.75, 1.0}));
}

TEST_F(Gles, TheNinthIntegerComesFromTheGuestsStack) {
  r.arguments(0x0DE1, 0, 0x1908, 256, 128, 0, 0x1908, 0x1401);
  r.stack[0] = 0x12345678;
  ASSERT_TRUE(runtime.invoke("glTexImage2D", r));
  EXPECT_EQ(seen,
            (std::vector<double>{0x0DE1, 0, 0x1908, 256, 128, 0, 0x1908, 0x1401, 0x12345678}));
}

TEST_F(Gles, IntegersAndFloatsMix) {
  r.arguments(3);
  floats({1.5F, 2.5F, 3.5F, 4.5F});
  ASSERT_TRUE(runtime.invoke("glUniform4f", r));
  EXPECT_EQ(seen, (std::vector<double>{3, 1.5, 2.5, 3.5, 4.5}));
}

TEST_F(Gles, ABooleanIsItsByte) {
  r.arguments(7);
  runtime.invoke("glIsTexture", r);
  EXPECT_EQ(r.xs[0], 1U);
}

TEST_F(Gles, ExtensionsComeFromEglGetProcAddress) {
  r.arguments(reinterpret_cast<std::uint64_t>("glDiscardFramebufferEXT"));
  runtime.invoke("eglGetProcAddress", r);
  EXPECT_EQ(r.xs[0], runtime.resolve("EXT.glDiscardFramebufferEXT"));
  r.arguments(reinterpret_cast<std::uint64_t>("glMapBufferOES"));
  runtime.invoke("eglGetProcAddress", r);
  EXPECT_EQ(r.xs[0], 0U) << "the host has no glMapBufferOES here";
}

TEST_F(Gles, NoContextStopsTheGame) {
  ASSERT_TRUE(runtime.invoke("glFlush", r));
  EXPECT_NE(r.stopped.find("glFlush"), std::string::npos);
}

}  // namespace
}  // namespace rr3::engine
