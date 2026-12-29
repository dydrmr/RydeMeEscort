// Everything the mod needs from the game. The mod logic only sees this file,
// so a different script hook means writing one new implementation of it.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace game {

struct Position {
    float x, y, z;
};

// ---- Player and vehicle -----------------------------------------------------
// True only while the player is in a vehicle; gives that vehicle's position and heading.
bool vehiclePose(Position& position, float& radians);

// Both return false while there is no player ped (menus, loading screens).
bool playerPosition(Position& out);
bool playerHeading(float& radians);
bool playerDead();
int wantedLevel();

struct VehicleStatus {
    std::uint64_t model;
    int passengerSeats;  // 0 when the game doesn't say
    float health;        // 0..1
    unsigned sideDoors = 0;      // bits: 1 front left, 2 front right, 4 rear left, 8 rear right (0: none, or not said)
    unsigned doorBones = 0;      // the same from the model's own door bones, and 16 for a middle (sliding) door
    int doorCount = 0;           // the game's count, bonnet and boot included (for the log)
    bool driver = true;          // the player is in the driver's seat
    bool companion = false;      // the other lead is in the car, or beside it
    bool seatTaken = false;      // someone alive is in a passenger seat
};
// False while the player is on foot.
bool vehicleStatus(VehicleStatus& out);
bool deadBodyAboard();  // a dead ped in a passenger seat of the player's vehicle
void closePassengerDoors();
// While on, nobody in the world takes notice of the player (valets, police). Safe to call every frame.
void setImmunity(bool on);
// The game's own hazard lights (not the two indicators). The mod's car is the one it last switched them on in, until it
// switches them off or forgets it; with none it is the car the player is in.
struct HazardState {
    bool on = false;
    bool held = false;       // locked, as the game's vehicle menu leaves them when it switches them on or off
    bool indicator = false;  // one of the indicators is on without them
};
bool hazardState(HazardState& out);  // false: no such car
bool switchHazards(bool on);         // false when it couldn't
void forgetHazards();

// ---- Screen -----------------------------------------------------------------
// Screen size in pixels. Drawing coordinates below run 0..1 of it.
void screenSize(int& width, int& height);
// Colours are 0xRRGGBBAA. size is text height as a fraction of screen height. Draw every frame.
void drawBox(float x, float y, float w, float h, uint32_t rgba);
// x is the text's left edge, or its right edge when rightAligned.
void drawText(const char* text, float x, float y, float size, uint32_t rgba, bool rightAligned);
// The panel's icons. False when they can't be drawn (the panel then draws a text arrow).
enum class Icon { ArrowAhead, ArrowAheadRight, ArrowRight, ArrowBehindRight, ArrowBehind, ArrowBehindLeft, ArrowLeft,
                  ArrowAheadLeft, Chevrons, Star, Dot,
                  PhoneBackground, PhoneJason, PhoneLucia, PhoneOther, PhoneLogo, StarHalf,  // the phone app's art (tools/make-phone-art.py)
                  // the tab bar's icons, pink for the open tab (On) and grey (Off), and the notices' icons
                  // (tools/make-app-icons.py)
                  TabHomeOn, TabHomeOff, TabHotZonesOn, TabHotZonesOff, TabPromotionsOn, TabPromotionsOff, TabInboxOn,
                  TabInboxOff, TabMeOn, TabMeOff, AlertRain, AlertEvening, AlertBeach, AlertCruise, AlertAirport,
                  AlertRush, BonusTrophy,
                  // the driver panel's route: person, checkmark, and the pin before and after the pickup
                  BadgePickup, BadgePickedUp, BadgeDropoffNext, BadgeDropoff,
                  NamePill };  // the app's name under its tile (tools/make-name-pill.py)
// A rectangle with rounded corners, filled with a fade from FROM to TO (top to bottom, or left to right when ACROSS),
// or only its outline LINE wide; RADIUS and LINE as fractions of the screen's height (ViceHook 0.24.0 drawGradient).
// False when this ViceHook can't (draw a plain box then).
bool drawRounded(float x, float y, float w, float h, std::uint32_t from, std::uint32_t to, bool across, float radius,
                 float line = 0);
