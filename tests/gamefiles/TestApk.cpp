#include "gamefiles/TestApk.h"

#include <zlib.h>

#include <fstream>
#include <random>
#include <stdexcept>

#include "gamefiles/domain/GameCheck.h"

namespace rr3::test {
namespace {

void u16(Bytes& out, std::uint32_t v) {
  out.push_back(static_cast<std::uint8_t>(v & 0xFFU));
  out.push_back(static_cast<std::uint8_t>((v >> 8U) & 0xFFU));
}

void u32(Bytes& out, std::uint32_t v) {
  u16(out, v & 0xFFFFU);
  u16(out, v >> 16U);
}

void put32(Bytes& out, std::size_t at, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    out.at(at + i) = static_cast<std::uint8_t>((v >> (8U * static_cast<unsigned>(i))) & 0xFFU);
  }
}

Bytes deflateRaw(const Bytes& data) {
  z_stream stream{};
  if (deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) !=
      Z_OK) {
    throw std::runtime_error("deflateInit2");
  }
  Bytes in = data;
  Bytes out(deflateBound(&stream, static_cast<uLong>(in.size())));
  stream.next_in = in.data();
  stream.avail_in = static_cast<uInt>(in.size());
  stream.next_out = out.data();
  stream.avail_out = static_cast<uInt>(out.size());
  deflate(&stream, Z_FINISH);
  out.resize(stream.total_out);
  deflateEnd(&stream);
  return out;
}

Bytes text(const std::string& s) { return {s.begin(), s.end()}; }

}  // namespace

Bytes zip(const std::vector<ZipEntry>& entries) {
  Bytes out;
  Bytes directory;
  for (const auto& entry : entries) {
    Bytes stored = entry.deflate ? deflateRaw(entry.data) : entry.data;
    auto crc = static_cast<std::uint32_t>(
        crc32(0, entry.data.data(), static_cast<uInt>(entry.data.size())));
    auto offset = static_cast<std::uint32_t>(out.size());
    std::uint32_t method = entry.deflate ? 8 : 0;
    u32(out, 0x04034b50);
    u16(out, 20);
    u16(out, 0);
    u16(out, method);
    u32(out, 0);
    u32(out, crc);
    u32(out, static_cast<std::uint32_t>(stored.size()));
    u32(out, static_cast<std::uint32_t>(entry.data.size()));
    u16(out, static_cast<std::uint32_t>(entry.name.size()));
    u16(out, 0);
    out.insert(out.end(), entry.name.begin(), entry.name.end());
    out.insert(out.end(), stored.begin(), stored.end());

    u32(directory, 0x02014b50);
    u16(directory, 20);
    u16(directory, 20);
    u16(directory, 0);
    u16(directory, method);
    u32(directory, 0);
    u32(directory, crc);
    u32(directory, static_cast<std::uint32_t>(stored.size()));
    u32(directory, static_cast<std::uint32_t>(entry.data.size()));
    u16(directory, static_cast<std::uint32_t>(entry.name.size()));
    u16(directory, 0);
    u16(directory, 0);
    u16(directory, 0);
    u16(directory, 0);
    u32(directory, 0);
    u32(directory, offset);
    directory.insert(directory.end(), entry.name.begin(), entry.name.end());
  }
  auto start = static_cast<std::uint32_t>(out.size());
  out.insert(out.end(), directory.begin(), directory.end());
  u32(out, 0x06054b50);
  u16(out, 0);
  u16(out, 0);
  u16(out, static_cast<std::uint32_t>(entries.size()));
  u16(out, static_cast<std::uint32_t>(entries.size()));
  u32(out, static_cast<std::uint32_t>(directory.size()));
  u32(out, start);
  u16(out, 0);
  return out;
}

