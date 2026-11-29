cmake_minimum_required(VERSION 3.22)
project(oops_wrong_layout VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# SDL3 provides SDL_Tray (system tray) and lazy-loaded Dear (not rlly dear) ImGui settings window.
# global hotkeys use native OS APIs (RegisterHotKey / Carbon / XGrabKey).
find_package(SDL3 REQUIRED)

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
  target_include_directories(owl PRIVATE ${DBUS_INCLUDE_DIRS} ${X11_INCLUDE_DIRS})
  target_link_libraries(owl PRIVATE ${DBUS_LIBRARIES} ${X11_LIBRARIES})
endif()

if(MSVC)
  target_compile_options(owl PRIVATE /O2 /GL)
else()
  target_compile_options(owl PRIVATE -Os -ffunction-sections -fdata-sections)
  target_link_options(owl PRIVATE -s)
endif()
