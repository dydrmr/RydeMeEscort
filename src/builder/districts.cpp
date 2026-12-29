#include "districts.h"

#include <algorithm>
#include <cmath>

#include "nlohmann/json.hpp"

namespace districts {
namespace {

using json = nlohmann::ordered_json;

double rounded(float v) { return std::round(v * 100.0) / 100.0; }

double turn(const Point& a, const Point& b, const Point& c) {
    return (static_cast<double>(b.x) - a.x) * (static_cast<double>(c.y) - a.y) -
           (static_cast<double>(b.y) - a.y) * (static_cast<double>(c.x) - a.x);
}

bool within(const Point& a, const Point& b, const Point& p) {  // P, on the line through A and B, is between them
    return p.x >= std::min(a.x, b.x) && p.x <= std::max(a.x, b.x) && p.y >= std::min(a.y, b.y) && p.y <= std::max(a.y, b.y);
}

bool meet(const Point& a, const Point& b, const Point& c, const Point& d) {
    const double t1 = turn(a, b, c), t2 = turn(a, b, d), t3 = turn(c, d, a), t4 = turn(c, d, b);
    if (((t1 > 0) != (t2 > 0)) && ((t3 > 0) != (t4 > 0)) && t1 != 0 && t2 != 0 && t3 != 0 && t4 != 0) return true;
    return (t1 == 0 && within(a, b, c)) || (t2 == 0 && within(a, b, d)) || (t3 == 0 && within(c, d, a)) ||
           (t4 == 0 && within(c, d, b));
}

Point between(const Point& a, const Point& b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

}  // namespace

std::string dump(const std::vector<District>& list) {
    json items = json::array();
    for (const District& d : list) {
        json corners = json::array();
        for (const Point& p : d.corners) corners.push_back({{"x", rounded(p.x)}, {"y", rounded(p.y)}, {"z", rounded(p.z)}});
        json item = {{"name", d.name}};
        item["type"] = d.type;
        item["corners"] = corners;
        items.push_back(item);
    }
    const json root = {{"version", 1}, {"districts", items}};
    return root.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

bool parse(const std::string& text, std::vector<District>& out, std::string& error) {
    std::size_t index = 0;
    try {
        const json root = json::parse(text);
        std::vector<District> next;
        for (const auto& j : root.at("districts")) {
            index++;
            District d;
            d.name = j.at("name").get<std::string>();
            d.type = j.value("type", std::string());
            for (const auto& c : j.at("corners"))
                d.corners.push_back({c.at("x").get<float>(), c.at("y").get<float>(), c.value("z", 0.0f)});
            next.push_back(d);
        }
        out = next;
        return true;
    } catch (const json::exception& e) {
        error = e.what();
        const auto tag = error.find("] ");
        if (tag != std::string::npos) error.erase(0, tag + 2);
        if (index) error = "district " + std::to_string(index) + ": " + error;
        return false;
    }
}

bool crossesItself(const District& d) {
    const auto& p = d.corners;
    const std::size_t n = p.size();
    if (n < 4) return false;
    for (std::size_t i = 0; i < n; i++)
        for (std::size_t j = i + 2; j < n; j++) {
            if (i == 0 && j == n - 1) continue;  // neighbours, over the end
            if (meet(p[i], p[i + 1], p[j], p[(j + 1) % n])) return true;
        }
    return false;
}

bool inside(const District& d, float x, float y) {  // as regions::areaAt does it
    const auto& p = d.corners;
    if (p.size() < 3) return false;
    bool in = false;
    for (std::size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
    return in;
}

Point middle(const District& d) {
    double x = 0, y = 0, z = 0;
    for (const Point& p : d.corners) x += p.x, y += p.y, z += p.z;
    const double n = d.corners.empty() ? 1 : static_cast<double>(d.corners.size());
    return {static_cast<float>(x / n), static_cast<float>(y / n), static_cast<float>(z / n)};
}

void size(const District& d, float& width, float& height) {
    width = height = 0;
    if (d.corners.empty()) return;
    float west = d.corners[0].x, east = west, south = d.corners[0].y, north = south;
    for (const Point& p : d.corners) {
        west = std::min(west, p.x), east = std::max(east, p.x);
        south = std::min(south, p.y), north = std::max(north, p.y);
    }
    width = east - west, height = north - south;
}

double area(const District& d) {
    const auto& p = d.corners;
    double twice = 0;
    for (std::size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        twice += static_cast<double>(p[j].x) * p[i].y - static_cast<double>(p[i].x) * p[j].y;
    return std::fabs(twice) / 2;
}

std::vector<Line> inView(const Point& a, const Point& b, int steps, bool dashed, const Project& project) {
    std::vector<Line> out;
    steps = std::max(1, steps);
    float x0 = 0, y0 = 0;
    bool seen0 = project(a, x0, y0);
    for (int i = 1; i <= steps; i++) {
        const float t0 = static_cast<float>(i - 1) / static_cast<float>(steps), t1 = static_cast<float>(i) / static_cast<float>(steps);
        float x1 = 0, y1 = 0;
        const bool seen1 = project(between(a, b, t1), x1, y1);
        if (!(dashed && i % 2 == 0) && (seen0 || seen1)) {
            Line line{x0, y0, x1, y1};
            if (seen0 != seen1) {  // halve the way to the edge of the view
                float in = seen0 ? t0 : t1, off = seen0 ? t1 : t0;
                float ex = seen0 ? x0 : x1, ey = seen0 ? y0 : y1;
                for (int k = 0; k < 7; k++) {
                    const float half = (in + off) / 2;
                    float hx = 0, hy = 0;
                    if (project(between(a, b, half), hx, hy)) in = half, ex = hx, ey = hy;
                    else off = half;
                }
                if (seen0) line.x2 = ex, line.y2 = ey;
                else line.x1 = ex, line.y1 = ey;
            }
            out.push_back(line);
        }
        x0 = x1, y0 = y1, seen0 = seen1;
    }
    return out;
}

}  // namespace districts
