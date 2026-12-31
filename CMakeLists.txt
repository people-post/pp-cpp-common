cmake_minimum_required(VERSION 3.24)
project(pp-cpp-common VERSION 1.17.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Tests are this repository's own CI's: on when it is the top-level project, off inside another project's build
# (pp-specs cpp-source-layout CS014).
option(PP_COMMON_BUILD_TESTS "Build pp-cpp-common unit tests" ${PROJECT_IS_TOP_LEVEL})

# pp_fuzz_target(), for every repository's fuzz targets (pp-specs cpp-source-layout CS027): defined here for whatever
# project adds this one, whether its tests are on or not.
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/PpFuzz.cmake")

add_library(pp_common STATIC
  src/AtomicFileWrite.cpp
  src/RemoveFiles.cpp
  src/CivilTime.cpp
  src/ExtArea.cpp
  src/Logger.cpp
  src/LogText.cpp
  src/ShareableLine.cpp
  src/Module.cpp
  src/ManualExecutor.cpp
  src/SequencedTaskRunner.cpp
  src/SerialExecutor.cpp
  src/ThreadExecutor.cpp
  src/Utilities.cpp
  src/Value.cpp
  src/WorkerPool.cpp
  src/io/Json.cpp
  src/metrics/MetricsRegistry.cpp
  src/net/PublicAddress.cpp
  src/runtime/AppRuntime.cpp
  src/runtime/CoordinatorThread.cpp
  src/runtime/OwnerTasks.cpp
  src/runtime/OwnerThread.cpp
  src/runtime/RuntimeOwnerExecutor.cpp
  src/runtime/ThreadRuntime.cpp
  src/runtime/WorkerDispatch.cpp
)
add_library(pp::common ALIAS pp_common)

target_include_directories(pp_common PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)

if(MSVC)
  target_compile_definitions(pp_common PUBLIC NOMINMAX)
endif()

if(WIN32)
  # BCryptGenRandom (Utilities.cpp GenerateUuid).
  target_link_libraries(pp_common PRIVATE bcrypt)
endif()

include(GNUInstallDirs)
install(TARGETS pp_common
  EXPORT pp_commonTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT pp_commonTargets
  FILE pp_commonTargets.cmake
  NAMESPACE pp::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/pp_common)

if(PP_COMMON_BUILD_TESTS)
  enable_testing()
  # googletest: a build that already has one (a consumer's own) keeps it (CS015); otherwise pp's version, under this
  # directory's binary folder. Its options are plain variables, which its option() and set(CACHE) honour.
  if(NOT TARGET GTest::gtest)
    include(FetchContent)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
    set(gtest_force_shared_crt ON)
    set(INSTALL_GTEST OFF)
    FetchContent_Declare(
      googletest
      GIT_REPOSITORY https://github.com/google/googletest.git
      GIT_TAG v1.14.0
      SOURCE_DIR ${CMAKE_CURRENT_BINARY_DIR}/_deps/googletest-src
      BINARY_DIR ${CMAKE_CURRENT_BINARY_DIR}/_deps/googletest-build
      SUBBUILD_DIR ${CMAKE_CURRENT_BINARY_DIR}/_deps/googletest-subbuild
    )
    FetchContent_MakeAvailable(googletest)
  endif()
  # pp-specs' vectors, at this repository's pin. By path: a consumer's own PpPins on the module path is not this one.
  list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
  include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/PpPins.cmake")
  include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/PpSpecs.cmake")

  add_executable(pp_common_test
    tests/atomic_file_write_test.cpp
    tests/civil_time_test.cpp
    tests/executor_test.cpp
    tests/ext_area_test.cpp
    tests/helpers_test.cpp
    tests/result_or_error_test.cpp
    tests/lifetime_test.cpp
    tests/serial_executor_test.cpp
    tests/logger_emit_floor_test.cpp
    tests/logger_line_breaks_test.cpp
    tests/log_text_test.cpp
    tests/shareable_line_test.cpp
    tests/startup_timing_test.cpp
    tests/metrics_registry_test.cpp
    tests/public_address_test.cpp
    tests/remove_files_test.cpp
    tests/utilities_test.cpp
    tests/value_meta_test.cpp
    tests/worker_pool_test.cpp
    tests/app_runtime_drain_test.cpp
    tests/app_runtime_teardown_test.cpp
    tests/app_runtime_worker_test.cpp
    tests/coordinator_thread_test.cpp
    tests/owner_tasks_test.cpp
    tests/owner_thread_test.cpp
    tests/runtime_owner_executor_test.cpp
    tests/ui_mailbox_thread_test.cpp)
  # The frozen extension-area vectors, in pp-specs (tests/ext_area_test.cpp; PP_WRITE_EXT_AREA_VECTORS=<path> writes a
  # fresh file, for a pp-specs pull request).
  # The repository's private headers (src/internal/), for the tests of what they hold.
  target_include_directories(pp_common_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_definitions(pp_common_test PRIVATE
    PP_EXT_AREA_VECTORS_PATH="${PP_SPECS_VECTORS_DIR}/ext_area_vectors.json")
  target_link_libraries(pp_common_test PRIVATE
    pp_common
    GTest::gtest
    GTest::gtest_main)
  include(GoogleTest)
  # PRE_TEST: with CMake 4.4, POST_BUILD discovery leaves TEST_TARGET out of its file name, so a second test target in
  # this directory would race on one discovery file.
  gtest_discover_tests(pp_common_test DISCOVERY_MODE PRE_TEST)

  # Fuzz targets of this repository's decoders of outside bytes (CS027; cmake/PpFuzz.cmake). Seeds: tests/fuzz/<kind>/,
  # from the tests and pp-specs' vectors (tests/fuzz/README.md).
  pp_fuzz_target(pp_common_fuzz_json_value
    SOURCES tests/fuzz/json_value_fuzz.cpp
    LINK pp_common
    SEEDS tests/fuzz/json)
  pp_fuzz_target(pp_common_fuzz_json_object
    SOURCES tests/fuzz/json_object_fuzz.cpp
    LINK pp_common
    SEEDS tests/fuzz/json)
  # An area holds up to ExtArea::kMaxEntriesBytes (4096) after its 8-byte length, and the seeds at and just past that
  # cap must reach the decoder whole: MAX_LEN leaves room past it.
  pp_fuzz_target(pp_common_fuzz_ext_area
    SOURCES tests/fuzz/ext_area_fuzz.cpp
    LINK pp_common
    SEEDS tests/fuzz/ext_area
    MAX_LEN 8192)
  pp_fuzz_target(pp_common_fuzz_ext_entries
    SOURCES tests/fuzz/ext_entries_fuzz.cpp
    LINK pp_common
    SEEDS tests/fuzz/ext_area
    MAX_LEN 8192)
  pp_fuzz_target(pp_common_fuzz_log_address
    SOURCES tests/fuzz/log_address_fuzz.cpp
    LINK pp_common
    SEEDS tests/fuzz/log_address)
  pp_fuzz_target(pp_common_fuzz_log_outside_text
    SOURCES tests/fuzz/log_outside_text_fuzz.cpp
    LINK pp_common
    SEEDS tests/fuzz/log_outside_text)
  pp_fuzz_target(pp_common_fuzz_binary_pack
    SOURCES tests/fuzz/binary_pack_fuzz.cpp
    LINK pp_common
    SEEDS tests/fuzz/binary_pack)

  # cmake/PpFetchPin.cmake, the canonical copy of the pin mechanism, against local git repositories.
  add_test(NAME pp_fetch_pin
    COMMAND ${CMAKE_COMMAND}
      -DPP_FETCH_PIN=${CMAKE_CURRENT_SOURCE_DIR}/cmake/PpFetchPin.cmake
      -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/pp_fetch_pin_test
      -DGENERATOR=${CMAKE_GENERATOR}
      -DMAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/pp_fetch_pin_test.cmake)

  # cmake/PpFuzzRun.cmake refuses a seed longer than the target's MAX_LEN, in both modes.
  add_test(NAME pp_fuzz_run
    COMMAND ${CMAKE_COMMAND}
      -DPP_FUZZ_RUN=${CMAKE_CURRENT_SOURCE_DIR}/cmake/PpFuzzRun.cmake
      -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/pp_fuzz_run_test
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/cmake/pp_fuzz_run_test.cmake)
endif()
