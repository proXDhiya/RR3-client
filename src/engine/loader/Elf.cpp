#include "engine/loader/Elf.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <optional>

namespace rr3::engine {
namespace {

// ELF64 constants (System V ABI, ELF for the Arm 64-bit Architecture)
constexpr std::uint16_t kSharedObject = 3;
constexpr std::uint16_t kAarch64 = 183;
constexpr std::uint32_t kLoad = 1;
constexpr std::uint32_t kDynamic = 2;
constexpr std::uint32_t kExecute = 1;
constexpr std::uint32_t kWrite = 2;
constexpr std::size_t kHeaderSize = 64;
constexpr std::size_t kPhoff = 0x20;
constexpr std::size_t kType = 0x10;
constexpr std::size_t kMachine = 0x12;
constexpr std::size_t kPhentsize = 0x36;
constexpr std::size_t kPhnum = 0x38;
constexpr std::size_t kProgramHeaderSize = 56;
constexpr std::size_t kSymbolSize = 24;
constexpr std::size_t kRelaEntrySize = 24;
constexpr std::int64_t kNull = 0;
constexpr std::int64_t kNeeded = 1;
constexpr std::int64_t kPltRelSize = 2;
constexpr std::int64_t kHash = 4;
constexpr std::int64_t kStrtab = 5;
constexpr std::int64_t kSymtab = 6;
constexpr std::int64_t kRela = 7;
constexpr std::int64_t kRelaTableSize = 8;
constexpr std::int64_t kStrSize = 10;
constexpr std::int64_t kJmpRel = 23;
constexpr std::int64_t kInitArray = 25;
constexpr std::int64_t kInitArraySize = 27;
constexpr std::uint32_t kAbs64 = 257;
constexpr std::uint32_t kGlobDat = 1025;
constexpr std::uint32_t kJumpSlot = 1026;
constexpr std::uint32_t kRelative = 1027;
constexpr std::uint8_t kGlobal = 1;
constexpr std::uint8_t kWeak = 2;
constexpr std::size_t kMaxImage = 512ULL * 1024ULL * 1024ULL;

struct Segment {
  std::uint32_t type;
  std::uint32_t flags;
  std::uint64_t offset;
  std::uint64_t vaddr;
  std::uint64_t filesz;
  std::uint64_t memsz;
};

class File {
 public:
  explicit File(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}
  bool fits(std::uint64_t at, std::uint64_t size) const {
    return at <= bytes_.size() && size <= bytes_.size() - at;
  }
  template <typename T>
  T read(std::uint64_t at) const {
    T value{};
    if (fits(at, sizeof(T))) {
      std::memcpy(&value, bytes_.data() + at, sizeof(T));
    }
    return value;
  }
  const std::uint8_t* data(std::uint64_t at) const { return bytes_.data() + at; }

