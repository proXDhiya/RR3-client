// The dynamic linker as the game sees it: dlopen, dlsym, dladdr, dlerror, dl_iterate_phdr. The
// game's own libraries answer from their exports; a system library (libGLESv2.so, libOpenSLES.so)
// answers from the runtime, and NULL for what the runtime does not provide, so the game falls back.
#include <array>
#include <cstring>
#include <memory>
#include <mutex>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

constexpr std::uint64_t kGameHandle = 0x100;  // game library n: kGameHandle + 16 n
constexpr std::uint64_t kSystemHandle = 0x10000;
constexpr std::uint64_t kHandleStep = 16;
constexpr std::size_t kPhdrInfoSize = 64;  // struct dl_phdr_info of Android on ARM64
constexpr std::size_t kPhoff = 0x20;
constexpr std::size_t kPhnum = 0x38;

struct State {
  std::vector<GameLibrary> libraries;
  std::string error;
  std::mutex lock;
};

const GameLibrary* byHandle(const State& s, std::uint64_t handle) {
  if (handle < kGameHandle || handle >= kSystemHandle ||
      (handle - kGameHandle) % kHandleStep != 0) {
    return nullptr;
  }
  auto index = (handle - kGameHandle) / kHandleStep;
  return index < s.libraries.size() ? &s.libraries[index] : nullptr;
}

}  // namespace

void installDynamic(Runtime& runtime, std::vector<GameLibrary> libraries) {
  auto state = std::make_shared<State>();
  state->libraries = std::move(libraries);
  Runtime* r = &runtime;
  runtime.function("dlopen", [state](Call& c) {
    std::string path = c.text(0) != nullptr ? c.text(0) : "";
    auto name = path.substr(path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
    for (std::size_t i = 0; i < state->libraries.size(); ++i) {
      if (state->libraries[i].name == name) {
        c.returns(kGameHandle + i * kHandleStep);
        return;
      }
    }
    c.returns(kSystemHandle);  // a system library: the runtime is all of them
  });
  runtime.function("dlclose", [](Call& c) { c.returns(std::uint64_t{0}); });
  runtime.function("dlsym", [state, r](Call& c) {
    std::string symbol = c.text(1) != nullptr ? c.text(1) : "";
    if (const auto* library = byHandle(*state, c.u64(0))) {
      auto found = library->exports.find(symbol);
      c.returns(found == library->exports.end() ? 0 : found->second);
    } else {
      std::uintptr_t address = 0;
      for (const auto& library : state->libraries) {
        auto found = library.exports.find(symbol);
        if (found != library.exports.end()) {
          address = found->second;
          break;
        }
      }
      if (address == 0 && r->provides(symbol)) address = r->resolve(symbol);
      c.returns(address);
    }
    if (c.registers().x(0) == 0) {
      std::lock_guard guard(state->lock);
      state->error = "undefined symbol: " + symbol;
    }
  });
  runtime.function("dlerror", [state](Call& c) {
    std::lock_guard guard(state->lock);
    if (state->error.empty()) {
      c.returns(std::uint64_t{0});
      return;
    }
    thread_local std::string last;
    last = state->error;
    state->error.clear();
    c.returns(last.c_str());
  });
  // dladdr(address, Dl_info*): the library around the address
  runtime.function("dladdr", [state](Call& c) {
    for (const auto& library : state->libraries) {
      if (c.u64(0) >= library.base && c.u64(0) < library.base + library.size) {
        auto* info = c.pointer<std::uint64_t>(1);
        info[0] = reinterpret_cast<std::uint64_t>(library.name.c_str());
        info[1] = library.base;
        info[2] = 0;
        info[3] = 0;
        c.returns(std::uint64_t{1});
        return;
      }
    }
    c.returns(std::uint64_t{0});
  });
  // dl_iterate_phdr(callback, data): each library's program headers, as the unwinder needs them
  runtime.function("dl_iterate_phdr", [state](Call& c) {
    std::array<std::uint8_t, kPhdrInfoSize> info{};
    for (const auto& library : state->libraries) {
      std::uint64_t phoff = 0;
      std::uint16_t phnum = 0;
      std::memcpy(&phoff, reinterpret_cast<const void*>(library.base + kPhoff), 8);  // NOLINT
      std::memcpy(&phnum, reinterpret_cast<const void*>(library.base + kPhnum), 2);  // NOLINT
      info.fill(0);
      std::uint64_t base = library.base;
      auto name = reinterpret_cast<std::uint64_t>(library.name.c_str());
      std::uint64_t phdr = library.base + phoff;
      std::memcpy(info.data(), &base, 8);
      std::memcpy(info.data() + 8, &name, 8);
      std::memcpy(info.data() + 16, &phdr, 8);
      std::memcpy(info.data() + 24, &phnum, 2);
      auto answer = c.callGuest(
          c.u64(0), {reinterpret_cast<std::uint64_t>(info.data()), kPhdrInfoSize, c.u64(1)});
      if (!answer.has_value()) return;  // the callback stopped the game: its reason stands
      if (static_cast<std::int32_t>(*answer) != 0) {
        c.returns(*answer);
        return;
      }
    }
    c.returns(std::uint64_t{0});
  });
}

}  // namespace rr3::engine::libc
