#include "seating.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace seating {
namespace {

// Metres to the right of the car's centre line, and ahead of its middle.
float sideways(const game::Position& car, float heading, const game::Position& p) {
    return (p.x - car.x) * std::cos(heading) + (p.y - car.y) * std::sin(heading);
}
float ahead(const game::Position& car, float heading, const game::Position& p) {
    return -(p.x - car.x) * std::sin(heading) + (p.y - car.y) * std::cos(heading);
}

}  // namespace

std::vector<game::Seat> assign(const game::Position& car, float heading, const std::vector<game::Position>& peds) {
    using game::Seat;
    std::vector<Seat> seats(peds.size(), Seat::RearRight);
    if (peds.size() == 1) {
        seats[0] = sideways(car, heading, peds[0]) < 0 ? Seat::RearLeft : Seat::RearRight;
        return seats;
    }
    std::vector<std::size_t> order(peds.size());  // left to right, as they stand, so paths don't cross
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return sideways(car, heading, peds[a]) < sideways(car, heading, peds[b]);
    });
    if (order.empty()) return seats;
    seats[order[0]] = Seat::RearLeft;
    if (order.size() >= 3) {
        const bool secondAhead = ahead(car, heading, peds[order[1]]) > ahead(car, heading, peds[order[2]]);
        seats[order[1]] = secondAhead ? Seat::FrontPassenger : Seat::RearRight;
        seats[order[2]] = secondAhead ? Seat::RearRight : Seat::FrontPassenger;
    }
    return seats;
}

game::Position doorPoint(const game::Position& car, float heading, game::Seat seat) {
    const float side = seat == game::Seat::RearLeft ? -1.7f : 1.7f;
    const float forward = seat == game::Seat::FrontPassenger ? 0.4f : -0.8f;
    const float c = std::cos(heading), s = std::sin(heading);
    return {car.x + side * c - forward * s, car.y + side * s + forward * c, car.z};
}

}  // namespace seating
