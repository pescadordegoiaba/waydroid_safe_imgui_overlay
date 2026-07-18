cmake_minimum_required(VERSION 3.20)
project(waydroid_safe_imgui_overlay LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)

FetchContent_Declare(
  imgui
  URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.9b.zip
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(imgui)

find_package(OpenGL REQUIRED)
find_package(glfw3 REQUIRED)
find_package(X11 REQUIRED)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LUA REQUIRED IMPORTED_TARGET lua5.4)
pkg_check_modules(CAPSTONE REQUIRED IMPORTED_TARGET capstone)

add_library(imgui_static STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)

target_include_directories(imgui_static PUBLIC
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
)

target_link_libraries(imgui_static PUBLIC glfw OpenGL::GL)

add_executable(waydroid_overlay
  main.cpp
  modding.cpp
)
target_include_directories(waydroid_overlay PRIVATE ${imgui_SOURCE_DIR})
target_compile_definitions(waydroid_overlay PRIVATE
  WAYDROID_OVERLAY_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)
target_link_libraries(waydroid_overlay PRIVATE
  imgui_static
  glfw
  OpenGL::GL
  X11::X11
  Threads::Threads
  OpenSSL::Crypto
  PkgConfig::LUA
  PkgConfig::CAPSTONE
)

if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(waydroid_overlay PRIVATE -Wall -Wextra -Wpedantic)
endif()
