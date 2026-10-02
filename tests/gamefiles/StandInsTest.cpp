// Stand-ins for missing game files, by the reference's rule and scores.
#include <gtest/gtest.h>

#include <set>

#include "gamefiles/domain/StandIns.h"

namespace {

using rr3::gamefiles::planStandIns;
using rr3::gamefiles::similarity;

TEST(StandIns, SimilarityIsDifflibsRatio) {
  EXPECT_DOUBLE_EQ(similarity("bldg_003_wall.etc.dds.z", "bldg_005_wall.etc.dds.z"), 0.9565217391304348);
  EXPECT_DOUBLE_EQ(similarity("wheel_racing6.m3g", "wheel_racing5.m3g"), 0.9411764705882353);
  EXPECT_DOUBLE_EQ(similarity("engine_accel.decomp", "engine2_accel.decomp"), 0.9743589743589743);
  EXPECT_DOUBLE_EQ(similarity("abc", ""), 0.0);
}

TEST(StandIns, SameFileElsewhereFirst) {
  std::set<std::string> here{"Tracks/newyork/bridge.etc.dds.z"};
  auto plan = planStandIns({{"Tracks/newyork/bridge.etc.dds.z", "aa"}, {"Tracks/newyork2021/bridge.etc.dds.z", "aa"}},
                           [&here](const std::string& p) { return here.contains(p); });
  EXPECT_EQ(plan.at("Tracks/newyork2021/bridge.etc.dds.z"), "Tracks/newyork/bridge.etc.dds.z");
}

TEST(StandIns, AlikeFileOfTheSameKindInTheSameArea) {
  std::set<std::string> here{"vehicles/wheels/racing5/wheel.m3g", "vehicles/wheels/racing5/wheel.etc.dds.z"};
  auto plan = planStandIns({{"vehicles/wheels/racing5/wheel.m3g", "1"},
                            {"vehicles/wheels/racing5/wheel.etc.dds.z", "2"},
                            {"vehicles/wheels/racing6/wheel.m3g", "3"}},
                           [&here](const std::string& p) { return here.contains(p); });
  EXPECT_EQ(plan.at("vehicles/wheels/racing6/wheel.m3g"), "vehicles/wheels/racing5/wheel.m3g");
}

TEST(StandIns, NothingForOtherFormatsOtherFoldersOrUnalike) {
  std::set<std::string> here{"Tracks/a/x.etc.dds.z"};
  auto plan = planStandIns({{"Tracks/a/x.etc.dds.z", "1"},
                            {"Tracks/a/y.dxt.dds.z", "2"},
                            {"gui_assets/z.etc.dds.z", "3"},
                            {"Tracks/b/completely_other_name_here.m3g", "4"}},
                           [&here](const std::string& p) { return here.contains(p); });
  EXPECT_TRUE(plan.empty());
}

}  // namespace
