cmake_minimum_required(VERSION 3.20)
project(krunner-appmenu)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(QT_DEFAULT_MAJOR_VERSION 6)
find_package(ECM REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(KDECMakeSettings)

if(NOT CMAKE_LIBRARY_OUTPUT_DIRECTORY)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
endif()

find_package(Qt6 REQUIRED COMPONENTS Core DBus Qml)
find_package(KF6 REQUIRED COMPONENTS Config Runner I18n WindowSystem)
find_package(XCB REQUIRED COMPONENTS XCB)
kcoreaddons_add_plugin(krunner_appmenu INSTALL_NAMESPACE "kf6/krunner" SOURCES appmenurunner.cpp)

target_link_libraries(krunner_appmenu
    Qt6::Core
    Qt6::DBus
    KF6::Runner
    KF6::I18n
    KF6::WindowSystem
    XCB::XCB
)

# Helper that registers org.kde.kappmenuview at login so apps export menus
add_executable(kappmenuview-register kappmenuview-register.cpp)
target_link_libraries(kappmenuview-register Qt6::Core Qt6::DBus)
install(TARGETS kappmenuview-register DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/krunner-appmenu)
install(FILES kappmenuview-register.service DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user)
