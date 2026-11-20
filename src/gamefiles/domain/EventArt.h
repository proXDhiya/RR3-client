// What the series of earlier years need from the game's own files to show and run.
// Pictures: each series has an entry in data/lud.dat.nct (a layout folder and named values, among
// them the pictures of its screens). This game version no longer holds the pictures of most series
// before 2021, so their windows came up grey. Every picture is still in the game under another
// name or for another series (the car's sales picture, the same sponsor logo, the background of a
// newer series with the same car). Nothing is drawn or downloaded.
// Screens: a series of 2016 to 2018 names a layout folder with its own copies of some screens. The
// game now looks for the reward card stack those copies lack and crashes. Such a copy is replaced
// by the game's current screen of that name.
// Retired cars: a car's description holds the time its licence ran out. A hub card whose series'
// car is retired hides itself, so the NASCAR and V8 Supercars series never showed.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "gamefiles/domain/FlatTable.h"

namespace rr3::gamefiles {

struct SeriesLayout {
  std::uint32_t series = 0;
  std::string folder;
  std::vector<std::pair<std::string, std::string>> values;
};
struct SeriesLayouts {
  std::uint32_t version = 0;
  std::vector<SeriesLayout> entries;
};
// the series layout table (data/lud.dat.nct); none when it has another format
std::optional<SeriesLayouts> readSeriesLayouts(const Bytes& lud);
Bytes writeSeriesLayouts(const SeriesLayouts& table);

// every picture of the game's menu picture sheets, as "<sheet folder>/<name>.png"
class Pictures {
 public:
  explicit Pictures(std::set<std::string> all);
  bool has(const std::string& path) const { return all_.count(path) != 0; }
  // a picture the game holds for a missing picture of a series ("" when there is none); kind:
  // car_image, sponsor_image or a background
  std::string standIn(const std::string& kind, const std::string& value) const;
  // the large poster, the splash poster and the card background of a round hub card for a series
  // (named by its layout folder, else its title): those of the newer series most alike it
  std::optional<std::array<std::string, 3>> posters(const std::string& name) const;

 private:
  std::set<std::string> all_;
  std::map<std::string, std::set<std::string>> folders_;  // series folder: its pictures
  template <typename Need>
  std::optional<std::pair<std::string, std::string>> best(const std::string& folder,
                                                          Need need) const;
  template <typename Need>
  std::optional<std::pair<std::string, std::string>> family(const std::string& name,
                                                            Need need) const;
};
// the image names of a picture sheet (sprites.android.atlas, XML)
std::vector<std::string> atlasImages(const std::string& atlas);
// the table with every missing picture pointed at one the game holds; how many changed
int repairPictures(SeriesLayouts& table, const Pictures& pictures);

// where the retirement time is in a car's description (vehicles/data/<id>_<name>.bin)
std::optional<std::size_t> retirementAt(const Bytes& desc);
// the car file names of the car list (vehicles/data/cardesc.list)
std::vector<std::string> carFiles(const Bytes& list);

// the part names (id_string) of a screen
std::set<std::string> screenParts(const std::string& screen);
// whether a screen of an old layout folder lacks a reward card stack the current screen has
bool lacksCardStack(const std::set<std::string>& current, const std::set<std::string>& own);

}  // namespace rr3::gamefiles
