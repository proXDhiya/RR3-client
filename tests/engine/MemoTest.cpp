// Task 18, the menus' text measurements kept per font and text.
#include <gtest/gtest.h>

#include "engine/runtime/Memo.h"

namespace rr3::engine {
namespace {

TEST(TextMeasuresTest, KeepsAnObjectPerFontAndText) {
  TextMeasures kept;
  EXPECT_FALSE(kept.find(1, u"99"));
  EXPECT_FALSE(kept.keep(1, u"99", 0x1000));
  EXPECT_EQ(kept.find(1, u"99"), 0x1000U);
  EXPECT_FALSE(kept.find(2, u"99"));  // another font
  EXPECT_FALSE(kept.find(1, u"98"));  // another text
  EXPECT_TRUE(kept.contains(1, u"99"));
}

TEST(TextMeasuresTest, PushesOutTheLeastRecentlyUsed) {
  TextMeasures kept(2);
  kept.keep(1, u"a", 0xA);
  kept.keep(1, u"b", 0xB);
  kept.find(1, u"a");  // "b" is now the oldest
  EXPECT_EQ(kept.keep(1, u"c", 0xC), 0xBU);
  EXPECT_EQ(kept.size(), 2U);
  EXPECT_FALSE(kept.contains(1, u"b"));
  EXPECT_TRUE(kept.contains(1, u"a"));
}

TEST(TextMeasuresTest, HoldsSixHundredByDefault) {
  TextMeasures kept;
  for (std::uint64_t i = 0; i < TextMeasures::kCapacity; ++i) {
    EXPECT_FALSE(kept.keep(i, u"x", i + 1));
  }
  EXPECT_EQ(kept.keep(9999, u"x", 1), 1U);
}

TEST(TextMeasuresTest, AFlushGivesBackEveryObject) {
  TextMeasures kept;
  kept.keep(1, u"a", 0xA);
  kept.keep(2, u"a", 0xB);
  auto all = kept.takeAll();
  EXPECT_EQ(all.size(), 2U);
  EXPECT_EQ(kept.size(), 0U);
  EXPECT_FALSE(kept.find(1, u"a"));
}

}  // namespace
}  // namespace rr3::engine
