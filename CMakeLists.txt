cmake_minimum_required(VERSION 3.21)
project(RydeMeEscort VERSION 0.9.1 LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "ViceHook plugins are x64 only")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no VC++ redist needed

# The SDK folder of a ViceHook release zip. Point this at a newer one to build against it.
set(VICEHOOK_SDK "${CMAKE_SOURCE_DIR}/SDK" CACHE PATH "ViceHook SDK folder (inc/ and lib/)")

add_library(RydeMeEscort SHARED src/vicehook/plugin.cpp src/vicehook/game_vicehook.cpp
            src/vicehook/sound_vicehook.cpp src/vicehook/traffic_vicehook.cpp src/vicehook/icons_vicehook.cpp src/core/mod.cpp
            src/core/editor.cpp src/core/locations.cpp src/core/builtin_locations.cpp src/core/ui.cpp
            src/core/config.cpp src/core/mission.cpp src/core/categories.cpp
            src/core/dispatch.cpp src/core/surge.cpp src/core/regions.cpp src/core/gforce.cpp src/core/areas.cpp src/core/ridescore.cpp src/core/tips.cpp src/core/records.cpp src/core/promos.cpp src/core/mail.cpp src/core/fare.cpp src/core/spawner.cpp src/core/hazards.cpp src/core/held_up.cpp src/core/gates.cpp src/core/hud.cpp
            src/core/markers.cpp src/core/seating.cpp src/core/departures.cpp src/core/payments.cpp src/core/guides.cpp
            src/core/doorlines.cpp src/core/bags.cpp src/core/trunk.cpp src/core/waits.cpp src/core/stories.cpp src/core/calls.cpp src/core/remarks.cpp)
set_target_properties(RydeMeEscort PROPERTIES SUFFIX ".asi")
target_include_directories(RydeMeEscort PRIVATE "${VICEHOOK_SDK}/inc" src/core third_party)
target_link_libraries(RydeMeEscort PRIVATE "${VICEHOOK_SDK}/lib/ViceHook.lib")
target_compile_definitions(RydeMeEscort PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(RydeMeEscort PRIVATE /W4 /utf-8)

# The districts builder, a plugin of its own (docs/GUIDE.md: "Districts of our own").
add_library(RydeMeEscortDistrictsBuilder SHARED src/builder/plugin.cpp src/builder/marking.cpp src/builder/districts.cpp
            src/core/surge.cpp src/core/categories.cpp)
set_target_properties(RydeMeEscortDistrictsBuilder PROPERTIES SUFFIX ".asi")
target_include_directories(RydeMeEscortDistrictsBuilder PRIVATE "${VICEHOOK_SDK}/inc" src/core third_party)
target_link_libraries(RydeMeEscortDistrictsBuilder PRIVATE "${VICEHOOK_SDK}/lib/ViceHook.lib")
target_compile_definitions(RydeMeEscortDistrictsBuilder PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(RydeMeEscortDistrictsBuilder PRIVATE /W4 /utf-8)
