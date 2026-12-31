# RydeMe Escort 0.9.1

![RydeMe Escort: ride-share missions for GTA VI](docs/cover.jpg)

A ViceHook plugin for GTA VI (build 1.0.2.1) that lets you drive for RydeMe. Log on in your own car, pick up Ryders around
Vice City, get them there in one piece, and live with the reviews.

> [!NOTE]
> **Coverage area:** right now, the pickup and drop-off places focus on Vice City. Future updates will expand to other parts of
> Leonida.

> **Disclaimer:** This mod was created with [Claude Code](https://claude.com/claude-code), Anthropic's AI coding tool.

## Install
1. You need [ViceHook](https://github.com/0x000NULL/vicehook). Use the newest version: 0.33.0 or newer has everything the mod
   uses; with an older one some features are missing.
2. Download [`RydeMeEscort.asi`](https://github.com/dydrmr/RydeMeEscort/raw/main/RydeMeEscort.asi) and copy it into
   your mods folder, beside `ViceHook.dll`.
3. Start the game, or press Insert to reload plugins while it runs.

To remove it, delete `RydeMeEscort.asi`, `RydeMeEscort.ini` (settings) and `RydeMeEscort.json` (your record).

To update, replace `RydeMeEscort.asi` with the new one. Your settings and record are kept.

## New in 0.9.1
- Ryders talk: two or more tell each other stories, and one alone may take or make a phone call, with a voice on the other end.
- Hellos and goodbyes that fit how the ryde went, and Ryders react to bumps and crashes. Jason and Lucia say something too.
- Luggage: suitcases go in the trunk, briefcases and duffle bags come along inside. Don't drive off with somebody's suitcase.
- Short animations on the panels and in the phone app.
- What a waiting Ryder has in hand is put away instead of dropped when they set off.
- More pickup and drop-off places: 2,338, up from 2,270. Many of the new ones are in Hamlet.

## How to play
The game's own RydeMe app has to be on your phone first; it comes with the story. Then sit at the wheel, alone, in a car
with rear doors and at least 3 passenger seats.

| Key | |
|---|---|
| **M** | log on; accept a request; log off |
| **P** | decline a request |
| **E** | honk, to hurry passengers along |

You can also log on and off in the RydeMe Escort app on your phone. The keys can be changed in the settings.

Stop at the marker to pick up and to drop off. Drive smoothly, don't crash and don't be late: the ryde score decides your
stars, your tip and what they write about you.

## What's in it
- 2,338 pickup and drop-off places, focused on Vice City for now, with Ryders who fit the place and the hour: flights, beaches, bars, offices, homes.
- Ryders who tell stories, take phone calls, and bring shopping bags and suitcases.
- Surge pricing by neighbourhood, day, hour and rain.
- Fares, fees and tips paid as real game money, into BuckMe or in cash.
- Premium Escort: expensive cars in good condition earn more.
- A phone app of its own: hot zones, promotions, earnings, ratings, ryde history with receipts, settings, and an inbox full
  of emails from RydeMe HQ.
- A rating that counts: good drivers get better Ryders, bad ones get suspended.
- Separate records for Jason and Lucia.

![The phone app: Hot Zones, Promotions, Me and Earnings](docs/phone-app.png)

## Settings
Most are in the phone app under Me > Settings. All of them are in `RydeMeEscort.ini`, which the mod creates beside the `.asi` with an
explanation of each. Press Insert in game after editing it.

[The full guide](docs/GUIDE.md) explains every feature and setting, and how to add places of your own.

## Something wrong?
Open an [issue](https://github.com/dydrmr/RydeMeEscort/issues) and say what happened, which ViceHook version and which other mods
you use. The lines about it in `ViceHook.log`, in your mods folder, help a lot. Look through them before you post them: they can
contain folder names from your PC.

## Source
- `src/core`: the mod's logic, no game code
- `src/vicehook`: every call into the game
- `src/builder`: a separate plugin for marking districts; players don't need it
- `tests`: run the logic without the game
- `tools/build-windows.sh` builds with zig on Linux; `CMakeLists.txt` is for Visual Studio

See [Build](docs/GUIDE.md#build) in the guide.

## Credits
Built on [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich. The GPS route follows
[VISE](https://github.com/letilav0/VISE), the road distance [OberDriver](https://github.com/armaku-mods/OberDriver), and the street names
come from [Street Names](https://github.com/DarthPotato/street-names). All third-party material and its terms are in
[NOTICE.md](NOTICE.md).

## License
[PolyForm Noncommercial 1.0.0](LICENSE.md): you may use, change and share the mod and its code for any noncommercial purpose. Whoever
gets a copy from you must also get the license (or its [address](https://polyformproject.org/licenses/noncommercial/1.0.0)) and this line:

> Required Notice: Copyright 2026 dydrmr (https://github.com/dydrmr/RydeMeEscort)

Third-party material, listed in [NOTICE.md](NOTICE.md), keeps its own terms.

Not made, endorsed or supported by Rockstar Games or Take-Two Interactive.
