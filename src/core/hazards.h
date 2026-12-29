// The car's hazard lights at pickup and drop-off spots (HazardsAtStops): on while stopping there, off again when the
// ryde drives on or everyone is out. The player's own choice wins: hazards already on are left alone, and hazards the
// player switches off at a stop stay off until the next one.
#pragma once

namespace hazards {

void update(bool atStop);  // every frame
void reset();              // forgets the stop, without touching the lights

}  // namespace hazards
