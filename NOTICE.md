# Notices

Required Notice: Copyright 2026 dydrmr (https://github.com/dydrmr/RydeMeEscort)

The PolyForm Noncommercial License 1.0.0 in `LICENSE.md` covers this mod's own code, texts, sounds and location list. It doesn't
cover the third-party material below, which keeps its own terms, or anything that belongs to the game.

## Third-party material

`SDK/` is the SDK folder of the ViceHook 0.9.0 release (MIT, https://github.com/0x000NULL/vicehook, Copyright (c) 2026
Ethan Aldrich: `SDK/LICENSE-ViceHook.txt`).

`SDK/inc/natives.h` is adapted from the GTA VI NativeDB of
[ScriptHook VI](https://github.com/modpapi/scripthook-vi), licensed under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) (`SDK/LICENSE-nativedb`): ViceHook turns each entry
into a C++ wrapper. The licence grants nothing over GTA VI or other Rockstar Games / Take-Two material.

Region outlines (`src/core/regions_data.h`, made by `tools/make-regions.py`) are the game's own map regions
(build 1.0.2.1 shape files, converted with vicerpf). Their names, and which regions the game names, come from ViceHook's
`menu/placelist.h` (github.com/0x000NULL/vicehook, MIT, Copyright (c) 2026 Ethan Aldrich); the way the shape files are
read follows ViceHook's `tools/placelist.py`.

The door and gate models (`src/vicehook/door_models.h`, made by `tools/make-door-models.py`) are picked by name from
ViceHook's `menu/spawnlist.h` (github.com/0x000NULL/vicehook, MIT, Copyright (c) 2026 Ethan Aldrich).

Street names (`src/core/street_names.h`, made by `tools/make-street-names.py`) and how the game's road codes map to them
come from the Street Names mod (github.com/DarthPotato/street-names, MIT, Copyright (c) 2026 the Street Names authors:
`src/core/LICENSE-street-names`). The names themselves are the game's own text.

Road distance (`roadDistance*` in `src/vicehook/game_vicehook.cpp`) follows the method of OberDriver
(github.com/armaku-mods/OberDriver, scripts/lib/ober_pick.luau, MIT, Copyright (c) 2026 Armaku): simulated routes,
their "ETA" read as metres, starts from road nodes on rings around the stop. Rewritten in C++.

The cars around and the light ahead (`src/core/held_up.cpp`, `src/vicehook/traffic_vicehook.cpp`) are from Wait Your Turn
(github.com/dydrmr/WaitYourTurn, MIT, Copyright (c) 2026 dydrmr). What the junction natives do was worked out by rage.tools
(github.com/ragetools/vi-natives); the layout of the nearby-vehicle list was documented by the Kerosene mods. No code was
copied from either.

The letters in `assets/icons/name_pill.png` are drawn with Schibsted Grotesk (Copyright 2023 The Schibsted-Grotesk Project
Authors, https://github.com/schibsted/schibsted-grotesk, SIL Open Font License 1.1). The font itself isn't included.

The ride's GPS route (`startRouteIn` in `src/vicehook/game_vicehook.cpp`) follows VISE's `core/src/gps_route.cpp`
(github.com/letilav0/VISE, MIT, Copyright (c) 2026 letilav0).

The voice on the other end of a Ryder's phone call (`src/vicehook/sounds/walla.h`) is computer speech made with Pocket TTS by
Kyutai (huggingface.co/kyutai/pocket-tts, CC BY 4.0, https://creativecommons.org/licenses/by/4.0/), filtered to sound like a phone afterwards; its
voices were set by samples from Kokoro-82M (huggingface.co/hexgrad/Kokoro-82M, Apache License 2.0). Neither model is included.

`third_party/nlohmann/` is JSON for Modern C++ (github.com/nlohmann/json, MIT, Copyright (c) 2013-2022 Niels Lohmann:
`third_party/nlohmann/LICENSE.MIT`).

Grand Theft Auto, RydeMe, BuckMe, the characters and places of the game, and the pictures of Jason and Lucia and the RydeMe
logo in `assets/` belong to Rockstar Games / Take-Two Interactive. This mod is not made, endorsed or supported by them.

## The MIT license

The terms of the material marked MIT above, each with the copyright line given there:

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
