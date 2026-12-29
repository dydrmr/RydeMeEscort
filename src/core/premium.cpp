#include "premium.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace premium {
namespace {

// From the game's own price list, by the names it shows.
constexpr std::uint32_t kWork[] = {
    0x20BEDDD0u,  // Dibnah
    0x38535C4Cu,  // Flatdeck
    0x0B1572C3u,  // Dump
    0x30D2C28Bu,  // Ripley
    0x857D2C7Cu,  // Dashound
    0x7A190FE3u,  // Bus
    0x6BE1FC10u,  // Airport Bus
    0x43E58E02u,  // Biff
    0x3C1D32DAu,  // '99 Stockade
    0xB6D96B85u,  // Pumper
    0xA87A2B1Du,  // Rubble
    0xE0A7310Bu,  // Ambulance
    0x2E990E83u,  // Ambulance
    0x11DB89EEu,  // CR5013
    0x5151E9DDu,  // D7700
    0xD4BEDE66u,  // Furrow TC 2350
    0xDD757AA7u,  // Wastelander
    0xD5270EA7u,  // '81 Phantom Custom
    0x421E1234u,  // Packer
    0x15AFFB9Du,  // Hauler
    0xCC038C12u,  // '82 Crawler
    0x62201986u,  // TH42 Telehandler
    0x2427D956u,  // B3000 Excavator
    0xBF5A505Eu,  // Bulldozer
    0x4CF2E1ECu,  // '99 Fieldmaster
    0x1D4E18E2u,  // Rental Bus
    0x0969402Au,  // Shuttle
    0x62C87711u,  // '97 Benson
    0xC0B7755Bu,  // Boxville
    0x661952A8u,  // Mule
    0x00F409E4u,  // '80 Yankee
    0x1A92CCE7u,  // Taco Van
    0x47A92CFEu,  // Airtug
    0x3699E536u,  // Marquis
    0x090E2137u,  // Squalo
    0x183E006Du,  // Sea Enchantress
    0x8EC6F5C1u,  // Seacab
    0xDC91EBD7u,  // Pontoon
    0xCED71527u,  // Airboat 09
    0xCB65C5C9u,  // Swamp Blaster
};

}  // namespace

bool workVehicle(std::uint32_t item) { return std::find(std::begin(kWork), std::end(kWork), item) != std::end(kWork); }

bool qualifies(int price, std::uint32_t item, int cutoff, float condition, float least) {
    return cutoff > 0 && price >= cutoff && !workVehicle(item) && condition >= least;
}

int charge(int fare) { return fare > 0 ? static_cast<int>(std::lround(static_cast<float>(fare) * kShare)) : 0; }

}  // namespace premium
