// Location types: reading the free text typed in the editor, and which types are busy at which hour.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace categories {

enum class Category {
    Residential, Entertainment, Shopping, Restaurant, FastFood, Bar, Theater, StripClub, Sport, Hotel, Motel,
    AirportDepart, AirportArrive, Religious, Office, School, Factory, Medical, Clinic,  // Medical: hospitals, open all day
    Retail  // shops with opening hours (Shopping has none)
};

using Set = std::uint32_t;  // one bit per Category
constexpr Set bit(Category c) { return Set{1} << static_cast<int>(c); }

// "Fast Food", "fast-food" and "fastfood" all match. 0 for a word the mod doesn't know.
Set parse(const std::string& type);
Set of(const std::vector<std::string>& types);
// For fees, which tell apart types that share a category: an airport type (airport, airportarrival, airportdeparture,
// airportprivate and their spellings) and a cruise terminal ("cruise").
bool isAirport(const std::string& type);
bool isCruise(const std::string& type);
// Who rides to and from where. An airline terminal (airport, airportarrival, airportdeparture and their spellings; not
// airportprivate): only from or to a hotel or motel, a home (apartment, house ...) or an office: tourists, locals going
// away, business travellers. A cruise terminal: only from or to a hotel or motel, or a home.
bool isAirlineTerminal(const std::string& type);
bool airportPartner(const std::string& type);
bool cruisePartner(const std::string& type);
// The tourists of HotelAttractions: guests of a hotel, resort or motel, and the places they come to see. Only the word
// "attraction" itself, not the types that share its category (museum, casino, gallery, spa ...).
bool isLodging(const std::string& type);
bool isAttraction(const std::string& type);
// For the bags Ryders carry (bags.h): narrower than the categories, which put liquor and gun shops with these.
bool isGrocery(const std::string& type);  // grocery, supermarket
bool isOffice(const std::string& type);
bool isMarina(const std::string& type);
bool isHome(const std::string& type);     // a house or an apartment
bool isRetail(const std::string& type);   // retail, shopping, mall
bool isBeach(const std::string& type);  // only the word "beach"
bool isGym(const std::string& type);    // only the word "gym"

Set pickupsAt(int hour);
Set dropOffsAt(int hour);
// Types with opening hours: clinics 7 am to 9 pm, retail 10 am to 10 pm. Others are always open.
bool openAt(Category c, int hour);
// A location whose every type is closed at this hour: no rides from or to it.
bool closedAt(Set types, int hour);

}  // namespace categories
