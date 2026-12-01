# Runs the CLI with an --output path that cannot be created and requires exit code 74.
# Invoked from CTest: cmake -DEXE=<u01_compare> -DOUT=<unwritable file> -P expect_output_failure.cmake
execute_process(
  COMMAND "${EXE}" 20,40 19,41 --output "${OUT}"
  RESULT_VARIABLE rc
  OUTPUT_QUIET
  ERROR_QUIET)
if(NOT rc EQUAL 74)
  message(FATAL_ERROR "expected exit code 74 for unwritable output, got: ${rc}")
endif()
