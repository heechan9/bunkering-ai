cmake_minimum_required(VERSION 3.16)
project(u01_compare LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/utf-8 /W4 /permissive-)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(u01_core STATIC src/u01_compare.cpp)
target_include_directories(u01_core PUBLIC include)

add_executable(u01_compare src/main.cpp)
target_link_libraries(u01_compare PRIVATE u01_core)

enable_testing()

add_executable(u01_compare_tests tests/u01_compare_tests.cpp)
target_link_libraries(u01_compare_tests PRIVATE u01_core)
add_test(NAME unit COMMAND u01_compare_tests)

# CLI output must match the committed example JSON byte for byte.
set(EX ${CMAKE_CURRENT_SOURCE_DIR}/examples)
foreach(pair "u01_20-40_vs_19-41;20,40;19,41" "invalid_input;20,40;-1,abc")
  list(GET pair 0 name)
  list(GET pair 1 p1)
  list(GET pair 2 p2)
  add_test(NAME cli_${name}_run
           COMMAND u01_compare ${p1} ${p2} --output ${CMAKE_CURRENT_BINARY_DIR}/${name}.json)
  add_test(NAME cli_${name}_matches_example
           COMMAND ${CMAKE_COMMAND} -E compare_files ${CMAKE_CURRENT_BINARY_DIR}/${name}.json ${EX}/${name}.json)
  set_tests_properties(cli_${name}_matches_example PROPERTIES DEPENDS cli_${name}_run)
endforeach()
# Invalid input exits 2, distinct from a valid comparison (0) where a plan fails.
set_tests_properties(cli_invalid_input_run PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli_usage_error COMMAND u01_compare 20,40)
set_tests_properties(cli_usage_error PROPERTIES WILL_FAIL TRUE)
# Unwritable --output path must exit exactly 74 (not just non-zero).
add_test(NAME cli_output_write_failure
         COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:u01_compare>
                 -DOUT=${CMAKE_CURRENT_BINARY_DIR}/no_such_dir/result.json
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_output_failure.cmake)

# Run the POSIX broken-pipe regression when Python is available for testing.
if(UNIX)
  find_package(Python3 QUIET COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_test(NAME cli_stdout_broken_pipe
      COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_broken_pipe.py" $<TARGET_FILE:u01_compare>)
  endif()
endif()
