// sscanf as bionic's: the asset list line format the game parses, at every edge of its text.
#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <vector>

#include "engine/runtime/libc/Format.h"

namespace {

using rr3::engine::libc::Arguments;

class Pointers final : public Arguments {
 public:
  explicit Pointers(std::vector<void*> p) : p_(std::move(p)) {}
  std::uint64_t integer() override { return reinterpret_cast<std::uint64_t>(p_.at(at_++)); }
  double floating() override { return 0; }

 private:
  std::vector<void*> p_;
  std::size_t at_ = 0;
};

constexpr const char* kLine = "%511[^\t]\t%n%63[^\n]\n%n";

void same(const char* text) {
  char a1[512] = "x", b1[64] = "x", a2[512] = "x", b2[64] = "x";
  int n1 = -7, m1 = -7, n2 = -7, m2 = -7;
  int host = std::sscanf(text, kLine, a1, &n1, b1, &m1);  // NOLINT
  Pointers args({a2, &n2, b2, &m2});
  auto ours = rr3::engine::libc::scan(text, kLine, args);
  SCOPED_TRACE(std::string("text '") + text + "'");
  EXPECT_EQ(ours, host);
  EXPECT_EQ(n2, n1);
  EXPECT_EQ(m2, m1);
  EXPECT_STREQ(a2, a1);
  EXPECT_STREQ(b2, b1);
}

TEST(Scan, AssetListLineAsTheCLibrary) {
  same("/a.dat\t0123\t5\t5\n/b.dat\tff\t1\t1\n");
  same("/b.dat\tff\t1\t1\n");
  same("/b.dat\tff\t1\t1");
  same("\n");
  same("");
  same("\t\n");
  same("/only-path\n");
}

TEST(Scan, DataOffsetsWithCrLfAsTheCLibrary) {
  int a1 = -7, n1 = -7, a2 = -7, n2 = -7;
  const char* text = "#SEC:MAX_IMAGES:24\r\n#SEC:bin:39\r\n";
  int host = std::sscanf(text, "#SEC:MAX_IMAGES:%d\n%n", &a1, &n1);  // NOLINT
  Pointers args({&a2, &n2});
  EXPECT_EQ(rr3::engine::libc::scan(text, "#SEC:MAX_IMAGES:%d\n%n", args), host);
  EXPECT_EQ(a2, a1);
  EXPECT_EQ(n2, n1);
  char s1[64] = "x", s2[64] = "x";
  int v1 = -7, m1 = -7, v2 = -7, m2 = -7;
  const char* line = "FFT_FONT_BIGNUMBERS,195\r\nFFT_X,1\r\n";
  host = std::sscanf(line, "%[A-Z0-9_],%d\n%n", s1, &v1, &m1);  // NOLINT
  Pointers more({s2, &v2, &m2});
  EXPECT_EQ(rr3::engine::libc::scan(line, "%[A-Z0-9_],%d\n%n", more), host);
  EXPECT_STREQ(s2, s1);
  EXPECT_EQ(v2, v1);
  EXPECT_EQ(m2, m1);
}

}  // namespace