// The game's picture blurred in a rectangle (fractions of the screen), STRENGTH a fraction of its height (ViceHook
// drawBlur, 0.21.0; needs ViceHook.ini [overlay] in_frame=1). Nothing on an older ViceHook.
void drawBlur(float x, float y, float w, float h, float strength);
bool drawIcon(Icon icon, float x, float y, float w, float h, float opacity = 1.0f);  // fractions of the screen, like drawBox
// Where a point in the world is on the screen (fractions of it). False when it is out of view.
bool toScreen(const Position& at, float& x, float& y);
// A straight line on the screen; WIDTH a fraction of its height (ViceHook 0.11.0; nothing on an older one).
void drawLine(float x1, float y1, float x2, float y2, float width, std::uint32_t rgba);
// How wide drawText draws TEXT at SIZE, as a fraction of the screen width.
float textWidth(const std::string& text, float size);

// ---- Map ----------------------------------------------------------------------
// The game's blip style values (64-bit). A style of 0 means no blip of that kind.
// modifier is added to the target blip when not 0; passengerParam is the passenger blip's extra value.
void removeBlip(int blip);

// ---- World markers ------------------------------------------------------------
// A chevron the game draws in the world, pointing down.
struct MarkerHandle {
    std::uint64_t a = 0, b = 0;
};
bool createMarker(const Position& at, float yawRadians, float scale, MarkerHandle& out);
// May replace the marker, which is why the handle is updated. False when it could not be kept.
bool moveMarker(MarkerHandle& marker, const Position& at, float yawRadians, float scale);
void removeMarker(const MarkerHandle& marker);
void clearOldMarkers();  // ones a reload of the mod left behind

// ---- Settings the hooks need ------------------------------------------------------
struct Tuning {
    float markerOpacity = 0.5f;  // 0..1
};
void tune(const Tuning& tuning);

// The way to a ride's pickup or drop-off on the map and minimap: a mission-style GPS route to a marker of the mod's own
// or, when this ViceHook or game build can't make one, the map waypoint.
void setRoute(const Position& at);
void clearRoute();  // never a waypoint of the player's
// The player's own map waypoint, when they ask for one in the app. False when it can't be set.
bool setWaypoint(const Position& at);


// ---- Input --------------------------------------------------------------------
struct Input {
    enum Kind {
        NewStopKey, AddSpawnKey, UndoKey, MissionKey, DeclineKey, HonkKey, PhoneToggle,
        Text, Backspace, Enter, Cancel,
        // While the app is open on the phone (phoneAppCapture): its own navigation, kept from the game.
        AppUp, AppDown, AppLeft, AppRight, AppSelect, AppBack
    };
    Kind kind;
    std::string text;  // UTF-8, for Text
};
// Next key press since the last call, oldest first. False when there are none.
bool nextInput(Input& out);
// Sets the key for an action from its name in the .ini ("L", "F6", "End"). False if the name is unknown.
bool bindKey(Input::Kind action, const std::string& name);
// Keeps the keyboard from the game for this frame. Call every frame while typing.
void captureKeyboard();

// ---- Time -----------------------------------------------------------------------
void clockTime(int& hours, int& minutes);
int dayOfWeek();  // 0 Sunday ... 6 Saturday
// The game clock's date and time as the natives give them (month as GET_CLOCK_MONTH returns it, 0-based in GTA V).
struct ClockDate { int year, month, day, weekday, hours, minutes, seconds; };
ClockDate clockDate();
std::uint64_t milliseconds();
bool paused();  // the game's own clock has stopped
// The pause menu stops scripts, which would leave the last frame on screen. This takes it off.

