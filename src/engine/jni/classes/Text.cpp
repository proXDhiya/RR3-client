// com.firemint.realracing.Font and GlyphVector: Android's Typeface, Paint and StaticLayout, on the
// engine's FreeType text. The game reads every answer from the objects' public fields (the font's
// metrics and glyph bitmaps, the layout's bounds and texture), so each method fills them as the
// Android classes do, and the textures are uploaded through the game's own GL context.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb_image.h>

#include "engine/jni/classes/Classes.h"
#include "engine/text/Font.h"

namespace rr3::engine::jni {
namespace {

constexpr const char* kFont = "com/firemint/realracing/Font";
constexpr const char* kGlyphs = "com/firemint/realracing/GlyphVector";

// GL enums the uploads use
constexpr int kTexture2d = 0x0DE1;
constexpr int kRgba = 0x1908;
constexpr int kRgb = 0x1907;
constexpr int kAlpha = 0x1906;
constexpr int kRed = 0x1903;
constexpr int kLuminance = 0x1909;
constexpr int kLuminanceAlpha = 0x190A;
constexpr int kUnsignedByte = 0x1401;
constexpr int kUnpackAlignment = 0x0CF5;
constexpr int kInternalFormat = 0x1003;
constexpr int kMinFilter = 0x2801;
constexpr int kMagFilter = 0x2800;
constexpr int kWrapS = 0x2802;
constexpr int kWrapT = 0x2803;
constexpr int kLinear = 0x2601;
constexpr int kClampToEdge = 0x812F;

using GenTextures = void (*)(int, unsigned*);
using BindTexture = void (*)(int, unsigned);
using TexParameteri = void (*)(int, int, int);
using PixelStorei = void (*)(int, int);
using TexImage2D = void (*)(int, int, int, int, int, int, int, int, const void*);
using TexSubImage2D = void (*)(int, int, int, int, int, int, int, int, const void*);
using GetTexLevelParameteriv = void (*)(int, int, int, int*);
using GetIntegerv = void (*)(int, int*);
constexpr int kTextureBinding2d = 0x8069;

using text::Box;
using text::Gray;

// a line of a paragraph: its text, pen x and baseline
struct Placed {
  std::string text;
  double x;
  double baseline;
};

struct Layout {
  std::shared_ptr<text::Font> font;
  std::string text;
  bool paragraph = false;
  std::vector<Placed> lines;
  Box bounds;
  double topOffset = 0;
};

struct FontState {
  std::shared_ptr<text::Font> font;
  float size = 0;
  float widthScale = 1;
};

struct State {
  std::mutex lock;
  TextServices services;
  std::map<Handle, FontState> fonts;
  std::map<Handle, Layout> layouts;

