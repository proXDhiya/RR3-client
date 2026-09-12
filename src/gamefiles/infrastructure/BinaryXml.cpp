#include "gamefiles/infrastructure/BinaryXml.h"

namespace rr3::gamefiles {
namespace {

constexpr std::uint16_t kXml = 0x0003;
constexpr std::uint16_t kStringPool = 0x0001;
constexpr std::uint16_t kStartElement = 0x0102;
constexpr std::uint32_t kUtf8Flag = 1U << 8U;
constexpr std::uint8_t kTypeString = 0x03;
constexpr std::uint32_t kNone = 0xFFFFFFFF;
constexpr std::size_t kChunkHeader = 8;
constexpr std::size_t kAttributeSize = 20;
// field offsets (frameworks/base/libs/androidfw/include/androidfw/ResourceTypes.h)
constexpr std::size_t kChunkHeaderSize = 2;
constexpr std::size_t kChunkSize = 4;
constexpr std::size_t kPoolCount = 8;
constexpr std::size_t kPoolFlags = 16;
constexpr std::size_t kPoolStringsStart = 20;
constexpr std::size_t kPoolOffsets = 28;
constexpr std::size_t kElementName = 4;
constexpr std::size_t kElementAttributeStart = 8;
constexpr std::size_t kElementAttributeSize = 10;
constexpr std::size_t kElementAttributeCount = 12;
constexpr std::size_t kAttributeName = 4;
constexpr std::size_t kAttributeRawValue = 8;
constexpr std::size_t kAttributeDataType = 15;
constexpr std::size_t kAttributeData = 16;

// Reads little-endian values, and remembers when one was out of the document.
class Reader {
 public:
  explicit Reader(const std::vector<std::uint8_t>& bytes) : bytes_(bytes) {}
  bool ok() const { return ok_; }
  std::uint8_t u8(std::size_t at) {
    if (at >= bytes_.size()) {
      ok_ = false;
      return 0;
    }
    return bytes_[at];
  }
  std::uint16_t u16(std::size_t at) {
    return static_cast<std::uint16_t>(u8(at) | (u8(at + 1) << 8U));
  }
  std::uint32_t u32(std::size_t at) {
    return static_cast<std::uint32_t>(u16(at)) | (static_cast<std::uint32_t>(u16(at + 2)) << 16U);
  }

 private:
  const std::vector<std::uint8_t>& bytes_;
  bool ok_ = true;
};

// The strings of the document's string pool, UTF-8 or UTF-16 (only its ASCII range is kept as is).
std::vector<std::string> strings(Reader& in, std::size_t pool) {
  std::uint32_t count = in.u32(pool + kPoolCount);
  std::uint32_t flags = in.u32(pool + kPoolFlags);
  std::size_t start = pool + in.u32(pool + kPoolStringsStart);
  std::vector<std::string> out;
  for (std::uint32_t i = 0; i < count && in.ok(); ++i) {
    std::size_t at = start + in.u32(pool + kPoolOffsets + static_cast<std::size_t>(i) * 4);
    std::string text;
    if ((flags & kUtf8Flag) != 0) {
      at += (in.u8(at) & 0x80U) != 0 ? 2 : 1;  // the length in characters
      std::size_t length = in.u8(at);
      if ((length & 0x80U) != 0) {
        length = ((length & 0x7FU) << 8U) | in.u8(at + 1);
        ++at;
      }
      ++at;
      for (std::size_t k = 0; k < length && in.ok(); ++k) {
        text.push_back(static_cast<char>(in.u8(at + k)));
      }
    } else {
      std::size_t length = in.u16(at);
      if ((length & 0x8000U) != 0) {
        length = ((length & 0x7FFFU) << 16U) | in.u16(at + 2);
        at += 2;
      }
      at += 2;
      for (std::size_t k = 0; k < length && in.ok(); ++k) {
        std::uint16_t unit = in.u16(at + k * 2);
        text.push_back(unit < 0x80 ? static_cast<char>(unit) : '?');
      }
    }
    out.push_back(std::move(text));
  }
  return out;
}

// The text of the attribute of the element whose body starts here, or nothing.
std::optional<std::string> attributeOf(Reader& in, const std::vector<std::string>& pool,
                                       std::size_t body, const std::string& attribute) {
  std::size_t first = body + in.u16(body + kElementAttributeStart);
  std::size_t step = in.u16(body + kElementAttributeSize);
  std::uint16_t count = in.u16(body + kElementAttributeCount);
  if (step < kAttributeSize) {
    return std::nullopt;
  }
  for (std::uint16_t i = 0; i < count && in.ok(); ++i) {
    std::size_t at = first + i * step;
    std::uint32_t name = in.u32(at + kAttributeName);
    if (name >= pool.size() || pool[name] != attribute) {
      continue;
    }
    std::uint32_t raw = in.u32(at + kAttributeRawValue);
    std::uint32_t data = in.u32(at + kAttributeData);
    bool text = in.u8(at + kAttributeDataType) == kTypeString;
    std::uint32_t index = raw != kNone ? raw : (text ? data : kNone);
    if (!in.ok() || index >= pool.size()) {
      return std::nullopt;
    }
    return pool[index];
  }
  return std::nullopt;
}

}  // namespace

std::optional<std::string> binaryXmlAttribute(const std::vector<std::uint8_t>& document,
                                              const std::string& element,
                                              const std::string& attribute) {
  Reader in(document);
  if (in.u16(0) != kXml || in.u32(kChunkSize) > document.size()) {
    return std::nullopt;
  }
  std::vector<std::string> pool;
  std::size_t at = in.u16(kChunkHeaderSize);
  while (at + kChunkHeader <= document.size() && in.ok()) {
    std::uint16_t type = in.u16(at);
    std::uint32_t size = in.u32(at + kChunkSize);
    if (size < kChunkHeader) {
      return std::nullopt;
    }
    if (type == kStringPool) {
      pool = strings(in, at);
    } else if (type == kStartElement) {
      std::size_t body = at + in.u16(at + kChunkHeaderSize);
      std::uint32_t name = in.u32(body + kElementName);
      if (name < pool.size() && pool[name] == element) {
        return attributeOf(in, pool, body, attribute);
      }
    }
    at += size;
  }
  return std::nullopt;
}

}  // namespace rr3::gamefiles
