cmake_minimum_required(VERSION 3.24)
project(vecdb_lite VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(VECDB_LITE_BUILD_TESTS "Build vecdb_lite tests" ON)
option(VECDB_LITE_ENABLE_COVERAGE "Enable coverage instrumentation and reports" OFF)

include(FetchContent)
include(CTest)
include(cmake/CodeCoverage.cmake)

add_library(vecdb_lite_sqlite STATIC third_party/sqlite/sqlite3.c)
target_include_directories(vecdb_lite_sqlite PUBLIC third_party/sqlite)
target_compile_definitions(vecdb_lite_sqlite PUBLIC SQLITE_THREADSAFE=1 SQLITE_ENABLE_JSON1=1)

add_library(vecdb_lite
  src/filter.cpp
  src/hnsw_index.cpp
  src/metadata_store.cpp
  src/collection.cpp
  src/mini_vector_db.cpp
)

target_include_directories(vecdb_lite
  PUBLIC include
  PRIVATE third_party/hnswlib
)

target_link_libraries(vecdb_lite PUBLIC vecdb_lite_sqlite)
target_compile_features(vecdb_lite PUBLIC cxx_std_20)
vecdb_lite_enable_coverage(vecdb_lite)

if(VECDB_LITE_BUILD_TESTS)
  FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip
  )
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)

  add_executable(vecdb_lite_tests
    tests/unit/filter_test.cpp
    tests/unit/hnsw_index_test.cpp
    tests/unit/metadata_store_test.cpp
    tests/integration/mini_vector_db_test.cpp
  )
  target_link_libraries(vecdb_lite_tests PRIVATE vecdb_lite GTest::gtest_main)
  target_include_directories(vecdb_lite_tests PRIVATE include tests)
  vecdb_lite_enable_coverage(vecdb_lite_tests)

  include(GoogleTest)
  gtest_discover_tests(vecdb_lite_tests)
  vecdb_lite_add_coverage_target()
endif()
