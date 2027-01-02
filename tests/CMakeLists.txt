function(mojo8_add_test target test_name)
  add_executable(${target} ${ARGN})
  add_test(NAME ${test_name} COMMAND ${target})
  set_target_properties(
    ${target}
    PROPERTIES
      C_STANDARD 11
      C_STANDARD_REQUIRED ON
      C_EXTENSIONS OFF
  )

  if(MSVC)
    target_compile_options(${target} PRIVATE /W4)
    if(MOJO8_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(
      ${target}
      PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wshadow
        -Wconversion
        -Wstrict-prototypes
    )
    if(MOJO8_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
endfunction()

mojo8_add_test(test_mojo8 mojo8_core_tests test_mojo8.c)
target_link_libraries(test_mojo8 PRIVATE mojo8::mojo8)
mojo8_copy_runtime_dll(test_mojo8)

mojo8_add_test(test_mojo8_abi mojo8_abi_tests test_abi.c)
target_compile_definitions(
  test_mojo8_abi
  PRIVATE
    MOJO8_CMAKE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    MOJO8_CMAKE_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    MOJO8_CMAKE_VERSION_PATCH=${PROJECT_VERSION_PATCH}
)
target_link_libraries(test_mojo8_abi PRIVATE mojo8::mojo8)
mojo8_copy_runtime_dll(test_mojo8_abi)

mojo8_add_test(test_mojo8_single_header mojo8_single_header_tests test_single_header_impl.c test_mojo8.c)
target_compile_definitions(test_mojo8_single_header PRIVATE MOJO8_USE_SINGLE_HEADER)
target_include_directories(test_mojo8_single_header PRIVATE ${CMAKE_SOURCE_DIR}/single_header)

mojo8_add_test(test_mojo8_single_header_static mojo8_single_header_static_tests test_single_header_static.c)
target_include_directories(test_mojo8_single_header_static PRIVATE ${CMAKE_SOURCE_DIR}/single_header)

if(EXISTS "${PROJECT_SOURCE_DIR}/examples/getting_started/main.c")
  mojo8_add_test(
    test_getting_started
    mojo8_getting_started_example
    ${PROJECT_SOURCE_DIR}/examples/getting_started/main.c
  )
  target_link_libraries(test_getting_started PRIVATE mojo8::mojo8)
  mojo8_copy_runtime_dll(test_getting_started)
endif()
