// Task 3, engine: loading an ARM64 library and running its code on the host.
#include <gtest/gtest.h>

#include <cstring>
#include <fstream>
#include <iterator>

#include "engine/application/LoadGame.h"
#include "engine/cpu/Cpu.h"
#include "engine/loader/Elf.h"

namespace rr3::engine {
namespace {

std::vector<std::uint8_t> sample() {
  std::ifstream file(RR3_SAMPLE_LIBRARY, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// svc 1 doubles x0: the host side of the library's import host_double
class Host final : public SvcHandler {
 public:
  void svc(std::uint32_t number, Registers& registers) override {
    calls.push_back(number);
    if (number == 1) {
      registers.setX(0, registers.x(0) * 2);
    }
  }
  std::vector<std::uint32_t> calls;
};

class Engine : public ::testing::Test {
 protected:
  void SetUp() override {
    thunk = memory->allocate(memory->pageSize());
    std::uint32_t code[] = {svcInstruction(1), kRetInstruction};
    std::memcpy(reinterpret_cast<void*>(thunk), code, sizeof(code));  // NOLINT
    memory->protect(thunk, memory->pageSize(), platform::Access::ReadExecute);
    stackSize = std::size_t{256} * 1024;
    stack = memory->allocate(stackSize);
  }
  void TearDown() override {
    memory->release(thunk, memory->pageSize());
    memory->release(stack, stackSize);
  }
  LoadedLibrary load() {
    LoadError error;
    auto library = ElfLoader(*memory).load(
        sample(), [this](const std::string& name) { return name == "host_double" ? thunk : 0; },
        error);
    EXPECT_TRUE(library.has_value()) << error.reason;
    return library.value_or(LoadedLibrary{});
  }
  std::optional<std::uint64_t> call(Cpu& cpu, const LoadedLibrary& library, const std::string& name,
                                    std::initializer_list<std::uint64_t> arguments = {}) {
    std::vector<std::uint64_t> values(arguments);
    return cpu.call(library.exports.at(name), values, stack + stackSize);
  }

  std::unique_ptr<platform::Memory> memory = platform::memory();
  std::uintptr_t thunk = 0;
  std::uintptr_t stack = 0;
  std::size_t stackSize = 0;
};

TEST_F(Engine, LoadsALibraryAndListsItsExports) {
  auto library = load();
  EXPECT_NE(library.base, 0U);
  for (const char* name : {"add", "double_plus_one", "next_count", "hello"}) {
    EXPECT_EQ(library.exports.count(name), 1U) << name;
  }
  EXPECT_TRUE(library.unresolved.empty());
}

TEST_F(Engine, NamesTheImportsNobodyHas) {
  LoadError error;
  auto library = ElfLoader(*memory).load(sample(), [](const std::string&) { return 0; }, error);
  ASSERT_TRUE(library.has_value()) << error.reason;
  EXPECT_EQ(library->unresolved, std::vector<std::string>{"host_double"});
}

TEST_F(Engine, RunsGuestCode) {
  auto library = load();
  Host host;
  auto cpu = dynarmicCpu(host, *memory);

  EXPECT_EQ(call(*cpu, library, "add", {2, 40}), 42U);
  // past the eighth argument, on the stack: 1*1 + 2*2 + ... + 10*10
  EXPECT_EQ(call(*cpu, library, "weigh", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10}), 385U);
  EXPECT_EQ(call(*cpu, library, "next_count"), 42U);
  EXPECT_EQ(call(*cpu, library, "next_count"), 43U);
  auto text = call(*cpu, library, "hello");
  ASSERT_TRUE(text.has_value());
  EXPECT_STREQ(reinterpret_cast<const char*>(*text), "hello from the guest");  // NOLINT
}

TEST_F(Engine, ImportsCallTheHost) {
  auto library = load();
  Host host;
  auto cpu = dynarmicCpu(host, *memory);

  EXPECT_EQ(call(*cpu, library, "double_plus_one", {20}), 41U);
  EXPECT_EQ(host.calls, std::vector<std::uint32_t>{1});
}

TEST_F(Engine, ANullPointerStopsTheCallWithItsAddress) {
  auto library = load();
  Host host;
  auto cpu = dynarmicCpu(host, *memory);

  EXPECT_FALSE(call(*cpu, library, "read_null").has_value());
  EXPECT_NE(cpu->error().find("read of address 0"), std::string::npos) << cpu->error();
  EXPECT_EQ(call(*cpu, library, "add", {1, 1}), 2U) << "the CPU runs again after an error";
}

TEST_F(Engine, RefusesWhatIsNotAnArm64Library) {
  LoadError error;
  ElfLoader loader(*memory);
  auto resolve = [](const std::string&) { return std::uintptr_t{0}; };
  EXPECT_FALSE(loader.load({}, resolve, error).has_value());
  EXPECT_EQ(error.reason, "not a 64-bit little-endian ELF file");

  auto x86 = sample();
  x86[0x12] = 62;  // EM_X86_64
  EXPECT_FALSE(loader.load(x86, resolve, error).has_value());
  EXPECT_EQ(error.reason, "not an ARM64 shared library");

  auto cut = sample();
  for (std::size_t size = 0; size < cut.size(); size += cut.size() / 40) {
    std::vector<std::uint8_t> part(cut.begin(), cut.begin() + static_cast<std::ptrdiff_t>(size));
    auto library = loader.load(part, resolve, error);
    if (library.has_value()) {
      memory->release(library->base, library->size);
    }
  }
}

TEST_F(Engine, LoadsALibraryWithTheRuntimeProvidingItsImports) {
  LibrarySource source = [](const std::string& name) -> std::optional<std::vector<std::uint8_t>> {
    if (name == "sample.so") {
      return sample();
    }
    return std::nullopt;
  };
  auto game = LoadGame(*memory, source, [this](const std::string& symbol) {
                return symbol == "host_double" ? thunk : std::uintptr_t{0};
              }).run("sample.so");

  EXPECT_TRUE(game.errors.empty());
  EXPECT_EQ(game.order, std::vector<std::string>{"sample.so"});
  EXPECT_TRUE(game.libraries.at("sample.so").unresolved.empty());
  EXPECT_TRUE(neededLibraries(sample()).empty());
  EXPECT_TRUE(neededLibraries({}).empty());
}

TEST_F(Engine, ALibraryTheApkHasNotIsLeftToTheRuntime) {
  LibrarySource none = [](const std::string&) {
    return std::optional<std::vector<std::uint8_t>>{};
  };
  auto game = LoadGame(*memory, none, [](const std::string&) {
                return std::uintptr_t{0};
              }).run("libRealRacing3.so");
  EXPECT_TRUE(game.order.empty());
  EXPECT_TRUE(game.errors.empty());
}

}  // namespace
}  // namespace rr3::engine
