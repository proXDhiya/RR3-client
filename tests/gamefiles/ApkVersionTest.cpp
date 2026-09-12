#include <gtest/gtest.h>

#include "gamefiles/domain/ApkVersion.h"

namespace rr3::gamefiles {
namespace {

TEST(ApkVersion, ReadsMajorMinorPatch) {
  auto version = ApkVersion::parse("14.0.1");
  ASSERT_TRUE(version.has_value());
  EXPECT_EQ(version->text(), "14.0.1");
}

TEST(ApkVersion, OrdersByNumberNotText) {
  EXPECT_LT(*ApkVersion::parse("9.9.9"), *ApkVersion::parse("10.0.0"));
  EXPECT_EQ(*ApkVersion::parse("14.0.1"), *ApkVersion::parse("14.0.1"));
}

TEST(ApkVersion, RefusesWhatIsNotAVersion) {
  for (const char* text : {"", "14", "14.0", "14.0.1.2", "14.0.x", "-1.0.0", "14..1", "14.0.1 ",
                           "v14.0.1", "10000.0.0"}) {
    EXPECT_FALSE(ApkVersion::parse(text).has_value()) << text;
  }
}

}  // namespace
}  // namespace rr3::gamefiles
