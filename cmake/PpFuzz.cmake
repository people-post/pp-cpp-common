# Fuzz targets for decoders of bytes from outside (pp-specs cpp-source-layout CS027, § 15): the one helper every
# repository uses. pp-cpp-common's CMakeLists.txt includes it, so a project that adds pp-cpp-common can call
# pp_fuzz_target() (a project that takes common's files only includes this file by path).
#
#   pp_fuzz_target(<name>
#     SOURCES <files...>          # defines extern "C" int LLVMFuzzerTestOneInput(const uint8_t*, size_t); nothing else
#     [LINK <targets...>]         # what it decodes with
#     [SEEDS <dirs or files...>]  # the repository's test inputs and pp-specs vectors, and every input kept after a
#                                 # fault (default: tests/fuzz/<name>/ beside the calling CMakeLists.txt, if present)
#     [RUNS <n>]                  # inputs tried on every pull request (default 20000)
#     [MAX_LEN <bytes>]           # the longest input tried (default 4096); every seed must fit
#     [MALLOC_LIMIT_MB <mb>]      # the most one allocation may ask for: the bound the decoder states (default 64)
#     [TIMEOUT <seconds>])        # one input taking longer is a hang (default 10)
#
# It makes one executable and one test, fuzz.<name> (label "fuzz"), in either of two builds:
#
#   -DPP_FUZZ=ON (clang, Linux): libFuzzer. The test runs the seeds and then RUNS inputs from the fixed seed 1,
#     under whatever sanitizers the build has. The fuzz build compiles everything with
#     -fsanitize=fuzzer-no-link (and the sanitizers) in CMAKE_C_FLAGS / CMAKE_CXX_FLAGS; this helper adds
#     -fsanitize=fuzzer to the target's link. The same code gives the same inputs: the seeds go to libFuzzer as an
#     ordered list (a directory's listing order differs between file systems) and nothing is written back, so only a
#     target that reads time, starts threads or keeps state from one input to the next can differ between two runs.
#   otherwise (every compiler and system): a replay. The test runs each seed once, so an input kept after a fault is
#     an ordinary test on every platform.
#
# A scheduled search sets PP_FUZZ_SEARCH_SECONDS=<n> in the environment of `ctest -L fuzz` (fuzz build): each test
# then searches for n seconds from a new seed. A fault, in either mode, fails the test and leaves its input in
# <build>/fuzz/<name>/: keep it by adding it to the target's seeds.

include_guard(GLOBAL)

option(PP_FUZZ "Build fuzz targets with libFuzzer (clang); off: each target replays its seeds" OFF)
set_property(GLOBAL PROPERTY PP_FUZZ_HOME "${CMAKE_CURRENT_LIST_DIR}")

function(pp_fuzz_target name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "RUNS;MAX_LEN;MALLOC_LIMIT_MB;TIMEOUT" "SOURCES;LINK;SEEDS")
  if(arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "pp_fuzz_target(${name}): unknown arguments ${arg_UNPARSED_ARGUMENTS}")
  endif()
  if(NOT arg_SOURCES)
    message(FATAL_ERROR "pp_fuzz_target(${name}): SOURCES is required")
  endif()
  foreach(_opt RUNS MAX_LEN MALLOC_LIMIT_MB TIMEOUT)
    if(DEFINED arg_${_opt} AND NOT arg_${_opt} MATCHES "^[1-9][0-9]*$")
      message(FATAL_ERROR "pp_fuzz_target(${name}): ${_opt} must be a positive whole number")
    endif()
  endforeach()
  if(NOT DEFINED arg_RUNS)
    set(arg_RUNS 20000)
  endif()
  if(NOT DEFINED arg_MAX_LEN)
    set(arg_MAX_LEN 4096)
  endif()
  if(NOT DEFINED arg_MALLOC_LIMIT_MB)
    set(arg_MALLOC_LIMIT_MB 64)
  endif()
  if(NOT DEFINED arg_TIMEOUT)
    set(arg_TIMEOUT 10)
  endif()
  if(NOT DEFINED arg_SEEDS AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/${name}")
    set(arg_SEEDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/${name}")
  endif()
  set(_seeds "")
  foreach(_seed IN LISTS arg_SEEDS)
    cmake_path(ABSOLUTE_PATH _seed BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
    if(NOT EXISTS "${_seed}")
      message(FATAL_ERROR "pp_fuzz_target(${name}): no seeds at ${_seed}")
    endif()
    if(_seed MATCHES "[,|]")
      message(FATAL_ERROR "pp_fuzz_target(${name}): a seed path may not hold ',' or '|': ${_seed}")
    endif()
    list(APPEND _seeds "${_seed}")
  endforeach()
  # A list in one -D argument: add_test would split it at each ';'.
  string(REPLACE ";" "|" _seeds "${_seeds}")

  get_property(_home GLOBAL PROPERTY PP_FUZZ_HOME)
  set(_work "${CMAKE_CURRENT_BINARY_DIR}/fuzz/${name}")
  if(PP_FUZZ)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR MSVC)
      message(FATAL_ERROR "pp_fuzz_target(${name}): PP_FUZZ needs clang (libFuzzer); this build uses "
                          "${CMAKE_CXX_COMPILER_ID}")
    endif()
    add_executable(${name} ${arg_SOURCES})
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    set(_mode fuzz)
  else()
    add_executable(${name} ${arg_SOURCES} "${_home}/../src/fuzz/ReplayMain.cpp")
    set(_mode replay)
  endif()
  if(arg_LINK)
    target_link_libraries(${name} PRIVATE ${arg_LINK})
  endif()

  # Every target, built by one name (`cmake --build <dir> --target pp_fuzz_targets`).
  if(NOT TARGET pp_fuzz_targets)
    add_custom_target(pp_fuzz_targets)
  endif()
  add_dependencies(pp_fuzz_targets ${name})

  add_test(NAME fuzz.${name}
    COMMAND ${CMAKE_COMMAND}
      -DMODE=${_mode}
      -DTARGET=$<TARGET_FILE:${name}>
      -DWORK=${_work}
      "-DSEEDS=${_seeds}"
      -DRUNS=${arg_RUNS}
      -DMAX_LEN=${arg_MAX_LEN}
      -DMALLOC_LIMIT_MB=${arg_MALLOC_LIMIT_MB}
      -DTIMEOUT=${arg_TIMEOUT}
      -P "${_home}/PpFuzzRun.cmake")
  set_tests_properties(fuzz.${name} PROPERTIES LABELS fuzz)
endfunction()
