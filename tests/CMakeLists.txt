add_executable(test_mojo8 test_mojo8.c)
target_link_libraries(test_mojo8 PRIVATE mojo8::mojo8)
set_target_properties(
  test_mojo8
  PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)

if(MSVC)
  target_compile_options(test_mojo8 PRIVATE /W4)
  if(MOJO8_WARNINGS_AS_ERRORS)
    target_compile_options(test_mojo8 PRIVATE /WX)
  endif()
else()
  target_compile_options(
    test_mojo8
    PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      -Wshadow
      -Wconversion
      -Wstrict-prototypes
  )
  if(MOJO8_WARNINGS_AS_ERRORS)
    target_compile_options(test_mojo8 PRIVATE -Werror)
  endif()
endif()

mojo8_copy_runtime_dll(test_mojo8)

add_test(NAME mojo8_core_tests COMMAND test_mojo8)
