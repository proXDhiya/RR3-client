// Files and folders, as Android's libc offers them. Every guest path goes through AndroidPaths;
// every host file through the platform. Descriptors 0, 1 and 2 are the console, sent to the log.
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <map>
#include <mutex>
#include <set>

#include "engine/runtime/libc/Descriptors.h"
#include "engine/runtime/libc/Families.h"

namespace rr3::engine::libc {
namespace {

// struct stat of Android on ARM64 (asm-generic/stat.h): 128 bytes
constexpr std::size_t kStatSize = 128;
constexpr std::size_t kStatMode = 16;
constexpr std::size_t kStatLinks = 20;
constexpr std::size_t kStatUser = 24;
constexpr std::size_t kStatGroup = 28;
constexpr std::size_t kStatSizeField = 48;
constexpr std::size_t kStatBlockSize = 56;
constexpr std::size_t kStatBlocks = 64;
constexpr std::size_t kStatAccess = 72;
constexpr std::size_t kStatModify = 88;
constexpr std::size_t kStatChange = 104;
constexpr std::uint32_t kModeFolder = 040755;
constexpr std::uint32_t kModeFile = 0100644;
constexpr std::int32_t kBlockSize = 4096;
constexpr std::uint32_t kAppUserId = 10123;

// struct dirent of Android: d_ino, d_off, d_reclen, d_type, d_name[256]
constexpr std::size_t kDirentSize = 280;
constexpr std::size_t kDirentLength = 16;
constexpr std::size_t kDirentType = 18;
constexpr std::size_t kDirentName = 19;
constexpr std::size_t kNameMax = 255;
constexpr std::uint8_t kTypeFolder = 4;
constexpr std::uint8_t kTypeFile = 8;

constexpr std::uint64_t kFailed = static_cast<std::uint64_t>(-1);

struct OpenDirectory {
  std::vector<platform::DirectoryEntry> entries;
  std::size_t next = 0;
  std::array<std::uint8_t, kDirentSize> entry{};
};

struct State {
  std::mutex lock;
  std::map<std::uint64_t, std::unique_ptr<OpenDirectory>> directories;
};

State& state() {
  static State shared;
  return shared;
}

template <typename T>
void put(std::uint8_t* base, std::size_t offset, T value) {
  std::memcpy(base + offset, &value, sizeof(T));
}

void fail(Call& c, std::int64_t negativeErrno) {
  errno = static_cast<int>(-negativeErrno);
  c.returns(kFailed);
}

void answer(Call& c, std::int64_t result) {
  if (result < 0) {
    fail(c, result);
  } else {
    c.returns(static_cast<std::uint64_t>(result));
  }
}

void fillStat(std::uint8_t* s, const platform::FileInfo& info) {
  std::memset(s, 0, kStatSize);
  put<std::uint32_t>(s, kStatMode, info.directory ? kModeFolder : kModeFile);
  put<std::uint32_t>(s, kStatLinks, 1);
  put<std::uint32_t>(s, kStatUser, kAppUserId);
  put<std::uint32_t>(s, kStatGroup, kAppUserId);
  put<std::int64_t>(s, kStatSizeField, static_cast<std::int64_t>(info.size));
  put<std::int32_t>(s, kStatBlockSize, kBlockSize);
  put<std::int64_t>(s, kStatBlocks, static_cast<std::int64_t>((info.size + 511) / 512));
  for (auto at : {kStatAccess, kStatModify, kStatChange}) {
    put<std::int64_t>(s, at, info.modifiedSeconds);
    put<std::int64_t>(s, at + 8, info.modifiedNanoseconds);
  }
}

}  // namespace

Descriptors& installFiles(Runtime& r, platform::Files& files, platform::Memory& memory,
                          const AndroidPaths& paths, const LogSink& log) {
  static std::unique_ptr<Descriptors> shared;
  shared = std::make_unique<Descriptors>(files, paths, log);
  Descriptors& d = *shared;
  auto path = [&paths](Call& c, int index, bool writing) {
    return paths.host(c.text(index) != nullptr ? c.text(index) : "", writing);
  };
  r.function("open", [&d](Call& c) { answer(c, d.open(c.text(0), c.u32(1))); });
  r.function("__open_2", [&d](Call& c) { answer(c, d.open(c.text(0), c.u32(1))); });
  r.function("close", [&d](Call& c) { answer(c, d.close(c.i64(0))); });
  r.function("read", [&d](Call& c) { answer(c, d.read(c.i64(0), c.pointer<void>(1), c.u64(2))); });
  r.function("__read_chk", [&d](Call& c) {
    if (c.u64(2) > c.u64(3)) {
      c.stop("read would write past the end of its buffer");
      return;
    }
    answer(c, d.read(c.i64(0), c.pointer<void>(1), c.u64(2)));
  });
  r.function("write",
             [&d](Call& c) { answer(c, d.write(c.i64(0), c.pointer<const void>(1), c.u64(2))); });
  r.function("lseek", [&d](Call& c) { answer(c, d.seek(c.i64(0), c.i64(1), c.i32(2))); });
  r.function("lseek64", [&d](Call& c) { answer(c, d.seek(c.i64(0), c.i64(1), c.i32(2))); });
  r.function("ftruncate", [&d](Call& c) { answer(c, d.truncate(c.i64(0), c.u64(1))); });
  r.function("fsync", [&d](Call& c) { answer(c, d.sync(c.i64(0))); });
  r.function("fstat", [&d](Call& c) {
    auto info = d.info(c.i64(0));
    if (!info) {
      fail(c, -EBADF);
      return;
    }
    fillStat(c.pointer<std::uint8_t>(1), *info);
    c.returns(std::uint64_t{0});
  });
  auto statPath = [&files, &paths, path](Call& c) {
    auto host = path(c, 0, false);
    auto info = host ? files.info(*host) : std::nullopt;
    if (!info && paths.isAncestor(c.text(0) != nullptr ? c.text(0) : "")) {
      info = platform::FileInfo{true, 0, 0, 0};
    }
    if (!info) {
      fail(c, -ENOENT);
      return;
    }
    fillStat(c.pointer<std::uint8_t>(1), *info);
    c.returns(std::uint64_t{0});
  };
  r.function("stat", statPath);
  r.function("lstat", statPath);
  r.function("access", [&files, path](Call& c) {
    auto host = path(c, 0, false);
    answer(c, host && files.info(*host) ? 0 : -ENOENT);
  });
  r.function("mkdir", [&files, &paths, path](Call& c) {
    auto host = path(c, 0, true);
    if (!host) {
      fail(c, paths.isAncestor(c.text(0) != nullptr ? c.text(0) : "") ? -EEXIST : -EACCES);
      return;
    }
    std::error_code ignored;
    std::filesystem::create_directories(host->parent_path(), ignored);
    answer(c, files.makeDirectory(*host));
  });
  auto removePath = [&files, path](Call& c) {
    auto host = path(c, 0, true);
    answer(c, host ? files.remove(*host) : -ENOENT);
  };
  r.function("unlink", removePath);
  r.function("rmdir", removePath);
  r.function("remove", removePath);
  r.function("rename", [&files, path](Call& c) {
    auto from = path(c, 0, true);
    auto to = path(c, 1, true);
    answer(c, from && to ? files.rename(*from, *to) : -ENOENT);
  });
  // a folder of the game's files lists the profile's overlay and the game data together, without
  // the game data's player files (they belong to another career)
  r.function("opendir", [&files, &paths](Call& c) {
    std::string guest = c.text(0) != nullptr ? c.text(0) : "";
    auto folders = paths.listedFrom(guest);
    if (folders.empty()) {
      errno = ENOENT;
      c.returns(std::uint64_t{0});  // opendir answers NULL
      return;
    }
    auto directory = std::make_unique<OpenDirectory>();
    std::set<std::string> seen;
    for (std::size_t i = 0; i < folders.size(); ++i) {
      for (auto& entry : files.list(folders[i])) {
        auto shared = paths.folders().gameData.lexically_normal();
        auto [end, rest] = std::mismatch(shared.begin(), shared.end(), folders[i].begin(), folders[i].end());
        bool fromGameData = end == shared.end();
        if (fromGameData && paths.hiddenFromGameData(guest, entry.name)) continue;
        if (seen.insert(entry.name).second) directory->entries.push_back(std::move(entry));
      }
    }
    auto id = reinterpret_cast<std::uint64_t>(directory.get());
    std::lock_guard guard(state().lock);
    state().directories[id] = std::move(directory);
    c.returns(id);
  });
  r.function("readdir", [](Call& c) {
    std::lock_guard guard(state().lock);
    auto found = state().directories.find(c.u64(0));
    if (found == state().directories.end() ||
        found->second->next >= found->second->entries.size()) {
      c.returns(std::uint64_t{0});
      return;
    }
    auto& dir = *found->second;
    const auto& entry = dir.entries[dir.next++];
    dir.entry.fill(0);
    put<std::uint16_t>(dir.entry.data(), kDirentLength, static_cast<std::uint16_t>(kDirentSize));
    dir.entry.at(kDirentType) = entry.directory ? kTypeFolder : kTypeFile;
    std::memcpy(dir.entry.data() + kDirentName, entry.name.data(),
                std::min(entry.name.size(), kNameMax));
    c.returns(dir.entry.data());
  });
  r.function("closedir", [](Call& c) {
    std::lock_guard guard(state().lock);
    state().directories.erase(c.u64(0));
    c.returns(std::uint64_t{0});
  });
  // what the game asks of files that has no effect in the profile's folders
  for (const char* name : {"chmod", "fchmod", "fchmodat", "fchown", "utimes", "utimensat"}) {
    r.function(name, [](Call& c) { c.returns(std::uint64_t{0}); });
  }
  r.function("fcntl", [](Call& c) { c.returns(std::uint64_t{0}); });
  // mmap(address, length, protection, flags, fd, offset): anonymous memory, or a file's bytes read
  // into new memory (the game maps its data files to read them)
  r.function("mmap", [&d, &memory](Call& c) {
    auto length = c.u64(1);
    auto address = memory.allocate(length);
    if (address == 0) {
      fail(c, -ENOMEM);
      return;
    }
    if (c.i64(4) != -1) {
      auto here = d.seek(c.i64(4), 0, 1);
      auto moved = d.seek(c.i64(4), c.i64(5), 0);
      if (here < 0 || moved < 0) {
        memory.release(address, length);
        fail(c, here < 0 ? here : moved);
        return;
      }
      std::uint64_t done = 0;
      while (done < length) {
        // NOLINTNEXTLINE(performance-no-int-to-ptr): guest addresses are host addresses
        auto got = d.read(c.i64(4), reinterpret_cast<void*>(address + done), length - done);
        if (got <= 0) break;
        done += static_cast<std::uint64_t>(got);
      }
      d.seek(c.i64(4), here, 0);
    }
    constexpr std::uint32_t kWrite = 2;
    constexpr std::uint32_t kExecute = 4;
    auto protection = c.u32(2);
    memory.protect(address, length,
                   (protection & kExecute) != 0 ? platform::Access::ReadExecute
                   : (protection & kWrite) != 0 ? platform::Access::ReadWrite
                                                : platform::Access::Read);
    c.returns(address);
  });
  r.function("pipe", [&d](Call& c) {
    auto [reader, writer] = d.pipe();
    c.pointer<std::int32_t>(0)[0] = static_cast<std::int32_t>(reader);
    c.pointer<std::int32_t>(0)[1] = static_cast<std::int32_t>(writer);
    c.returns(std::uint64_t{0});
  });
  r.function("readlink", [](Call& c) { fail(c, -EINVAL); });
  r.function("link", [](Call& c) { fail(c, -EPERM); });
  r.function("symlink", [](Call& c) { fail(c, -EPERM); });
  // statfs and statvfs: the profile's disk, as the reference tells it (ext4, 4 KiB blocks)
  auto space = [&paths] {
    std::error_code error;
    auto info = std::filesystem::space(paths.folders().profile, error);
    constexpr std::uint64_t kBlock = 4096;
    constexpr std::uint64_t kFiles = 1U << 20U;
    struct Numbers {
      std::uint64_t block, blocks, free, available, files;
    };
    if (error) return Numbers{kBlock, 0, 0, 0, kFiles};
    return Numbers{kBlock, info.capacity / kBlock, info.free / kBlock, info.available / kBlock, kFiles};
  };
  r.function("statfs", [space](Call& c) {
    constexpr std::uint64_t kExt4 = 0xEF53;
    constexpr std::uint64_t kNameLength = 255;
    auto n = space();
    std::array<std::uint64_t, 15> out{kExt4, n.block, n.blocks, n.free, n.available, n.files, n.files, 0,
                                      kNameLength, n.block, 0, 0, 0, 0, 0};
    std::memcpy(c.pointer<void>(1), out.data(), sizeof(out));
    c.returns(std::uint64_t{0});
  });
  r.function("statvfs", [space](Call& c) {
    constexpr std::uint64_t kNameLength = 255;
    auto n = space();
    std::array<std::uint64_t, 14> out{n.block, n.block, n.blocks, n.free, n.available, n.files, n.files, n.files,
                                      0, 0, kNameLength, 0, 0, 0};
    std::memcpy(c.pointer<void>(1), out.data(), sizeof(out));
    c.returns(std::uint64_t{0});
  });
  r.function("chdir", [](Call& c) { c.returns(std::uint64_t{0}); });
  r.function("getcwd", [](Call& c) {
    std::strncpy(c.pointer<char>(0), "/", c.u64(1));
    c.returns(c.u64(0));
  });
  return d;
}

}  // namespace rr3::engine::libc
