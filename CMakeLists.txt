cmake_minimum_required(VERSION 3.22)
project(oops_wrong_layout VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# SDL3 provides SDL_Tray (system tray) and lazy-loaded Dear (not rlly dear) ImGui settings window.
# global hotkeys use native OS APIs (RegisterHotKey / Carbon / XGrabKey).
# Use system SDL3 if installed, otherwise fetch and build SDL3 statically via FetchContent.
find_package(SDL3 QUIET)
if(NOT SDL3_FOUND)
  include(FetchContent)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        release-3.2.4
    GIT_SHALLOW    TRUE
  )
  FetchContent_MakeAvailable(SDL3)
endif()

add_executable(owl
  src/main.cpp
  src/layout_engine.hpp
)

target_link_libraries(owl PRIVATE SDL3::SDL3)

if(WIN32)
  target_link_libraries(owl PRIVATE user32 shell32 advapi32 winhttp)
  set_target_properties(owl PROPERTIES WIN32_EXECUTABLE TRUE)
elseif(APPLE)
  find_library(COCOA_LIB Cocoa REQUIRED)
  find_library(CARBON_LIB Carbon REQUIRED)
  find_library(COREGRAPHICS_LIB CoreGraphics REQUIRED)
  target_link_libraries(owl PRIVATE ${COCOA_LIB} ${CARBON_LIB} ${COREGRAPHICS_LIB})
elseif(UNIX)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(DBUS dbus-1)
  pkg_check_modules(X11 x11 xtst)
  if(DBUS_FOUND)
    target_include_directories(owl PRIVATE ${DBUS_INCLUDE_DIRS})
    target_link_libraries(owl PRIVATE ${DBUS_LIBRARIES})
  endif()
  if(X11_FOUND)
    target_include_directories(owl PRIVATE ${X11_INCLUDE_DIRS})
    target_link_libraries(owl PRIVATE ${X11_LIBRARIES})
  endif()
endif()

if(MSVC)
  target_compile_options(owl PRIVATE /O2)
elseif(APPLE)
  target_compile_options(owl PRIVATE -Os)
  target_link_options(owl PRIVATE -Wl,-dead_strip)
else()
  target_compile_options(owl PRIVATE -Os -ffunction-sections -fdata-sections)
  target_link_options(owl PRIVATE -s)
endif()
