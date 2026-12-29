# A standalone downstream project that checks how mojo8 is consumed. It is not part of the mojo8
# build. By default it uses an installed package; set MOJO8_CONSUMER_SOURCE_DIR to the mojo8 source
# tree to use add_subdirectory() instead.
cmake_minimum_required(VERSION 3.21)

project(mojo8_consumer LANGUAGES C)

set(MOJO8_CONSUMER_SOURCE_DIR "" CACHE PATH "mojo8 source tree (empty: use an installed package)")

if(MOJO8_CONSUMER_SOURCE_DIR)
  add_subdirectory("${MOJO8_CONSUMER_SOURCE_DIR}" mojo8_subproj)
  foreach(option IN ITEMS MOJO8_BUILD_EXAMPLES MOJO8_BUILD_TESTS MOJO8_INSTALL)
    if(NOT DEFINED ${option} OR ${option})
      message(FATAL_ERROR "${option} must default to OFF in a subproject, but is '${${option}}'.")
    endif()
  endforeach()
else()
  find_package(mojo8 0.1 CONFIG REQUIRED)
  message(STATUS "Found mojo8 ${mojo8_VERSION} in ${mojo8_DIR}")
endif()

add_executable(mojo8_consumer_smoke main.c)
target_link_libraries(mojo8_consumer_smoke PRIVATE mojo8::mojo8)
set_target_properties(
  mojo8_consumer_smoke
  PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)

if(MSVC)
  target_compile_options(mojo8_consumer_smoke PRIVATE /W4 /WX)
else()
  target_compile_options(
    mojo8_consumer_smoke
    PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wstrict-prototypes -Werror
  )
endif()

# Windows finds DLLs next to the executable.
get_target_property(mojo8_type mojo8::mojo8 TYPE)
if(WIN32 AND mojo8_type STREQUAL "SHARED_LIBRARY")
  add_custom_command(
    TARGET mojo8_consumer_smoke POST_BUILD
    COMMAND
      ${CMAKE_COMMAND} -E copy_if_different
      $<TARGET_FILE:mojo8::mojo8> $<TARGET_FILE_DIR:mojo8_consumer_smoke>
    VERBATIM
  )
endif()

enable_testing()
add_test(NAME mojo8_consumer_smoke COMMAND mojo8_consumer_smoke)
