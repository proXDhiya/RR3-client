#include <gtest/gtest.h>

#include "gamefiles/TestApk.h"
#include "gamefiles/infrastructure/BinaryXml.h"

namespace rr3::gamefiles {
namespace {

TEST(BinaryXml, ReadsTheVersionNameOfTheManifest) {
  auto document = test::manifest("manifest", {{"versionCode", "1499"}, {"versionName", "14.0.1"}});
  EXPECT_EQ(binaryXmlAttribute(document, "manifest", "versionName"), "14.0.1");
  EXPECT_EQ(binaryXmlAttribute(document, "manifest", "versionCode"), "1499");
}

TEST(BinaryXml, ReadsUtf8StringPools) {
  auto document = test::manifest("manifest", {{"versionName", "13.5.0"}}, true);
  EXPECT_EQ(binaryXmlAttribute(document, "manifest", "versionName"), "13.5.0");
}

TEST(BinaryXml, AnswersNothingForAnAbsentAttributeOrElement) {
  auto document = test::manifest("manifest", {{"versionCode", "1"}});
  EXPECT_FALSE(binaryXmlAttribute(document, "manifest", "versionName").has_value());
  EXPECT_FALSE(binaryXmlAttribute(document, "application", "versionCode").has_value());
}

TEST(BinaryXml, AnswersNothingForDamagedDocuments) {
  auto document = test::manifest("manifest", {{"versionName", "14.0.1"}});
  EXPECT_FALSE(binaryXmlAttribute({}, "manifest", "versionName").has_value());
  EXPECT_FALSE(
      binaryXmlAttribute({'<', '?', 'x', 'm', 'l'}, "manifest", "versionName").has_value());
  for (std::size_t cut = 0; cut < document.size(); cut += 7) {
    test::Bytes part(document.begin(), document.begin() + static_cast<std::ptrdiff_t>(cut));
    auto value = binaryXmlAttribute(part, "manifest", "versionName");
    EXPECT_TRUE(!value.has_value() || *value == "14.0.1") << cut;
  }
}

}  // namespace
}  // namespace rr3::gamefiles
