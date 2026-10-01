// The engine's text against the reference's: metrics, ink boxes, advances and the exact pixels of
// a drawn and a resized line, recorded from the reference with two of the game's fonts. Skipped
// when the game data is not in the folder (it is never in git).
#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>
#include <string>

#include "engine/text/Font.h"
#include "gamefiles/infrastructure/Md5.h"

namespace {

using rr3::engine::text::Font;
using rr3::engine::text::Gray;

struct Expected {
  const char* file;
  float size;
  const char* text;
  int ascent, descent;
  int left, top, right, bottom;
  double length;
  const char* drawn;
  const char* resized;
};

const Expected kCases[] = {
    {"HelveticaNeueBold.ttf", 23.5F, "Race 1/12", 23, 6, 0, -18, 112, 1, 111.8594,
     "e38d458fbe30dc756c73d5d8459c2ac8", "5f4974e45c62b8dcc11223f442267053"},
    {"HelveticaNeueBold.ttf", 23.5F, "AVg Wq", 23, 6, -1, -17, 88, 5, 88.3438,
     "fdaeef7b679ca76c08ccaa529b090ad4", "39b55bafbec387dc925a2d42aca0b126"},
    {"HelveticaNeueBold.ttf", 23.5F, "\xC3\x89v\xC3\xA8nement", 23, 6, 0, -22, 126, 1, 125.3438,
     "dcf3e3b4040339359dc638a225e4a9a9", "3a632d902abfd32312c44985bbfa116e"},
    {"EurostileLTStd.otf", 17.0F, "Race 1/12", 13, 5, 0, -13, 94, 2, 93.9219,
     "b5a357832c951250c72c2a03f42518f2", "b5e494715cc5845040943494d686d665"},
    {"EurostileLTStd.otf", 17.0F, "AVg Wq", 13, 5, 0, -13, 66, 4, 65.9219,
     "773533e76f50dd1fb0afcb0d3156f127", "9c7ce8e7e9552947488c41a209e6721b"},
    {"EurostileLTStd.otf", 17.0F, "\xC3\x89v\xC3\xA8nement", 13, 5, 0, -17, 88, 0, 87.6094,
     "2d3e9602efeb9aa1dc995b089e51d645", "50d5ab5b4b8910276dc3b43037f88c00"},
};

TEST(Text, SamePixelsAsTheReference) {
  auto depot = std::filesystem::path(RR3_SOURCE_DIR) / "game" / "files" / ".depot";
  if (!std::filesystem::exists(depot / kCases[0].file)) GTEST_SKIP() << "no game data";
  for (const auto& c : kCases) {
    SCOPED_TRACE(std::string(c.file) + " " + c.text);
    std::string error;
    auto font = Font::open(depot / c.file, c.size, error);
    ASSERT_TRUE(font) << error;
    EXPECT_EQ(font->ascent(), c.ascent);
    EXPECT_EQ(font->descent(), c.descent);
    auto box = font->bounds(c.text);
    EXPECT_EQ(box.left, c.left);
    EXPECT_EQ(box.top, c.top);
    EXPECT_EQ(box.right, c.right);
    EXPECT_EQ(box.bottom, c.bottom);
    EXPECT_NEAR(font->length(c.text), c.length, 1e-3);
    Gray canvas(160, 48);
    font->draw(canvas, 3.3, 30.6, c.text);
    EXPECT_EQ(rr3::gamefiles::md5Hex(canvas.pixels), c.drawn);
    auto small = rr3::engine::text::resize(canvas, 97, 48);
    EXPECT_EQ(rr3::gamefiles::md5Hex(small.pixels), c.resized);
  }
}

TEST(Text, MissingFontSaysWhy) {
  std::string error;
  EXPECT_FALSE(Font::open("/nonexistent/font.ttf", 12.0F, error));
  EXPECT_FALSE(error.empty());
}

}  // namespace
