// pthread and semaphores. A guest thread is a host thread with its own CPU. A guest mutex,
// condition, read-write lock or semaphore is a host object kept by the guest's address, so the
// layout of Android's structures never matters, except the static initializer of a mutex (its
// first word says recursive or error-checking) and pthread_attr_t, whose fields the game reads.
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <thread>

#include "engine/cpu/Cpu.h"
#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

// errno values (Linux and Android share them)
constexpr std::uint64_t kBusy = 16;
constexpr std::uint64_t kTimedOut = 110;
constexpr std::uint64_t kInvalid = 22;
constexpr std::uint64_t kDeadlock = 35;

// Android's pthread_mutex_t: bits 14 and 15 of the first word are its type
constexpr std::uint32_t kTypeShift = 14;
constexpr std::uint32_t kTypeMask = 3;
constexpr std::uint32_t kRecursive = 1;
constexpr std::uint32_t kErrorCheck = 2;

// Android's pthread_attr_t (bionic/libc/include/pthread.h)
constexpr std::size_t kAttrFlags = 0;
constexpr std::size_t kAttrStackBase = 8;
constexpr std::size_t kAttrStackSize = 16;
constexpr std::size_t kAttrGuardSize = 24;
constexpr std::size_t kAttrPolicy = 32;
constexpr std::size_t kAttrPriority = 36;
constexpr std::size_t kAttrSize = 56;
constexpr std::uint32_t kDetached = 1;
constexpr std::uint64_t kDefaultStack = std::uint64_t{1} * 1024 * 1024;
constexpr std::uint64_t kGuardSize = 4096;
constexpr std::size_t kThreadBlockSize = 4096;
constexpr std::uint64_t kMaxKeys = 1024;
constexpr std::int32_t kOnceRunning = 1;
constexpr std::int32_t kOnceDone = 2;

template <typename T>
T field(std::uint64_t base, std::size_t offset) {
  T value{};
  std::memcpy(&value, reinterpret_cast<const void*>(base + offset), sizeof(T));  // NOLINT
  return value;
}

template <typename T>
void setField(std::uint64_t base, std::size_t offset, T value) {
  std::memcpy(reinterpret_cast<void*>(base + offset), &value, sizeof(T));  // NOLINT
}

class Mutex {
 public:
  explicit Mutex(std::uint32_t type) : type_(type) {}
  std::uint64_t lock() {
    std::unique_lock guard(lock_);
    auto me = std::this_thread::get_id();
    if (count_ > 0 && owner_ == me) {
      if (type_ == kRecursive) {
        ++count_;
        return 0;
      }
      if (type_ == kErrorCheck) {
        return kDeadlock;
      }
    }
    free_.wait(guard, [this] { return count_ == 0; });
    owner_ = me;
    count_ = 1;
    return 0;
  }
  std::uint64_t tryLock() {
    std::lock_guard guard(lock_);
    auto me = std::this_thread::get_id();
    if (count_ > 0 && owner_ == me && type_ == kRecursive) {
      ++count_;
      return 0;
    }
    if (count_ > 0) {
      return kBusy;
    }
    owner_ = me;
    count_ = 1;
    return 0;
  }
  void unlock() {
    std::lock_guard guard(lock_);
    if (count_ == 0) {
      return;
    }
    --count_;
    if (count_ == 0) {
      owner_ = {};
      free_.notify_one();
    }
  }
  // a condition wait gives the mutex up whole and takes it back with the same count
  int releaseAll() {
    std::lock_guard guard(lock_);
    int held = count_;
    count_ = 0;
    owner_ = {};
    free_.notify_one();
    return held;
  }
  void takeBack(int held) {
    std::unique_lock guard(lock_);
    free_.wait(guard, [this] { return count_ == 0; });
    owner_ = std::this_thread::get_id();
    count_ = held;
  }

 private:
  std::uint32_t type_;
  std::mutex lock_;
  std::condition_variable free_;
  std::thread::id owner_;
  int count_ = 0;
};

