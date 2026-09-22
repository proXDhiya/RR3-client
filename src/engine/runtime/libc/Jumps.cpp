// setjmp and longjmp. A jump buffer keeps what ARM64 functions must keep across a call: x19 to x29,
// the return address x30, the stack pointer and d8 to d15. longjmp puts them back and answers the
// value: the thunk's own "ret" then returns to where setjmp was called.
#include <cstring>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

constexpr int kFirstKept = 19;
constexpr int kReturnAddress = 30;
constexpr int kFirstKeptVector = 8;
constexpr int kKeptVectors = 8;
// slots of the buffer (Android's jmp_buf has 32 of 8 bytes; its layout is the C library's own)
constexpr std::size_t kSlots = kReturnAddress - kFirstKept + 1;  // x19 to x30
constexpr std::size_t kStackSlot = kSlots;
constexpr std::size_t kVectorSlots = kStackSlot + 1;

void save(Call& c) {
  auto* buffer = c.pointer<std::uint64_t>(0);
  auto& registers = c.registers();
  for (std::size_t i = 0; i < kSlots; ++i) {
    buffer[i] = registers.x(kFirstKept + static_cast<int>(i));
  }
  buffer[kStackSlot] = registers.sp();
  for (int i = 0; i < kKeptVectors; ++i) {
    buffer[kVectorSlots + static_cast<std::size_t>(i)] = registers.v(kFirstKeptVector + i);
  }
  c.returns(std::uint64_t{0});
}

void jump(Call& c) {
  const auto* buffer = c.pointer<const std::uint64_t>(0);
  auto value = c.u32(1) == 0 ? 1U : c.u32(1);
  auto& registers = c.registers();
  for (std::size_t i = 0; i < kSlots; ++i) {
    registers.setX(kFirstKept + static_cast<int>(i), buffer[i]);
  }
  registers.setSp(buffer[kStackSlot]);
  for (int i = 0; i < kKeptVectors; ++i) {
    registers.setV(kFirstKeptVector + i, buffer[kVectorSlots + static_cast<std::size_t>(i)]);
  }
  c.returns(std::uint64_t{value});
}

}  // namespace

void installJumps(Runtime& r) {
  r.function("setjmp", save);
  r.function("sigsetjmp", save);
  r.function("longjmp", jump);
  r.function("siglongjmp", jump);
}

}  // namespace rr3::engine::libc
