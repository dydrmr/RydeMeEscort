// Street names: the road codes GET_STREET_NAME_AT_COORD gives, and the names the game shows for them.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <string>

#include "street_names.h"

namespace streets {

// "Shore Dr"; null for a road the table doesn't have, and for 0.
inline const char* known(std::uint32_t code) {
    const auto* end = std::end(street_names::kRoads);
    const auto* it = std::lower_bound(std::begin(street_names::kRoads), end, code,
                                      [](const street_names::Road& r, std::uint32_t c) { return r.code < c; });
    return it != end && it->code == code ? it->name : nullptr;
}

// For the debug window and the log: the name, the code ("0x00000001") for a road the table doesn't have, "none" for 0.
inline std::string name(std::uint32_t code) {
    if (!code) return "none";
    if (const char* n = known(code)) return n;
    char text[16];
    std::snprintf(text, sizeof(text), "0x%08X", code);
    return text;
}

// For the panels: the street in front of a stop's area, "Shore Dr, Ocean Beach, Vice Beach". At a junction the game may
// give only the crossing: then that one. The area alone without a street we know by name (never a code).
inline std::string inFront(std::uint32_t street, std::uint32_t crossing, const std::string& area) {
    const char* n = known(street ? street : crossing);
    if (!n) return area;
    return area.empty() ? std::string(n) : std::string(n) + ", " + area;
}

}  // namespace streets
