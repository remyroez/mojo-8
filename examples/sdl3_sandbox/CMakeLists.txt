find_package(SDL3 CONFIG REQUIRED)

add_executable(mojo8_sdl3_sandbox main.cpp)
target_link_libraries(
  mojo8_sdl3_sandbox
  PRIVATE
    mojo8::mojo8
    SDL3::SDL3
)

target_compile_features(mojo8_sdl3_sandbox PRIVATE cxx_std_20)
set_target_properties(
  mojo8_sdl3_sandbox
  PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

if(MSVC)
  target_compile_options(mojo8_sdl3_sandbox PRIVATE /W4)
else()
  target_compile_options(mojo8_sdl3_sandbox PRIVATE -Wall -Wextra -Wpedantic)
endif()
