# SHARED rather than MODULE: on macOS, CMake gives modules the suffix .so, but RetroArch looks for
# .dylib. The result is mojo8_sandbox_libretro.dylib, .so, or .dll.
add_library(mojo8_sandbox_libretro SHARED main.cpp)
target_link_libraries(mojo8_sandbox_libretro PRIVATE mojo8::mojo8)
# Presets, demo scene, and demo song shared with the other example hosts.
target_include_directories(mojo8_sandbox_libretro PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)

target_compile_features(mojo8_sandbox_libretro PRIVATE cxx_std_20)
set_target_properties(
  mojo8_sandbox_libretro
  PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    PREFIX ""
    OUTPUT_NAME "mojo8_sandbox_libretro"
)

# Hidden visibility covers main.cpp only. The static mojo8 library and C++ standard library
# templates keep default visibility, so the linker limits the exports to the libretro API.
# On Windows, RETRO_API (dllexport) already does.
if(APPLE)
  target_link_options(mojo8_sandbox_libretro PRIVATE "LINKER:-exported_symbol,_retro_*")
elseif(UNIX)
  set(_mojo8_link_map "${CMAKE_CURRENT_SOURCE_DIR}/link.map")
  target_link_options(mojo8_sandbox_libretro PRIVATE "LINKER:--version-script=${_mojo8_link_map}")
  set_property(TARGET mojo8_sandbox_libretro APPEND PROPERTY LINK_DEPENDS "${_mojo8_link_map}")
endif()

if(MSVC)
  target_compile_options(mojo8_sandbox_libretro PRIVATE /W4)
  if(MOJO8_WARNINGS_AS_ERRORS)
    target_compile_options(mojo8_sandbox_libretro PRIVATE /WX)
  endif()
else()
  target_compile_options(mojo8_sandbox_libretro PRIVATE -Wall -Wextra -Wpedantic)
  if(MOJO8_WARNINGS_AS_ERRORS)
    target_compile_options(mojo8_sandbox_libretro PRIVATE -Werror)
  endif()
endif()

# Keep a fresh copy of shared mojo8 next to the core (and the co-located test executable) on Windows.
mojo8_copy_runtime_dll(mojo8_sandbox_libretro)

if(MOJO8_BUILD_TESTS)
  # The test acts as a frontend and loads the built core through its public ABI.
  add_library(mojo8_libretro_sandbox ALIAS mojo8_sandbox_libretro)
  add_executable(test_mojo8_libretro test_libretro.c)
  add_dependencies(test_mojo8_libretro mojo8_sandbox_libretro)
  target_link_libraries(test_mojo8_libretro PRIVATE ${CMAKE_DL_LIBS})
  set_target_properties(test_mojo8_libretro PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
  )
  if(MSVC)
    target_compile_options(test_mojo8_libretro PRIVATE /W4)
    if(MOJO8_WARNINGS_AS_ERRORS)
      target_compile_options(test_mojo8_libretro PRIVATE /WX)
    endif()
  else()
    target_compile_options(test_mojo8_libretro PRIVATE
      -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wstrict-prototypes
    )
    if(MOJO8_WARNINGS_AS_ERRORS)
      target_compile_options(test_mojo8_libretro PRIVATE -Werror)
    endif()
  endif()

  add_test(NAME mojo8_libretro_tests COMMAND test_mojo8_libretro $<TARGET_FILE:mojo8_libretro_sandbox>)
endif()
