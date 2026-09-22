// Task 3, engine: the runtime's families, each called as the game calls them.
#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstring>
#include <thread>

#include "engine/runtime/Android.h"

namespace rr3::engine {
namespace {

class FakeRegisters final : public Registers {
 public:
  std::uint64_t x(int i) const override { return xs.at(static_cast<std::size_t>(i)); }
  void setX(int i, std::uint64_t value) override { xs.at(static_cast<std::size_t>(i)) = value; }
  std::uint64_t pc() const override { return 0; }
  std::uint64_t v(int i) const override { return vs.at(static_cast<std::size_t>(i)); }
  void setV(int i, std::uint64_t value) override { vs.at(static_cast<std::size_t>(i)) = value; }
  std::uint64_t sp() const override {
    return stackPointer != 0 ? stackPointer : reinterpret_cast<std::uint64_t>(stack.data());
  }
  void setSp(std::uint64_t value) override { stackPointer = value; }
  void stop(const std::string& reason) override { stopped = reason; }
  std::optional<std::uint64_t> callGuest(std::uintptr_t, std::span<const std::uint64_t>) override {
    return std::nullopt;
  }
  template <typename... T>
  void arguments(T... values) {
    std::size_t i = 0;
    ((xs.at(i++) = std::uint64_t(values)), ...);
  }
  std::array<std::uint64_t, 31> xs{};
  std::array<std::uint64_t, 32> vs{};
  std::array<std::uint64_t, 16> stack{};
  std::string stopped;
  std::uint64_t stackPointer = 0;
};

std::uint64_t at(const void* pointer) { return reinterpret_cast<std::uint64_t>(pointer); }

class RuntimeTest : public ::testing::Test {
 protected:
  std::unique_ptr<platform::Memory> memory = platform::memory();
  std::vector<std::string> logged;
  std::unique_ptr<platform::Files> files = platform::files();
  AndroidPaths paths{{std::filesystem::temp_directory_path() / "rr3-no-game",
                      std::filesystem::temp_directory_path() / "rr3-no-profile"}};
  std::unique_ptr<Runtime> runtime = androidRuntime(
      *memory, *files, paths, [this](int, const std::string& tag, const std::string& text) {
        logged.push_back(tag + ": " + text);
      });
  FakeRegisters r;
};

TEST_F(RuntimeTest, FormatsLikePrintf) {
  std::array<char, 128> out{};
  const char* format = "%s=%d %5.2f %x %c %05u %%";
  r.arguments(at(out.data()), out.size(), at(format), at("gold"), static_cast<std::uint32_t>(-42),
              0xBEEF, std::uint64_t{'Z'}, 7);
  r.vs[0] = std::bit_cast<std::uint64_t>(3.14);
  ASSERT_TRUE(runtime->invoke("snprintf", r));
  EXPECT_STREQ(out.data(), "gold=-42  3.14 beef Z 00007 %");
  EXPECT_EQ(r.xs[0], std::strlen(out.data()));
}

TEST_F(RuntimeTest, SnprintfCutsAtTheBufferAndAnswersTheFullLength) {
  std::array<char, 6> out{};
  r.arguments(at(out.data()), out.size(), at("%s"), at("a long text"));
  runtime->invoke("snprintf", r);
  EXPECT_STREQ(out.data(), "a lon");
  EXPECT_EQ(r.xs[0], 11U);
}

TEST_F(RuntimeTest, ArgumentsPastTheRegistersComeFromTheStack) {
  std::array<char, 64> out{};
  r.arguments(at(out.data()), out.size(), at("%d %d %d %d %d %d %d"), 1, 2, 3, 4, 5);
  r.stack[0] = 6;
  r.stack[1] = 7;
  runtime->invoke("snprintf", r);
  EXPECT_STREQ(out.data(), "1 2 3 4 5 6 7");
}

TEST_F(RuntimeTest, LogsGoToTheSink) {
  r.arguments(4, at("RR3"), at("level %d"), 12);
  runtime->invoke("__android_log_print", r);
  EXPECT_EQ(logged, std::vector<std::string>{"RR3: level 12"});
}

TEST_F(RuntimeTest, Utf8RoundTrip) {
  std::uint32_t point = 0;
  const char* euro = "\xE2\x82\xAC";
  r.arguments(at(&point), at(euro), 3, 0);
  runtime->invoke("mbrtowc", r);
  EXPECT_EQ(r.xs[0], 3U);
  EXPECT_EQ(point, 0x20ACU);

  std::array<char, 4> back{};
  r.arguments(at(back.data()), point, 0);
  runtime->invoke("wcrtomb", r);
  EXPECT_EQ(r.xs[0], 3U);
  EXPECT_EQ(std::memcmp(back.data(), euro, 3), 0);

  r.arguments(at(&point), at("\xC3"), 1, 0);
  runtime->invoke("mbrtowc", r);
  EXPECT_EQ(r.xs[0], static_cast<std::uint64_t>(-2)) << "an incomplete character";
}

TEST_F(RuntimeTest, RecursiveMutexesLockTwiceNormalOnesExcludeOthers) {
  std::array<std::uint32_t, 10> recursive{0x4000};  // Android's PTHREAD_RECURSIVE_MUTEX_INITIALIZER
  r.arguments(at(recursive.data()));
  runtime->invoke("pthread_mutex_lock", r);
  r.arguments(at(recursive.data()));
  runtime->invoke("pthread_mutex_trylock", r);
  EXPECT_EQ(r.xs[0], 0U);

  std::array<std::uint32_t, 10> normal{};
  r.arguments(at(normal.data()));
  runtime->invoke("pthread_mutex_lock", r);
  std::uint64_t other = 99;
  std::thread([&] {
    FakeRegisters theirs;
    theirs.arguments(at(normal.data()));
    runtime->invoke("pthread_mutex_trylock", theirs);
    other = theirs.xs[0];
  }).join();
  EXPECT_EQ(other, 16U) << "EBUSY";
}

TEST_F(RuntimeTest, FutexWaitTimesOutAndWakeWakes) {
  std::uint32_t word = 5;
  std::array<std::int64_t, 2> tenMs{0, 10'000'000};
  r.arguments(98, at(&word), 0x80, 5, at(tenMs.data()));  // FUTEX_WAIT | FUTEX_PRIVATE_FLAG
  runtime->invoke("syscall", r);
  EXPECT_EQ(r.xs[0], static_cast<std::uint64_t>(-1));
  EXPECT_EQ(errno, 110) << "ETIMEDOUT";

  r.arguments(98, at(&word), 0x80, 4, 0);
  runtime->invoke("syscall", r);
  EXPECT_EQ(errno, 11) << "EAGAIN: the word changed";

  std::thread waiter([&] {
    FakeRegisters theirs;
    theirs.arguments(98, at(&word), 0x80, 5, 0);
    runtime->invoke("syscall", theirs);
  });
  std::uint64_t woken = 0;
  for (int tries = 0; tries < 200 && woken == 0; ++tries) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    r.arguments(98, at(&word), 0x81, 1);  // FUTEX_WAKE | FUTEX_PRIVATE_FLAG
    runtime->invoke("syscall", r);
    woken = r.xs[0];
  }
  waiter.join();
  EXPECT_EQ(woken, 1U);
}

TEST_F(RuntimeTest, LongjmpPutsBackWhatSetjmpKept) {
  std::array<std::uint64_t, 32> buffer{};
  r.xs[19] = 1919;
  r.xs[30] = 0x3030;
  r.stackPointer = 0x5000;
  r.vs[8] = 88;
  r.arguments(at(buffer.data()));
  runtime->invoke("setjmp", r);
  EXPECT_EQ(r.xs[0], 0U);

  r.xs[19] = 0;
  r.xs[30] = 0;
  r.stackPointer = 0x9000;
  r.vs[8] = 0;
  r.arguments(at(buffer.data()), 0);
  runtime->invoke("longjmp", r);
  EXPECT_EQ(r.xs[0], 1U) << "longjmp(buffer, 0) answers 1";
  EXPECT_EQ(r.xs[19], 1919U);
  EXPECT_EQ(r.xs[30], 0x3030U);
  EXPECT_EQ(r.stackPointer, 0x5000U);
  EXPECT_EQ(r.vs[8], 88U);
}

TEST_F(RuntimeTest, SscanfReadsNumbersAndWords) {
  std::int32_t level = 0;
  double gold = 0;
  std::array<char, 16> name{};
  std::array<char, 16> rest{};
  r.arguments(at("lvl 12 gold 3.5 Driver x,y"), at("lvl %d gold %lf %15s %[^,]"), at(&level),
              at(&gold), at(name.data()), at(rest.data()));
  runtime->invoke("sscanf", r);
  EXPECT_EQ(r.xs[0], 4U);
  EXPECT_EQ(level, 12);
  EXPECT_DOUBLE_EQ(gold, 3.5);
  EXPECT_STREQ(name.data(), "Driver");
  EXPECT_STREQ(rest.data(), "x");

  r.arguments(at(""), at("%d"), at(&level));
  runtime->invoke("sscanf", r);
  EXPECT_EQ(r.xs[0], static_cast<std::uint64_t>(-1)) << "EOF before the first conversion";
}

TEST_F(RuntimeTest, AMissingImportStopsWithItsName) {
  auto thunk = runtime->resolve("glDrawNothing");
  EXPECT_NE(thunk, 0U);
  EXPECT_FALSE(runtime->invoke("glDrawNothing", r));
  EXPECT_EQ(runtime->resolve("glDrawNothing"), thunk) << "one thunk per name";
  EXPECT_NE(runtime->resolve("__stack_chk_guard"), 0U);
}

}  // namespace
}  // namespace rr3::engine
