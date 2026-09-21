// malloc and its family: the host's allocator. Guest and host addresses are the same, and both
// align to 16 bytes, as Android's does on ARM64.
#include <cstdlib>
#include <cstring>

#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {

void installMemory(Runtime& r) {
  r.function("malloc", [](Call& c) {
    c.returns(std::malloc(c.u64(0)));
  });  // NOLINT(cppcoreguidelines-no-malloc)
  r.function("calloc", [](Call& c) { c.returns(std::calloc(c.u64(0), c.u64(1))); });  // NOLINT
  r.function("realloc",
             [](Call& c) { c.returns(std::realloc(c.pointer<void>(0), c.u64(1))); });  // NOLINT
  r.function("free", [](Call& c) { std::free(c.pointer<void>(0)); });                  // NOLINT
  r.function("memalign", [](Call& c) {
    void* out = nullptr;
    c.returns(posix_memalign(&out, c.u64(0), c.u64(1)) == 0 ? out : nullptr);
  });
  r.function("posix_memalign", [](Call& c) {
    c.returns(static_cast<std::uint64_t>(posix_memalign(c.pointer<void*>(0), c.u64(1), c.u64(2))));
  });
}

}  // namespace rr3::engine::libc
