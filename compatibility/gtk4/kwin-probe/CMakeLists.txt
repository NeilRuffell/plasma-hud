cmake_minimum_required(VERSION 3.28)
project(plasma_hud_gtk_shell_probe LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(QT_MAJOR_VERSION 6)
# KWin's exported target links Qt Widgets and DBus, but its package config
# does not explicitly discover both components.
find_package(Qt6 REQUIRED COMPONENTS Core DBus Gui Quick Widgets)
find_package(KWin 6.7.5 EXACT REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_SERVER REQUIRED IMPORTED_TARGET wayland-server)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
set(protocol "${CMAKE_CURRENT_SOURCE_DIR}/gtk-shell-v1.xml")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/gtk-shell-server.h"
    COMMAND "${WAYLAND_SCANNER}" server-header "${protocol}" "${CMAKE_CURRENT_BINARY_DIR}/gtk-shell-server.h"
    DEPENDS "${protocol}" VERBATIM)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/gtk-shell-protocol.c"
    COMMAND "${WAYLAND_SCANNER}" private-code "${protocol}" "${CMAKE_CURRENT_BINARY_DIR}/gtk-shell-protocol.c"
    DEPENDS "${protocol}" VERBATIM)
add_library(plasmahud_gtk_shell_probe MODULE probe.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/gtk-shell-server.h"
    "${CMAKE_CURRENT_BINARY_DIR}/gtk-shell-protocol.c")
target_include_directories(plasmahud_gtk_shell_probe PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(plasmahud_gtk_shell_probe PRIVATE KWin::kwin Qt6::Core PkgConfig::WAYLAND_SERVER)
# Deliberately no install target: build-only experiment.
