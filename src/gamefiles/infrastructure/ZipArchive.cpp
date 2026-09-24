#include "gamefiles/infrastructure/ZipArchive.h"

#include <zlib.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <utility>

namespace rr3::gamefiles {
namespace {

constexpr std::uint32_t kEndOfDirectory = 0x06054b50;
constexpr std::uint32_t kDirectoryEntry = 0x02014b50;
constexpr std::uint32_t kLocalHeader = 0x04034b50;
constexpr std::size_t kEndSize = 22;
constexpr std::size_t kMaxComment = 0xFFFF;
constexpr std::size_t kDirectoryEntrySize = 46;
constexpr std::size_t kLocalHeaderSize = 30;
// field offsets of the zip records (APPNOTE.TXT 4.3.7, 4.3.12, 4.3.16)
constexpr std::size_t kEndCount = 10;
constexpr std::size_t kEndDirectoryOffset = 16;
constexpr std::size_t kEntryMethod = 10;
constexpr std::size_t kEntryCompressedSize = 20;
constexpr std::size_t kEntrySize = 24;
constexpr std::size_t kEntryNameLength = 28;
constexpr std::size_t kEntryExtraLength = 30;
constexpr std::size_t kEntryCommentLength = 32;
constexpr std::size_t kEntryLocalHeader = 42;
constexpr std::size_t kLocalNameLength = 26;
constexpr std::size_t kLocalExtraLength = 28;
constexpr std::uint16_t kStored = 0;
constexpr std::uint16_t kDeflated = 8;
// The APKs of the game are a few hundred megabytes. A larger file is not one of them.
constexpr std::uintmax_t kMaxArchive = 4ULL * 1024ULL * 1024ULL * 1024ULL;

std::uint16_t u16(const std::vector<std::uint8_t>& b, std::size_t at) {
  return static_cast<std::uint16_t>(b.at(at) | (b.at(at + 1) << 8U));
}

std::uint32_t u32(const std::vector<std::uint8_t>& b, std::size_t at) {
  return static_cast<std::uint32_t>(u16(b, at)) |
         (static_cast<std::uint32_t>(u16(b, at + 2)) << 16U);
}

}  // namespace

std::optional<ZipArchive> ZipArchive::open(const std::filesystem::path& path) {
  std::error_code error;
  auto size = std::filesystem::file_size(path, error);
  if (error || size > kMaxArchive) {
    return std::nullopt;
  }
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    return std::nullopt;
  }
  std::vector<std::uint8_t> bytes(size);
  file.read(
      reinterpret_cast<char*>(bytes.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
      static_cast<std::streamsize>(size));
  if (!file) {
    return std::nullopt;
  }
  return fromBytes(std::move(bytes));
}

std::optional<ZipArchive> ZipArchive::fromBytes(std::vector<std::uint8_t> bytes) {
  ZipArchive archive(std::move(bytes));
  if (!archive.readDirectory()) {
    return std::nullopt;
  }
  return archive;
}

bool ZipArchive::readDirectory() {
  if (bytes_.size() < kEndSize) {
    return false;
  }
  // the end record sits in the last 22 bytes plus at most a 64 KiB comment
  std::size_t lowest =
      bytes_.size() > kEndSize + kMaxComment ? bytes_.size() - kEndSize - kMaxComment : 0;
  std::size_t end = bytes_.size() - kEndSize;
  while (u32(bytes_, end) != kEndOfDirectory) {
    if (end == lowest) {
      return false;
    }
    --end;
  }
  std::size_t count = u16(bytes_, end + kEndCount);
  std::size_t at = u32(bytes_, end + kEndDirectoryOffset);
  for (std::size_t i = 0; i < count; ++i) {
    if (at + kDirectoryEntrySize > bytes_.size() || u32(bytes_, at) != kDirectoryEntry) {
      return false;
    }
    std::size_t nameLength = u16(bytes_, at + kEntryNameLength);
    std::size_t extraLength = u16(bytes_, at + kEntryExtraLength);
    std::size_t commentLength = u16(bytes_, at + kEntryCommentLength);
    if (at + kDirectoryEntrySize + nameLength > bytes_.size()) {
      return false;
    }
    auto name = bytes_.begin() + static_cast<std::ptrdiff_t>(at + kDirectoryEntrySize);
    entries_.push_back({std::string(name, name + static_cast<std::ptrdiff_t>(nameLength)),
                        u16(bytes_, at + kEntryMethod), u32(bytes_, at + kEntryCompressedSize),
                        u32(bytes_, at + kEntrySize), u32(bytes_, at + kEntryLocalHeader)});
    at += kDirectoryEntrySize + nameLength + extraLength + commentLength;
  }
  return true;
}

const ZipArchive::Entry* ZipArchive::find(const std::string& name) const {
  auto found = std::find_if(entries_.begin(), entries_.end(),
                            [&name](const Entry& entry) { return entry.name == name; });
  return found == entries_.end() ? nullptr : &*found;
}

bool ZipArchive::has(const std::string& name) const { return find(name) != nullptr; }

std::vector<std::string> ZipArchive::names() const {
  std::vector<std::string> out;
  out.reserve(entries_.size());
  for (const auto& entry : entries_) {
    out.push_back(entry.name);
  }
  return out;
}

std::optional<std::vector<std::uint8_t>> ZipArchive::read(const std::string& name) const {
  const Entry* entry = find(name);
  if (entry == nullptr || entry->size > kMaxEntry || entry->compressedSize > kMaxEntry) {
    return std::nullopt;
  }
  std::size_t at = entry->localHeader;
  if (at + kLocalHeaderSize > bytes_.size() || u32(bytes_, at) != kLocalHeader) {
    return std::nullopt;
  }
  std::size_t start = at + kLocalHeaderSize + u16(bytes_, at + kLocalNameLength) +
                      u16(bytes_, at + kLocalExtraLength);
  if (start + entry->compressedSize > bytes_.size()) {
    return std::nullopt;
  }
  auto data = bytes_.begin() + static_cast<std::ptrdiff_t>(start);
  if (entry->method == kStored) {
    if (entry->compressedSize != entry->size) {
      return std::nullopt;
    }
    return std::vector<std::uint8_t>(data, data + static_cast<std::ptrdiff_t>(entry->size));
  }
  if (entry->method != kDeflated) {
    return std::nullopt;
  }
  std::vector<std::uint8_t> out(entry->size);
  z_stream stream{};
  std::vector<std::uint8_t> in(data, data + static_cast<std::ptrdiff_t>(entry->compressedSize));
  stream.next_in = in.data();
  stream.avail_in = static_cast<uInt>(in.size());
  stream.next_out = out.data();
  stream.avail_out = static_cast<uInt>(out.size());
  if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
    return std::nullopt;
  }
  int status = inflate(&stream, Z_FINISH);
  inflateEnd(&stream);
  if (status != Z_STREAM_END || stream.total_out != entry->size) {
    return std::nullopt;
  }
  return out;
}

}  // namespace rr3::gamefiles
