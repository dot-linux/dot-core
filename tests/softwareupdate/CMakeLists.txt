cmake_minimum_required(VERSION 3.22)
project(softwareupdate_test LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(DotToolkit REQUIRED)
find_package(DotClients REQUIRED COMPONENTS update)
find_package(GTest REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(Systemd REQUIRED IMPORTED_TARGET libsystemd)
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
set(SERVICE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../dot-services)
add_executable(softwareupdate_test softwareupdate_test.cpp
    ${SERVICE_DIR}/softwareupdate/softwareupdate.cpp
    ${SERVICE_DIR}/notification.cpp
    ${SERVICE_DIR}/log.cpp)
target_include_directories(softwareupdate_test PRIVATE ${SERVICE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_compile_definitions(softwareupdate_test PRIVATE FAKE_DOT_UPDATE="${CMAKE_CURRENT_SOURCE_DIR}/fake-dot-update")
target_link_libraries(softwareupdate_test PRIVATE Dot::ToolkitBase Dot::UpdateClient GTest::gtest_main
    PkgConfig::Systemd)
enable_testing()
# A session bus without service files: nothing the test talks to can be
# activated from the installed system, only what it starts itself.
add_test(NAME softwareupdate_test COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_CURRENT_SOURCE_DIR}/dbus-session.conf
    -- $<TARGET_FILE:softwareupdate_test>)
