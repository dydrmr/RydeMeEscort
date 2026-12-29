#!/usr/bin/env bash
# Cross-builds RydeMeEscort.asi on Linux with zig (python3 -m pip install ziglang). Output: build/RydeMeEscort.asi
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
python3 tools/embed-locations.py  # the locations built in: always the ones in assets/locations/
python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O2 -s -shared -DNOMINMAX -DWIN32_LEAN_AND_MEAN \
  -D_CRT_SECURE_NO_WARNINGS -Wall -Wextra -ISDK/inc -Isrc/core -Ithird_party \
  src/vicehook/*.cpp src/core/*.cpp SDK/lib/ViceHook.lib -luser32 -o build/RydeMeEscort.asi
# The districts builder, a plugin of its own (docs/GUIDE.md: "Districts of our own").
python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O2 -s -shared -DNOMINMAX -DWIN32_LEAN_AND_MEAN \
  -D_CRT_SECURE_NO_WARNINGS -Wall -Wextra -ISDK/inc -Isrc/core -Ithird_party \
  src/builder/*.cpp src/core/surge.cpp src/core/categories.cpp SDK/lib/ViceHook.lib -luser32 -o build/RydeMeEscortDistrictsBuilder.asi
echo built build/RydeMeEscort.asi build/RydeMeEscortDistrictsBuilder.asi
