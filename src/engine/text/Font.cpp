#include "engine/text/Font.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_GLYPH_H
#include <hb-ft.h>
#include <hb.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <utility>

namespace rr3::engine::text {
namespace {

constexpr int kOne = 64;  // 26.6 fixed point

// 26.6 to whole pixels, half up
int pixels(long value) { return static_cast<int>(((value + kOne / 2) & -kOne) >> 6); }

struct Placed {
  unsigned index;
  int xAdvance;
  int yAdvance;
  int xOffset;
  int yOffset;
};

// (a * b) / 255, rounded, for 8-bit values
unsigned scale255(unsigned a, unsigned b) {
  unsigned t = a * b + 128;
  return ((t >> 8) + t) >> 8;
}

std::mutex& libraryLock() {
  static std::mutex lock;
  return lock;
}

FT_Library library() {
  static FT_Library shared = [] {
    FT_Library made = nullptr;
    FT_Init_FreeType(&made);
    return made;
  }();
  return shared;
}

class FreeTypeFont final : public Font {
 public:
  FreeTypeFont(FT_Face face, float size) : face_(face), size_(size), shaper_(hb_ft_font_create_referenced(face)) {}
  ~FreeTypeFont() override {
    hb_font_destroy(shaper_);
    std::lock_guard guard(libraryLock());
    FT_Done_Face(face_);
  }
  FreeTypeFont(const FreeTypeFont&) = delete;
  FreeTypeFont& operator=(const FreeTypeFont&) = delete;

  float size() const override { return size_; }
  int ascent() const override { return pixels(face_->size->metrics.ascender); }
  int descent() const override { return -pixels(face_->size->metrics.descender); }

  double length(std::string_view utf8) const override {
    std::lock_guard guard(lock_);
    long total = 0;
    for (const auto& g : shape(utf8)) total += g.xAdvance;
    return static_cast<double>(total) / kOne;
  }

  Box bounds(std::string_view utf8) const override {
    std::lock_guard guard(lock_);
    return inkBox(shape(utf8));
  }

  void draw(Gray& canvas, double x, double y, std::string_view utf8) const override {
    std::lock_guard guard(lock_);
    std::vector<std::string_view> lines;
    for (std::size_t start = 0;;) {
      auto end = utf8.find('\n', start);
      lines.push_back(utf8.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
      if (end == std::string_view::npos) break;
      start = end + 1;
    }
    constexpr int kLineGap = 4;
    double spacing = lines.size() > 1 ? inkBox(shape("A")).bottom + kLineGap : 0;
    for (std::size_t i = 0; i < lines.size(); ++i) {
      drawLine(canvas, x, y + static_cast<double>(i) * spacing, lines[i]);
    }
  }

  FT_Face face() const { return face_; }

 private:
  std::vector<Placed> shape(std::string_view utf8) const {
    hb_buffer_t* buffer = hb_buffer_create();
    hb_buffer_add_utf8(buffer, utf8.data(), static_cast<int>(utf8.size()), 0, static_cast<int>(utf8.size()));
    hb_buffer_guess_segment_properties(buffer);
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): HarfBuzz flags combine
    hb_buffer_set_flags(buffer, static_cast<hb_buffer_flags_t>(HB_BUFFER_FLAG_BOT | HB_BUFFER_FLAG_EOT));
    hb_shape(shaper_, buffer, nullptr, 0);
    unsigned count = 0;
    auto* info = hb_buffer_get_glyph_infos(buffer, &count);
    auto* position = hb_buffer_get_glyph_positions(buffer, &count);
    std::vector<Placed> out(count);
    for (unsigned i = 0; i < count; ++i) {
      out[i] = {info[i].codepoint, position[i].x_advance, position[i].y_advance, position[i].x_offset,
                position[i].y_offset};
    }
    hb_buffer_destroy(buffer);
    return out;
  }

  // the ink of every glyph and the pen line from 0 to the advance
  Box inkBox(const std::vector<Placed>& glyphs) const {
    long pen = 0;
    int xMin = 0;
    int xMax = 0;
    int yMin = 0;
    int yMax = 0;
    for (const auto& g : glyphs) {
      int px = pixels(pen + g.xOffset);
      int py = pixels(g.yOffset);
      pen += g.xAdvance;
      xMax = std::max(xMax, pixels(pen));
      if (FT_Load_Glyph(face_, g.index, FT_LOAD_DEFAULT) != 0) continue;
      FT_Glyph glyph = nullptr;
      if (FT_Get_Glyph(face_->glyph, &glyph) != 0) continue;
      FT_BBox box;
      FT_Glyph_Get_CBox(glyph, FT_GLYPH_BBOX_PIXELS, &box);
      FT_Done_Glyph(glyph);
      xMax = std::max(xMax, static_cast<int>(box.xMax) + px);
      xMin = std::min(xMin, static_cast<int>(box.xMin) + px);
      yMax = std::max(yMax, static_cast<int>(box.yMax) + py);
      yMin = std::min(yMin, static_cast<int>(box.yMin) + py);
    }
    return {xMin, -yMax, xMax, -yMin};
  }