  template <typename F>
  F gl(const char* name) {
    return services.glFunction ? reinterpret_cast<F>(services.glFunction(name)) : nullptr;
  }
};

std::u32string decode(std::string_view utf8) {
  std::u32string out;
  for (std::size_t i = 0; i < utf8.size();) {
    auto c = static_cast<unsigned char>(utf8[i]);
    int extra = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
    char32_t code = extra == 0 ? c : c & (0x3FU >> static_cast<unsigned>(extra));
    for (int k = 1; k <= extra && i + static_cast<std::size_t>(k) < utf8.size(); ++k) {
      code = (code << 6U) | (static_cast<unsigned char>(utf8[i + static_cast<std::size_t>(k)]) & 0x3FU);
    }
    out.push_back(code);
    i += static_cast<std::size_t>(extra) + 1;
  }
  return out;
}

std::string encode(std::u32string_view codes) {
  std::string out;
  for (char32_t c : codes) out += text::utf8(c);
  return out;
}

std::vector<std::string> split(const std::string& text, char at) {
  std::vector<std::string> parts;
  std::size_t start = 0;
  for (;;) {
    auto end = text.find(at, start);
    parts.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
    if (end == std::string::npos) return parts;
    start = end + 1;
  }
}

// Paint.getTextBounds: the integer ink box from (left, baseline)
Box ink(const text::Font& font, const std::string& text) {
  return text.empty() ? Box{} : font.bounds(text);
}

// greedy word wrap as StaticLayout, explicit newlines kept
std::vector<std::string> wrap(const text::Font& font, const std::string& text, double width) {
  std::vector<std::string> lines;
  for (const auto& paragraph : split(text, '\n')) {
    if (width <= 0) {
      lines.push_back(paragraph);
      continue;
    }
    std::string current;
    bool any = false;
    for (const auto& word : split(paragraph, ' ')) {
      std::string candidate = any ? std::string(current).append(" ").append(word) : word;
      if (font.length(candidate) <= width || !any) {
        current = candidate;
        any = true;
      } else {
        lines.push_back(current);
        current = word;
      }
    }
    lines.push_back(current);
  }
  return lines;
}

enum class Cut : std::uint8_t { Start, End, Middle };

std::string ellipsize(const text::Font& font, const std::string& text, double width, Cut where) {
  if (width <= 0 || font.length(text) <= width) return text;
  const std::u32string ellipsis = U"…";
  auto codes = decode(text);
  for (std::size_t n = codes.size(); n > 0; --n) {
    std::u32string candidate;
    switch (where) {
      case Cut::End: candidate = codes.substr(0, n) + ellipsis; break;
      case Cut::Start: candidate = ellipsis + codes.substr(codes.size() - n); break;
      case Cut::Middle:
        candidate = codes.substr(0, n / 2) + ellipsis + codes.substr(codes.size() - (n - n / 2));
        break;
    }
    auto made = encode(candidate);
    if (font.length(made) <= width) return made;
  }
  return encode(ellipsis);
}

Handle byteArray(Vm& vm, const Gray& picture) {
  return vm.make({"[B", PrimitiveArray{'B', picture.pixels}, {}});
}

void setFloat(Object& o, const char* name, double v) { o.fields[name] = Value::ofFloat(static_cast<float>(v)); }
void setInt(Object& o, const char* name, std::int64_t v) { o.fields[name] = Value::of(v); }

// Font.loadBitmap and loadBitmapDynamic: one glyph's coverage with its padding
bool renderGlyph(Vm& vm, Object& self, const FontState& state, char32_t code, double xOff, double yOff,
                 double outlineWidth, int outlineMode, bool dynamic) {
  auto ch = text::utf8(code);
  Box b = ink(*state.font, ch);
  double pad = (outlineMode == 1 || outlineMode == 3) ? 1.0 + outlineWidth : 1.0;
  auto left = static_cast<int>(std::floor(b.left + xOff - pad));
  auto right = static_cast<int>(std::ceil(b.right + xOff + pad));
  double base = 0;
  int top = 0;
  int bottom = 0;
  if (dynamic) {
    base = -yOff;
    top = static_cast<int>(std::floor(b.top + base - pad));
    bottom = static_cast<int>(std::ceil(b.bottom + base + pad));
  } else {
    top = static_cast<int>(std::floor(pad));
    bottom = static_cast<int>(std::ceil((b.bottom - b.top) + pad));
  }
  int w = right - left;
  int h = bottom - top;
  setInt(self, "bmpLeft", left);
  setInt(self, "bmpTop", -top);
  setInt(self, "bmpWidth", w);
  setInt(self, "bmpHeight", h);
  if (w <= 0 || h <= 0) return false;
  Gray picture(w, h);
  state.font->draw(picture, xOff - left, base - top, ch);
  if (state.widthScale != 1.0F) {
    auto scaled = static_cast<int>(std::nearbyint(w * static_cast<double>(state.widthScale)));
    picture = text::resize(picture, std::max(1, scaled), h);
    setInt(self, "bmpWidth", picture.width);
  }
  setInt(self, "bmpPitch", picture.width);
  self.fields["bmpData"] = Value::handle(byteArray(vm, picture));
  return true;
}

int powerOfTwo(int at_least) {
  int v = 1;
  while (v < std::max(1, at_least)) v *= 2;
  return v;
}

Gray drawLayout(const Layout& layout, int w, int h) {
  Gray picture(w, h);
  const Box& b = layout.bounds;
  if (!layout.paragraph) {
    layout.font->draw(picture, -b.left, -b.top, layout.text);
  } else {
    for (const auto& line : layout.lines) {
      layout.font->draw(picture, line.x - b.left, line.baseline - layout.topOffset, line.text);
    }
  }
  return picture;
}

// the coverage in the format the game made its texture in: OpenGL ES 3 refuses another format
std::pair<int, std::vector<std::uint8_t>> forTexture(State& s, const Gray& picture) {
  int format = 0;
  if (auto get = s.gl<GetTexLevelParameteriv>("glGetTexLevelParameteriv")) {
    get(kTexture2d, 0, kInternalFormat, &format);
  }
  const auto& a = picture.pixels;
  auto expand = [&a](int channels, auto fill) {
    std::vector<std::uint8_t> out(a.size() * static_cast<std::size_t>(channels));
    for (std::size_t i = 0; i < a.size(); ++i) fill(&out[i * static_cast<std::size_t>(channels)], a[i]);
    return out;
  };
  switch (format) {
    case 0x8229:
    case kRed: return {kRed, a};
    case kLuminance:
    case 0x8040: return {kLuminance, a};
    case kLuminanceAlpha:
    case 0x8045:
      return {kLuminanceAlpha, expand(2, [](std::uint8_t* p, std::uint8_t v) { p[0] = 255; p[1] = v; })};
    case kRgba:
    case 0x8058:
      return {kRgba, expand(4, [](std::uint8_t* p, std::uint8_t v) { p[0] = p[1] = p[2] = 255; p[3] = v; })};
    case kRgb:
    case 0x8051: return {kRgb, expand(3, [](std::uint8_t* p, std::uint8_t v) { p[0] = p[1] = p[2] = v; })};
    default: return {kAlpha, a};
  }
}

void installFont(Vm& vm, const std::shared_ptr<State>& s) {
  vm.method(kFont, "<init>", "", [](Vm&, Handle, std::span<const Value>) { return Value{}; });
  vm.method(kFont, "init", "", [s](Vm& v, Handle self, std::span<const Value> a) {
    auto path = v.text(a[0].bits).value_or("");
    float size = a[3].asFloat();
    float widthScale = a[4].asFloat();
    auto file = s->services.file ? s->services.file(path) : std::nullopt;
    std::string error = "no such file";
    auto font = file ? text::Font::open(*file, size, error) : nullptr;
    if (!font) {
      v.log("cannot open font " + path + ": " + error);
      return Value::of(0);
    }
    std::lock_guard guard(s->lock);
    s->fonts[self] = {font, size, widthScale > 0 ? widthScale : 1.0F};
    auto* o = v.object(self);
    if (o == nullptr) return Value::of(0);
    double asc = font->ascent();
    double desc = font->descent();
    for (auto [name, value] : {std::pair{"ascent", asc}, {"descent", desc}, {"height", asc + desc},
                               {"top", asc}, {"bottom", desc}, {"leading", 0.0}, {"glyphOffX", 0.0},
                               {"glyphOffY", 0.0}, {"glyphWidth", 0.0}, {"glyphHeight", 0.0},
                               {"glyphAdvance", 0.0}}) {
      setFloat(*o, name, value);
    }
    for (const char* name : {"bmpLeft", "bmpTop", "bmpWidth", "bmpHeight", "bmpPitch"}) setInt(*o, name, 0);
    o->fields["bmpData"] = Value::handle(0);
    return Value::of(1);
  });
  vm.method(kFont, "loadGlyph", "", [s](Vm& v, Handle self, std::span<const Value> a) {
    std::lock_guard guard(s->lock);
    auto found = s->fonts.find(self);
    auto* o = v.object(self);
    if (found == s->fonts.end() || o == nullptr) return Value::of(0);
    const auto& f = found->second;
    auto ch = text::utf8(static_cast<char32_t>(a[0].asInt()));
    Box b = ink(*f.font, ch);
    double scale = f.widthScale;
    setFloat(*o, "glyphOffX", b.left * scale);
    setFloat(*o, "glyphOffY", -b.top);
    setFloat(*o, "glyphWidth", (b.right - b.left) * scale);
    setFloat(*o, "glyphHeight", b.bottom - b.top);
    setFloat(*o, "glyphAdvance", f.font->length(ch) * scale);
    return Value::of(1);
  });
  for (auto [name, dynamic] : {std::pair{"loadBitmap", false}, {"loadBitmapDynamic", true}}) {
    vm.method(kFont, name, "", [s, dynamic](Vm& v, Handle self, std::span<const Value> a) {
      std::lock_guard guard(s->lock);
      auto found = s->fonts.find(self);
      auto* o = v.object(self);
      if (found == s->fonts.end() || o == nullptr) return Value::of(0);
      return Value::of(renderGlyph(v, *o, found->second, static_cast<char32_t>(a[0].asInt()), a[1].asFloat(),
                                   a[2].asFloat(), a[3].asFloat(), a[4].asInt(), dynamic)
                           ? 1
                           : 0);
    });
  }
  vm.method(kFont, "getSize", "", [s](Vm&, Handle self, std::span<const Value>) {
    std::lock_guard guard(s->lock);
    auto found = s->fonts.find(self);
    return Value::ofFloat(found == s->fonts.end() ? 0.0F : found->second.size);
  });
  vm.method(kFont, "getWidthScale", "", [s](Vm&, Handle self, std::span<const Value>) {
    std::lock_guard guard(s->lock);
    auto found = s->fonts.find(self);
    return Value::ofFloat(found == s->fonts.end() ? 1.0F : found->second.widthScale);
  });
}

void setLayoutFields(Object& o, double offX, double offY, double bw, double bh, double pw, double ph, double top,
                     std::int64_t lines) {
  setFloat(o, "offsetX", offX);
  setFloat(o, "offsetY", offY);
  setFloat(o, "boundsW", bw);
  setFloat(o, "boundsH", bh);
  setFloat(o, "pixelBoundsW", pw);
  setFloat(o, "pixelBoundsH", ph);
  setFloat(o, "pixelTopOffset", top);
  setInt(o, "numLines", lines);
  setInt(o, "texId", -1);
  setInt(o, "texWidth", 0);
  setInt(o, "texHeight", 0);
}

void installGlyphs(Vm& vm, const std::shared_ptr<State>& s) {
  vm.method(kGlyphs, "<init>", "", [](Vm&, Handle, std::span<const Value>) { return Value{}; });
  vm.method(kGlyphs, "init", "", [s](Vm& v, Handle self, std::span<const Value> a) {
    std::lock_guard guard(s->lock);
    auto found = s->fonts.find(a[0].bits);
    auto* o = v.object(self);
    if (found == s->fonts.end() || o == nullptr) return Value{};
    auto text = v.text(a[1].bits).value_or("");
    Box b = ink(*found->second.font, text);
    b.top -= 1;  // as the class: top - 1, bottom + 1
    b.bottom += 1;
    s->layouts[self] = {found->second.font, text, false, {}, b, 0.0};
    setLayoutFields(*o, -b.left, -b.bottom, b.right - b.left, b.bottom - b.top, b.right - b.left,
                    b.bottom - b.top, 0.0, 1);
    return Value{};
  });
  vm.method(kGlyphs, "initWithParagraph", "", [s](Vm& v, Handle self, std::span<const Value> a) {
    std::lock_guard guard(s->lock);
    auto found = s->fonts.find(a[0].bits);
    auto* o = v.object(self);
    if (found == s->fonts.end() || o == nullptr) return Value{};
    const auto& font = *found->second.font;
    auto text = v.text(a[1].bits).value_or("");
    double maxW = std::max(0.0, static_cast<double>(a[2].asFloat()));
    double maxH = std::max(0.0, static_cast<double>(a[3].asFloat()));
    int mode = a[4].asInt();
    int align = a[5].asInt();
    double asc = font.ascent();
    double lineH = asc + font.descent();
    std::vector<std::string> lines;
    if (mode >= 3 && mode <= 5) {  // one line, cut at the start, the end or the middle
      auto single = text;
      std::replace(single.begin(), single.end(), '\n', ' ');
      lines.push_back(ellipsize(font, single, maxW, mode == 3 ? Cut::Start : mode == 4 ? Cut::End : Cut::Middle));
    } else {
      lines = wrap(font, text, maxW);
      if ((mode == 2 || mode == 6) && maxH > 0 && lineH > 0) {  // clipped, or wrapped and cut, to the height
        auto keep = static_cast<std::size_t>(std::max(1.0, std::floor(maxH / lineH)));
        if (lines.size() > keep) {
          lines.resize(keep);
          if (mode == 6) lines.back() = ellipsize(font, lines.back() + "…", maxW, Cut::End);
        }
      }
    }
    double layoutW = maxW;
    if (layoutW <= 0) {
      for (const auto& line : lines) layoutW = std::max(layoutW, font.length(line));
    }
    std::vector<Placed> placed;
    for (std::size_t i = 0; i < lines.size(); ++i) {
      double lw = font.length(lines[i]);
      double x = align == 1 ? layoutW - lw : align == 2 ? (layoutW - lw) / 2 : 0.0;
      placed.push_back({lines[i], x, static_cast<double>(i) * lineH + asc});
    }
    double lb0 = 0;
    double lb2 = 0;
    for (std::size_t i = 0; i < placed.size(); ++i) {
      double right = placed[i].x + font.length(placed[i].text);
      lb0 = i == 0 ? placed[i].x : std::min(lb0, placed[i].x);
      lb2 = i == 0 ? right : std::max(lb2, right);
    }
    double lb3 = static_cast<double>(lines.size()) * lineH;
    double ink0 = 1e9;
    double ink1 = 1e9;
    double ink2 = -1e9;
    double ink3 = -1e9;
    double topOffset = 0;
    for (std::size_t i = 0; i < placed.size(); ++i) {
      Box b = ink(font, placed[i].text);
      if (i == 0) topOffset = b.top + placed[i].baseline;
      ink0 = std::min(ink0, placed[i].x + b.left);
      ink1 = std::min(ink1, placed[i].baseline + b.top);
      ink2 = std::max(ink2, placed[i].x + b.right);
      ink3 = std::max(ink3, placed[i].baseline + b.bottom);
    }
    if (ink0 > ink2) ink0 = ink1 = ink2 = ink3 = 0;
    double lastBottom = lines.empty() ? 0 : ink(font, lines.back()).bottom;
    double underline = 0.1 * font.size();  // Paint.getUnderlinePosition(): below the baseline
    lastBottom = std::max(lastBottom - underline, 0.0);
    Box bounds{static_cast<int>(lb0), 0, static_cast<int>(lb2), static_cast<int>(lb3)};
    s->layouts[self] = {found->second.font, text, true, placed, bounds, topOffset};
    setLayoutFields(*o, 0.0, lastBottom, lb2 - lb0, lb3, ink2 - ink0, ink3 - ink1, topOffset,
                    static_cast<std::int64_t>(lines.size()));
    return Value{};
  });
  vm.method(kGlyphs, "createTexture", "", [s](Vm& v, Handle self, std::span<const Value>) {
    std::lock_guard guard(s->lock);
    auto found = s->layouts.find(self);
    auto* o = v.object(self);
    auto gen = s->gl<GenTextures>("glGenTextures");
    auto bind = s->gl<BindTexture>("glBindTexture");
    auto param = s->gl<TexParameteri>("glTexParameteri");
    auto store = s->gl<PixelStorei>("glPixelStorei");
    auto image = s->gl<TexImage2D>("glTexImage2D");
    if (found == s->layouts.end() || o == nullptr || !gen || !bind || !param || !store || !image) {
      return Value::of(0);
    }
    const Box& b = found->second.bounds;
    int w = powerOfTwo(b.right - b.left);
    int h = powerOfTwo(b.bottom - b.top);
    Gray picture = drawLayout(found->second, w, h);
    // white text on transparent as an Android bitmap: premultiplied, so every channel is the alpha
    std::vector<std::uint8_t> rgba(picture.pixels.size() * 4);
    for (std::size_t i = 0; i < picture.pixels.size(); ++i) {
      std::fill_n(&rgba[i * 4], 4, picture.pixels[i]);
    }
    unsigned texture = 0;
    gen(1, &texture);
    bind(kTexture2d, texture);
    for (auto [name, value] : {std::pair{kMinFilter, kLinear}, {kMagFilter, kLinear}, {kWrapS, kClampToEdge},
                               {kWrapT, kClampToEdge}}) {
      param(kTexture2d, name, value);
    }
    store(kUnpackAlignment, 1);
    image(kTexture2d, 0, kRgba, w, h, 0, kRgba, kUnsignedByte, rgba.data());
    setInt(*o, "texId", texture);
    setInt(*o, "texWidth", w);
    setInt(*o, "texHeight", h);
    return Value::of(1);
  });
  vm.method(kGlyphs, "renderToTexture", "", [s](Vm& v, Handle self, std::span<const Value> a) {
    std::lock_guard guard(s->lock);
    auto found = s->layouts.find(self);
    auto texture = static_cast<unsigned>(a[0].asInt());
    int w = a[1].asInt();
    int h = a[2].asInt();
    double scale = a[3].asFloat();
    auto bind = s->gl<BindTexture>("glBindTexture");
    auto store = s->gl<PixelStorei>("glPixelStorei");
    auto sub = s->gl<TexSubImage2D>("glTexSubImage2D");
    if (found == s->layouts.end() || w <= 0 || h <= 0 || !bind || !store || !sub) return Value::of(0);
    (void)v;
    const auto& layout = found->second;
    const Box& b = layout.bounds;
    double ox = (w - (b.right - b.left) * scale) * 0.5 - b.left * scale;
    double oy = (h - (b.bottom - b.top) * scale) * 0.5 - b.top * scale;
    Gray picture(w, h);
    if (std::abs(scale - 1.0) > 1e-3) {
      Gray big(std::max(1, static_cast<int>(w / scale) + 2), std::max(1, static_cast<int>(h / scale) + 2));
      layout.font->draw(big, ox / scale, oy / scale, layout.text);
      Gray resized = text::resize(big, std::max(1, static_cast<int>(big.width * scale)),
                                  std::max(1, static_cast<int>(big.height * scale)));
      for (int y = 0; y < std::min(h, resized.height); ++y) {
        for (int x = 0; x < std::min(w, resized.width); ++x) picture.at(x, y) = resized.at(x, y);
      }
    } else {
      layout.font->draw(picture, ox, oy, layout.text);
    }
    // Android flips the canvas here
    Gray flipped(w, h);
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) flipped.at(x, y) = picture.at(x, h - 1 - y);
    }
    bind(kTexture2d, texture);
    store(kUnpackAlignment, 1);
    auto [format, data] = forTexture(*s, flipped);
    sub(kTexture2d, 0, 0, 0, w, h, format, kUnsignedByte, data.data());
    return Value::of(1);
  });
}