class Condition {
 public:
  // false when the time ran out
  bool wait(Mutex& mutex, const std::chrono::system_clock::time_point* until) {
    std::unique_lock guard(lock_);
    auto seen = generation_;
    int held = mutex.releaseAll();
    bool signalled = true;
    if (until == nullptr) {
      changed_.wait(guard, [&] { return generation_ != seen; });
    } else {
      signalled = changed_.wait_until(guard, *until, [&] { return generation_ != seen; });
    }
    guard.unlock();
    mutex.takeBack(held);
    return signalled;
  }
  void signal(bool all) {
    std::lock_guard guard(lock_);
    ++generation_;
    if (all) {
      changed_.notify_all();
    } else {
      changed_.notify_one();
    }
  }

 private:
  std::mutex lock_;
  std::condition_variable changed_;
  std::uint64_t generation_ = 0;
};

class Semaphore {
 public:
  explicit Semaphore(std::uint32_t value) : value_(value) {}
  void post() {
    std::lock_guard guard(lock_);
    ++value_;
    changed_.notify_one();
  }
  bool wait(const std::chrono::system_clock::time_point* until) {
    std::unique_lock guard(lock_);
    auto ready = [this] { return value_ > 0; };
    if (until == nullptr) {
      changed_.wait(guard, ready);
    } else if (!changed_.wait_until(guard, *until, ready)) {
      return false;
    }
    --value_;
    return true;
  }
  bool tryWait() {
    std::lock_guard guard(lock_);
    if (value_ == 0) {
      return false;
    }
    --value_;
    return true;
  }
  std::uint32_t value() {
    std::lock_guard guard(lock_);
    return value_;
  }

 private:
  std::mutex lock_;
  std::condition_variable changed_;
  std::uint32_t value_;
};

// A guest thread: its id is the address of this object, which pthread_self answers.
struct GuestThread {
  std::uintptr_t stack = 0;
  std::uint64_t stackSize = 0;
  std::uintptr_t block = 0;
  std::thread host;
  std::atomic<bool> finished{false};
  std::uint64_t result = 0;
  bool detached = false;
};

struct State {
  std::mutex lock;
  std::map<std::uint64_t, std::unique_ptr<Mutex>> mutexes;
  std::map<std::uint64_t, std::unique_ptr<Condition>> conditions;
  std::map<std::uint64_t, std::unique_ptr<std::shared_mutex>> rwlocks;
  std::map<std::uint64_t, std::unique_ptr<Semaphore>> semaphores;
  std::map<std::uint64_t, std::uint64_t> keyDestructors;
  std::uint64_t nextKey = 1;
  std::mutex onceLock;
  std::condition_variable onceDone;
};

State& state() {
  static State shared;
  return shared;
}

thread_local std::map<std::uint64_t, std::uint64_t> keyValues;
thread_local GuestThread* self = nullptr;
GuestThread mainThread;

Mutex& mutexAt(std::uint64_t address) {
  auto& s = state();
  std::lock_guard guard(s.lock);
  auto& slot = s.mutexes[address];
  if (!slot) {
    auto type = (field<std::uint32_t>(address, 0) >> kTypeShift) & kTypeMask;
    slot = std::make_unique<Mutex>(type);
  }
  return *slot;
}

template <typename T, typename... Args>
T& objectAt(std::map<std::uint64_t, std::unique_ptr<T>>& map, std::uint64_t address, Args... args) {
  std::lock_guard guard(state().lock);
  auto& slot = map[address];
  if (!slot) {
    slot = std::make_unique<T>(args...);
  }
  return *slot;
}

template <typename T>
void forget(std::map<std::uint64_t, std::unique_ptr<T>>& map, std::uint64_t address) {
  std::lock_guard guard(state().lock);
  map.erase(address);
}

// an absolute struct timespec of CLOCK_REALTIME
std::chrono::system_clock::time_point deadline(std::uint64_t timespec) {
  auto seconds = field<std::int64_t>(timespec, 0);
  auto nanoseconds = field<std::int64_t>(timespec, 8);
  return std::chrono::system_clock::time_point(
      std::chrono::duration_cast<std::chrono::system_clock::duration>(
          std::chrono::seconds(seconds) + std::chrono::nanoseconds(nanoseconds)));
}

