# RydeMe Escort: the full guide

Everything the mod does, every setting, and how to build it. For a short introduction see the [README](../README.md).

With debug on (off by default, see Settings) a window at the lower right shows X, Y, Z and heading (radians).

## Coverage area

Right now, the pickup and drop-off places focus on Vice City. Future updates will expand to other parts of Leonida. Where there is
no place within 1.5 km of you, you can't log on: the app says you're outside the escorting zone. You can
add places of your own, see "Collecting locations".

## Missions

Sit at the wheel of a vehicle with at least 3 passenger seats and rear doors, alone, and press **M**. (A car whose back
seats are reached past the front ones is refused, as passengers get stuck; so is one with somebody in a passenger seat, or
with your companion, the other lead, in it or within 15 m. The same goes for each new request during a shift.) While "Searching for Ryders..." is up, a
**Ryde Escort request** panel pops up under it (with the request chime): the pickup and drop-off, how far away and how
long the trip is, the riders, the estimated fare (with the fare and its add-on charges listed above it when there are
any add-ons), and a 15 s countdown (a bar and the seconds left). Press **M** to accept (while a request is up, M
accepts instead of logging off; the phone's Log Off still logs off) and the ryde-accepted chime plays, the panel shows "Accepted" and folds away, and the drive to the
pickup begins. Press **P** to decline it, or let it run out: either way it is turned down quietly; the search goes on and the next request comes after the
usual wait. Once accepted, passengers walk over and get in, you drive them to their
drop-off and are paid a fare, plus a tip if they enjoyed the ride. **M** again logs off: anyone still in the car gets out first.

- Stop at the marker to pick up and drop off.
- Honk (**E**) to hurry passengers along.
- A party waits together at one spawn point. Alone, a passenger takes the nearer
  rear door; two take a rear door each; with three, one rides in front.
- They get at least 45 s (up to 2 min from far off) before being placed in their seat.
- At the destination they walk to one of its spawn points, one in five looks for a
  seat within 3 m, and after 10 s they become ordinary pedestrians.
- The next fare comes 3 to 20 seconds later.
- The panel shows the direction and straight-line distance to the target.
- Missions end if you die, get a wanted level, stay out of the car for 30 s,
  lose a passenger, or wreck the car with passengers aboard.

Pickups and drop-offs depend on the in-game hour and each location's types:
residential, entertainment, shopping, restaurant, fastfood, bar (or club,
nightclub, danceclub), theater, stripclub, sport (or park, beach, gym, golf),
hotel, motel, airportarrive, airportdepart (or just airport), religious, office,
school, factory. Also: grocery, supermarket, convenience and liquor count
as shopping, spa as entertainment, marina as sport and entertainment, bank as
office, airportprivate as airport, and hospital is busy all day. Clinic (or urgentcare, doctor) is its own type,
open 7 am to 9 pm, and retail (also pawn, guns) is its own type, open 10 am to 10 pm: no rides start or end at a
location whose types are all closed. Venue counts as entertainment and theater (evening events), gallery and
sculpture as entertainment, leisure as sport, industry as factory, government as office, and cruise (a cruise
terminal) as airport, both arrivals and departures.
A location needs ped spawns to be a pickup; if none has any,
passengers appear beside the stop.

In the rain, passengers being picked up hurry to the car: below rain level 0.05 (the debug window's Rain row)
they walk as usual; from there their pace rises in step with the rain: a brisk walk in light rain, a run around 0.4,
and from 0.75 a sprint. If rain
starts while they are on their way, they speed up. Only where the rain reaches them: under an awning, a roof or a tree (anything
straight above them within 60 m; it needs ViceHook 0.32.0, on an older one they always hurry) they walk as usual.

Who rides where: a ride from or to an airline terminal (airportarrival, airportdeparture, or just airport; not
airportprivate) is always paired with a hotel (or resort, motel), a home (apartment, house, residential, condo) or an office
(also business, work): tourists, locals going away, business travellers. A ride from or to a cruise terminal is
always paired with a hotel, motel or a home. Other places never send riders to, or get riders from, those terminals.

## Differences from the GTA V mod

| GTA V | Here | Why |
|---|---|---|
| GPS route on the minimap | A route of the mod's own to a pink marker, as a story mission draws it, so your own waypoint stays. Plus a direction line in the panel | The method comes from VISE |
| Map blips | Passengers get the cyan circle the game uses; the pickup/drop-off has the route's pink marker | Hashes taken from a trace of the game's own calls |
| Road distance | The game's route planner (simulated routes), measured before the request shows; straight line x `RouteFactor` when there is no route | See "Road distance" |
| Game money | Fares are paid into BuckMe, and each tip either with the fare (6 in 10) or all in pocket cash (4 in 10), by ViceHook's `moneyAdd` (0.19.0 or newer, game build 1.0.2.1; see below). Totals are also kept in `RydeMeEscort.json` | No native adds money |
| Chevron markers | The game's own race chevron, made with its marker system, off by default: over passengers walking to the car (`PassengerMarkers=1`) and over the stop (`TargetMarker=1`), in the cyan of your waypoint route | Found in [gta6-gps-hud](https://github.com/garuspl/gta6-gps-hud) |
| Hazard lights | Come on by themselves as you stop at a pickup or drop-off spot, and go off when everyone is in, or 4 seconds after everyone is out (`HazardsAtStops=1`, the default; 0 = never). Hazards you switched on yourself are left alone, and so are ones you switch off at a stop | The game's own hazard lights, so steering doesn't cancel them |
| Locked fence gates and house doors | Unlocked while passengers walk to the car, and after the drop-off to their spot (for up to a minute): they push them open themselves, or after 3 s of standing at one it swings open. A passenger who stands still for 6 s on the way is sent on again, and may walk through an object in their way. Once everyone is in, or at their spot, it is shut and locked again | Needs ViceHook 0.14.0. Goes by distance (locked doors within 8 m of a walking passenger), so a stop's passenger spots can be by a front door behind a fence |
| Valets and onlookers | While you are stopped on a mission, nobody reacts to you (`StopImmunity`) | Best effort: see the ini |
| Dirty-car refusal | Not included | Dirt level can't be read |
| Taxis, limousines, street hails | Not included: every fare comes from RydeMe dispatch | The mod is for RydeMe drivers |
| Zone names | Not included | No native gives the district of a position |
| Calming nearby peds | Only your passengers | Nearby peds can't be listed reliably |
| Named celebrity passengers | Not included | Those are GTA V characters |

Two bugs were fixed rather than copied: a damaged-car fare is now scaled by the
car's health (it rounded to all or nothing), and Sunday counts as the weekend.
Passenger wealth (Low, Med, High, Max) makes a tip likelier and bigger (see "Tips"). A location's wealth is the least
wealth of the passengers picked up there: each request rolls the passengers' own, from that level up to Max, spread as
the city's riders are (Low 35%, Med 35%, High 20%, Max 10%, among the levels allowed). So a Low stop sends anyone, a
High stop only High and Max passengers. The passengers' wealth picks who spawns, their tip and the surge rule below.

## Screen

The panel (top left; `HudSize` in `[Screen]` makes the panels smaller or larger, 50 to 125%) is a route card in RydeMe's colours:

- Title bar: "RydeMe Escort" and the weekday and time of day (game clock: "Friday 14:05"; `Clock12h=1` for
  "Friday 2:05 pm").
- Route: a round badge for what happens at each stop (a person: pick up; a checkmark: picked up; a pin: drop off), its
  name and, under the name, its area
  with the street in front ("Shore Dr, Ocean Beach, Vice Beach"; see "Areas and streets").
- Estimated fare (bottom, once there is a ride; without the tip): "Estimated fare" and the total; with a surge, a small
  line under it lists the parts ("Fare $52 + Airport fee $5 + Surge $16", surge in pink; always in the order fare, premium, fees, surge).

## Fees

A flat $5 "Airport fee" when a ride starts or ends at an airport location (types airportarrival, airportdeparture,
airportprivate, or airport), and a $5 "Port fee" when it starts or ends at a cruise location. Each is charged at most
once a ride (a cruise terminal to the airport pays both). Fees are shown in the estimated fare, paid in full with the
fare (even after a rough ride, which cuts only the fare and surge) and get no tip.
- Progress bar under it: fills pink once the passengers are in, by how much nearer the drop-off you are than the
  pickup was (straight lines, the same distance as "trip"); if you are ever further from the drop-off than that, the
  bar's whole length grows to that distance. Full on arrival.
- Headline: a pink arrow, the distance and the direction word ("0.3 mi right"); "Stop at the marker" with cyan
  chevrons near a stop; otherwise what to do ("Searching for Ryders..." with a spinner, "Drive to the drop off" with `ShowDirection=0`).
  At the right: the trip length, pickup to drop-off in a straight line.
- Route: the pickup and drop-off joined by a cyan line, the leg being driven with a filled badge and in bold.
- Ryde score (during a ride, `ShowComfort=1` in `[Screen]`; 0 hides it): the points left now, and the last 30 seconds as a
  line over a soft fill, with a faint guide at 85 (five stars from there). For 4 seconds after a loss it says what it was
  for ("Hard braking -4", "Bump -5").

Once seated, each passenger has an 80% chance of saying hello, and on opening the door at the drop-off an 80% chance
of saying goodbye, each rolled for that passenger alone, after a pause of their own of up to 1 second, in their own game voice (the
game picks the recording). Which line it is, is random too, among those their voice has (names of the game's own lines):

| When | Lines |
|---|---|
| Hello | `greet_friendly`, or `greet_friendly_male` to Jason and `greet_friendly_female` to Lucia |
| Goodbye, 4 or 5 stars | `goodbye_response`, `thanks_friendly` |
| Goodbye, 3 stars | `generic_disappointed` |
| Goodbye, 1 or 2 stars | `insult_mutter`, `go_to_hell`, `generic_outrage_callout`, `generic_outrage_insult` |
| The driver's hello | `greet_friendly`, `greet_response`, `#030686CD` |
| The driver's goodbye, 4 or 5 stars | `#1EDC3A76` to a man or `#7EED55F4` to a woman, `greet_friendly_farewell`, `thanks_friendly`, `thanks_compliment`, `thanks_clerk`, `#259E7DEA` |
| The driver's goodbye, 1 or 2 stars | `#07CE6366` |
| The driver, after a crash | `#D8A99553`, `generic_disappointed`, `excuse_me`, `generic_curse_med`, `generic_shocked_med`, `#07082FFF` |
| A bump | `bump`, `bump_agitated`, `generic_shocked`, `generic_shocked_high` |
| A crash | `incoming_reaction`, `generic_frightened`, `generic_frightened_high` |

The driver (Jason or Lucia, in their own voice) says hello to the first passenger to get in, a second after they begin to open the car door, and a goodbye to
the first one out (none at 3 stars); driver and passengers wait for each other to finish. After a crash the driver has a
word too, once every passenger has reacted. Lines given by a number have no known name, and those a voice lacks are left out.

Everyone aboard reacts to each bump and each crash the ryde score notices, breaking off what they are saying. A bump is a
landing or a dip, or a light hit ("Bump"); a crash is anything harder ("Crash", "Bad crash", "Wreck"). Scrapes, and being
hit while stopped, are let go, as in the score. A story or a phone call goes on with its next line afterwards. The
lines are in `src/core/remarks.cpp`.

On 60% of the rides with two Ryders or more, one of them tells another a story and the other one answers: the talks people
in the streets have, in the game's own recordings. It is always one that both of them have the lines for; when there is
none, it is a remark and an answer to it, then two to five rounds in which the first one says "chatter" (below), if their voice has it, and the other one gives short answers. On 60% of the rides a Ryder alone is on the phone. Half of these calls come in:
their phone rings (one of twelve ringtones, never the last one again), they look at it and answer. The others they dial, and wait until it's picked up;
after two dialed ones in a row the next one comes in. Then it's their side of a
story, or as often a generic call: "what's up", 3 to 8 short lines picked at random (small talk, answers and mutters their voice
has) and a goodbye. Where their voice has it, about half of those lines are "chatter": one number of the game's (C4F11994) with many
unrelated remarks in it, so it comes several times in a call, each time another recording. The game doesn't say how many there are:
one that stays silent tells the mod, and it takes another. In pauses of 4 to 15 seconds the other end speaks: a thin, tinny voice from the phone, one of five women and five men (two each with a Latino accent or speaking AAVE), the same for the whole call
(`tools/make-walla.py`). On a shorter drive there are fewer lines, and a beep ends every call. If the game gives a Ryder no phone, the call goes on all the same, on speaker (the log line "no phone came out" says what the game answered). A conversation begins at a random point between 10% and 40% of the
way (sooner on a short ride), never within 10 seconds of a crash or hard driving, and only with enough of the drive left
to finish it; otherwise there is none. The story told last isn't told again while they have another. No more lines come
once the drop-off is reached. The numbers are in `src/core/talk_plan.h`. With `Debug=1` the debug window's Conversation
card says whether one is planned and when, or why not, what each Ryder's voice has, and who is speaking.

RydeMe Escort waits for the game's own RydeMe app: until the story puts it on your phone, there is no RydeMe Escort
tile and logging on is refused. (The tile is decided each time the phone opens, from the phone's own apps. For logging
on, the answer is remembered for each character until the phone is opened again.)

Promotions: a new escort's first ryde rated 4 stars or better earns a $150 first-time bonus (a lower one just misses it, with no notice); after that, while you're
online, RydeMe offers up to three at a time, with a lull of a few game hours now and then (so many rydes from a neighbourhood, a streak of rydes rated 5 stars, or of 4 or better, late-night
pickups (offered in the evening, until 5 AM), airport runs), with no notice when a new one comes, each for some game hours, paid to BuckMe when done (a panel under the rating says so, counting the bonus up). They take turns on a card on the app's
Home, and the Promotions tab lists them; select a neighbourhood's promotion there to set a waypoint to it.

The app has tabs along the bottom (Home, Hot Zones, Promotions, Inbox, Me; Left / Right). Home shows your rating and where
you rank among Leonida's escorts in the city you're in (it moves with your rating and rydes, and a little day to day),
the Log On / Off button, tonight's takings while online, a notice when it rains or at a busy time (see "Surge pricing"), and the hot zones taking turns on
a card (select it for the Hot Zones tab). Me has your lifetime stats, your earnings, your ratings, your
ryde history and the settings.

Me > Earnings shows the last 7 game days, a bar for each, with fares, tips and promotion bonuses; Down switches to all time: what
the money was made of (base fares, premium service, fees, surge, tips, bonuses), the three best neighbourhoods and the
best hour of the week. Me > Ratings has the rating, the stars it is made of, what it means for your account, and what
Ryders wrote. Me > Ryde history lists the last 50 rydes. On both, Select opens a ryde's receipt: the charges, the tip and
how it was paid, and the review; Up / Down there goes to the next one. Rydes from before this version have no names,
distances or separate charges on their receipts.

The Inbox holds emails from RydeMe HQ, with the number of unread ones on its tab (no sound, no notice). While any
are unread, the app's tile on the phone has a red dot (ViceHook 0.33.0 or newer; an older one shows no dot). Up / Down pick
one, Select opens it, Up / Down scroll it, Back returns. A welcome with the rules comes first; then emails that follow
your standing (warnings during the grace period, grace period over, warning, suspensions, reinstated, terminated, rehired) as it happens; and at most one
other a game day: milestones, a new best tip of $100 or more, Ryder feedback quoting the review, a weekly statement on
Monday, and company mail every 2 to 3 game days, none repeated until all 49 have come (about four
months of game time); ones that build on another come after it. Each character has their own
mailbox, the last 30 emails and always the welcome. InboxPreview=1 in [Phone] shows one of every email, to read them.

The Hot Zones tab lists up to three places surging near you, with which way and how far they are
and how high a fare there can surge; select one to set a waypoint there (not during a ryde).

The first time a new escort (no rydes yet) opens the app, it welcomes them in three pages: congratulations (with
confetti), a first-shift checklist, and a partner agreement to scroll through before "I agree". Onboarding=Always in
[Phone] shows them every time (to see them again), Off never.

On the phone, select the RydeMe Escort tile to open the app (hovering it shows the game's home screen); the game's
own select works, whatever it is bound to. In the app,
Up / Down (the d-pad) move the highlight, Select (A) presses it and Back (B) goes back. On the keyboard the app uses
the keys your runner gives those pad buttons: under VODKA, whatever its bindings.ini says (F10 > Key bindings; by
default Shift / Enter to select, or Space while driving, R / Backspace to go back, the arrows to move); without one,
Enter, Esc / Backspace and the arrows:
Home has the Log On / Off button and "All stats", which opens a scrolling list of the character's lifetime figures.
Back on Home closes the app. While it is open those buttons are the app's, not the phone's. If a press
still reaches the phone, the app stays open and ViceHook.log says "the game's phone moved too" (a PlayStation pad that
the runner doesn't read through SDL can't be kept from the game; under VODKA, install SDL3 in its launcher).

The driver panel and the rating panel are rounded sheets of frosted glass: the game blurred behind them
(`FrostedPanels=1` in `[Screen]`, off by default; needs ViceHook.ini `[overlay] in_frame=1`, and does not work with
HDR on for now: ViceHook can't draw on the game's 10-bit HDR picture, logs "Direct2D can't draw on the back buffer
(format 24)" and falls back to its own window, where nothing can be blurred. Off, the panels get a darker
see-through background), a navy tint and a hairline edge. The driver panel's title is the "rydeme ESCORT" logo, with
the clock at the right and a thin pink progress line under it; both stops are cyan rounded squares (filled
for the leg being driven). The score chart and the rating panel's bars use the brand's scale: cyan when good, violet at 75%, pink from
50%, over a soft pink fill, with a dashed guide at 75%. Logging off shows the shift's summary on the phone app (see "Phone app"). The icons are PNGs (`assets/icons`, drawn by
`tools/make-icons.py`), embedded in the `.asi` and written to `%TEMP%\RydeMeEscort` for ViceHook's `createTexture`;
without them the panel draws text arrows. Earnings are in the phone app and `RydeMeEscort.json`.

Short animations play when something has just happened, and nothing loops. The rating panel eases open, then its stars fill
by halves (five of them glint), the points count up while the bars grow, and the tip lands last: about 2.6 seconds at most.
On the driver panel a point loss pops in and fades out, a fare that changes during the ryde rolls to its new total, and
one headline fades into the next. A request's countdown pulses in its last five seconds, and "Accepted" pops. On the
phone, the Earnings page's bars grow in, and the shift summary counts up before the rating slides from its old figure to
the new one. They are timed in `src/core/ui.cpp` (the driver panel's in `src/core/hud.cpp`).

## Surge pricing

Like Uber and Lyft, RydeMe charges more when riders outnumber drivers. Real apps measure that live per neighbourhood;
here each area of the map has its own day, after its real Miami counterpart, built from the same blocks (rush hours,
lunch, shops and sights, dinner, nightlife, beach days, cruise ships, flights) in different amounts:

| Area (real place) | Busy |
|---|---|
| Ocean Beach (South Beach) | beach days, evenings, and above all Friday and Saturday nights (2.0 from midnight to 2 am) |
| Washington Beach, Vinewood Beach | beach days and dinner, calmer nights |
| Downtown (Downtown Miami, Brickell) | weekday rush hours (1.8 at 5-6 pm) and lunch; quiet weekends |
| Stockyard (Wynwood) | galleries by day, bars late, Friday and Saturday nights (1.65) |
| Decor District (Design District) | shops by day, dinner, weekends |
| Little Cuba (Little Havana) | lunch, dinner, Calle Ocho nights at weekends |
| Bayside (Bayside Marketplace) | sightseeing, shops and dinner, weekends |
| Peacock Bay (Coconut Grove) | dinner and some nightlife |
| Rockridge (civic blocks) | weekday working hours |
| Tequesta | homes and offices, weekday rush hours |
| La Perle, Crosstown, Balsero, Salton, Southside | homes: mostly the morning rush |
| Starfish, Waxman, Dalton, Catalan and Gloriana Keys, Tequesta Retreat | wealthy islands: few rides, mostly evenings |
| Leaf Links | homes and golf |
| port vc (PortMiami) | cruise mornings and middays; Saturdays and Sundays the big days (2.35) |
| VCIA (Miami International) | flights from 5 am to 11 pm, Fridays and Sundays busiest |
| Vice City elsewhere | the city-wide curve: weekday rush hours, Friday and Saturday nights |
| Other towns; the Keys | rush hours; tourists and evenings |
| Swamp, farmland, small islands | never busy enough to surge on their own |

1 is normal; quiet hours in quiet areas are below it. On top of the area: a bar, club, strip club or entertainment
pickup on a big night adds up to 0.3, an airport arrival 0.15, a weekend evening 0.3 (below), and rain from nothing at level 0.1 or less to 0.6 at
1.0. Any time, there is a 6% chance of a small surge (1.1-1.3x: a game, a concert). The debug window's Mission
section shows "Demand here": the demand where you are now (pink above 1), then Area (the neighbourhood and city
you are in, as the pickup and drop-off sections name them), Area type (its profile, "Business"), Base demand (that
profile's demand for this day and hour), Rain (what the rain adds) and Random (the drift, as a multiplier: demand =
(base demand + rain) x random). The profiles are in
`src/core/surge.cpp`, which area has which in `src/core/areas.cpp`.

**Weekend evenings.** On Friday, Saturday and Sunday from 7 pm to midnight everybody is going out: demand is 0.3 higher
everywhere but at the airport, the port and in the wild, and the app's Home says so ("Friday evening surge"; not with
`Surge=0`). After midnight the Friday and Saturday nights go on as in the table.

**Notices.** Home has a card for one notice at a time, with how high fares can surge: at that place for the beach (Ocean
Beach), the port and the airport, near you for the others. None but the rain's with `Surge=0`. The first of these that applies:

| Notice | When |
|---|---|
| Rain | rain level 0.25 or more; it names the busy time below too |
| Weekend evening | Friday, Saturday and Sunday, 7 pm to midnight |
| Beach day | Saturday and Sunday, 10 am to 4 pm, when it's dry and not overcast, foggy or the like |
| Cruise day | Saturday and Sunday, 7 am to noon |
| Rush hour | Monday to Friday, 7 to 9 am and 5 to 7 pm |
| Airport rush | Friday and Sunday, 6 to 10 am and 4 to 9 pm |

**Beach days bring beach rides.** While it is one (with `Surge=0` too), 25% of the requests start at a beach when there is
one within 2 km of you, and 25% of the Ryders picked up elsewhere go to one, if they aren't flying out or sightseeing (see
below) and a beach is within `MinDistance` and `MaxDistance`. A beach is a location with the type `beach`.

**Demand drifts.** Like real surge zones, each area's demand rises and falls over the minutes: a smooth random wobble
(a new random value every 90 s, eased between, plus two slow waves of 2.5 and 7 minutes), different for every area,
multiplying its demand by up to 20% either way (`SurgeNoise=0.2` in `[Surge]`; 0 turns it off, 0.5 at most). It
moves surge chances and the wait between requests alike; the debug window's "Random" row shows it as a multiplier ("x1.08").

**Busy means quicker requests.** The wait before the next ride request is worked out from the demand where you are
(the next pickup will be near): 3-20 s at normal demand, shrinking to 2-8 s at 1.8 and above.

Not every busy request surges, and how much varies (in steps of 0.1x, up to `SurgeMax`, default 3.5). The surcharge
(fare x (multiplier - 1)) is added to the fare and shown beside it as "+ $Y surge"; tips are figured on the fare
without it. `Surge=0` turns it off. The day comes from the game's clock (GET_CLOCK_DAY_OF_WEEK, 0 = Sunday, as in
GTA V: confirmed in game), the rain level from GET_RAIN_LEVEL (the debug window's Rain row).

**Low-income passengers skip surges.** The surge is rolled with each request's pickup. When it comes up surging and
the passengers rolled are of wealth 0 (Low), they won't pay it and another pickup is tried in its place (logged as
"a wealth 0 passenger, won't pay it"); if none of the tries suit, the next request comes after the usual wait. Without a surge
they ride as always, so surges tilt the rides you get toward better-off areas.

## Premium Escort

In a premium car, most Ryders pay a "Premium service charge" of half the fare on top of it, with a line of its own on
the request and driver panels, and are harder to please. No tip is due on it, and a rough ride cuts it with the fare.
A car is premium when all of these hold:
- the game sells it for `PremiumCarPrice` or more (`[Premium]` in the ini, default 50000 dollars; 0 = off);
- it is in good condition: a few scratches or some dust are fine, real damage or a filthy car isn't;
- it isn't a work vehicle: buses, ambulances, trucks, building machines and boats never count (`src/core/premium.cpp`).

It is decided for each request, by the car you are in then. Ryders of wealth 0 (Low) pay the ordinary fare. Swap the car
or wreck it before they get in and the charge is dropped, with a notice. On a premium ryde everything that goes wrong
costs 1.25 times the points. While logged off in a premium car, the app says so under the Log On button. HQ sends an email
about it right after the welcome, or once to an escort who signed up before there was one.

The price is read from the game's own price list in memory, whose address is known for game 1.0.2.1 only. In any other
version there are no premium rydes and no email, and `ViceHook.log` says so at log on ("car price: ..."); it also gives
the price and condition of the car there.

## Road distance

The fare and the "trip" on the panel use the driving distance from the pickup stop to the drop-off stop, from the
game's own route planner: a simulated route (nothing shows on the map) whose "ETA" is its length in metres, as
OberDriver (MIT) found. It is measured while "Searching for Ryders..." is up, before the request shows (a few seconds
at most). Routes start on the road: the road node nearest the pickup, then nodes 40 and 120 m around it, because a stop on a
car park, a hotel drive or a service road can plan only empty routes; then the drop-off moves to its nearest road
node too. The straight bits from the stops to the route are added. No route (or one shorter than the straight line,
or over 10 times it (bridges)): the straight line x `RouteFactor`, as before. `ViceHook.log` has a `road distance` line for every
fare, so stops that never get a route can be found ("NONE"). The progress bar still uses the straight line.

## Fare length

`MinDistance` and `MaxDistance` (metres, empty by default) limit how long a fare is: the straight line from the pickup
stop to the drop-off stop. Only pickups that have a drop-off within the limits are offered. If no pair of saved
locations fits, fares are chosen as usual.

Both can be set in the phone app too: Me > Settings, "Shortest ryde" and "Longest ryde" (Up / Down picks one, Left /
Right changes it by 0.25 mi, or 0.5 km with `Units=KM`; "Any" = no limit). The page says how many of the pickup spots
have a ryde that fits. A change counts from the next request and is written into the ini a second after the last press,
or on leaving the page; the rest of the file, comments included, stays as it is.

## Rides to the airport's departures

`AirportDepartures` ([Fares], 15 by default) is the percentage of the Ryders who could be flying out that go to an
airline terminal's departures (airportdeparture or airport). They are the ones picked up at a home, hotel, motel or
office from 4 AM to 11 PM (game time; at 4 and 5 AM hotels and motels only), with a departures stop at least 450 m away and within `MinDistance` and
`MaxDistance`. 0 = none, 100 = all of them; empty = departures are picked like any other place, which is rare: they are
a few stops among hundreds. If departures are the only places that fit, they are used whatever the setting. Rides from
arrivals, and to private airfields and cruise terminals, are not affected.

## Hotel guests to attractions

`HotelAttractions` ([Fares], 40 by default) is the percentage of the hotel guests who aren't flying out that go to an
attraction: any location with the type `attraction`, whatever its other types. Museum, casino, gallery and the like don't
count unless the location also has that type. Guests are the Ryders picked up at a hotel, resort or motel, from 6 AM to
midnight (game time), with an attraction at least 450 m away and within `MinDistance` and `MaxDistance`.
`AirportDepartures` is rolled first: with 15 and 40, 15% of the guests fly out and 40% of the other 85% (34%) go
sightseeing. 0 = none, 100 = all who aren't flying out; empty = attractions are picked like any other place.

## Phone app

A RydeMe Escort tile on the phone's home screen (ViceHook 0.10.0+). Its icon is the game's own RydeMe icon (0xDA894B11C537CEA3
on build 1.0.2.1), from the first time the phone opens. The mod still checks the game's tile list each session: if a
game update changed the icon, it uses the new one from the next phone open and says so in ViceHook.log.
(`RydeMePhone.txt`, where earlier versions kept the icon, is no longer used: delete it.)

The app shows the figures of the character you are playing. On foot, Log On
is dimmed with "Get in your car and start earning!" under it (or, in a car without room for 3 passengers, that it is
too small), and selecting the tile does nothing until you are in a car that suits.

While the tile has focus, "RydeMe Escort" shows in a grey pill at the foot of the home screen, like the names of the
game's own apps. The game names only its own, so the mod draws this one (ViceHook 0.24.0 or newer), and it can come a
moment later than the game's.

With ViceHook 0.24.0 or newer the app, once selected, is drawn on the phone's own screen (its
`phoneScreenShow`; no game files change), over the whole screen like the game's own apps:
a pink glow background, the "rydeme ESCORT" logo (the RydeMe logo with a cyan ESCORT pill) and the game's weekday and time ("Friday 14:05"; "Fri 2:05 pm" with `Clock12h=1`), the
driver's round picture in a pink ring (Jason or Lucia; a stand-in for anyone else) with a status dot (cyan online, a hollow grey ring offline), their name and rating with stars (to the nearest half star) and the number of rated rydes, where fares are surging
now ("Surging: Ocean Beach up to 1.8×": up to three neighbourhoods or towns within 3 km, busiest first, rain and
wobble included, or the busiest anywhere when none is that close; with more than one they take turns, 3 s each, the
next sliding in from the right, with a dot for each under them; "No surge right now" when nowhere is; not shown with
Surge=0), the Log On / Log Off pill (with the reason under it when it
is dimmed), and four tiles: time driven, rydes, earnings and distance driven (with passengers aboard). The art is
made by `tools/make-phone-art.py` from `assets/phone/` (the pictures of Jason and Lucia, and the RydeMe logo). The game's home screen is still
live underneath, so the d-pad moves off the tile (the game's screen comes back) and selecting it logs on or off as
before. On a ViceHook older than 0.24.0, or where the
phone can't be drawn on (ViceHook.log says "phone screen: drawing on the phone works", or why it can't), selecting
the tile still logs on or off, but nothing shows. Outside the service area (no saved location within 1.5 km of you) you can't log on: in place of the Log On button
the app says "You're outside our escorting zone" with one of a few cheeky lines ("This is a no-pickup zone. Even we
have standards. Expansion coming soon."), and the mission key gets a notice. The surge pill still points to where it's
busy.

After logging off, the phone app shows the shift's summary in place of the button and the stats for 7 seconds (a thin
pink bar under it runs down; logging on waits until it is over), then the app is back: "SHIFT SUMMARY" and the
time online (game time), what you earned this shift, large, tiles for fares, tips, rydes and distance, and how your
rating moved since the shift began ("Your rating went up!" on a pink banner with confetti and the change, e.g.
"4.67 to 4.82 · 4 five-star rydes", +0.15; "Your rating slipped" with the drop in red; "Rating held steady"; or "No
rated rydes this shift"). The phone's screen is one slot for
all plugins: the mod only takes it while its tile has focus and gives it back as soon as it hasn't.

## Sounds

Logging on and off play the RydeMe log-on and log-off chimes, each new ride request plays the request chime (a single
ding), accepting it plays the ryde-accepted chime (a single, higher ding; letting it time out plays nothing), and
getting within 30 m of the pickup (when it asks you to stop at the marker) plays the pickup chime, and getting within
30 m of the drop-off the same way plays the ride complete chime. Both only count on the stop's own level, no more than
4 m above or below it: driving over an arrivals pickup on the airport's departures road doesn't
(`assets/sounds/`, embedded in the `.asi`, so there is no extra file to install). They are played through ViceHook's `audioPlay`
(Windows' XAudio2, 0.14.0 or newer) like phone notifications, not by the game, because no named native plays a general
sound effect; `audioPlay` reads files, so the mod writes the WAVs once to `%TEMP%\RydeMeEscort`. Sounds can overlap;
the first request still comes 3 to 8 s after logging on, once the log-on chime is over. `SoundVolume` (0 to 100, 0 =
off, default 50) sets their volume. To change a sound, replace
its WAV (16-bit PCM) and run `tools/embed-file.py`, e.g. `tools/embed-file.py assets/sounds/rydeme_request.wav src/vicehook/sounds/rydeme_request.h kRideRequestWav`
(log on: `rydeme_log_on` / `kLogOnWav`, log off: `rydeme_log_off` / `kLogOffWav`, pickup: `rydeme_pickup` / `kPickupWav`, ride complete: `rydeme_ride_complete` / `kRideCompleteWav`, ryde accepted:
`rydeme_ryde_accepted` / `kRydeAcceptedWav`). A Ryder's phone
(`rydeme_call_dial`, `rydeme_call_ringback`, `rydeme_call_end`, `ringtone_*`, and the voice on the other end) has fixed volumes, apart from `SoundVolume` (60%, the voice 50%: `kPhoneVolume` and `kWallaVolume` in `sound_vicehook.cpp`), is heard from where the Ryder is (quieter with distance from the camera, silent 25 m away), and is made by `tools/make-call-sounds.py` and `tools/make-ringtones.py` (the voice: `tools/make-walla.py`). `tools/make-dings.py` makes the request and ryde-accepted chimes from `rydeme_two_dings.wav`.

## Notifications

Messages ("Missions need a car that seats 3 passengers" and the like) use ViceHook's own notification
(`showNotification`): shown in the corner for a few seconds, up to five stacked. (The game's own HUD toast,
`VH_NOTICE_TOAST`, needs a newer ViceHook than the SDK the mod is built with.)

## How money is paid

Payments go through ViceHook's `moneyAdd` (0.19.0 or newer, game build 1.0.2.1), as real payments of the game's own:
cash as a wallet transaction, BuckMe as the game's own deposit into checking. `src/core/payments.cpp` keeps what is
owed, pays within about 2 s and never makes a deposit twice that the game took. `FarePaidTo=BuckMe` is the default;
`Cash` pays fares into pocket cash instead.

- The game holds at most $20,000 in cash and loses what goes over it, so a payment that doesn't fit goes to BuckMe.
- When BuckMe refuses three times (the story hasn't opened the account yet, or ViceHook is older than 0.19.0), takes
  only part of it (full), or shows nothing of it after 10 s, the rest goes to cash. The next fare tries BuckMe again.
- When neither takes it, it stays owed until the game is closed or the plugins are reloaded, and is tried again.
- On a game build ViceHook can't pay in, nothing is paid and the log says so.

BuckMe's history showed payments as "Unknown" with our own earlier code; no way to set that label is known.
`ViceHook.log` lines starting `money:` show each payment, `moneyAdd:` what ViceHook did.

## Settings

`RydeMeEscort.ini`, beside the `.asi`, is created on first start with a comment on each setting, in groups:
[Controls], [Fares], [Surge], [Premium], [Tips], [Screen], [Phone], [Markers] and [Gameplay]. The group
lines are only for reading: a setting works in any group. Press Insert in game after editing it.

An older ini without groups, or one missing settings added since or with retired ones, is rewritten the next time the mod starts: every
setting keeps its value, new settings get their defaults, retired ones go (`ViceHook.log` names both), and the file as it was is kept
as `RydeMeEscort.ini.bak` only until the new one is safely on the disk. Comments you added yourself are not kept. The retired settings are listed in
`src/core/config.cpp` (`kRetired`).

The phone app's Me > Settings page changes these without leaving the game. A change counts at once and is written into the
ini a second after the last press, or on leaving the page; only the lines changed are touched.

| On the page | In the ini | Choices |
|---|---|---|
| Shortest ryde, Longest ryde | `MinDistance`, `MaxDistance` | see "Fare length" |
| Distance units | `Units` (and `AverageSpeed`, rewritten in the new unit) | Miles, Km. Fares stay the same |
| Clock | `Clock12h` | 12-hour, 24-hour |
| Volume | `SoundVolume` | off to 100% by 10, with a chime to hear it |
| HUD size | `HudSize` | 50% to 125% by 5: the panels at the top left, not the phone app |
| Auto hazard lights | `HazardsAtStops` | On, Off |
| Ryder strictness | `DrivingSensitivity` and `CollisionSensitivity` | Relaxed 0.5, Normal 1, Strict 2; "Custom" when the ini has anything else |

Debug is off and is not in the file. To turn on the debug window and the location recording keys (PageUp, PageDown and
Home), add this anywhere in the ini and press Insert in game:

```
[Debug]
Debug=1
```

It stays when the file is rewritten or saved from the phone app; a `Debug=0` is dropped by a rewrite.

For trying out conversations, these can go under `Debug=1` (they do nothing without it, and aren't in the file either):

| Line | |
| --- | --- |
| `ForceRyders=2` | every ryde has this many Ryders, 1 to 3; 0 = as usual |
| `ForceLuggage=1` | every Ryder, anywhere, has a suitcase; 2 = a briefcase, 3 = a duffle bag; 0 = as usual |
| `ForceConversation=1` | every ryde has its conversation: a story with two Ryders or more, a phone call with one |
| `ForceIncomingCall=1` | every ryde has one Ryder, whose phone rings (a forced call begins 4 s after everyone is in) |
| `ForceOutgoingCall=1` | every ryde has one Ryder, who dials someone |

A forced conversation begins once everyone is seated and the hellos are over. `ForceRyders` goes first: with 2 or 3 there
are no calls. With both calls forced it is one or the other at random. A new number of Ryders counts from the next request.

## Weather (debug)

With `Debug=1`, the debug window's Player section shows the weather: the type ("Clouds"), or while it changes, both
types and how far the change has got ("Clouds > Rain 42%"), then the rain level (0 to 1) and the wind speed. A type the
mod has no name for shows as a hex hash and is written to `ViceHook.log` once ("unknown weather type 0x...").

## G-force charts (debug)

With `Debug=1`, while you are in a car the debug window has a G-force section: three small line charts of the last
5 seconds, sampled every 50 ms, on the car's own axes. X lateral (+ right), Y longitudinal (+ speeding up, - braking),
each drawn from -1 to +1 g, and Z vertical, 0 to 2 g (1.00 g at rest: gravity included, as a passenger feels it). The
latest value is at the right. Each point is coloured by the ride score's limits: green while it costs nothing, yellow at
"hard", red from "violent", blending in between.

| Axis | Green up to | Yellow at | Red from |
|---|---|---|---|
| X lateral, Y longitudinal | 0.5 g | 0.7 g | 0.9 g |
| Z vertical (distance from 1 g) | 0.6 g | 1.0 g | 1.5 g |

Leaving the car freezes the charts ("last car") until the next one.

## Ryde score

Every ride starts at 100 points and loses some for each thing that goes wrong. What is left sets the stars and the tip;
the review is about whatever cost the most.

| What goes wrong | Points off | At most |
|---|---|---|
| Rough driving | 2, 4 or 7 for each incident: over 0.5, 0.7 or 0.9 g for 0.4 s (landings and dips: 0.6, 1.0, 1.5 g) | 35 |
| Crashes | 5, 18, 32 or 55: a collision reading from 500, 5,000, 20,000 or 50,000 | 70 |
| Late | none up to the ETA (the road distance at `AverageSpeed`, plus 20%), all of it at twice the ETA. Standing at a red light or behind another car, 6 seconds count as 1 | 25 |
| The car, as they find it | by its body, engine and dirt | 20 |
| Wait at the pickup | none up to 3 minutes, all of it at 10. Red lights and other cars count as for Late | 15 |
| Drop-off | none within 10 m of the marker, all of it at 75 m | 10 |

- Stars: 85 points or more is 5, 70 is 4, 50 is 3, 30 is 2.
- Rough driving is earned back, 1 point for every 4 seconds of smooth driving (not while standing). Quick twitches are free;
  an incident ends after a second of calm, and is charged again every 3 seconds while it goes on.
- Crashes are never earned back. Readings within a second of each other are one crash, priced by the strongest. Scrapes and
  being hit while stopped are free, and the g-forces around a crash don't count as rough driving. Car damage costs no
  points, but still cuts the fare.
- The car: body (full marks down to 95%, little at half), engine (down to 90%, little once it smokes at 40%) and dirt (no
  effect until 75% dirty), weighed 0.4 / 0.35 / 0.25.
- `DrivingSensitivity` and `CollisionSensitivity` in `[Gameplay]` (0 to 3, 1 by default) multiply the points for rough
  driving and for crashes.

`ViceHook.log` gets a `score:` line for each incident, each crash and each ride. With `Debug=1` the Ryde score card shows
every part live, the last loss, what the review would be about, the Ryder's temperament and the score over the last 60
seconds. The rules and numbers are in `src/core/ridescore.h`.

## Waiting at the pickup

Ryders do something while they wait: on their phone, arms crossed, waiting, smoking or having a drink, each of a party something else.
Six in ten do what goes with the place, where there is such a thing: sunscreen at a beach (8 AM to 6 PM, dry), a map at a hotel, ill at a
hospital or clinic, worn out at a gym, photos or a selfie at an attraction. When you stop they break it off at once and walk over; what they had in hand vanishes, as if put in a pocket. With
`Debug=1` its name is shown over the Ryder; `ViceHook.log` has a `waiting:` line for each step. The choices are in `src/core/waits.cpp`.

## Shopping bags

Of the Ryders picked up at shops, 60 in 100 carry a bag, each with a chance of their own; those stand still while they wait. From a grocery or supermarket they walk to the car with a grocery bag in their left hand, those from a retail place with
a shopping bag (a place that is both: a grocery bag). Others carry none. The bag disappears as they open the car door; out of the car again they get it back and walk off with it. If the game doesn't
give them one they come without. The shopping bags are two models in turn; with `Debug=1` the model's name is shown over
the Ryder. `ViceHook.log` has a `bag:` line for each step.

## Luggage

Ryders picked up at an airport or a cruise terminal, or on their way to one or to a hotel, have a suitcase (three in four) or a
duffle bag. Hotel guests on their way to a marina have a duffle bag, one in four of those to a house or an apartment a suitcase or a
duffle bag, and those going anywhere else none. As for briefcases, those between an airport, a cruise terminal or a hotel and an office have a briefcase, and so do those picked up at an
office of wealth 1 or more, or going to one from home. That is 70 in 100 of them (the one in four aside), each on their own; the chances are
`bags::Chances` in `src/core/bags.h`. A shop's bag goes before luggage for a destination.

Briefcases and duffle bags come into the car with them, and vanish and return like shopping bags. Suitcases go in the trunk
(`src/core/trunk.cpp`): the Ryders walk to the back of the car, the lid opens, each reaches in for about a second and puts theirs in (it disappears), the lid
shuts after the last one, and they go to their doors. At the drop-off they get them out again the same way, and only then
is the ryde paid and rated.

- No lid at the back (none at all, broken off, or the engine is there), or a Ryder who can't get to it within 20 s: the
  suitcase vanishes at the car door instead. At the drop-off, after 20 s they have it where they stand, and the ryde ends as usual.
- Drive off before they have it, and they shout after you (`toTheft` in `src/core/remarks.cpp`). Over 20 m away: no points, one star, no tip and a review about it. The fare is still
  paid (`kFareIfKept` in `src/core/mission.cpp`, in 100 of it).

Nine suitcase models are used in turn. The game has a way of carrying three of them; the others are fixed to the hand by the
mod, measured when the Ryder first takes it. `ViceHook.log` has `trunk:` lines, one of them with what was found out about each car model.

## Debug window

With `Debug=1`, the debug window sits at the bottom right as a stack of small cards, one per subject: Player, World
(game time, weather), Stops, Ride, Demand here, Ryde score, Conversation (what the Ryders can tell each
other, and who is speaking), Pickup, Drop-off, Car, G-force, Collision (the raw collision natives, to
learn what they report in GTA VI: collided now and when, count, `_GET_COLLISION_INTENSITY` with a 5 s chart, and the
last damage source: vehicle, object or ped). Text is at most 12 px. When
a column would reach the top of the screen, the next card starts a new column to its left, so more can be added.

## Tips

Passengers tip by the ryde score (above). Below 35 points there is no tip. Above it, whether they tip depends on the
score and on wealth (a poor passenger sometimes skips it after a good ride), and the amount is a share of the base fare,
never of surge or fees: about 10% at 50 points, 17.5% at 80, 27.5% at 95, 30% at a perfect ride, more for wealthier
passengers, at least $1 / $2 / $3 / $5 by wealth, rounded to amounts people give ($3, $5,
$8, $10, $15 ...). Each passenger also has a hidden temperament (0.7-1.3x; a few never tip, a few are big tippers).
`TipScale` multiplies every tip (0: none). With several passengers, one pays and tips.

After each ride a Ryde rating panel shows for 15 seconds, under the info panel : the passenger's stars and review with their first name (990 review lines: 55 for each kind of
review, from praise to "I could've walked faster", picked by what cost the most points and not repeated among the
last 20 of a kind; names by the payer's look via IS_PED_MALE, 186 male / 173 female, or 88 that suit anyone when it
isn't known, none of the last 40 reused), the trip's duration in the title bar, the points left beside the stars, the
six parts as bars with their real figures and the points each cost ("0:38 late  -3"; the car by its weakest point: "Dirt
82%  -1"), which add up to the score, and the tip tile in
three sections: the amount, its share of the fare, and how it was paid (Cash or BuckMe); or "None" and why (too unhappy, doesn't tip, didn't tip
this time).

After a collision the review is often about that instead, in the voice of how hard the worst one was (220 of the lines):
a bump (reading 500 to 5,000), a crash (to 20,000), a bad crash (to 50,000) or a wreck, as the ryde score grades them.
A bump is mentioned half the time, a crash 80%, a bad crash or wreck always; when something else cost half its points or more (very late,
say), a bump never and a crash half the time. Scrapes and being hit while stopped are not mentioned. Stars and tips don't
change, and HQ's compliment emails never quote these. `ViceHook.log`: `review: worst collision crash, about crash: ...`.

`ViceHook.log` gets a line per tip (`tip: score 82, wealth 2 temper 1.1 -> 18% = $9`).

## Areas and streets

Under each stop's name the panel shows where it is, from the game's own map regions: the neighbourhood and the city or
town ("Ocean Beach, Vice Beach", "Decor District, Vice City"), either alone when the other has no name, or the county
when neither has. The outlines of the 92 regions the game names (38 neighbourhoods, 49 cities and towns, 5 counties)
are built into the mod (`src/core/regions_data.h`), so nothing else needs installing. They work for any point, near or
far.

In front of the area, on this panel and on the request panel, is the street the stop is on (at a junction perhaps the
crossing street). It is left out while the game gives none, or gives a road the mod has no name for.

With `Debug=1`, the debug window's Mission section shows each end's area and county, and its street and crossing
street by name ("NE 2nd St"), from the game's GET_STREET_NAME_AT_COORD and a built-in table of the game's 409 roads
(build 1.0.2.1). A road the table doesn't have shows its code ("0x1234ABCD"). "none" (pink) when the game gives none: roads far from you may not be loaded yet,
so a missing street is asked for again every 3 seconds. `ViceHook.log` has a `zones:` line for each new fare.

To rebuild the outlines (another game build): convert the shapes with vicerpf
(`vicerpf convert "<game>\levels.rpf/levels/americas/gameshapes/americascommon.rpf" -o <folder>`), then
`python tools/make-regions.py <folder> <vicehook folder>` (names from ViceHook's `menu/placelist.h`).
`tools/make-street-names.py <street-names folder>/src/streets.inc` rebuilds `src/core/street_names.h`.

### Districts of our own

The mod can have districts the game doesn't, built into the `.asi`. They count as neighbourhoods: the smallest outline
that holds a point wins, so a subdivision can lie inside one of the game's neighbourhoods. With a demand type (Suburban,
Residential, Nightlife beach ...: `profileName` in `src/core/surge.cpp`) a district has that kind of day and can be a hot
zone; without one it has the demand of the game's neighbourhood, or town, around it. The game's own map doesn't show them.

They are marked in game with a plugin of its own, `RydeMeEscortDistrictsBuilder.asi` (ViceHook 0.11.0 or newer; put it
beside `RydeMeEscort.asi`; players don't need it):

- **End** opens and closes it. While it is open, K, J, N and U are kept from the game.
- **N** starts a district: its name, then its demand type (may be empty).
- **K** adds a corner where you stand (or drive). Go around the edge in order; the shape closes by itself.
- **J** removes the last corner. **U** picks the next district.

The picked district is pink, with a numbered 50 m pillar at each corner, a dashed closing side and a faint line to where
you are; the others are cyan. They show through buildings. The map has a dot at each corner (pink, others blue).

Every change is saved to `RydeMeEscortDistricts.json` beside the `.asi`. The mod doesn't read that file: copy it to
`assets/districts/`, run `python tools/make-districts.py` (it checks the names, types and shapes and writes
`src/core/custom_districts.h`), and build.

## Navigation

The way to a pickup or drop-off shows as in a story mission: a pink
marker on the map with a route to it. A waypoint you placed stays, with its own route. It needs ViceHook
0.10.0 or newer; without it, or if a game update breaks it, rides use the map waypoint (replacing
yours), and `ViceHook.log` says so.

The route runs in GPS slot 2, or slot 1 when that is taken (slot 0 is your waypoint; the game's missions use slot 1). It
is made the way VISE worked out (its `docs/gps-route.md`, MIT). `ViceHook.log` has a "gps route:" line when it starts and
ends.

A waypoint you ask for in the app (Hot Zones, a neighbourhood's promotion) is your own map waypoint, set with native
`0x43D5F41AED047FF0`; a ryde doesn't replace it. `ViceHook.log` says "the waypoint native
works" or that it did not set one; after a failure it is tried again when Insert reloads the settings.

## The RydeMe Escort phone app (ViceHook 0.10.0 or newer)

A "RydeMe Escort" tile is added to the phone's home screen (its icon and app card: see "Phone app" above).
Select it to log on or off, the same as the mission key; the usual panel then shows, and you put the phone away.
The tile has no name and opens no screen of its own: that part is a UI mod made from your own game files
(see ViceHook's `examples/phone-app`). The values for its screen are published for it to bind to, under
`ScriptDatastoreRoot.rydemeescort`: `online` (bool), `buckme`, `cash`, `trips`, `ratingtenths` (48 = 4.8 stars),
for the character being played.

## Your record and rating

Jason and Lucia each have their own record in `RydeMeEscort.json` beside the .asi (a character the mod doesn't
know gets an "other" record). The phone app shows the one being played, with the name under "Driver". The file stays
the same size however many rydes you drive (about 20-30 KB each):
- lifetime totals: rydes, time driven, fares (with their surge, premium charges and fees), tips and fares by cash and BuckMe, best
  tip, longest ride, rides cut short, suspensions; and how many 1 to 5 star rydes, all time
- the stars of the last 100 rated rydes: **the rating** is their average (4.87), 5.00 before the first; the phone
  shows it with the number of rated rydes
- the last 50 rides in detail (when, from, to, fare and its parts, tip, stars, review and who wrote it), the takings of the last 7 days, and rydes and earnings by neighbourhood and
  by hour of the week
Saved at each drop-off and log off (written to a temporary file and swapped in, so a crash can't leave half a file);
the session's first save copies the old file to `RydeMeEscort.json.bak`, and deletes the copy once the new file has been
read back and is right. A `.bak` left by an earlier version is deleted at the next start, if the file itself can be read. A file that can't be read is set aside as
`RydeMeEscort.json.unreadable`, never written over. `RideLog=1` ([Gameplay]) also adds every ride as a line to
`RydeMeRides.csv`, for a spreadsheet; the mod never reads it.

The rating counts. Well rated (towards 5.0): fewer of the poorest Ryders (half as many at 5.0), shorter waits between
requests (x0.85 from 4.9) and slightly more generous passengers (+10% at 5.0). Badly rated (towards 4.0): fewer
well-off Ryders and fewer airport and cruise trips, longer waits (x1.3 at 4.0), stingier passengers. Neutral at 4.5.
The first 10 rated rydes are a grace period: the rating can't suspend you yet, but HQ emails you if it isn't good
enough so far (below 4.60 from the 5th; a last warning below 4.30 from the 8th; each at most once). It starts again
after a suspension. From 10 rated rydes: below 4.60 the app warns you (once a shift); below 4.30 your account is suspended for a game day
(`RatingSuspension=1`, the default; 0 = warnings only). The shift ends once the passengers are out, Log On is dimmed
with when it ends, and after it you start again with a fresh rating. The third suspension terminates the partnership
instead: HQ takes you back after 3 game days, with a fresh rating and no suspensions counted against you. The debug window's Rating card shows whose
record it is, the rating, its tone and the wait it gives.

## Locations: built in, or your own file

The locations are built into the `.asi`; no other file is needed. A `RydeMeEscortLocations.json` beside the `.asi`
replaces the whole built-in list (it doesn't add to it), so an old one left there also hides the new places of an update:
delete it to use the built-in ones. If the file has a mistake in it, the built-in locations are used, and a notification and
`ViceHook.log` say what is wrong. The "locations:" line in `ViceHook.log` says which list is in use at each start.

To change the built-in list, replace `assets/locations/RydeMeEscortLocations.json` and build: `tools/build-windows.sh` packs it
in. For Visual Studio, run `python tools/embed-locations.py` first.

## Collecting locations (Debug=1)

The stops around you are drawn in the world as thin lines (needs ViceHook 0.11.0; an older one shows only the texts):

- The active stop, magenta: a circle on the ground with a 2 m bar, its name on top and, under
  the name, its line in `RydeMeEscortLocations.json` (as the mod last read or wrote the file: after editing it by hand,
  press Insert).
- Its ped spawns, cyan: smaller circles with a 1 m bar and their number, 1 for the first in the file, and an arrow
  on the ground the way the ped faces.
- Yellow: a circle of 60 m around the stop, as far away as its ped spawns can be added.
- The 5 nearest other stops within 200 m of you, faint gray, without their ped spawns.

The 12 nearest gates and the 12 nearest other doors within 50 m of you are drawn too: an outline that moves with the door,
its state over it and, within 15 m, its model's name and the door's id as in the `door` and `gate` lines of `ViceHook.log`. "open 40%" is added when it isn't shut.

The lock is read from 25 m on; until then a door is gray and says "come closer for its lock". The game remembers every door the
mod asks about and seems to have room for 1,250; `ViceHook.log` says how many it holds ("the game keeps track of ..."). At
1,000 the drawings ask for no more, at 1,200 the passengers' unlocking doesn't either. Above 10 m/s no new doors are looked for.

A door is found when its model is on the mod's list or when it is in plain sight. Models it learns that way are kept in
`RydeMeEscortDoorModels.txt` beside the `.asi`, and found from then on without being in sight.

- Red: locked. "barred" is a second flag the game has on some locked gates.
- Green: unlocked. Blue: unlocked by the mod for passengers, until they are all in the car or at their spot.
- Orange: not locked, but barred, stuck or broken.
- Gray: "no lock info" is a door to the game, but it says nothing about a lock. "no lock, not a door to the game" is a gate
  by its name only: the mod can't unlock or open it.

1. In your car, parked where the taxi should stop: **Page Up**. Type the name, the
   type(s) (commas between them) and the least wealth of its passengers (0-3 or low, med, high, max; 0 = anyone).
2. On foot, where a passenger should wait, facing their way: **Page Down**. Repeat.
3. **Home** removes the active stop's last ped spawn.

The nearest stop within 30 m is active. On foot it stays active up to 60 m away.

Data is saved to `RydeMeEscortLocations.json` beside the `.asi`. Without that file, the first place or ped spawn you add or
remove creates it with the whole built-in list in it, and from then on it is used instead of the built-in list. To rename or delete a
location, edit the file, then press Insert in game. A file that can't be parsed
is never overwritten, and the built-in locations are used instead: a notification and `ViceHook.log` say where the mistake is
("line 214, column 5: syntax error ... unexpected ']'", often a comma after the last item of a list) or which location
lacks a field ("location 37: key 'stop' not found").

## Layout

- `src/core/`: the mod logic. No game or hook code.
- `src/core/game.h`: what the logic needs from the game.
- `src/vicehook/`: the only code of the mod that knows about ViceHook.
- `src/builder/`: the districts builder, a separate `.asi` (only `plugin.cpp` knows about ViceHook).
- `third_party/`: nlohmann/json (MIT).
- `tests/`: runs the mod logic (`test.cpp`) and the districts builder's (`districts_test.cpp`) without the game (commands at the top of each).
- `SDK/`: ViceHook's SDK, copied from its plugin template (see [NOTICE.md](../NOTICE.md)).

## Build

Visual Studio 2022 (C++ desktop workload) and CMake 3.21 or newer:

    cmake -S . -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release

## Install

Copy `build\Release\RydeMeEscort.asi` into the folder that holds `ViceHook.dll` (for VIctory: `%LOCALAPPDATA%\victory\mods`). Start the game, or press Insert
in game to reload plugins. Errors go to `ViceHook.log` in the same folder.
