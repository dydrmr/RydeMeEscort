#include "regions.h"

#include <iterator>

#include "custom_districts.h"
#include "regions_data.h"

namespace regions {
namespace {

using regions_data::kOutlines;
using regions_data::kPoints;
using regions_data::Outline;

template <class Point>
bool inside(const Point* p, std::size_t count, float x, float y) {
    bool in = false;
    for (std::size_t i = 0, j = count - 1; i < count; j = i++)
        if ((p[i][1] > y) != (p[j][1] > y) && x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0])
            in = !in;
    return in;
}

template <class Point>
double area(const Point* p, std::size_t count) {
    double twice = 0;
    for (std::size_t i = 0, j = count - 1; i < count; j = i++)
        twice += static_cast<double>(p[j][0]) * p[i][1] - static_cast<double>(p[i][0]) * p[j][1];
    return twice < 0 ? -twice / 2 : twice / 2;
}

bool inside(const Outline& o, float x, float y) { return inside(kPoints + o.first, o.count, x, y); }
double area(const Outline& o) { return area(kPoints + o.first, o.count); }

}  // namespace

std::vector<District>& custom() {
    static std::vector<District> list = custom_districts::builtIn();
    return list;
}

Area areaAt(float x, float y) {
    Area out;
    double best[5] = {0, 0, 0, 0, 0};  // the smallest region found so far, by kind
    for (const Outline& o : kOutlines) {
        if (!inside(o, x, y)) continue;
        std::string* slot = o.kind == 4 ? &out.neighbourhood : o.kind == 3 ? &out.city : o.kind == 1 ? &out.county : nullptr;
        if (!slot) continue;
        const double a = area(o);
        if (slot->empty() || a < best[o.kind]) {
            *slot = o.name;
            best[o.kind] = a;
        }
    }
    for (const District& d : custom()) {  // the smallest wins here too, over the game's neighbourhoods
        if (d.corners.size() < 3 || !inside(d.corners.data(), d.corners.size(), x, y)) continue;
        const double a = area(d.corners.data(), d.corners.size());
        if (!out.neighbourhood.empty() && a >= best[4]) continue;
        if (out.around.empty()) out.around = out.neighbourhood;  // the game's, on the first of ours
        out.neighbourhood = d.name;
        best[4] = a;
    }
    return out;
}

// A region's name as the screen shows it: the game's own names are kept for lookups (areas.cpp), and the few that
// read like internal ids get a proper one here.
std::string shown(const std::string& name) {
    if (name == "port vc") return "Port Vice City";
    return name;
}

std::string line(const Area& area) {
    const std::string hood = shown(area.neighbourhood), city = shown(area.city);
    if (!hood.empty() && !city.empty() && hood != city) return hood + ", " + city;
    if (!hood.empty()) return hood;
    if (!city.empty()) return city;
    return shown(area.county);
}

std::size_t count() { return std::size(kOutlines); }

bool centre(const std::string& name, float& x, float& y) {
    for (const District& d : custom()) {
        if (d.name != name || d.corners.empty()) continue;
        double sx = 0, sy = 0;
        for (const auto& p : d.corners) sx += p[0], sy += p[1];
        x = static_cast<float>(sx / static_cast<double>(d.corners.size()));
        y = static_cast<float>(sy / static_cast<double>(d.corners.size()));
        return true;
    }
    double best = -1;
    for (const Outline& o : kOutlines) {
        if (name != o.name) continue;
        const double a = area(o);
        if (a <= best) continue;
        best = a;
        double sx = 0, sy = 0;
        for (std::size_t i = 0; i < o.count; i++) sx += kPoints[o.first + i][0], sy += kPoints[o.first + i][1];
        x = static_cast<float>(sx / o.count);
        y = static_cast<float>(sy / o.count);
    }
    return best >= 0;
}

}  // namespace regions
