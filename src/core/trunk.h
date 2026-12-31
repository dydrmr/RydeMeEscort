// The lid of the car's trunk while Ryders put their suitcases in or take them out.
#pragma once

namespace trunk {

bool open();   // asks for it to be open; true once it is (or has had its time). Call it until then
bool shut();   // the same for shut; true also when it was never opened by us
void letGo();  // the ryde is off: shut, without waiting

}  // namespace trunk
