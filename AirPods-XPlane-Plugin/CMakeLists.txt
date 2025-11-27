cmake_minimum_required(VERSION 3.24)   # back to your original floor
project(AirHead LANGUAGES CXX)

# ---- Your toolchain settings (restored) ----
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")   # universal binary
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0")       # macOS 12.0 min

# ---- X-Plane SDK path (required) ----
if(NOT DEFINED ENV{XPLANE_SDK_ROOT})
  message(FATAL_ERROR "Please set XPLANE_SDK_ROOT to your X-Plane SDK path")
endif()
set(XPLANE_SDK_ROOT $ENV{XPLANE_SDK_ROOT})

# Optional: auto-install path (export XPLANE_DIR="$HOME/X-Plane 12")
set(XPLANE_DIR "$ENV{XPLANE_DIR}" CACHE PATH "X-Plane install dir (e.g. ~/X-Plane 12)")

# ---- Sources ----
set(SRC
  src/NPLAirHeadPlugin.cpp
  src/NPLHeadTrackingManager.cpp
    src/NPLSettingsWindow.cpp
  src/NPLLogger.cpp
)

# Build as MODULE (bundle-style plugin)
add_library(AirHead MODULE ${SRC})

target_include_directories(AirHead PRIVATE
  ${XPLANE_SDK_ROOT}/CHeaders/XPLM
  ${XPLANE_SDK_ROOT}/CHeaders/Widgets
  src
  .
)

# Link OpenGL framework on macOS
if(APPLE)
  target_link_libraries(AirHead "-framework OpenGL")
endif()

# ---- macOS shaping for X-Plane SDK 3.0+ layout ----
if(APPLE)
  # Output to build/AirHead/mac_x64/AirHead.xpl
  set(_out "${CMAKE_BINARY_DIR}/AirHead/mac_x64")

  # Name shaping -> AirHead.xpl (no lib prefix)
  set_target_properties(AirHead PROPERTIES
    PREFIX ""
    OUTPUT_NAME "AirHead"
    SUFFIX ".xpl"
    LIBRARY_OUTPUT_DIRECTORY "${_out}"
    RUNTIME_OUTPUT_DIRECTORY "${_out}"
    ARCHIVE_OUTPUT_DIRECTORY "${_out}"
    CXX_VISIBILITY_PRESET default
    VISIBILITY_INLINES_HIDDEN OFF
  )

  # Multi-config generators (Xcode) – set per-config output dirs
  foreach(cfg IN ITEMS Debug Release RelWithDebInfo MinSizeRel)
    set_target_properties(AirHead PROPERTIES
      LIBRARY_OUTPUT_DIRECTORY_${cfg} "${_out}"
      RUNTIME_OUTPUT_DIRECTORY_${cfg} "${_out}"
      ARCHIVE_OUTPUT_DIRECTORY_${cfg} "${_out}"
    )
  endforeach()

  # X-Plane platform defines; link so unresolved symbols bind at runtime
  # Define XPLM200 to expose command/window APIs in SDK 4.0 headers
  target_compile_definitions(AirHead PRIVATE APL=1 IBM=0 LIN=0 XPLM300=1 XPLM200=1)
  target_link_options(AirHead PRIVATE "-Wl,-undefined,dynamic_lookup")
  
  # Link OpenGL and system libraries for ImGui
  find_library(OPENGL_LIBRARY OpenGL)
  find_library(APPLICATION_SERVICES ApplicationServices)
  find_library(CORE_FOUNDATION_LIBRARY CoreFoundation)
  target_link_libraries(AirHead ${OPENGL_LIBRARY} ${APPLICATION_SERVICES} ${CORE_FOUNDATION_LIBRARY})
endif()

# ---- Optional: auto-install after build ----
if(APPLE AND XPLANE_DIR AND EXISTS "${XPLANE_DIR}")
  set(PLUGIN_DST "${XPLANE_DIR}/Resources/plugins/AirHead/mac_x64")
  add_custom_command(TARGET AirHead POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PLUGIN_DST}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:AirHead>" "${PLUGIN_DST}/AirHead.xpl"
    COMMENT "Installing AirHead to ${PLUGIN_DST}"
  )
endif()