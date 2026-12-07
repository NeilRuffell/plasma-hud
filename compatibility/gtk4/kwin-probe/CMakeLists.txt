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

# Reuse KDE's converter, excluding its X11 discovery and session integration.
set(vendor "${CMAKE_CURRENT_SOURCE_DIR}/../../../third_party")
set(converter "${vendor}/gmenu-dbusmenu-proxy")
set(types "${vendor}/libdbusmenuqt")
set(converter_sources
    converter-test.cpp
    "${converter}/window.cpp" "${converter}/window.h"
    "${converter}/menu.cpp" "${converter}/menu.h"
    "${converter}/actions.cpp" "${converter}/actions.h"
    "${converter}/gdbusmenutypes_p.cpp"
    "${converter}/icons.cpp" "${converter}/utils.cpp"
    "${types}/dbusmenutypes_p.cpp" "${types}/dbusmenushortcut_p.cpp")
set_source_files_properties("${converter}/org.gtk.Actions.xml" "${converter}/org.gtk.Menus.xml"
    PROPERTIES NO_NAMESPACE true INCLUDE "gdbusmenutypes_p.h")
qt_add_dbus_interface(converter_sources "${converter}/org.gtk.Actions.xml" gtkactions_interface)
qt_add_dbus_interface(converter_sources "${converter}/org.gtk.Menus.xml" gtkmenus_interface)
qt_add_dbus_adaptor(converter_sources "${types}/com.canonical.dbusmenu.xml" "${converter}/window.h" Window)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/debug.h" "#pragma once\n#include <QLoggingCategory>\nQ_DECLARE_LOGGING_CATEGORY(DBUSMENUPROXY)\n")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/converter-logging.cpp" "#include \"debug.h\"\nQ_LOGGING_CATEGORY(DBUSMENUPROXY, \"plasmahud.test.converter\")\n")
add_executable(hud_gtk4_converter_test ${converter_sources} "${CMAKE_CURRENT_BINARY_DIR}/converter-logging.cpp")
target_include_directories(hud_gtk4_converter_test PRIVATE "${converter}" "${types}" "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(hud_gtk4_converter_test PRIVATE Qt6::Core Qt6::DBus Qt6::Gui)

# Exercise the same recursive importer and search widget as the Plasma applet.
# Separate binary avoids symbol conflicts with the converter's own D-Bus types.
find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(ECMQtDeclareLoggingCategory)
add_subdirectory("${types}" "${CMAKE_CURRENT_BINARY_DIR}/hud-importer")
set(hud_src "${CMAKE_CURRENT_SOURCE_DIR}/../../../src")
add_executable(hud_gtk4_search_test importer-search-test.cpp
    "${hud_src}/hudsearchwidget.cpp" "${hud_src}/hudsearchwidget.h")
target_include_directories(hud_gtk4_search_test PRIVATE "${hud_src}")
target_link_libraries(hud_gtk4_search_test PRIVATE dbusmenuqt Qt6::Core Qt6::Widgets Qt6::DBus)

# Compile the actual applet model outside plasmashell for an isolated Wayland
# focus-routing test, using the same dependencies as the production applet.
find_package(KF6 REQUIRED COMPONENTS Config I18n WindowSystem)
find_package(Plasma 6.5 REQUIRED)
find_package(LibTaskManager REQUIRED CONFIG)
add_executable(hud_gtk4_active_task_test active-task-test.cpp
    "${hud_src}/appmenumodel.cpp" "${hud_src}/appmenumodel.h"
    "${hud_src}/hudsearchwidget.cpp" "${hud_src}/hudsearchwidget.h")
target_include_directories(hud_gtk4_active_task_test PRIVATE "${hud_src}")
target_compile_definitions(hud_gtk4_active_task_test PRIVATE TRANSLATION_DOMAIN="plasma_applet_org.kde.plasma.appmenu")
target_link_libraries(hud_gtk4_active_task_test PRIVATE dbusmenuqt
    Qt6::Core Qt6::Widgets Qt6::Quick Qt6::DBus
    Plasma::Plasma KF6::WindowSystem KF6::I18n PW::LibTaskManager)
