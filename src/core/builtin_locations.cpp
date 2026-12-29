// The locations built into the .asi, as JSON in the same form as RydeMeEscortLocations.json. In a file of its own: it is big.
#include "builtin_locations.h"

#include "locations_data.h"

namespace locations {

std::string builtInText() { return std::string(reinterpret_cast<const char*>(kBuiltInLocations), sizeof kBuiltInLocations); }

}  // namespace locations
