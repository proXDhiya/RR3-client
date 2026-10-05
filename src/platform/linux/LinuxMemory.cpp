#include <malloc.h>
// Linux memory: anonymous private mappings.
#include <sys/mman.h>
#include <unistd.h>

#include <map>
#include <mutex>

#include "platform/Memory.h"

namespace rr3::platform {
namespace {

// guest addresses are host addresses: the one place an address becomes a pointer
void* pointer(std::uintptr_t address) {
  // NOLINTNEXTLINE(performance-no-int-to-ptr, cppcoreguidelines-pro-type-reinterpret-cast)
  return reinterpret_cast<void*>(address);
}

int protection(Access access) {
  switch (access) {
    case Access::None:
      return PROT_NONE;
    case Access::Read:
      return PROT_READ;
    case Access::ReadWrite:
      return PROT_READ | PROT_WRITE;
    case Access::ReadExecute:
      return PROT_READ | PROT_EXEC;
    case Access::ReadWriteExecute:
      return PROT_READ | PROT_WRITE | PROT_EXEC;
  }
  return PROT_NONE;
}

class LinuxMemory final : public Memory {
 public:
  std::uintptr_t allocate(std::size_t bytes) override {
    void* at =
        mmap(nullptr, round(bytes), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (at == MAP_FAILED) {
      return 0;
    }
    auto address = reinterpret_cast<std::uintptr_t>(at);  // NOLINT
    std::lock_guard guard(lock_);
    ranges_[address] = round(bytes);
    return address;
  }

  bool protect(std::uintptr_t address, std::size_t bytes, Access access) override {
    return mprotect(pointer(address), round(bytes), protection(access)) == 0;
  }

  void release(std::uintptr_t address, std::size_t bytes) override {
    munmap(pointer(address), round(bytes));
    std::lock_guard guard(lock_);
    ranges_.erase(address);
  }

  bool owns(std::uintptr_t address, std::size_t bytes) const override {
    std::lock_guard guard(lock_);
    auto next = ranges_.upper_bound(address);
    if (next == ranges_.begin()) {
      return false;
    }
    --next;
    return address - next->first <= next->second && bytes <= next->second - (address - next->first);
  }

  std::size_t pageSize() const override { return page_; }

 private:
  std::size_t round(std::size_t bytes) const { return (bytes + page_ - 1) / page_ * page_; }
  std::size_t page_ = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
  mutable std::mutex lock_;
  std::map<std::uintptr_t, std::size_t> ranges_;  // start -> size
};

}  // namespace

std::unique_ptr<Memory> memory() { return std::make_unique<LinuxMemory>(); }

void keepFreedMemoryMapped() {
  // no heap trimming, and no block of its own mapping (those are unmapped at free)
  mallopt(M_TRIM_THRESHOLD, -1);
  mallopt(M_MMAP_MAX, 0);
}

}  // namespace rr3::platform