  // one line: its coverage mask is made at the line's own origin (with the fraction of the start
  // point), then laid on the canvas
  void drawLine(Gray& canvas, double x, double y, std::string_view utf8) const {
    auto glyphs = shape(utf8);
    if (glyphs.empty()) return;
    auto box = inkBox(glyphs);
    double fx = x - std::trunc(x);
    double fy = y - std::trunc(y);
    auto width = static_cast<long>(box.right - box.left) + static_cast<long>(std::ceil(fx));
    auto height = static_cast<long>(box.bottom - box.top) + static_cast<long>(std::ceil(fy));
    if (width <= 0 || height <= 0) return;
    Gray mask(static_cast<int>(width), static_cast<int>(height));
    // where the glyphs' bitmaps start
    int left = 0;
    int top = 0;
    long penX = 0;
    long penY = 0;
    for (const auto& g : glyphs) {
      int px = pixels(penX + g.xOffset);
      int py = pixels(penY + g.yOffset);
      if (FT_Load_Glyph(face_, g.index, FT_LOAD_DEFAULT | FT_LOAD_RENDER) == 0) {
        top = std::max(top, face_->glyph->bitmap_top + py);
        left = std::min(left, face_->glyph->bitmap_left + px);
      }
      penX += g.xAdvance;
      penY += g.yAdvance;
    }
    penX = std::lround((-left + fx) * kOne);
    penY = std::lround((-top - fy) * kOne);
    for (const auto& g : glyphs) {
      int px = pixels(penX + g.xOffset);
      int py = pixels(penY + g.yOffset);
      penX += g.xAdvance;
      penY += g.yAdvance;
      if (FT_Load_Glyph(face_, g.index, FT_LOAD_DEFAULT | FT_LOAD_RENDER) != 0) continue;
      const FT_Bitmap& bitmap = face_->glyph->bitmap;
      if (bitmap.buffer == nullptr || bitmap.pixel_mode != FT_PIXEL_MODE_GRAY) continue;
      int gx = px + face_->glyph->bitmap_left;
      int gy = -(py + face_->glyph->bitmap_top);
      for (unsigned row = 0; row < bitmap.rows; ++row, ++gy) {
        if (gy < 0 || gy >= mask.height) continue;
        const unsigned char* source = bitmap.buffer + static_cast<std::ptrdiff_t>(row) * bitmap.pitch;
        for (unsigned col = 0; col < bitmap.width; ++col) {
          int tx = gx + static_cast<int>(col);
          if (tx < 0 || tx >= mask.width || source[col] == 0) continue;
          auto& target = mask.at(tx, gy);
          unsigned s = source[col];
          target = static_cast<std::uint8_t>(target > 0 ? std::min(255U, s + scale255(target, 255 - s)) : s);
        }
      }
    }
    // the mask goes where the text's box starts: the whole part of the start point plus the box
    int ox = static_cast<int>(std::trunc(x)) + box.left;
    int oy = static_cast<int>(std::trunc(y)) + box.top;
    for (int my = 0; my < mask.height; ++my) {
      int cy = oy + my;
      if (cy < 0 || cy >= canvas.height) continue;
      for (int mx = 0; mx < mask.width; ++mx) {
        int cx = ox + mx;
        if (cx < 0 || cx >= canvas.width) continue;
        unsigned m = mask.at(mx, my);
        auto& out = canvas.at(cx, cy);
        unsigned t = out * (255 - m) + 255 * m + 128;
        out = static_cast<std::uint8_t>(((t >> 8) + t) >> 8);
      }
    }
  }

