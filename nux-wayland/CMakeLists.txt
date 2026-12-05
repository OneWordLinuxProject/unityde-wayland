cmake_minimum_required(VERSION 3.20)
project(nux-wayland VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED wayland-client)
pkg_check_modules(WAYLAND_EGL REQUIRED wayland-egl)
pkg_check_modules(EGL REQUIRED egl)
pkg_check_modules(GLESV2 REQUIRED glesv2)
pkg_check_modules(XKBCOMMON REQUIRED xkbcommon)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)

set(XDG_XML "/usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml")
set(XDG_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/gen")
file(MAKE_DIRECTORY "${XDG_GEN_DIR}")

add_custom_command(
  OUTPUT "${XDG_GEN_DIR}/xdg-shell-client-protocol.h"
  COMMAND ${WAYLAND_SCANNER} client-header "${XDG_XML}" "${XDG_GEN_DIR}/xdg-shell-client-protocol.h"
  DEPENDS "${XDG_XML}"
)
add_custom_command(
  OUTPUT "${XDG_GEN_DIR}/xdg-shell-protocol.c"
  COMMAND ${WAYLAND_SCANNER} private-code "${XDG_XML}" "${XDG_GEN_DIR}/xdg-shell-protocol.c"
  DEPENDS "${XDG_XML}"
)

add_library(nux-wayland STATIC
  src/EasingCurve.cpp
  src/Animation.cpp
  src/GLShaderProgram.cpp
  src/GLFramebufferObject.cpp
  src/GraphicsEngine.cpp
  src/GraphicsDisplayWayland.cpp
  "${XDG_GEN_DIR}/xdg-shell-client-protocol.h"
  "${XDG_GEN_DIR}/xdg-shell-protocol.c"
)

target_include_directories(nux-wayland PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${XDG_GEN_DIR}"
  ${WAYLAND_CLIENT_INCLUDE_DIRS}
  ${WAYLAND_EGL_INCLUDE_DIRS}
  ${EGL_INCLUDE_DIRS}
  ${GLESV2_INCLUDE_DIRS}
  ${XKBCOMMON_INCLUDE_DIRS}
)

target_link_libraries(nux-wayland PUBLIC
  ${WAYLAND_CLIENT_LIBRARIES}
  ${WAYLAND_EGL_LIBRARIES}
  ${EGL_LIBRARIES}
  ${GLESV2_LIBRARIES}
  ${XKBCOMMON_LIBRARIES}
)

add_executable(test_easing_unit tests/test_easing_unit.cpp)
target_link_libraries(test_easing_unit PRIVATE nux-wayland)

add_executable(nux-wayland-test tests/nux_wayland_test.cpp)
target_link_libraries(nux-wayland-test PRIVATE nux-wayland)