std::uint64_t idOf(const GuestThread* thread) { return reinterpret_cast<std::uint64_t>(thread); }

}  // namespace

void installThreads(Runtime& runtime, platform::Memory& memory) {
  auto& r = runtime;
  self = &mainThread;
  r.function("pthread_self",
             [](Call& c) { c.returns(idOf(self != nullptr ? self : &mainThread)); });
  r.function("pthread_equal", [](Call& c) { c.returns(std::uint64_t{c.u64(0) == c.u64(1)}); });

  // mutexes
  r.function("pthread_mutexattr_init", [](Call& c) {
    setField<std::uint32_t>(c.u64(0), 0, 0);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_mutexattr_destroy", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("pthread_mutexattr_settype", [](Call& c) {
    setField<std::uint32_t>(c.u64(0), 0, c.u32(1) & kTypeMask);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_mutexattr_setpshared", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("pthread_mutex_init", [](Call& c) {
    std::uint32_t type = c.u64(1) == 0 ? 0 : field<std::uint32_t>(c.u64(1), 0) & kTypeMask;
    setField<std::uint32_t>(c.u64(0), 0, type << kTypeShift);
    forget(state().mutexes, c.u64(0));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_mutex_destroy", [](Call& c) {
    forget(state().mutexes, c.u64(0));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_mutex_lock", [](Call& c) { c.returns(mutexAt(c.u64(0)).lock()); });
  r.function("pthread_mutex_trylock", [](Call& c) { c.returns(mutexAt(c.u64(0)).tryLock()); });
  r.function("pthread_mutex_unlock", [](Call& c) {
    mutexAt(c.u64(0)).unlock();
    c.returns(std::uint64_t{0});
  });

  // conditions
  r.function("pthread_cond_init", [](Call& c) {
    forget(state().conditions, c.u64(0));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_cond_destroy", [](Call& c) {
    forget(state().conditions, c.u64(0));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_cond_signal", [](Call& c) {
    objectAt(state().conditions, c.u64(0)).signal(false);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_cond_broadcast", [](Call& c) {
    objectAt(state().conditions, c.u64(0)).signal(true);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_cond_wait", [](Call& c) {
    objectAt(state().conditions, c.u64(0)).wait(mutexAt(c.u64(1)), nullptr);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_cond_timedwait", [](Call& c) {
    auto until = deadline(c.u64(2));
    bool signalled = objectAt(state().conditions, c.u64(0)).wait(mutexAt(c.u64(1)), &until);
    c.returns(signalled ? 0 : kTimedOut);
  });

  // read-write locks
  r.function("pthread_rwlock_init", [](Call& c) {
    forget(state().rwlocks, c.u64(0));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_rwlock_destroy", [](Call& c) {
    forget(state().rwlocks, c.u64(0));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_rwlock_rdlock", [](Call& c) {
    objectAt(state().rwlocks, c.u64(0)).lock_shared();
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_rwlock_wrlock", [](Call& c) {
    objectAt(state().rwlocks, c.u64(0)).lock();
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_rwlock_unlock", [](Call& c) {
    // one unlock for both kinds: try the exclusive side first, as only one of them is held
    auto& lock = objectAt(state().rwlocks, c.u64(0));
    if (lock.try_lock_shared()) {
      lock.unlock_shared();
      lock.unlock_shared();
    } else {
      lock.unlock();
    }
    c.returns(std::uint64_t{0});
  });

  // once
  // once: Android's pthread_once_t is one int: 0 not started, 1 running, 2 done. The routine
  // runs without any lock held, so it may itself call pthread_once for another control.
  r.function("pthread_once", [](Call& c) {
    auto* control = c.pointer<std::int32_t>(0);
    std::unique_lock guard(state().onceLock);
    if (*control == kOnceDone) {
      c.returns(std::uint64_t{0});
      return;
    }
    if (*control == kOnceRunning) {
      state().onceDone.wait(guard, [control] { return *control == kOnceDone; });
      c.returns(std::uint64_t{0});
      return;
    }
    *control = kOnceRunning;
    guard.unlock();
    c.callGuest(c.u64(1), {});
    guard.lock();
    *control = kOnceDone;
    state().onceDone.notify_all();
    c.returns(std::uint64_t{0});
  });

  // thread-specific data
  r.function("pthread_key_create", [](Call& c) {
    std::lock_guard guard(state().lock);
    if (state().nextKey >= kMaxKeys) {
      c.returns(std::uint64_t{11});  // EAGAIN
      return;
    }
    auto key = state().nextKey++;
    state().keyDestructors[key] = c.u64(1);
    *c.pointer<std::uint32_t>(0) = static_cast<std::uint32_t>(key);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_key_delete", [](Call& c) {
    std::lock_guard guard(state().lock);
    state().keyDestructors.erase(c.u32(0));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_getspecific", [](Call& c) {
    auto found = keyValues.find(c.u32(0));
    c.returns(found == keyValues.end() ? 0 : found->second);
  });
  r.function("pthread_setspecific", [](Call& c) {
    keyValues[c.u32(0)] = c.u64(1);
    c.returns(std::uint64_t{0});
  });

  // attributes
  r.function("pthread_attr_init", [](Call& c) {
    std::memset(c.pointer<void>(0), 0, kAttrSize);
    setField<std::uint64_t>(c.u64(0), kAttrStackSize, kDefaultStack);
    setField<std::uint64_t>(c.u64(0), kAttrGuardSize, kGuardSize);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_attr_destroy", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("pthread_attr_setdetachstate", [](Call& c) {
    auto flags = field<std::uint32_t>(c.u64(0), kAttrFlags);
    setField<std::uint32_t>(c.u64(0), kAttrFlags,
                            c.i32(1) != 0 ? flags | kDetached : flags & ~kDetached);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_attr_setstacksize", [](Call& c) {
    setField<std::uint64_t>(c.u64(0), kAttrStackSize, c.u64(1));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_attr_setstack", [](Call& c) {
    setField<std::uint64_t>(c.u64(0), kAttrStackBase, c.u64(1));
    setField<std::uint64_t>(c.u64(0), kAttrStackSize, c.u64(2));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_attr_getstack", [](Call& c) {
    *c.pointer<std::uint64_t>(1) = field<std::uint64_t>(c.u64(0), kAttrStackBase);
    *c.pointer<std::uint64_t>(2) = field<std::uint64_t>(c.u64(0), kAttrStackSize);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_attr_setschedpolicy", [](Call& c) {
    setField<std::int32_t>(c.u64(0), kAttrPolicy, c.i32(1));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_attr_setschedparam", [](Call& c) {
    setField<std::int32_t>(c.u64(0), kAttrPriority, *c.pointer<std::int32_t>(1));
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_attr_getschedparam", [](Call& c) {
    *c.pointer<std::int32_t>(1) = field<std::int32_t>(c.u64(0), kAttrPriority);
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_getattr_np", [](Call& c) {
    auto* thread = reinterpret_cast<GuestThread*>(c.u64(0));  // NOLINT(performance-no-int-to-ptr)
    std::memset(c.pointer<void>(1), 0, kAttrSize);
    setField<std::uint64_t>(c.u64(1), kAttrStackBase, thread->stack);
    setField<std::uint64_t>(c.u64(1), kAttrStackSize, thread->stackSize);
    setField<std::uint64_t>(c.u64(1), kAttrGuardSize, kGuardSize);
    c.returns(std::uint64_t{0});
  });

  // threads
  r.function("pthread_create", [&runtime, &memory](Call& c) {
    auto attr = c.u64(1);
    auto* thread =
        new GuestThread();  // NOLINT(cppcoreguidelines-owning-memory): lives until joined
    thread->stackSize = attr != 0 ? field<std::uint64_t>(attr, kAttrStackSize) : kDefaultStack;
    if (thread->stackSize < kGuardSize) {
      thread->stackSize = kDefaultStack;
    }
    thread->detached = attr != 0 && (field<std::uint32_t>(attr, kAttrFlags) & kDetached) != 0;
    thread->stack = memory.allocate(thread->stackSize);
    thread->block = memory.allocate(kThreadBlockSize);
    if (thread->stack == 0 || thread->block == 0) {
      delete thread;                 // NOLINT(cppcoreguidelines-owning-memory)
      c.returns(std::uint64_t{11});  // EAGAIN
      return;
    }
    setField<std::uint64_t>(thread->block, 0, thread->block);
    auto start = c.u64(2);
    auto argument = c.u64(3);
    *c.pointer<std::uint64_t>(0) = idOf(thread);
    thread->host = std::thread([thread, start, argument, &runtime, &memory] {
      self = thread;
      auto cpu = dynarmicCpu(runtime, memory);
      cpu->setThreadPointer(thread->block);
      const std::uint64_t arguments[] = {argument};  // NOLINT(modernize-avoid-c-arrays)
      auto result = cpu->call(start, arguments, thread->stack + thread->stackSize);
      thread->result = result.value_or(0);
      thread->finished = true;
    });
    if (thread->detached) {
      thread->host.detach();
    }
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_join", [](Call& c) {
    auto* thread = reinterpret_cast<GuestThread*>(c.u64(0));  // NOLINT(performance-no-int-to-ptr)
    if (thread == nullptr || thread->detached || !thread->host.joinable()) {
      c.returns(kInvalid);
      return;
    }
    thread->host.join();
    if (c.u64(1) != 0) {
      *c.pointer<std::uint64_t>(1) = thread->result;
    }
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_detach", [](Call& c) {
    auto* thread = reinterpret_cast<GuestThread*>(c.u64(0));  // NOLINT(performance-no-int-to-ptr)
    if (thread != nullptr && thread->host.joinable()) {
      thread->detached = true;
      thread->host.detach();
    }
    c.returns(std::uint64_t{0});
  });
  r.function("pthread_exit", [](Call& c) {
    if (self != nullptr) {
      self->result = c.u64(0);
    }
    c.stop("thread exit");
  });
  r.function("sched_yield", [](Call& c) {
    std::this_thread::yield();
    c.returns(std::uint64_t{0});
  });

  // semaphores (sem_open's named ones are not used before the first frame)
  r.function("sem_init", [](Call& c) {
    forget(state().semaphores, c.u64(0));
    objectAt(state().semaphores, c.u64(0), c.u32(2));
    c.returns(std::uint64_t{0});
  });
  r.function("sem_destroy", [](Call& c) {
    forget(state().semaphores, c.u64(0));
    c.returns(std::uint64_t{0});
  });
  r.function("sem_post", [](Call& c) {
    objectAt(state().semaphores, c.u64(0), 0U).post();
    c.returns(std::uint64_t{0});
  });
  r.function("sem_wait", [](Call& c) {
    objectAt(state().semaphores, c.u64(0), 0U).wait(nullptr);
    c.returns(std::uint64_t{0});
  });
  r.function("sem_trywait", [](Call& c) {
    c.returns(
        objectAt(state().semaphores, c.u64(0), 0U).tryWait() ? 0 : static_cast<std::uint64_t>(-1));
  });
  r.function("sem_timedwait", [](Call& c) {
    auto until = deadline(c.u64(1));
    c.returns(objectAt(state().semaphores, c.u64(0), 0U).wait(&until)
                  ? 0
                  : static_cast<std::uint64_t>(-1));
  });
  r.function("sem_getvalue", [](Call& c) {
    *c.pointer<std::int32_t>(1) =
        static_cast<std::int32_t>(objectAt(state().semaphores, c.u64(0), 0U).value());
    c.returns(std::uint64_t{0});
  });
}

void setMainThreadStack(std::uintptr_t stack, std::uint64_t size) {
  mainThread.stack = stack;
  mainThread.stackSize = size;
}

}  // namespace rr3::engine::libc
