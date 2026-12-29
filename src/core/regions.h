// The map's own named regions: the game's region outlines for
// counties, cities and towns, and neighbourhoods, built into the mod (regions_data.h, made by tools/make-regions.py
// from the game's shape files), and a point-in-polygon test. Works for any x, y (a drop-off far away too): no native,
// no hook. Names are the game's own (from ViceHook's place list).
#pragma once
#include <array>
#include <string>
#include <vector>

namespace regions {

// The named regions that hold a point, the smallest of each kind; empty where there is none.
struct Area {
    std::string neighbourhood, city, county;  // city: a city or town
    std::string around{};  // the game's own neighbourhood there, when NEIGHBOURHOOD is one of the mod's districts
};
Area areaAt(float x, float y);

// For the panel: "Neighbourhood, City", either alone, or the county when there is neither ("Ocean Beach, Vice Beach",
// "Decor District, Vice City", "Kelly County"). Empty outside every region.
std::string line(const Area& area);
// A region's name as the screen shows it ("port vc" -> "Port Vice City").
std::string shown(const std::string& name);

std::size_t count();  // the game's outlines built in

// The mod's own districts, which count as neighbourhoods: marked in game with the districts builder and built in
// (custom_districts.h, made by tools/make-districts.py). TYPE: the demand type (surge::profileName), empty for none.
struct District {
    std::string name, type;
    std::vector<std::array<float, 2>> corners;
};
std::vector<District>& custom();  // the tests add to it

// The middle of the named region (the average of its outline's points; the largest region of that name). False when
// no region has that name.
bool centre(const std::string& name, float& x, float& y);

}  // namespace regions
