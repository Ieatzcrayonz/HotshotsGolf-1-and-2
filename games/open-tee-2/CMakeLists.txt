cmake_minimum_required(VERSION 3.20)
project(Fairway VERSION 1.0.0 LANGUAGES CXX)

# PortableKit brings the recompiler, the runtime and the system layer, and
# defines portablekit_add_game().
add_subdirectory(../../portablekit portablekit)

portablekit_add_game(FairwayNative
    PROFILE_DIR "${CMAKE_CURRENT_SOURCE_DIR}"
    SOURCES host/fairway_profile.cpp)