// ---- World doors ----------------------------------------------------------------
// Buildings' doors and fence gates (not cars'). ID is the game's own.
struct DoorState {
    bool locked = false;
    float open = 0;                      // 0 shut, 1 or -1 wide open
    bool barred = false, stuck = false;  // more of the game's flags, for the log and the debug drawings
    bool ours = false;                   // unlocked by the mod: between unlockDoor and giveBackLock
    bool broken = false;
};
struct Door {
    std::uint64_t id = 0;
    Position at{};
    DoorState state;
};
// The doors within RANGE metres of any of AROUND. Each call looks through only a part of the world's objects: call it
// every frame, and all of them come by within a second. Empty when this ViceHook or game build can't.
// THINGS gets every object, door or not, within kTouch of one of them.
struct Thing {
    std::uint64_t a = 0, b = 0;  // the object's handle
    std::uint64_t model = 0;
    Position at{};
    bool door = false;
    bool felt = false;  // by feelAround: right in front of them, wherever its origin is
};
constexpr float kTouch = 3;
std::vector<Door> doorsNear(const std::vector<Position>& around, float range, std::vector<Thing>& things);
bool doorState(std::uint64_t id, DoorState& out);  // false: no such door any more
void unlockDoor(std::uint64_t id);    // for everyone, until giveBackLock
void openDoor(std::uint64_t id);      // swings it open, or shut; a locked door ignores it
void shutDoor(std::uint64_t id);
void giveBackLock(std::uint64_t id);  // undoes unlockDoor: the lock is again what the game wants
void lockDoor(std::uint64_t id);
// For the debug drawings: the objects within RANGE metres of AROUND that are doors or gates, by the game's word or by the
// name of their model, whether or not the game keeps a lock for them. Like doorsNear, each call looks through a part of the world, on a round of its own.
struct DoorObject {
    std::uint64_t a = 0, b = 0;  // the object's handle
    std::uint64_t id = 0;        // the door's, 0: none, or not asked for yet (doorId)
    std::uint64_t model = 0;
    Position at{};
    bool isDoor = true;     // false: only its model's name says so, the game doesn't treat it as a door
    const char* name = "";  // the model's, when known
};
struct DoorLook {
    bool hasState = false;  // false: the game says nothing about its lock
    DoorState state;
    bool measured = false;  // false: its size isn't known, CORNERS are a 1 m bar at its origin
    Position corners[4]{};  // of its upright face as it stands now: two at the bottom, then the two above them, back round
};
std::vector<DoorObject> doorObjectsNear(const Position& around, float range);  // nothing while driving fast
// The door's id. The game remembers every door asked about and has room for only so many: ask for few. 0: none, or full.
std::uint64_t doorId(const DoorObject& door);
bool doorLook(const DoorObject& door, DoorLook& out);  // false: it is gone

// ---- Peds ----------------------------------------------------------------------
// A ped the mod is looking after. Opaque to the mod.
struct PedHandle {
    std::uint64_t a = 0, b = 0;
    std::uint32_t originalGroup = 0;  // relationship group to give back on release
};
enum class Seat { FrontPassenger = 0, RearLeft = 1, RearRight = 2 };
struct PedStatus {
    bool exists = false, dead = false, fleeing = false, seated = false, visible = false;
    Position position{};
};