 private:
  const std::vector<std::uint8_t>& bytes_;
};

std::uint8_t* at(std::uintptr_t address) {
  return reinterpret_cast<std::uint8_t*>(address);  // NOLINT(performance-no-int-to-ptr)
}

platform::Access accessOf(std::uint32_t flags) {
  if ((flags & kExecute) != 0) {
    return (flags & kWrite) != 0 ? platform::Access::ReadWriteExecute
                                 : platform::Access::ReadExecute;
  }
  return (flags & kWrite) != 0 ? platform::Access::ReadWrite : platform::Access::Read;
}

}  // namespace

std::vector<std::string> neededLibraries(const std::vector<std::uint8_t>& bytes) {
  File file(bytes);
  std::vector<std::string> needed;
  const std::array<std::uint8_t, 6> magic = {0x7F, 'E', 'L', 'F', 2, 1};
  if (!file.fits(0, kHeaderSize) || std::memcmp(file.data(0), magic.data(), magic.size()) != 0 ||
      file.read<std::uint16_t>(kPhentsize) != kProgramHeaderSize) {
    return needed;
  }
  auto phoff = file.read<std::uint64_t>(kPhoff);
  auto phnum = file.read<std::uint16_t>(kPhnum);
  if (!file.fits(phoff, static_cast<std::uint64_t>(phnum) * kProgramHeaderSize)) {
    return needed;
  }
  std::vector<Segment> loads;
  std::optional<Segment> dynamic;
  for (std::uint16_t i = 0; i < phnum; ++i) {
    auto h = phoff + static_cast<std::uint64_t>(i) * kProgramHeaderSize;
    Segment s{file.read<std::uint32_t>(h),      file.read<std::uint32_t>(h + 4),
              file.read<std::uint64_t>(h + 8),  file.read<std::uint64_t>(h + 16),
              file.read<std::uint64_t>(h + 32), file.read<std::uint64_t>(h + 40)};
    if (s.type == kLoad) {
      loads.push_back(s);
    } else if (s.type == kDynamic) {
      dynamic = s;
    }
  }
  // a virtual address of the image as an offset of the file
  auto offsetOf = [&loads](std::uint64_t vaddr) -> std::optional<std::uint64_t> {
    for (const auto& s : loads) {
      if (vaddr >= s.vaddr && vaddr - s.vaddr < s.filesz) {
        return s.offset + (vaddr - s.vaddr);
      }
    }
    return std::nullopt;
  };
  if (!dynamic.has_value() || !file.fits(dynamic->offset, dynamic->filesz)) {
    return needed;
  }
  std::vector<std::uint64_t> names;
  std::uint64_t strtab = 0;
  std::uint64_t strsz = 0;
  for (std::uint64_t d = dynamic->offset; d + 16 <= dynamic->offset + dynamic->filesz; d += 16) {
    auto tag = file.read<std::int64_t>(d);
    auto value = file.read<std::uint64_t>(d + 8);
    if (tag == kNull) {
      break;
    }
    if (tag == kNeeded) {
      names.push_back(value);
    } else if (tag == kStrtab) {
      strtab = value;
    } else if (tag == kStrSize) {
      strsz = value;
    }
  }
  auto table = offsetOf(strtab);
  if (!table.has_value() || !file.fits(*table, strsz)) {
    return needed;
  }
  for (auto offset : names) {
    if (offset < strsz) {
      const char* text = reinterpret_cast<const char*>(file.data(*table + offset));  // NOLINT
      needed.emplace_back(text, strnlen(text, strsz - offset));
    }
  }
  return needed;
}

std::optional<LoadedLibrary> ElfLoader::load(const std::vector<std::uint8_t>& bytes,
                                             const Resolver& resolve, LoadError& error) const {
  File file(bytes);
  constexpr std::array<std::uint8_t, 6> magic = {0x7F, 'E', 'L', 'F', 2, 1};
  if (!file.fits(0, kHeaderSize) || std::memcmp(file.data(0), magic.data(), magic.size()) != 0) {
    error.reason = "not a 64-bit little-endian ELF file";
    return std::nullopt;
  }
  if (file.read<std::uint16_t>(kType) != kSharedObject ||
      file.read<std::uint16_t>(kMachine) != kAarch64) {
    error.reason = "not an ARM64 shared library";
    return std::nullopt;
  }
  auto phoff = file.read<std::uint64_t>(kPhoff);
  auto phnum = file.read<std::uint16_t>(kPhnum);
  if (file.read<std::uint16_t>(kPhentsize) != kProgramHeaderSize ||
      !file.fits(phoff, static_cast<std::uint64_t>(phnum) * kProgramHeaderSize)) {
    error.reason = "damaged program headers";
    return std::nullopt;
  }
  std::vector<Segment> segments;
  std::uint64_t span = 0;
  for (std::uint16_t i = 0; i < phnum; ++i) {
    auto h = phoff + static_cast<std::uint64_t>(i) * kProgramHeaderSize;
    Segment s{file.read<std::uint32_t>(h),      file.read<std::uint32_t>(h + 4),
              file.read<std::uint64_t>(h + 8),  file.read<std::uint64_t>(h + 16),
              file.read<std::uint64_t>(h + 32), file.read<std::uint64_t>(h + 40)};
    if (s.type == kLoad) {
      if (s.filesz > s.memsz || !file.fits(s.offset, s.filesz) || s.vaddr > kMaxImage ||
          s.memsz > kMaxImage - s.vaddr) {
        error.reason = "damaged loadable segment";
        return std::nullopt;
      }
      span = std::max(span, s.vaddr + s.memsz);
    }
    segments.push_back(s);
  }
  if (span == 0) {
    error.reason = "no loadable segment";
    return std::nullopt;
  }

  LoadedLibrary library;
  library.size = span;
  library.base = memory_.allocate(span);
  if (library.base == 0) {
    error.reason = "no memory for the library";
    return std::nullopt;
  }
  for (const auto& s : segments) {
    if (s.type == kLoad && s.filesz > 0) {
      std::memcpy(at(library.base + s.vaddr), file.data(s.offset), s.filesz);
    }
  }
  // inside the mapped image: every address the dynamic section names
  auto inside = [&](std::uint64_t vaddr, std::uint64_t size) {
    return vaddr <= span && size <= span - vaddr;
  };
  auto dynamic = std::find_if(segments.begin(), segments.end(),
                              [](const Segment& s) { return s.type == kDynamic; });
  std::map<std::int64_t, std::uint64_t> tags;
  std::vector<std::uint64_t> needed;
  if (dynamic != segments.end()) {
    if (!inside(dynamic->vaddr, dynamic->memsz)) {
      error.reason = "damaged dynamic section";
      return std::nullopt;
    }
    for (std::uint64_t d = dynamic->vaddr; d + 16 <= dynamic->vaddr + dynamic->memsz; d += 16) {
      std::int64_t tag = 0;
      std::uint64_t value = 0;
      std::memcpy(&tag, at(library.base + d), 8);
      std::memcpy(&value, at(library.base + d + 8), 8);
      if (tag == kNull) {
        break;
      }
      if (tag == kNeeded) {
        needed.push_back(value);
      } else {
        tags[tag] = value;
      }
    }
  }
  auto strtab = tags[kStrtab];
  auto strsz = tags[kStrSize];
  auto symtab = tags[kSymtab];
  if (!inside(strtab, strsz)) {
    error.reason = "damaged string table";
    return std::nullopt;
  }
  auto name = [&](std::uint32_t offset) -> std::string {
    if (offset >= strsz) {
      return {};
    }
    const char* text = reinterpret_cast<const char*>(at(library.base + strtab + offset));  // NOLINT
    return {text, strnlen(text, strsz - offset)};
  };
  for (auto n : needed) {
    library.needed.push_back(name(static_cast<std::uint32_t>(n)));
  }
  // the symbol count: from DT_HASH when there is one, else up to the string table
  std::uint64_t symbols = 0;
  if (tags.count(kHash) != 0 && inside(tags[kHash], 8)) {
    std::uint32_t chains = 0;
    std::memcpy(&chains, at(library.base + tags[kHash] + 4), 4);
    symbols = chains;
  } else if (strtab > symtab) {
    symbols = (strtab - symtab) / kSymbolSize;
  }
  if (!inside(symtab, symbols * kSymbolSize)) {
    error.reason = "damaged symbol table";
    return std::nullopt;
  }
  struct Symbol {
    std::string name;
    std::uint8_t bind;
    std::uint16_t section;
    std::uint64_t value;
  };
  auto symbol = [&](std::uint64_t index) {
    auto s = library.base + symtab + index * kSymbolSize;
    std::uint32_t nameOffset = 0;
    std::uint16_t section = 0;
    std::uint64_t value = 0;
    std::memcpy(&nameOffset, at(s), 4);
    std::memcpy(&section, at(s + 6), 2);
    std::memcpy(&value, at(s + 8), 8);
    return Symbol{name(nameOffset), static_cast<std::uint8_t>(*at(s + 4) >> 4U), section, value};
  };
  for (std::uint64_t i = 1; i < symbols; ++i) {
    auto s = symbol(i);
    if (s.section != 0 && (s.bind == kGlobal || s.bind == kWeak) && !s.name.empty()) {
      library.exports.emplace(s.name, library.base + s.value);
    }
  }
  // relocations: RELA then the PLT's
  std::map<std::string, std::uintptr_t> resolved;
  auto relocate = [&](std::uint64_t table, std::uint64_t size) -> bool {
    if (!inside(table, size)) {
      error.reason = "damaged relocation table";
      return false;
    }
    for (std::uint64_t r = table; r + kRelaEntrySize <= table + size; r += kRelaEntrySize) {
      std::uint64_t offset = 0;
      std::uint64_t info = 0;
      std::int64_t addend = 0;
      std::memcpy(&offset, at(library.base + r), 8);
      std::memcpy(&info, at(library.base + r + 8), 8);
      std::memcpy(&addend, at(library.base + r + 16), 8);
      auto type = static_cast<std::uint32_t>(info & 0xFFFFFFFFU);
      auto index = info >> 32U;
      if (!inside(offset, 8) || index >= std::max<std::uint64_t>(symbols, 1)) {
        error.reason = "relocation outside the library";
        return false;
      }
      std::uint64_t value = 0;
      if (type == kRelative) {
        value = library.base + addend;
      } else if (type == kAbs64 || type == kGlobDat || type == kJumpSlot) {
        auto s = symbol(index);
        std::uintptr_t address = 0;
        if (s.section != 0) {
          address = library.base + s.value;
        } else {
          auto known = resolved.find(s.name);
          address = known != resolved.end() ? known->second : resolve(s.name);
          resolved[s.name] = address;
          if (address == 0 && s.bind != kWeak &&
              std::find(library.unresolved.begin(), library.unresolved.end(), s.name) ==
                  library.unresolved.end()) {
            library.unresolved.push_back(s.name);
          }
        }
        value = address == 0 ? 0 : address + addend;
      } else {
        error.reason = "unsupported relocation type " + std::to_string(type);
        return false;
      }
      std::memcpy(at(library.base + offset), &value, 8);
    }
    return true;
  };
  if (!relocate(tags[kRela], tags[kRelaTableSize]) || !relocate(tags[kJmpRel], tags[kPltRelSize])) {
    memory_.release(library.base, library.size);
    return std::nullopt;
  }
  if (tags.count(kInitArray) != 0 && inside(tags[kInitArray], tags[kInitArraySize])) {
    for (std::uint64_t i = 0; i + 8 <= tags[kInitArraySize]; i += 8) {
      std::uint64_t function = 0;
      std::memcpy(&function, at(library.base + tags[kInitArray] + i), 8);
      if (function != 0 && function != UINT64_MAX) {
        library.initializers.push_back(function);
      }
    }
  }
  for (const auto& s : segments) {
    if (s.type == kLoad) {
      auto page = memory_.pageSize();
      auto first = (library.base + s.vaddr) / page * page;
      memory_.protect(first, library.base + s.vaddr + s.memsz - first, accessOf(s.flags));
    }
  }
  return library;
}

}  // namespace rr3::engine