// Platform.loadTextureFromMemory(byte[], size): a PNG or JPEG (avatars, downloaded pictures) decoded
// and uploaded as a texture, as GLUtils.texImage2D does; rows bottom first, as the game draws them
void installPictures(Vm& vm, const std::shared_ptr<State>& s) {
  vm.method("com/firemint/realracing/Platform", "loadTextureFromMemory", "",
            [s](Vm& v, Handle, std::span<const Value> a) {
    auto* o = v.object(a[0].bits);
    auto* bytes = o == nullptr ? nullptr : std::get_if<PrimitiveArray>(&o->data);
    if (bytes == nullptr) return Value::handle(0);
    auto size = std::min<std::size_t>(bytes->bytes.size(), static_cast<std::size_t>(std::max(a[1].asInt(), 0)));
    int w = 0;
    int h = 0;
    int channels = 0;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(bytes->bytes.data(), static_cast<int>(size), &w, &h, &channels, 4), &stbi_image_free);
    if (!pixels) {
      v.log("loadTextureFromMemory: could not decode " + std::to_string(size) + " bytes");
      return Value::handle(0);
    }
    auto row = static_cast<std::size_t>(w) * 4;
    std::vector<std::uint8_t> flipped(row * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
      std::memcpy(&flipped[static_cast<std::size_t>(y) * row], pixels.get() + static_cast<std::size_t>(h - 1 - y) * row, row);
    }
    std::lock_guard guard(s->lock);
    auto gen = s->gl<GenTextures>("glGenTextures");
    auto bind = s->gl<BindTexture>("glBindTexture");
    auto param = s->gl<TexParameteri>("glTexParameteri");
    auto store = s->gl<PixelStorei>("glPixelStorei");
    auto image = s->gl<TexImage2D>("glTexImage2D");
    auto get = s->gl<GetIntegerv>("glGetIntegerv");
    if (!gen || !bind || !param || !store || !image || !get) return Value::handle(0);
    int previous = 0;
    get(kTextureBinding2d, &previous);
    unsigned texture = 0;
    gen(1, &texture);
    bind(kTexture2d, texture);
    for (auto [name, value] : {std::pair{kMinFilter, kLinear}, {kMagFilter, kLinear}, {kWrapS, kClampToEdge},
                               {kWrapT, kClampToEdge}}) {
      param(kTexture2d, name, value);
    }
    store(kUnpackAlignment, 1);
    image(kTexture2d, 0, kRgba, w, h, 0, kRgba, kUnsignedByte, flipped.data());
    bind(kTexture2d, static_cast<unsigned>(previous));
    Object info{"com/firemint/realracing/TextureInfo", {}, {}};
    setInt(info, "texId", texture);
    setInt(info, "texWidth", w);
    setInt(info, "texHeight", h);
    setInt(info, "width", w);
    setInt(info, "height", h);
    return Value::handle(v.make(std::move(info)));
  });
}

}  // namespace

void installText(Vm& vm, TextServices services) {
  auto state = std::make_shared<State>();
  state->services = std::move(services);
  installFont(vm, state);
  installGlyphs(vm, state);
  installPictures(vm, state);
}

}  // namespace rr3::engine::jni
