include_guard(GLOBAL)

function(vecdb_lite_enable_coverage target)
  if(NOT VECDB_LITE_ENABLE_COVERAGE)
    return()
  endif()

  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|AppleClang|GNU")
    target_compile_options(${target} PRIVATE -O0 -g --coverage)
    target_link_options(${target} PRIVATE --coverage)
  else()
    message(FATAL_ERROR "Coverage is only supported on Clang/GCC toolchains")
  endif()
endfunction()

function(vecdb_lite_add_coverage_target)
  if(NOT VECDB_LITE_ENABLE_COVERAGE)
    return()
  endif()

  find_program(
    GCOVR_EXECUTABLE
    NAMES gcovr
    HINTS
      "$ENV{HOME}/Library/Python/3.13/bin"
      "$ENV{HOME}/Library/Python/3.14/bin"
  )
  if(NOT GCOVR_EXECUTABLE)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(GCOVR_COMMAND "${Python3_EXECUTABLE}" -m gcovr)
  else()
    set(GCOVR_COMMAND "${GCOVR_EXECUTABLE}")
  endif()

  find_program(LLVM_COV_EXECUTABLE NAMES llvm-cov PATHS ENV PATH NO_CACHE)
  if(NOT LLVM_COV_EXECUTABLE AND APPLE)
    execute_process(
      COMMAND xcrun --find llvm-cov
      OUTPUT_VARIABLE LLVM_COV_EXECUTABLE
      OUTPUT_STRIP_TRAILING_WHITESPACE
      RESULT_VARIABLE LLVM_COV_RESULT
    )
    if(NOT LLVM_COV_RESULT EQUAL 0)
      unset(LLVM_COV_EXECUTABLE)
    endif()
  endif()

  set(GCOV_EXECUTABLE "")
  if(LLVM_COV_EXECUTABLE)
    set(GCOV_EXECUTABLE --gcov-executable "${LLVM_COV_EXECUTABLE} gcov")
  endif()

  set(COVERAGE_DIR "${CMAKE_BINARY_DIR}/coverage")
  file(MAKE_DIRECTORY "${COVERAGE_DIR}")

  add_custom_target(coverage
    COMMAND "${CMAKE_COMMAND}" -E echo "Clearing stale gcda files"
    COMMAND /bin/sh -c "find '${CMAKE_BINARY_DIR}' -name '*.gcda' -delete"
    COMMAND "${CMAKE_CTEST_COMMAND}" --output-on-failure
    COMMAND ${GCOVR_COMMAND}
            --root "${PROJECT_SOURCE_DIR}"
            --filter "${PROJECT_SOURCE_DIR}/include/vecdb_lite"
            --filter "${PROJECT_SOURCE_DIR}/src"
            --exclude "${PROJECT_SOURCE_DIR}/tests"
            --exclude "${PROJECT_SOURCE_DIR}/third_party"
            --exclude "${CMAKE_BINARY_DIR}"
            ${GCOV_EXECUTABLE}
            --html-details "${COVERAGE_DIR}/index.html"
            --xml "${COVERAGE_DIR}/coverage.xml"
            --txt "${COVERAGE_DIR}/coverage.txt"
            --print-summary
            --fail-under-line 80
            --fail-under-branch 40
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    USES_TERMINAL
    COMMENT "Running tests and generating coverage reports"
  )
endfunction()
