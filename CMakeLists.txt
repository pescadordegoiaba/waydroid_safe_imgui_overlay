cmake_minimum_required(VERSION 3.20)
project(waydroid_safe_imgui_overlay LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(IMGUI_VENDORED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
if(EXISTS "${IMGUI_VENDORED_DIR}/imgui.h")
  set(imgui_SOURCE_DIR "${IMGUI_VENDORED_DIR}")
else()
  include(FetchContent)
  FetchContent_Declare(
    imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.9b.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(imgui)
endif()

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
  v25_port/offset_registry.cpp
  v25_port/feature_controller.cpp
  v25_port/runtime_bridge.cpp
  v25_port/menu.cpp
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

# ---- Rust: modding_core (nucleo do modding em Rust, ABI C mc_*) ----
# O crate embute o ebperf (path dependency) e a std UMA unica vez: linkar
# libebperf.a separadamente duplicaria rust_eh_personality/EMPTY_PANIC.
find_program(CARGO_EXE cargo)
if(CARGO_EXE)
  set(MODDING_TARGET_DIR "${CMAKE_BINARY_DIR}/modding_core")
  file(GLOB MODDING_CORE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/rust/modding_core/src/*.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/rust/ebperf/src/*.rs")
  add_custom_command(
    OUTPUT "${MODDING_TARGET_DIR}/release/libmodding_core.a"
    COMMAND ${CMAKE_COMMAND} -E env CARGO_TARGET_DIR=${MODDING_TARGET_DIR} ${CARGO_EXE} build --release
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/rust/modding_core"
    DEPENDS ${MODDING_CORE_SOURCES}
            "${CMAKE_CURRENT_SOURCE_DIR}/rust/modding_core/Cargo.toml"
            "${CMAKE_CURRENT_SOURCE_DIR}/rust/ebperf/Cargo.toml"
    VERBATIM
  )
  add_custom_target(modding_core_build
    DEPENDS "${MODDING_TARGET_DIR}/release/libmodding_core.a")
  add_dependencies(waydroid_overlay modding_core_build)
  target_link_libraries(waydroid_overlay PRIVATE
    "${MODDING_TARGET_DIR}/release/libmodding_core.a")
endif()

if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(waydroid_overlay PRIVATE -Wall -Wextra -Wpedantic)
endif()