  FT_Face face_;
  float size_;
  hb_font_t* shaper_;
  mutable std::mutex lock_;
};

double bicubic(double x) {
  constexpr double a = -0.5;
  x = std::fabs(x);
  if (x < 1.0) return ((a + 2.0) * x - (a + 3.0)) * x * x + 1;
  if (x < 2.0) return (((x - 5) * x + 8) * x - 4) * a;
  return 0.0;
}

// the fixed-point weights of each output pixel along one axis: first source pixel and weights
struct Weights {
  std::vector<int> first;
  std::vector<int> count;
  std::vector<std::vector<int>> weights;
};

constexpr int kPrecision = 32 - 8 - 2;

Weights weights(int in, int out) {
  constexpr double kSupport = 2.0;
  double scale = static_cast<double>(in) / out;
  double filterScale = std::max(scale, 1.0);
  double support = kSupport * filterScale;
  Weights w;
  for (int o = 0; o < out; ++o) {
    double center = (o + 0.5) * scale;
    // truncating (x + 0.5) here gives the taps the recorded pictures were made with
    int lo = std::max(static_cast<int>(center - support + 0.5), 0);  // NOLINT(bugprone-incorrect-roundings)
    int hi = std::min(static_cast<int>(center + support + 0.5), in);  // NOLINT(bugprone-incorrect-roundings)
    std::vector<double> k;
    double total = 0;
    for (int i = lo; i < hi; ++i) {
      k.push_back(bicubic((i - center + 0.5) / filterScale));
      total += k.back();
    }
    std::vector<int> fixed;
    for (double v : k) {
      double n = total != 0.0 ? v / total : v;
      fixed.push_back(static_cast<int>(n < 0 ? -0.5 + n * (1 << kPrecision) : 0.5 + n * (1 << kPrecision)));
    }
    w.first.push_back(lo);
    w.count.push_back(hi - lo);
    w.weights.push_back(std::move(fixed));
  }
  return w;
}

std::uint8_t clip(long long sum) {
  if (sum >= (1LL << kPrecision << 8)) return 255;
  if (sum <= 0) return 0;
  return static_cast<std::uint8_t>(sum >> kPrecision);
}

}  // namespace

std::shared_ptr<Font> Font::open(const std::filesystem::path& file, float size, std::string& error) {
  static std::mutex cacheLock;
  static std::map<std::pair<std::string, long>, std::weak_ptr<Font>> cache;
  size = std::max(size, 1.0F);
  auto key = std::make_pair(file.string(), std::lround(size * kOne));
  std::lock_guard cacheGuard(cacheLock);
  if (auto found = cache[key].lock()) return found;
  FT_Face face = nullptr;
  {
    std::lock_guard guard(libraryLock());
    if (FT_New_Face(library(), file.c_str(), 0, &face) != 0) {
      error = "FreeType cannot open " + file.string();
      return nullptr;
    }
  }
  FT_Size_RequestRec request{};
  request.type = FT_SIZE_REQUEST_TYPE_NOMINAL;
  request.width = static_cast<FT_Long>(size * kOne);
  request.height = request.width;
  if (FT_Request_Size(face, &request) != 0) {
    std::lock_guard guard(libraryLock());
    FT_Done_Face(face);
    error = "FreeType cannot size " + file.string();
    return nullptr;
  }
  std::shared_ptr<Font> font = std::make_shared<FreeTypeFont>(face, size);
  cache[key] = font;
  return font;
}

Gray resize(const Gray& picture, int width, int height) {
  if (width <= 0 || height <= 0 || picture.width <= 0 || picture.height <= 0) return {std::max(width, 0), std::max(height, 0)};
  Gray across(width, picture.height);
  if (width == picture.width) {
    across = picture;
  } else {
    auto w = weights(picture.width, width);
    for (int y = 0; y < picture.height; ++y) {
      for (int x = 0; x < width; ++x) {
        long long sum = 1LL << (kPrecision - 1);
        for (int i = 0; i < w.count[static_cast<std::size_t>(x)]; ++i) {
          sum += static_cast<long long>(picture.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) +
                                                       static_cast<std::size_t>(w.first[static_cast<std::size_t>(x)] + i)]) *
                 w.weights[static_cast<std::size_t>(x)][static_cast<std::size_t>(i)];
        }
        across.at(x, y) = clip(sum);
      }
    }
  }
  if (height == picture.height) return across;
  Gray out(width, height);
  auto w = weights(picture.height, height);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      long long sum = 1LL << (kPrecision - 1);
      for (int i = 0; i < w.count[static_cast<std::size_t>(y)]; ++i) {
        sum += static_cast<long long>(across.at(x, w.first[static_cast<std::size_t>(y)] + i)) *
               w.weights[static_cast<std::size_t>(y)][static_cast<std::size_t>(i)];
      }
      out.at(x, y) = clip(sum);
    }
  }
  return out;
}

std::string utf8(char32_t code) {
  std::string out;
  if (code < 0x80) {
    out.push_back(static_cast<char>(code));
  } else if (code < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (code >> 6)));
    out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
  } else if (code < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (code >> 12)));
    out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (code >> 18)));
    out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
  }
  return out;
}

}  // namespace rr3::engine::text
