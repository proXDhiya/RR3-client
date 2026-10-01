// printf formatting of guest arguments. The arguments come from the registers and stack of a
// variadic call, or from an ARM64 va_list.
#pragma once

#include <cstdint>
#include <string>

#include "engine/runtime/Runtime.h"

namespace rr3::engine::libc {

class Arguments {
 public:
  virtual ~Arguments() = default;
  virtual std::uint64_t integer() = 0;
  virtual double floating() = 0;
};

// The variadic arguments of a call whose fixed arguments use the first integers x registers.
class CallArguments final : public Arguments {
 public:
  CallArguments(Call& call, int integers) : call_(call), next_(integers) {}
  std::uint64_t integer() override;
  double floating() override;

 private:
  std::uint64_t fromStack();
  Call& call_;
  int next_;
  int nextVector_ = 0;
  int stackSlot_ = 0;
};

// The arguments of an ARM64 va_list (AAPCS64 appendix B): { stack, gr_top, vr_top, gr_offs, vr_offs
// }.
class VaList final : public Arguments {
 public:
  explicit VaList(std::uint64_t address);
  std::uint64_t integer() override;
  double floating() override;

 private:
  std::uint8_t* stack_;
  std::uint8_t* generalTop_;
  std::uint8_t* vectorTop_;
  std::int32_t generalOffset_;
  std::int32_t vectorOffset_;
};

// The number of conversions sscanf stores from this text, or -1 at the end of the text; used, when
// given, gets the number of characters the scan consumed (fscanf moves the stream by it).
std::int64_t scan(const char* text, const char* format, Arguments& arguments, std::size_t* used = nullptr);

// The text printf would write for this format and these arguments.
std::string format(const char* text, Arguments& arguments);

}  // namespace rr3::engine::libc
