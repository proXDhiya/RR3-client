// The families of Android's C library the runtime provides, each installed by one function.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "engine/runtime/AndroidPaths.h"
#include "engine/runtime/Runtime.h"
#include "platform/Files.h"

namespace rr3::engine::libc {

void installStrings(Runtime& runtime);  // string.h, ctype.h, stdlib.h conversions, wchar.h
void installMemory(Runtime& runtime);   // malloc and its family
void installMath(Runtime& runtime);     // math.h
// A line the game logs: Android's priority (2 verbose to 7 fatal), its tag, its text.
using LogSink = std::function<void(int priority, const std::string& tag, const std::string& text)>;

// atexit, stack protector, abort, errno, auxv, sysconf, properties, ctype table, Android's log
void installStartup(Runtime& runtime, const LogSink& log);
void installFormat(Runtime& runtime);

// files, folders and descriptors, through the Android paths and the platform's files.
class Descriptors;
Descriptors& installFiles(Runtime& runtime, platform::Files& files, platform::Memory& memory,
                          const AndroidPaths& paths, const LogSink& log);
// fopen and the rest of stdio, on the descriptors.
void installStdio(Runtime& runtime, Descriptors& descriptors, platform::Memory& memory);

// inet_pton, inet_ntop, inet_addr.
void installAddresses(Runtime& runtime);
// A loaded library of the game, as the dynamic linker functions see it.
struct GameLibrary {
  std::string name;
  std::uintptr_t base;
  std::size_t size;
  std::map<std::string, std::uintptr_t> exports;
};
// dlopen, dlsym, dladdr, dlerror, dl_iterate_phdr, over the game's loaded libraries.
void installDynamic(Runtime& runtime, std::vector<GameLibrary> libraries);

// sscanf and vsscanf.
void installScan(Runtime& runtime);
// setjmp, longjmp and their sig variants.
void installJumps(Runtime& runtime);
// signal sets and handlers (never delivered).
void installSignals(Runtime& runtime);
// process identity, signals, anonymous mmap.
void installProcess(Runtime& runtime, platform::Memory& memory);
// clocks, sleeps, calendar time.
void installTime(Runtime& runtime);

// newlocale and the *_l functions, UTF-8 multibyte conversions, strftime.
void installLocale(Runtime& runtime);

// OpenSL ES for FMOD, through the PC's sound output; volume 0..100, mute: nothing reaches the speakers
void installOpenSl(Runtime& runtime, platform::Memory& memory, int volume, bool mute);

// syscall(): futex, gettid, getrandom.
void installSyscalls(Runtime& runtime);

// pthread and semaphores. The memory gives each new guest thread its stack.
void installThreads(Runtime& runtime, platform::Memory& memory);
// The main guest thread's stack, which pthread_getattr_np reports.
void setMainThreadStack(
    std::uintptr_t stack,
    std::uint64_t size);  // the printf family into buffers, and sscanf of numbers

}  // namespace rr3::engine::libc
