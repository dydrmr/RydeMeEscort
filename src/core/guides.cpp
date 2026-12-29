#include "guides.h"

#include <cmath>

namespace guides {
namespace {

using game::Position;

Position between(const Position& a, const Position& b, float t) {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

struct Seen {
    bool in = false;
    float x = 0, y = 0;
};

Seen look(const Position& at) {
    Seen s;
    s.in = game::toScreen(at, s.x, s.y);
    return s;
}

// The last point in view on the way from IN, which is, to OUT, which isn't.
Seen edge(const Position& in, const Seen& from, const Position& out) {
    Seen best = from;
    float near = 0, far = 1;
    for (int i = 0; i < 6; i++) {
        const float half = (near + far) / 2;
        const Seen s = look(between(in, out, half));
        if (s.in) near = half, best = s;
        else far = half;
    }
    return best;
}

void labelOver(const Seen& head, float size, const std::string& text, std::uint32_t rgba, const std::string& note) {
    if (!head.in) return;
    float y = head.y;
    for (const std::string& t : {note, text}) {  // from the bottom up
        if (t.empty()) continue;
        y -= size * 1.2f;
        game::drawText(t.c_str(), head.x - game::textWidth(t, size) / 2, y, size, rgba, false);
    }
}

}  // namespace

std::vector<Position> ring(const Position& middle, float radius, int pieces) {
    std::vector<Position> points;
    for (int i = 0; i <= pieces; i++) {
        const float angle = static_cast<float>(i % pieces) * 6.2831853f / static_cast<float>(pieces);
        points.push_back({middle.x + std::cos(angle) * radius, middle.y + std::sin(angle) * radius, middle.z});
    }
    return points;
}

void path(const std::vector<Position>& points, float width, std::uint32_t rgba) {
    Seen last;
    for (std::size_t i = 0; i < points.size(); i++) {
        const Seen now = look(points[i]);
        if (i && (last.in || now.in)) {
            const Seen a = last.in ? last : edge(points[i], now, points[i - 1]);
            const Seen b = now.in ? now : edge(points[i - 1], last, points[i]);
            game::drawLine(a.x, a.y, b.x, b.y, width, rgba);
        }
        last = now;
    }
}

void post(const Position& foot, const Post& shape, const std::string& text, std::uint32_t rgba, const std::string& note) {
    const Position top{foot.x, foot.y, foot.z + shape.height};
    const Seen head = look(top);
    if (!head.in && !look(foot).in) return;
    path(ring(foot, shape.radius, shape.pieces), shape.width, rgba);
    path({foot, between(foot, top, 0.5f), top}, shape.width, rgba);
    labelOver(head, shape.text, text, rgba, note);
}

void label(const Position& at, float size, const std::string& text, std::uint32_t rgba, const std::string& note) {
    labelOver(look(at), size, text, rgba, note);
}

void arrow(const Position& from, float heading, float length, float width, std::uint32_t rgba) {
    const float dx = -std::sin(heading), dy = std::cos(heading), head = length * 0.25f;
    const Position tip{from.x + dx * length, from.y + dy * length, from.z};
    const auto wing = [&](float side) {
        return Position{tip.x - (dx + dy * side * 0.7f) * head, tip.y - (dy - dx * side * 0.7f) * head, tip.z};
    };
    path({from, tip}, width, rgba);
    path({wing(-1), tip, wing(1)}, width, rgba);
}

}  // namespace guides