Bytes manifest(const std::string& element,
               const std::vector<std::pair<std::string, std::string>>& attributes, bool utf8) {
  std::vector<std::string> strings = {element};
  for (const auto& [name, value] : attributes) {
    strings.push_back(name);
    strings.push_back(value);
  }
  Bytes pool;
  u16(pool, 0x0001);
  u16(pool, 28);
  u32(pool, 0);
  u32(pool, static_cast<std::uint32_t>(strings.size()));
  u32(pool, 0);
  u32(pool, utf8 ? 1U << 8U : 0);
  u32(pool, static_cast<std::uint32_t>(28 + 4 * strings.size()));
  u32(pool, 0);
  Bytes data;
  for (const auto& s : strings) {
    u32(pool, static_cast<std::uint32_t>(data.size()));
    if (utf8) {
      data.push_back(static_cast<std::uint8_t>(s.size()));
      data.push_back(static_cast<std::uint8_t>(s.size()));
      data.insert(data.end(), s.begin(), s.end());
      data.push_back(0);
    } else {
      u16(data, static_cast<std::uint32_t>(s.size()));
      for (char c : s) {
        u16(data, static_cast<std::uint8_t>(c));
      }
      u16(data, 0);
    }
  }
  while (data.size() % 4 != 0) {
    data.push_back(0);
  }
  pool.insert(pool.end(), data.begin(), data.end());
  put32(pool, 4, static_cast<std::uint32_t>(pool.size()));

  Bytes start;
  u16(start, 0x0102);
  u16(start, 16);
  u32(start, static_cast<std::uint32_t>(16 + 20 + 20 * attributes.size()));
  u32(start, 1);
  u32(start, 0xFFFFFFFF);
  u32(start, 0xFFFFFFFF);
  u32(start, 0);
  u16(start, 20);
  u16(start, 20);
  u16(start, static_cast<std::uint32_t>(attributes.size()));
  u16(start, 0);
  u16(start, 0);
  u16(start, 0);
  for (std::size_t i = 0; i < attributes.size(); ++i) {
    auto name = static_cast<std::uint32_t>(1 + 2 * i);
    u32(start, 0xFFFFFFFF);
    u32(start, name);
    u32(start, name + 1);
    u16(start, 8);
    start.push_back(0);
    start.push_back(0x03);
    u32(start, name + 1);
  }

  Bytes out;
  u16(out, 0x0003);
  u16(out, 8);
  u32(out, 0);
  out.insert(out.end(), pool.begin(), pool.end());
  out.insert(out.end(), start.begin(), start.end());
  put32(out, 4, static_cast<std::uint32_t>(out.size()));
  return out;
}

Bytes apk(const std::string& versionName) {
  std::vector<ZipEntry> entries = {
      {"AndroidManifest.xml",
       manifest("manifest", {{"versionCode", "1"}, {"versionName", versionName}}), true}};
  for (const auto& library : gamefiles::kRequiredLibraries) {
    entries.push_back({std::string(library), text("not a real library"), true});
  }
  return zip(entries);
}

TempFolder::TempFolder() {
  std::random_device random;
  path_ = std::filesystem::temp_directory_path() /
          ("rr3-client-test-" + std::to_string(random()) + std::to_string(random()));
  std::filesystem::create_directories(path_);
}

TempFolder::~TempFolder() {
  std::error_code ignored;
  std::filesystem::remove_all(path_, ignored);
}

void write(const std::filesystem::path& file, const Bytes& bytes) {
  std::filesystem::create_directories(file.parent_path());
  std::ofstream out(file, std::ios::binary);
  out.write(reinterpret_cast<const char*>(
                bytes.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
            static_cast<std::streamsize>(bytes.size()));
}

void makeGame(const std::filesystem::path& folder, const std::string& versionName) {
  write(folder / "real-racing-3.apk", apk(versionName));
  for (const auto& path : gamefiles::kRequiredData) {
    auto file = folder / "files" / std::filesystem::path(path);
    if (file.extension().empty()) {
      std::filesystem::create_directories(file);
    } else {
      write(file, text("data"));
    }
  }
}

}  // namespace rr3::test
