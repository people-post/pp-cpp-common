# cmake/PpFuzzRun.cmake refuses a seed longer than MAX_LEN, which libFuzzer would cut short without a word, before the
# target runs and in both modes; a seed exactly MAX_LEN long passes that check. The target named here does not exist:
# the check comes first, and a run that gets past it fails on the missing target, with another message.
#
#   cmake -DPP_FUZZ_RUN=<PpFuzzRun.cmake> -DWORK_DIR=<scratch dir> -P pp_fuzz_run_test.cmake

cmake_minimum_required(VERSION 3.24)
foreach(_var PP_FUZZ_RUN WORK_DIR)
  if(NOT ${_var})
    message(FATAL_ERROR "pass -D${_var}=…")
  endif()
endforeach()

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}/seeds/nested")
set(_failures 0)

# `count` bytes of 'a' at `path`.
function(write_seed path count)
  string(REPEAT "a" ${count} _text)
  file(WRITE "${path}" "${_text}")
endfunction()

# Runs PpFuzzRun.cmake on `seeds` (a '|' list) with MAX_LEN 64; `out` gets its result and its messages.
function(run_fuzz mode seeds out_result out_text)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -DMODE=${mode} "-DTARGET=${WORK_DIR}/no-such-target" "-DWORK=${WORK_DIR}/work"
            "-DSEEDS=${seeds}" -DRUNS=1 -DMAX_LEN=64 -DMALLOC_LIMIT_MB=64 -DTIMEOUT=10 -P "${PP_FUZZ_RUN}"
    RESULT_VARIABLE _result OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  set(${out_result} "${_result}" PARENT_SCOPE)
  set(${out_text} "${_out}${_err}" PARENT_SCOPE)
endfunction()

# The condition comes as separate words (ARGN), as if() needs them.
function(expect what)
  if(NOT (${ARGN}))
    message(SEND_ERROR "FAILED: ${what}")
    math(EXPR _n "${_failures} + 1")
    set(_failures ${_n} PARENT_SCOPE)
  endif()
endfunction()

write_seed("${WORK_DIR}/seeds/fits" 64)
write_seed("${WORK_DIR}/seeds/nested/fits_too" 10)

foreach(_mode replay fuzz)
  run_fuzz(${_mode} "${WORK_DIR}/seeds" _result _text)
  string(FIND "${_text}" "longer than MAX_LEN" _found)
  expect("${_mode}: a seed of exactly MAX_LEN bytes passes the check" _found EQUAL -1)
  expect("${_mode}: the run went on to the target (which is missing)" NOT _result EQUAL 0)
endforeach()

write_seed("${WORK_DIR}/seeds/nested/one_over" 65)
write_seed("${WORK_DIR}/single_over" 100)
foreach(_mode replay fuzz)
  run_fuzz(${_mode} "${WORK_DIR}/seeds|${WORK_DIR}/single_over" _result _text)
  expect("${_mode}: a seed over MAX_LEN fails the test" NOT _result EQUAL 0)
  string(FIND "${_text}" "longer than MAX_LEN (64)" _found)
  expect("${_mode}: the message says why" NOT _found EQUAL -1)
  string(FIND "${_text}" "one_over (65 bytes)" _found)
  expect("${_mode}: it names a seed in a nested directory, with its size" NOT _found EQUAL -1)
  string(FIND "${_text}" "single_over (100 bytes)" _found)
  expect("${_mode}: it names a seed given as a file" NOT _found EQUAL -1)
  string(FIND "${_text}" "fits (" _found)
  expect("${_mode}: it does not name a seed that fits" _found EQUAL -1)
endforeach()

if(_failures GREATER 0)
  message(FATAL_ERROR "${_failures} check(s) failed")
endif()
message(STATUS "pp_fuzz_run_test: all checks passed")