// wealth 0..3 picks the kind of person. Takes a few frames to return: call only from the spawning script.
bool spawnPed(const Position& at, float radians, int wealth, PedHandle& out);
PedStatus pedStatus(const PedHandle& ped);
// Friend of the player, and ignores the events that would make it panic.
void makePassenger(const PedHandle& ped);
void standStill(const PedHandle& ped, int ms);
// SPEED: a move blend ratio (1 walk, 2 run, 3 sprint).
void walkToPlayer(const PedHandle& ped, float speed = 1.0f);
void walkTo(const PedHandle& ped, const Position& at, float speed = 1.0f);
void movePed(const PedHandle& ped, const Position& at);
// The speed of whatever the ped is walking to now (a move blend ratio: 1 walk, 2 run, 3 sprint). Lasts a frame: call
// it every tick while it should hold (the task speeds above may be ignored in GTA VI).
void setPace(const PedHandle& ped, float speed);
// 1 male, 0 female (IS_PED_MALE), -1 when the ped is gone.
int pedIsMale(const PedHandle& ped);
// The player's car's condition, each 0..1: body and engine health (1 = like new) and dirt (0 = clean, 1 = filthy).
// GET_VEHICLE_BODY_HEALTH / GET_VEHICLE_ENGINE_HEALTH / GET_VEHICLE_DIRT_LEVEL (0x08DEC77710F86AAA, GTA VI's own
// hash, from VISE). GTA VI gives 0..1 where GTA V gave 0..1000 (dirt 0..15): both are read. False: not in a car.
struct CarCondition {
    float body = 1, engine = 1, dirt = 0;
};
bool carCondition(CarCondition& out);
// What the game sells the player's car for, from its own price list, and the car's id in that list. False on foot, for a
// car that isn't in it, or when the list can't be read (carPricesKnown: only in the game builds it is known for).
struct CarPrice {
    int dollars = -1;
    std::uint32_t item = 0;
};
bool carPrice(CarPrice& out);
bool carPricesKnown();
void enterVehicle(const PedHandle& ped, Seat seat, int ms, float speed = 1.0f);
bool seatDoorOpen(Seat seat);  // the player's car's door for SEAT is open, or opening
void placeInSeat(const PedHandle& ped, Seat seat);
void leaveVehicle(const PedHandle& ped, bool immediately);
// A line of the game's own ambient speech: the first of CONTEXTS (speech context hashes, e.g. 0x9C023ECA generic_greet)
// the ped's voice has, said to the player (PLAY_PED_AMBIENT_SPEECH_NATIVE with its request filled as the game's scripts
// fill it). The game picks the recording. False: none said (no such line in the voice, or the ped is gone).
bool sayLine(const PedHandle& ped, std::initializer_list<std::uint32_t> contexts);
// Holds a ped where it is (far away, the ground under it may not be loaded yet).
void holdPed(const PedHandle& ped, bool hold);
// This frame PED and THING don't bump into each other. Call every frame.
void passThrough(const PedHandle& ped, const Thing& thing);
// What stands around PED, who is at AT: RAYS rays of kFeel metres, in new directions each call. This finds any door in
// plain view of them, also one doorsNear can't; the doors are added to DOORS and all objects struck to THINGS. Returns
// how many rays ended where. Needs ViceHook 0.32.0: all 0 on an older one.
struct Felt {
    int walls = 0, objects = 0, others = 0, clear = 0;  // the map itself; objects; people and cars; nothing
};
constexpr float kFeel = 4;
Felt feelAround(const PedHandle& ped, const Position& at, int rays, std::vector<Door>& doors, std::vector<Thing>& things);
// Whether the rain reaches PED: Covered when something is straight above them within 60 m (tried in game).
// Unknown: the game gave no answer, or ViceHook is older than 0.32.0. People and birds overhead don't count.
enum class Sky { Unknown, Open, Covered };
Sky skyAbove(const PedHandle& ped);
// Uses the nearest seat or other scenario spot within radius metres, if there is one.
void useSeat(const PedHandle& ped, const Position& at, float radius, int ms);
bool usingSeat(const PedHandle& ped);
// One of the game's scenarios, by its id, where PED stands, until cutScenario or another order. Takes a moment to load.
void startScenario(const PedHandle& ped, std::uint32_t scenario);
bool inScenario(const PedHandle& ped);     // doing one, also while beginning or ending it
void cutScenario(const PedHandle& ped);    // break it off without its ending (putting the sunscreen away takes 4 to 5 s)
void stopTasks(const PedHandle& ped);      // drop all they do this instant; the pose may jump
// The game's ped groups. The handle is empty if the game would not make one.
struct GroupHandle {
    std::uint64_t a = 0, b = 0;
};
GroupHandle groupPeds(const PedHandle* peds, int count);  // the first one leads
void ungroup(GroupHandle group);
int addPedBlip(const PedHandle& ped);  // 0 when there is none
// Back to an ordinary pedestrian. The mod must forget the ped afterwards.
void releasePed(const PedHandle& ped);

