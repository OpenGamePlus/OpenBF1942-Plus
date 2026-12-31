cmake_minimum_required(VERSION 3.20)
project(OpenBF1942Plus CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  # No fused multiply-add contraction: the same arithmetic gives the same bits in every file and build (Jolt's
  # -mfma reaches our sources through its usage requirements); simulations must replay exactly (ADR 0005).
  add_compile_options(-Wall -Wextra -Wconversion -ffp-contract=off)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(EPOXY REQUIRED IMPORTED_TARGET epoxy)

# Jolt Physics (ADR 0004): pinned commit of tag v5.6.0, built with the engine.
include(FetchContent)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)  # MSVC: same /MD runtime as our code and the SDL2 DLL
set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
foreach(opt JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_CPU_COMPUTE)
  set(${opt} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(JoltPhysics
  GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
  GIT_TAG e77f175595e64cb44218cc9d9d56fc365ad0e36a
  SOURCE_SUBDIR Build
  SYSTEM)
FetchContent_MakeAvailable(JoltPhysics)
target_compile_options(Jolt PRIVATE -w)  # third-party code; our -Wconversion is for our sources

add_library(obf STATIC engine/meme.cpp engine/menu.cpp engine/rfa.cpp engine/vfs.cpp engine/dds.cpp engine/terrain.cpp engine/conscript.cpp engine/sm.cpp engine/scene.cpp engine/tm.cpp engine/anim.cpp engine/physics.cpp engine/damage.cpp engine/conquest.cpp engine/game.cpp engine/game_net.cpp engine/controls.cpp engine/profile.cpp engine/hostgame.cpp engine/sai.cpp engine/nav.cpp engine/audio.cpp engine/bink.cpp engine/shake.cpp engine/sound.cpp engine/hud.cpp engine/spawnscreen.cpp engine/effects.cpp engine/net.cpp engine/udp.cpp engine/query.cpp engine/netconn.cpp engine/replica.cpp engine/netgame.cpp)
target_include_directories(obf PUBLIC engine)
target_link_libraries(obf PRIVATE Jolt)
if(WIN32)
  target_link_libraries(obf PUBLIC ws2_32)  # Winsock for engine/udp.cpp
endif()

add_library(obf_render STATIC engine/render.cpp)
target_link_libraries(obf_render PUBLIC obf PRIVATE PkgConfig::EPOXY)

add_executable(obf_mapview engine/mapview.cpp)
target_link_libraries(obf_mapview PRIVATE obf_render PkgConfig::SDL2)

add_executable(obf_sim engine/sim.cpp)
target_link_libraries(obf_sim PRIVATE obf)

add_executable(obf_server engine/server.cpp)
target_link_libraries(obf_server PRIVATE obf)

# The icon: a resource of the Windows programs (SDL gives it to the window); elsewhere in the program, for its window.
if(WIN32)
  target_sources(obf_mapview PRIVATE dist/icon/icon.rc)
  target_sources(obf_server PRIVATE dist/icon/icon.rc)
else()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS dist/icon/icon.bmp)
  file(READ dist/icon/icon.bmp icon HEX)
  string(REGEX REPLACE "(..)" "0x\\1," icon "${icon}")
  file(CONFIGURE OUTPUT icon.inc CONTENT "${icon}\n")
  target_include_directories(obf_mapview PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
endif()

enable_testing()
add_executable(test_engine engine/test_engine.cpp)
target_link_libraries(test_engine PRIVATE obf)
target_compile_options(test_engine PRIVATE -UNDEBUG)  # asserts must run in every build type
add_test(NAME engine COMMAND test_engine)
