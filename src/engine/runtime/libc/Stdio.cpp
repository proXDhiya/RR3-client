// stdio on the guest's descriptors. A FILE* is a block of Android's FILE size, kept by address, so
// a game that reads its fields reads zeros. stdin, stdout and stderr are Android's __sF[0..2].
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <optional>
#include <vector>

#include "engine/runtime/libc/Descriptors.h"
#include "engine/runtime/libc/Format.h"
#include "engine/runtime/libc/Families.h"
#include "engine/runtime/libc/Format.h"

namespace rr3::engine::libc {
namespace {

constexpr std::size_t kFileSize = 152;  // sizeof(FILE) of Android on ARM64
constexpr std::size_t kStandardFiles = 3;
constexpr std::size_t kReadAhead = std::size_t{64} * 1024;
constexpr std::int64_t kEnd = -1;  // EOF
constexpr std::uint64_t kNull = 0;

struct File {
  std::int64_t descriptor = -1;
  bool atEnd = false;
  bool failed = false;
  std::int32_t pushedBack = kEnd;
  std::vector<std::uint8_t> buffer;  // read ahead, from position `used`
  std::size_t used = 0;
};

struct State {
  std::mutex lock;
  std::map<std::uint64_t, File> files;
  std::array<std::uint8_t, kFileSize * kStandardFiles> standard{};
  std::uint64_t stdinPointer = 0;
  std::uint64_t stdoutPointer = 0;
  std::uint64_t stderrPointer = 0;
};

State& state() {
  static State shared;
  return shared;
}

File* fileAt(std::uint64_t address) {
  auto found = state().files.find(address);
  return found == state().files.end() ? nullptr : &found->second;
}

// the bytes of the read-ahead buffer not read yet: seeking or writing drops them first
std::int64_t dropReadAhead(Descriptors& d, File& f) {
  auto unread =
      static_cast<std::int64_t>(f.buffer.size() - f.used) + (f.pushedBack != kEnd ? 1 : 0);
  f.buffer.clear();
  f.used = 0;
  f.pushedBack = kEnd;
  return unread == 0 ? 0 : d.seek(f.descriptor, -unread, 1);
}

std::int32_t nextByte(Descriptors& d, File& f) {
  if (f.pushedBack != kEnd) {
    auto c = f.pushedBack;
    f.pushedBack = kEnd;
    return c;
  }
  if (f.used == f.buffer.size()) {
    f.buffer.resize(kReadAhead);
    auto got = d.read(f.descriptor, f.buffer.data(), f.buffer.size());
    f.buffer.resize(got > 0 ? static_cast<std::size_t>(got) : 0);
    f.used = 0;
    if (got <= 0) {
      (got == 0 ? f.atEnd : f.failed) = true;
      return kEnd;
    }
  }
  return f.buffer[f.used++];
}

std::uint64_t readInto(Descriptors& d, File& f, std::uint8_t* out, std::uint64_t bytes) {
  std::uint64_t done = 0;
  while (done < bytes) {
    if (f.pushedBack == kEnd && f.used < f.buffer.size()) {
      auto n = std::min<std::uint64_t>(bytes - done, f.buffer.size() - f.used);
      std::memcpy(out + done, f.buffer.data() + f.used, n);
      f.used += n;
      done += n;
      continue;
    }
    auto c = nextByte(d, f);
    if (c == kEnd) break;
    out[done++] = static_cast<std::uint8_t>(c);
  }
  return done;
}

std::int64_t writeOut(Descriptors& d, File& f, const void* data, std::uint64_t bytes) {
  if (f.used < f.buffer.size() || f.pushedBack != kEnd) dropReadAhead(d, f);
  auto wrote = d.write(f.descriptor, data, bytes);
  if (wrote < 0) f.failed = true;
  return wrote;
}

// fopen's mode as open flags
std::optional<std::uint32_t> flagsOf(const char* mode) {
  if (mode == nullptr) return std::nullopt;
  bool plus = std::strchr(mode, '+') != nullptr;
  switch (mode[0]) {
    case 'r':
      return plus ? Descriptors::kReadWrite : 0;
    case 'w':
      return (plus ? Descriptors::kReadWrite : Descriptors::kWriteOnly) | Descriptors::kCreate |
             Descriptors::kTruncate;
    case 'a':
      return (plus ? Descriptors::kReadWrite : Descriptors::kWriteOnly) | Descriptors::kCreate |
             Descriptors::kAppend;
    default:
      return std::nullopt;
  }
}

std::uint64_t track(Call& c, std::int64_t descriptor) {
  auto* block =
      static_cast<std::uint8_t*>(std::calloc(1, kFileSize));  // NOLINT(cppcoreguidelines-no-malloc)
  auto address = reinterpret_cast<std::uint64_t>(block);
  File f;
  f.descriptor = descriptor;
  state().files[address] = std::move(f);
  (void)c;
  return address;
}

}  // namespace

void installStdio(Runtime& r, Descriptors& d, platform::Memory& /*memory*/) {
  auto& s = state();
  {
    std::lock_guard guard(s.lock);
    for (std::size_t i = 0; i < kStandardFiles; ++i) {
      File f;
      f.descriptor = static_cast<std::int64_t>(i);
      s.files[reinterpret_cast<std::uint64_t>(s.standard.data() + i * kFileSize)] = f;
    }
    s.stdinPointer = reinterpret_cast<std::uint64_t>(s.standard.data());
    s.stdoutPointer = s.stdinPointer + kFileSize;
    s.stderrPointer = s.stdoutPointer + kFileSize;
  }
  r.variable("__sF", reinterpret_cast<std::uintptr_t>(s.standard.data()));
  r.variable("stdin", reinterpret_cast<std::uintptr_t>(&s.stdinPointer));
  r.variable("stdout", reinterpret_cast<std::uintptr_t>(&s.stdoutPointer));
  r.variable("stderr", reinterpret_cast<std::uintptr_t>(&s.stderrPointer));

  r.function("fopen", [&d](Call& c) {
    auto flags = flagsOf(c.text(1));
    if (!flags) {
      errno = EINVAL;
      c.returns(kNull);
      return;
    }
    auto descriptor = d.open(c.text(0), *flags);
    if (descriptor < 0) {
      errno = static_cast<int>(-descriptor);
      c.returns(kNull);
      return;
    }
    std::lock_guard guard(state().lock);
    c.returns(track(c, descriptor));
  });
  r.function("fdopen", [](Call& c) {
    std::lock_guard guard(state().lock);
    c.returns(track(c, c.i64(0)));
  });
  r.function("fclose", [&d](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(0));
    if (f == nullptr) {
      c.returns(static_cast<std::uint64_t>(kEnd));
      return;
    }
    auto closed = d.close(f->descriptor);
    if (f->descriptor >= Descriptors::kConsole) {
      state().files.erase(c.u64(0));
      std::free(c.pointer<void>(0));  // NOLINT(cppcoreguidelines-no-malloc)
    }
    c.returns(closed < 0 ? static_cast<std::uint64_t>(kEnd) : 0);
  });
  r.function("fread", [&d](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(3));
    if (f == nullptr || c.u64(1) == 0) {
      c.returns(kNull);
      return;
    }
    auto got = readInto(d, *f, c.pointer<std::uint8_t>(0), c.u64(1) * c.u64(2));
    c.returns(got / c.u64(1));
  });
  auto fwrite = [&d](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(3));
    if (f == nullptr || c.u64(1) == 0) {
      c.returns(kNull);
      return;
    }
    auto wrote = writeOut(d, *f, c.pointer<const void>(0), c.u64(1) * c.u64(2));
    c.returns(wrote < 0 ? 0 : static_cast<std::uint64_t>(wrote) / c.u64(1));
  };
  r.function("fwrite", fwrite);
  r.function("__fwrite_chk", fwrite);
  r.function("fgets", [&d](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(2));
    auto size = c.i32(1);
    if (f == nullptr || size <= 0) {
      c.returns(kNull);
      return;
    }
    auto* out = c.pointer<char>(0);
    std::int32_t n = 0;
    while (n < size - 1) {
      auto ch = nextByte(d, *f);
      if (ch == kEnd) break;
      out[n++] = static_cast<char>(ch);
      if (ch == '\n') break;
    }
    out[n] = '\0';
    c.returns(n == 0 ? kNull : c.u64(0));
  });
  r.function("getc", [&d](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(0));
    c.returns(static_cast<std::uint64_t>(f == nullptr ? kEnd : nextByte(d, *f)));
  });
  r.function("ungetc", [](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(1));
    if (f == nullptr || c.i32(0) == kEnd) {
      c.returns(static_cast<std::uint64_t>(kEnd));
      return;
    }
    f->pushedBack = c.i32(0) & 0xFF;
    f->atEnd = false;
    c.returns(static_cast<std::uint64_t>(f->pushedBack));
  });
  auto putText = [&d](Call& /*call*/, std::uint64_t file, const std::string& text) -> std::int64_t {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(file);
    return f == nullptr ? -1 : writeOut(d, *f, text.data(), text.size());
  };
  r.function("fputc", [putText](Call& c) {
    auto wrote = putText(c, c.u64(1), std::string(1, static_cast<char>(c.i32(0))));
    c.returns(wrote < 0 ? static_cast<std::uint64_t>(kEnd)
                        : static_cast<std::uint64_t>(c.i32(0) & 0xFF));
  });
  r.function("fputs", [putText](Call& c) {
    c.returns(putText(c, c.u64(1), c.text(0)) < 0 ? static_cast<std::uint64_t>(kEnd) : 0);
  });
  r.function("puts", [putText](Call& c) {
    c.returns(putText(c, state().stdoutPointer, std::string(c.text(0)) + "\n") < 0
                  ? static_cast<std::uint64_t>(kEnd)
                  : 0);
  });
  r.function("printf", [putText](Call& c) {
    CallArguments args(c, 1);
    auto text = format(c.text(0), args);
    putText(c, state().stdoutPointer, text);
    c.returns(text.size());
  });
  r.function("vprintf", [putText](Call& c) {
    VaList args(c.u64(1));
    auto text = format(c.text(0), args);
    putText(c, state().stdoutPointer, text);
    c.returns(text.size());
  });
  r.function("fprintf", [putText](Call& c) {
    CallArguments args(c, 2);
    auto text = format(c.text(1), args);
    putText(c, c.u64(0), text);
    c.returns(text.size());
  });
  r.function("vfprintf", [putText](Call& c) {
    VaList args(c.u64(2));
    auto text = format(c.text(1), args);
    putText(c, c.u64(0), text);
    c.returns(text.size());
  });
  r.function("perror", [putText](Call& c) {
    std::string prefix =
        c.text(0) != nullptr && *c.text(0) != '\0' ? std::string(c.text(0)) + ": " : "";
    putText(c, state().stderrPointer, prefix + std::strerror(errno) + "\n");
  });
  r.function("fflush", [](Call& c) { c.returns(kNull); });
  r.function("setvbuf", [](Call& c) { c.returns(kNull); });
  r.function("setbuf", [](Call&) {});
  auto seek = [&d](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(0));
    if (f == nullptr) {
      c.returns(static_cast<std::uint64_t>(-1));
      return;
    }
    dropReadAhead(d, *f);
    auto at = d.seek(f->descriptor, c.i64(1), c.i32(2));
    f->atEnd = false;
    c.returns(at < 0 ? static_cast<std::uint64_t>(-1) : 0);
  };
  r.function("fseek", seek);
  r.function("fseeko", seek);
  auto tell = [&d](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(0));
    if (f == nullptr) {
      c.returns(static_cast<std::uint64_t>(-1));
      return;
    }
    auto at = d.seek(f->descriptor, 0, 1);
    auto unread =
        static_cast<std::int64_t>(f->buffer.size() - f->used) + (f->pushedBack != kEnd ? 1 : 0);
    c.returns(at < 0 ? static_cast<std::uint64_t>(-1) : static_cast<std::uint64_t>(at - unread));
  };
  r.function("ftell", tell);
  // fscanf: scan from the stream's position, then move it to just after what the scan consumed
  r.function("fscanf", [&d](Call& c) {
    constexpr std::size_t kLook = 65536;
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(0));
    if (f == nullptr) {
      c.returns(static_cast<std::uint64_t>(-1));
      return;
    }
    auto at = d.seek(f->descriptor, 0, 1);
    auto unread =
        static_cast<std::int64_t>(f->buffer.size() - f->used) + (f->pushedBack != kEnd ? 1 : 0);
    auto start = at - unread;
    dropReadAhead(d, *f);
    d.seek(f->descriptor, start, 0);
    std::string text(kLook, '\0');
    auto got = d.read(f->descriptor, text.data(), kLook);
    if (got <= 0) {
      f->atEnd = true;
      c.returns(static_cast<std::uint64_t>(-1));
      return;
    }
    text.resize(static_cast<std::size_t>(got));
    CallArguments args(c, 2);
    std::size_t used = 0;
    auto stored = scan(text.c_str(), c.text(1), args, &used);
    d.seek(f->descriptor, start + static_cast<std::int64_t>(used), 0);
    // as bionic: a scan that reached the end of the file (a trailing white space directive skipping
    // to it) sets the stream's end flag, so a feof() loop stops after the last line
    f->atEnd = used >= text.size() && text.size() < kLook;
    c.returns(static_cast<std::uint64_t>(stored));
  });
  r.function("ftello", tell);
  r.function("rewind", [&d](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(0));
    if (f != nullptr) {
      dropReadAhead(d, *f);
      d.seek(f->descriptor, 0, 0);
      f->atEnd = f->failed = false;
    }
  });
  r.function("feof", [](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(0));
    c.returns(std::uint64_t{f != nullptr && f->atEnd});
  });
  r.function("ferror", [](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(0));
    c.returns(std::uint64_t{f != nullptr && f->failed});
  });
  r.function("clearerr", [](Call& c) {
    std::lock_guard guard(state().lock);
    if (auto* f = fileAt(c.u64(0))) f->atEnd = f->failed = false;
  });
  r.function("fileno", [](Call& c) {
    std::lock_guard guard(state().lock);
    auto* f = fileAt(c.u64(0));
    c.returns(f == nullptr ? static_cast<std::uint64_t>(-1)
                           : static_cast<std::uint64_t>(f->descriptor));
  });
}

}  // namespace rr3::engine::libc