// ---- Shopping bags (see bags.h) --------------------------------------------------
struct BagHandle {
    std::uint64_t a = 0, b = 0;
};
struct BagModel {
    const char* name;      // the game's name of the model
    std::uint64_t key;     // its key (ViceHook's menu/spawnlist.h)
    std::uint32_t carry;   // the game's way of carrying it
};
void prepareBag(const BagModel& model, const PedHandle& ped);  // asks the game to load the way of carrying it
bool bagReady(const BagModel& model, const PedHandle& ped);    // it is loaded
bool makeBag(const BagModel& model, const PedHandle& ped, BagHandle& out);  // beside PED. Takes a few frames: only from the spawning script
void handOverBag(const BagModel& model, const BagHandle& bag, const PedHandle& ped);  // into PED's left hand, a moment later
bool holdsBag(const BagHandle& bag, const PedHandle& ped);
void removeBag(const BagHandle& bag);               // out of the hand it is in, if any, and out of the world

// ---- Road distance ---------------------------------------------------------------
// The driving distance between two points from the game's route planner, nothing shown on the map. It takes a few
// frames: start it, then ask each frame until it is done. Failed: no route (a stop off the road network, the planner
// not answering), the caller uses the straight line instead.
enum class RouteState { Pending, Done, Failed };
int roadDistanceStart(const Position& from, const Position& to);  // a ticket, never 0
RouteState roadDistance(int ticket, float& metres, std::string& why);  // Done/Failed are reported once
void roadDistanceCancel(int ticket);

// The same, but this one stays with leader.
void releaseFollower(const PedHandle& ped, const PedHandle& leader);

// ---- Money ----------------------------------------------------------------------
enum class Account { BuckMe, Cash };
// Owes the player DOLLARS. False when this game build or ViceHook can't pay. True means it will be paid:
// paymentsTick() (called from the spawn fiber) does it, see payments.h.
bool payPlayer(Account account, long long dollars);
// What the account holds, -1 when it can't be read now; and paying into it. True: the game took it, and the balance
// follows a moment later.
long long balance(Account account);
bool deposit(Account account, long long dollars);
void paymentsTick();

