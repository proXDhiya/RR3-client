// The game's text on FreeType and HarfBuzz: a font file at a size, measured and drawn by the rules
// the reference's text follows, so every label lands on the same pixels. Sizes are FreeType's
// nominal size in pixels; shaping applies the font's kerning and ligatures; boxes are integer ink
// boxes from the left of the pen line and the baseline, y down.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace rr3::engine::text {

struct Box {
  int left = 0;
  int top = 0;
  int right = 0;
  int bottom = 0;
};

// an 8-bit coverage picture, rows top first
struct Gray {
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> pixels;
  Gray() = default;
  Gray(int w, int h) : width(w), height(h), pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h)) {}
  std::uint8_t& at(int x, int y) { return pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)]; }
};

class Font {
 public:
  // the font file at this size (at least 1 pixel), shared by every caller asking for the same
  // file and size; null with the reason when FreeType cannot open it
  static std::shared_ptr<Font> open(const std::filesystem::path& file, float size, std::string& error);
  virtual ~Font() = default;

  virtual float size() const = 0;
  virtual int ascent() const = 0;   // pixels above the baseline
  virtual int descent() const = 0;  // pixels below it
  // the pen advance of the text, in pixels
  virtual double length(std::string_view utf8) const = 0;
  // the ink box with the pen line, from (left, baseline)
  virtual Box bounds(std::string_view utf8) const = 0;
  // the text drawn white on the canvas, its baseline starting at (x, y); lines split at '\n'
  virtual void draw(Gray& canvas, double x, double y, std::string_view utf8) const = 0;
};

// Bicubic resampling of a coverage picture to a new size, as the reference's pictures resize.
Gray resize(const Gray& picture, int width, int height);

// UTF-8 of one code point
std::string utf8(char32_t code);

}  // namespace rr3::engine::text
