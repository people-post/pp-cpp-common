# The test pp_fuzz_target() adds (cmake/PpFuzz.cmake): `cmake -DMODE=fuzz|replay -DTARGET=<exe> -DWORK=<dir>
# -DSEEDS=<a|b|...> -DRUNS=<n> -DMAX_LEN=<n> -DMALLOC_LIMIT_MB=<n> -DTIMEOUT=<s> -P PpFuzzRun.cmake`.

foreach(_var MODE TARGET WORK RUNS MAX_LEN MALLOC_LIMIT_MB TIMEOUT)
  if(NOT DEFINED ${_var} OR "${${_var}}" STREQUAL "")
    message(FATAL_ERROR "PpFuzzRun: ${_var} is not set")
  endif()
endforeach()
string(REPLACE "|" ";" SEEDS "${SEEDS}")

# A fresh directory each run: a fault's input lands here, and nothing from an earlier run is read.
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

# libFuzzer cuts a seed longer than -max_len short without a word, so a search never starts from the whole of it (and a
# cut seed of a structured format seldom parses). Both modes refuse such a seed, before the target runs, so the replay
# builds most runs use say so too.
set(_over "")
foreach(_seed IN LISTS SEEDS)
  if(IS_DIRECTORY "${_seed}")
    file(GLOB_RECURSE _found LIST_DIRECTORIES false "${_seed}/*")
  else()
    set(_found "${_seed}")
  endif()
  foreach(_file IN LISTS _found)
    file(SIZE "${_file}" _size)
    if(_size GREATER MAX_LEN)
      list(APPEND _over "${_file} (${_size} bytes)")
    endif()
  endforeach()
endforeach()
if(_over)
  list(JOIN _over "\n  " _over)
  message(FATAL_ERROR "Seeds longer than MAX_LEN (${MAX_LEN}), which libFuzzer would cut short: raise the target's "
                      "MAX_LEN above them, or shorten them.\n  ${_over}")
endif()

if(MODE STREQUAL "replay")
  execute_process(COMMAND "${TARGET}" ${SEEDS} RESULT_VARIABLE _result)
  if(NOT _result EQUAL 0)
    message(FATAL_ERROR "Replaying the seeds failed (${_result}): the last input named above is the one")
  endif()
  return()
endif()

if(NOT MODE STREQUAL "fuzz")
  message(FATAL_ERROR "PpFuzzRun: MODE is fuzz or replay, not ${MODE}")
endif()

# A pull request's run repeats: the same code tries the same inputs, so a fault belongs to the change that made it.
# A fixed seed and run count are not enough on their own:
#   - libFuzzer reads a directory in the order the file system lists it (it differs between machines), then shuffles
#     from its seed: the seeds go to it as one list in path order, and no directory is given, so nothing is written
#     back among them either;
#   - the sanitizers' checks branch on addresses (alignment, shadow memory, the vptr check's cache), and so the
#     coverage the search follows moves with where memory lies: the target runs with address space layout
#     randomisation off (setarch -R), in an empty environment but for the sanitizers' options, and is named by
#     relative paths from its own directory, so neither the caller's environment nor where the build sits moves its
#     stack.
# The scheduled search (PP_FUZZ_SEARCH_SECONDS) wants the opposite, a new seed each time, and runs as it is.
cmake_path(GET TARGET PARENT_PATH _bin_dir)
cmake_path(GET TARGET FILENAME _bin_name)
set(_files "")
foreach(_seed IN LISTS SEEDS)
  if(IS_DIRECTORY "${_seed}")
    file(GLOB_RECURSE _found LIST_DIRECTORIES false "${_seed}/*")
    list(SORT _found)
  else()
    set(_found "${_seed}")
  endif()
  foreach(_file IN LISTS _found)
    cmake_path(RELATIVE_PATH _file BASE_DIRECTORY "${_bin_dir}")
    list(APPEND _files "${_file}")
  endforeach()
endforeach()
set(_work_rel "${WORK}")
cmake_path(RELATIVE_PATH _work_rel BASE_DIRECTORY "${_bin_dir}")
set(_args
  -max_len=${MAX_LEN}
  -malloc_limit_mb=${MALLOC_LIMIT_MB}
  -timeout=${TIMEOUT}
  -reload=0
  -print_final_stats=1
  "-artifact_prefix=${_work_rel}/")
if(_files)
  string(REPLACE ";" "," _list "${_files}")
  file(WRITE "${WORK}/seeds.txt" "${_list}")
  list(APPEND _args "-seed_inputs=@${_work_rel}/seeds.txt")
endif()

set(_launch "")
if(DEFINED ENV{PP_FUZZ_SEARCH_SECONDS} AND NOT "$ENV{PP_FUZZ_SEARCH_SECONDS}" STREQUAL "")
  list(APPEND _args -seed=0 -max_total_time=$ENV{PP_FUZZ_SEARCH_SECONDS})
else()
  list(APPEND _args -seed=1 -runs=${RUNS})
  find_program(_env env)
  find_program(_setarch setarch)
  if(NOT _env OR NOT _setarch)
    message(FATAL_ERROR "PpFuzzRun: env and setarch (util-linux) are needed for a run that repeats")
  endif()
  set(_keep "")
  foreach(_var ASAN_OPTIONS UBSAN_OPTIONS LSAN_OPTIONS MSAN_OPTIONS)
    if(DEFINED ENV{${_var}})
      list(APPEND _keep "${_var}=$ENV{${_var}}")
    endif()
  endforeach()
  execute_process(COMMAND uname -m OUTPUT_VARIABLE _arch OUTPUT_STRIP_TRAILING_WHITESPACE)
  set(_launch "${_env}" -i ${_keep} "${_setarch}" "${_arch}" -R)
endif()

execute_process(COMMAND ${_launch} "./${_bin_name}" ${_args} WORKING_DIRECTORY "${_bin_dir}" RESULT_VARIABLE _result)
if(NOT _result EQUAL 0)
  file(GLOB _faults LIST_DIRECTORIES false "${WORK}/crash-*" "${WORK}/leak-*" "${WORK}/timeout-*" "${WORK}/oom-*"
       "${WORK}/slow-unit-*")
  message(FATAL_ERROR "The fuzz target found a fault (${_result}). Its input: ${_faults}\n"
                      "Keep it among the target's seeds once fixed, so every platform replays it.")
endif()
