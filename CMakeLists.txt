cmake_minimum_required(VERSION 3.21)

project(
  mojo8
  VERSION 0.1.0
  DESCRIPTION "Hardware-constrained 8-bit video and audio library for fantasy consoles"
  LANGUAGES C
)

include(CMakeDependentOption)

option(MOJO8_BUILD_SHARED "Build mojo8 as a shared library" OFF)
option(MOJO8_BUILD_EXAMPLES "Build sample host applications (SDL3 and libretro)" ${PROJECT_IS_TOP_LEVEL})
cmake_dependent_option(
  MOJO8_BUILD_SDL3_SANDBOX
  "Build the SDL3 sandbox example"
  ON
  "MOJO8_BUILD_EXAMPLES"
  OFF
)
cmake_dependent_option(
  MOJO8_BUILD_LIBRETRO_SANDBOX
  "Build the libretro core sandbox example"
  ON
  "MOJO8_BUILD_EXAMPLES;NOT EMSCRIPTEN"
  OFF
)
option(MOJO8_BUILD_TESTS "Build mojo8 unit tests" ${PROJECT_IS_TOP_LEVEL})
option(MOJO8_INSTALL "Generate install targets for mojo8" ${PROJECT_IS_TOP_LEVEL})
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

# Before 1.0 every minor version may break the ABI, as SameMinorVersion below also states.
if(PROJECT_VERSION_MAJOR EQUAL 0)
  set(_mojo8_soversion ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR})
else()
  set(_mojo8_soversion ${PROJECT_VERSION_MAJOR})
endif()

target_compile_features(mojo8 PUBLIC c_std_11)
set_target_properties(
  mojo8
  PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${_mojo8_soversion}
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    C_VISIBILITY_PRESET hidden # Shared libraries export only MOJO8_API functions.
    POSITION_INDEPENDENT_CODE ON # Lets hosts link the static library into a shared one.
)

target_include_directories(
  mojo8
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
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

# Windows finds DLLs next to the executable, not through an RPATH, so hosts and tests of a shared
# mojo8 need their own copy of it.
function(mojo8_copy_runtime_dll target)
  if(WIN32 AND MOJO8_BUILD_SHARED)
    add_custom_command(
      TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:mojo8> $<TARGET_FILE_DIR:${target}>
      VERBATIM
    )
  endif()
endfunction()

if(MOJO8_BUILD_TESTS)
  include(CTest)
  add_subdirectory(tests)
endif()

# The samples are C++; the core and its tests never need a C++ compiler.
if(MOJO8_BUILD_SDL3_SANDBOX OR MOJO8_BUILD_LIBRETRO_SANDBOX)
  enable_language(CXX)
endif()
if(MOJO8_BUILD_SDL3_SANDBOX)
  add_subdirectory(examples/sdl3_sandbox)
endif()
if(MOJO8_BUILD_LIBRETRO_SANDBOX)
  add_subdirectory(examples/libretro_sandbox)
endif()

if(MOJO8_INSTALL)
  include(GNUInstallDirs)
  include(CMakePackageConfigHelpers)

  set(_mojo8_cmake_dir ${CMAKE_INSTALL_LIBDIR}/cmake/mojo8)

  install(
    TARGETS mojo8
    EXPORT mojo8Targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  )
  install(DIRECTORY include/mojo8 DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(
    EXPORT mojo8Targets
    FILE mojo8Targets.cmake
    NAMESPACE mojo8::
    DESTINATION ${_mojo8_cmake_dir}
  )

  configure_package_config_file(
    cmake/mojo8Config.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/mojo8Config.cmake
    INSTALL_DESTINATION ${_mojo8_cmake_dir}
  )
  write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/mojo8ConfigVersion.cmake
    COMPATIBILITY SameMinorVersion
  )
  install(
    FILES
      ${CMAKE_CURRENT_BINARY_DIR}/mojo8Config.cmake
      ${CMAKE_CURRENT_BINARY_DIR}/mojo8ConfigVersion.cmake
    DESTINATION ${_mojo8_cmake_dir}
  )

  # The install directories may be absolute (Nix passes them that way) or relative to the prefix.
  foreach(_mojo8_dir IN ITEMS LIBDIR INCLUDEDIR)
    if(IS_ABSOLUTE "${CMAKE_INSTALL_${_mojo8_dir}}")
      set(MOJO8_PC_${_mojo8_dir} "${CMAKE_INSTALL_${_mojo8_dir}}")
    else()
      set(MOJO8_PC_${_mojo8_dir} "\${prefix}/${CMAKE_INSTALL_${_mojo8_dir}}")
    endif()
  endforeach()
  set(MOJO8_PC_EXTRA_CFLAGS "")
  if(WIN32 AND MOJO8_BUILD_SHARED)
    set(MOJO8_PC_EXTRA_CFLAGS " -DMOJO8_USING_SHARED")
  endif()
  # The prefix is filled in while installing, so that `cmake --install --prefix` is honored.
  set(MOJO8_PC_PREFIX "@CMAKE_INSTALL_PREFIX@")
  configure_file(cmake/mojo8.pc.in ${CMAKE_CURRENT_BINARY_DIR}/mojo8.pc.in @ONLY)
  install(
    CODE
      "configure_file(\"${CMAKE_CURRENT_BINARY_DIR}/mojo8.pc.in\" \"${CMAKE_CURRENT_BINARY_DIR}/mojo8.pc\" @ONLY)"
  )
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/mojo8.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()