// ---- The phone app ----------------------------------------------------------------
// "RydeMe Escort": a tile on the phone's home screen. Selecting it arrives as Input::PhoneToggle.
// These are the values its screen can show (published for the UI to bind to).
struct DriverApp {
    bool online = false;
    long long buckMe = 0, cash = 0;
    int trips = 0;
    int ratingTenths = 50;  // 50 = 5.0 stars
};
void publishDriverApp(const DriverApp& app);  // call every frame; cheap
bool phoneAppFocused();
// Whether the game's own RydeMe app is on the phone's home screen (it comes with the story, with BuckMe): 1 yes, 0 no,
// -1 not known yet (the phone hasn't been opened since the mod loaded: its tiles are read as it opens).
int gameRydeMeOnPhone();
// Show our tile on the phone (from the next time it opens) or take it off. Call every frame; cheap.
void showPhoneTile(bool shown);
// The red dot on our tile, as on a game app with news (ViceHook 0.33.0; an older one shows none). Call every frame, after
// showPhoneTile; cheap.
void phoneTileDot(bool on);
// While ON (call every frame), the phone's navigation is the app's: the pad's d-pad, A and B, and the keys the runner
// binds to them (VODKA's bindings.ini; else Up, Down, Left, Right, Enter, Esc and Backspace), are kept from the game
// (ViceHook blockGameInput / blockGameKey, and holdGamePad where there is one), so the phone neither moves off the tile nor closes, and arrive as
// Input::AppUp ... AppBack instead (the left stick too, which can't be kept from the game). After ON ends, those stay blocked until they are let go, so the press that closed the
// app doesn't reach the game as a new one.
void phoneAppCapture(bool on);
// The app's own screen on the in-game phone (ViceHook 0.24.0 phoneScreenShow): the drawing calls between
// phoneScreenBegin and phoneScreenEnd go into a layer shown on the phone's 512 x 1024 screen, over the game's, while the
// phone is open. Coordinates and sizes are then fractions of that screen (x of 512, y and text sizes of 1024).
// phoneScreenBegin is false when this ViceHook can't (older than 0.24.0): draw nothing then. phoneScreenHide gives the
// game's screen back, only if ours is showing (the screen is one slot shared by all plugins).
bool phoneScreenBegin();
void phoneScreenEnd();
void phoneScreenHide();
// Who the player is: "Jason", "Lucia", or the game's character hash in hex when it is neither known value.
std::string playerCharacter();  // the RydeMe Escort tile has focus on the open phone
// The weather for the debug window: "Clouds" or, mid-change, "Clouds > Rain 42%" (unknown types in hex), the rain
// level ("0.35", 0..1) and the wind speed ("4.2 m/s").
struct WeatherText { std::string state, rain, wind; };
WeatherText weather();
// The street at a point and the first other street there (a crossing): GET_STREET_NAME_AT_COORD, which looks at the
// road nodes within about 40 m. 0 = none (or the roads there aren't loaded). False if the call can't be made.
bool streetAt(const Position& at, std::uint32_t& street, std::uint32_t& crossing);
// The player's car's velocity (world, m/s) and its forward direction (world unit vector). False: not in a car.
struct Motion {
    Position velocity, forward;
};
bool vehicleMotion(Motion& out);
// The player's car's collision natives, raw, for the debug window (what they report in GTA VI is being found out):
// HAS_ENTITY_COLLIDED_WITH_ANYTHING, _GET_COLLISION_INTENSITY (a guide name, unchecked) and
// HAS_ENTITY_BEEN_DAMAGED_BY_ANY_VEHICLE / _OBJECT / _PED. The damage flags are sticky in GTA V, so they are cleared
// (CLEAR_ENTITY_LAST_DAMAGE_ENTITY) after each read that finds one set: each set flag is a new hit. False: not in a car.
struct Collision {
    bool collided = false;
    float intensity = 0;
    bool byVehicle = false, byObject = false, byPed = false;
};
bool carCollision(Collision& out);
// Traffic, for the late timer (held_up.h). Ask each frame while the player's car stands; forgetTraffic once it drives.
enum class Light { Unknown, Green, Amber, Red };
Light lightAhead();  // at the car's side of the junction ahead (Unknown: no junction, no lights, or it can't be read)
struct NearCar {
    Position at, forward;
    float speed = 0;          // m/s
    bool atRedLight = false;  // ordinary traffic, and the game holds its driver at a red light
};
// The vehicles within RANGE metres. Looked through a few per call, so the first ones come after some frames.
const std::vector<NearCar>& carsNear(float range);
void forgetTraffic();
float rainLevel();  // 0 (dry) to 1 (pouring): GET_RAIN_LEVEL

// ---- Files and messages ---------------------------------------------------------
// Files in the mod's folder.
enum class Read { Ok, Missing, Failed };
// TEXT added to the end of NAME; HEADER first when the file is new. False when it can't be written.
bool appendFile(const char* name, const std::string& text, const std::string& header);
Read readFile(const char* file, std::string& content);
bool writeFile(const char* file, const std::string& content);  // replaces the file in one step
void deleteFile(const char* file);  // for good; nothing happens when there is none
void notify(const std::string& text);

// Notification sounds, played like a phone's (not placed in the world).
enum class Sound { RideRequest, LogOn, LogOff, Pickup, RideComplete, RydeAccepted };  // the order of the clips in sound_vicehook.cpp
void setSoundVolume(int percent);  // 0 = silent
void playSound(Sound sound);
void stopSounds();
void log(const std::string& text);

}  // namespace game
