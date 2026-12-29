if(EMSCRIPTEN)
  # Prefer an SDL3 already built for Emscripten; otherwise build a static one from source.
  find_package(SDL3 CONFIG QUIET)
  if(NOT SDL3_FOUND)
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
      SDL3
      GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
      GIT_TAG release-3.4.22
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(SDL3)
  endif()
else()
  find_package(SDL3 CONFIG REQUIRED)
endif()

add_executable(mojo8_sdl3_sandbox main.cpp)
target_link_libraries(
  mojo8_sdl3_sandbox
  PRIVATE
    mojo8::mojo8
    SDL3::SDL3
)
# Presets, demo scene, and demo song shared with the other example hosts.
target_include_directories(mojo8_sdl3_sandbox PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)

target_compile_features(mojo8_sdl3_sandbox PRIVATE cxx_std_20)
set_target_properties(
  mojo8_sdl3_sandbox
  PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

mojo8_copy_runtime_dll(mojo8_sdl3_sandbox)

# These apply to the sandbox only, never to a fetched SDL3.
if(MSVC)
  target_compile_options(mojo8_sdl3_sandbox PRIVATE /W4)
  if(MOJO8_WARNINGS_AS_ERRORS)
    target_compile_options(mojo8_sdl3_sandbox PRIVATE /WX)
  endif()
else()
  target_compile_options(mojo8_sdl3_sandbox PRIVATE -Wall -Wextra -Wpedantic)
  if(MOJO8_WARNINGS_AS_ERRORS)
    target_compile_options(mojo8_sdl3_sandbox PRIVATE -Werror)
  endif()
endif()

if(EMSCRIPTEN)
  # Produces index.html, index.js, and index.wasm. Single-threaded, so the page needs no
  # cross-origin isolation headers and works on GitHub Pages.
  set(_mojo8_web_shell "${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html")
  set_target_properties(
    mojo8_sdl3_sandbox
    PROPERTIES
      OUTPUT_NAME "index"
      SUFFIX ".html"
  )
  target_link_options(
    mojo8_sdl3_sandbox
    PRIVATE
      "--shell-file=${_mojo8_web_shell}"
      -sALLOW_MEMORY_GROWTH=1
      -sENVIRONMENT=web
  )
  set_property(TARGET mojo8_sdl3_sandbox APPEND PROPERTY LINK_DEPENDS "${_mojo8_web_shell}")
endif()
