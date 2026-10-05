// Memory for the game's code and data, from the operating system. The engine maps the game's
// libraries at host addresses and runs them there, so guest and host addresses are the same.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace rr3::platform {

enum class Access : std::uint8_t { None, Read, ReadWrite, ReadExecute, ReadWriteExecute };

class Memory {
 public:
  virtual ~Memory() = default;
  // A reserved range of this many bytes, readable and writable and zero filled, or 0 when the
  // system refuses. Sizes are rounded up to pages.
  virtual std::uintptr_t allocate(std::size_t bytes) = 0;
  virtual bool protect(std::uintptr_t address, std::size_t bytes, Access access) = 0;
  virtual void release(std::uintptr_t address, std::size_t bytes) = 0;
  virtual std::size_t pageSize() const = 0;
  // Whether this range lies inside one range allocate() answered and release() did not take back.
  virtual bool owns(std::uintptr_t address, std::size_t bytes) const = 0;
};

// The memory of the system the client was built for.
std::unique_ptr<Memory> memory();

// The heap keeps freed memory mapped, as Android's allocator does: the game reads some memory just
// after freeing it, harmless on Android, a crash where freed pages go back to the system. Called
// once, before the game runs.
void keepFreedMemoryMapped();

}  // namespace rr3::platform
