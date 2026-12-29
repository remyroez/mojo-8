cmake_minimum_required(VERSION 3.21)

project(
  mojo8
  VERSION 0.1.0
  DESCRIPTION "Hardware-constrained 8-bit video and audio library for fantasy consoles"
  LANGUAGES C
)

option(MOJO8_BUILD_SHARED "Build mojo8 as a shared library" OFF)
option(MOJO8_BUILD_EXAMPLES "Build sample host applications (SDL3 and libretro)" ${PROJECT_IS_TOP_LEVEL})
option(MOJO8_BUILD_TESTS "Build mojo8 unit tests" ${PROJECT_IS_TOP_LEVEL})
option(MOJO8_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

if(PROJECT_IS_TOP_LEVEL)
  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

if(MOJO8_BUILD_SHARED)
  set(_mojo8_lib_type SHARED)
else()
  set(_mojo8_lib_type STATIC)
endif()

add_library(
  mojo8 ${_mojo8_lib_type}
  src/mojo8_context.c
  src/mojo8_video.c
  src/mojo8_audio.c
  src/mojo8_state.c
)
add_library(mojo8::mojo8 ALIAS mojo8)

target_compile_features(mojo8 PUBLIC c_std_11)
set_target_properties(
  mojo8
  PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON # Lets hosts link the static library into a shared one.
)

target_include_directories(
  mojo8
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(MOJO8_BUILD_SHARED)
  target_compile_definitions(
    mojo8
    PRIVATE MOJO8_BUILDING_SHARED
    INTERFACE MOJO8_USING_SHARED
  )
endif()

if(MSVC)
  target_compile_options(mojo8 PRIVATE /W4)
  if(MOJO8_WARNINGS_AS_ERRORS)
    target_compile_options(mojo8 PRIVATE /WX)
  endif()
else()
  target_compile_options(
    mojo8
    PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      -Wshadow
      -Wconversion
      -Wstrict-prototypes
  )
  if(MOJO8_WARNINGS_AS_ERRORS)
    target_compile_options(mojo8 PRIVATE -Werror)
  endif()
endif()

if(MOJO8_BUILD_TESTS)
  include(CTest)
  add_subdirectory(tests)
endif()

if(MOJO8_BUILD_EXAMPLES)
  enable_language(CXX)
  add_subdirectory(examples/sdl3_sandbox)
  # A libretro core is a native shared library, so the web build leaves it out.
  if(NOT EMSCRIPTEN)
    add_subdirectory(examples/libretro_sandbox)
  endif()
endif()
