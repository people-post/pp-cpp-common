# cmake/PpFetchPin.cmake against local git repositories (no network): the first pin wins, a newer later pin warns, an
# older one goes into the status line, a -D tag wins on the first configure and stays, a moved pin is followed,
# pp_pins_from fills the gaps, a local source is the top-level build's choice, and the fetch cache mirrors a repository
# once and serves pins from the mirror (new tags fetched into it, the repository itself no longer needed).
#
#   cmake -DPP_FETCH_PIN=<PpFetchPin.cmake> -DWORK_DIR=<scratch dir> [-DGENERATOR=<generator>] [-DMAKE_PROGRAM=<path>]
#         -P pp_fetch_pin_test.cmake

cmake_minimum_required(VERSION 3.24)
foreach(_var PP_FETCH_PIN WORK_DIR)
  if(NOT ${_var})
    message(FATAL_ERROR "pass -D${_var}=…")
  endif()
endforeach()
find_package(Git REQUIRED)

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")
set(_failures 0)

function(git dir)
  execute_process(COMMAND "${GIT_EXECUTABLE}" -c user.name=test -c user.email=test@invalid -c core.autocrlf=false
                          -c init.defaultBranch=main ${ARGN}
                  WORKING_DIRECTORY "${dir}" RESULT_VARIABLE _rc OUTPUT_QUIET ERROR_VARIABLE _err)
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "git ${ARGN} in ${dir}: ${_err}")
  endif()
endfunction()

# A library repository: one commit per tag, its VERSION file saying which. Its CMakeLists.txt reads its own pin list,
# when it has one, as a pp repository's root does.
function(make_repo name)
  set(_dir "${WORK_DIR}/repos/${name}")
  file(MAKE_DIRECTORY "${_dir}/cmake")
  git("${_dir}" init -q)
  file(WRITE "${_dir}/README.md" "${name}\n")
  file(COPY "${PP_FETCH_PIN}" DESTINATION "${_dir}/cmake")
  file(WRITE "${_dir}/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.24)
project(@NAME@ LANGUAGES NONE)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/PpPins.cmake")
  list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
  include(PpPins)
endif()
]=])
  file(READ "${_dir}/CMakeLists.txt" _cml)
  string(REPLACE "@NAME@" "${name}" _cml "${_cml}")
  file(WRITE "${_dir}/CMakeLists.txt" "${_cml}")
  foreach(_tag IN LISTS ARGN)
    file(WRITE "${_dir}/VERSION" "${_tag}")
    git("${_dir}" add -A)
    git("${_dir}" commit -q -m "${_tag}")
    git("${_dir}" tag "${_tag}")
  endforeach()
endfunction()

# lib-top's pin list: lib-a v1.0.0 and lib-b v2.0.0, written into its v1.0.0.
make_repo(lib-a v1.0.0 v1.1.0)
make_repo(lib-b v2.0.0)
set(_top "${WORK_DIR}/repos/lib-top")
make_repo(lib-top)
file(WRITE "${_top}/cmake/PpPins.cmake" "include(PpFetchPin)
pp_pin(lib-a TAG v1.0.0 REPOSITORY \"${WORK_DIR}/repos/lib-a\")
pp_pin(lib-b TAG v2.0.0 REPOSITORY \"${WORK_DIR}/repos/lib-b\")
")
file(WRITE "${_top}/VERSION" "v1.0.0")
git("${_top}" add -A)
git("${_top}" commit -q -m v1.0.0)
git("${_top}" tag v1.0.0)

# A root project: `body` between including PpFetchPin and printing which tag each library came from.
function(configure_root case body out_log)
  set(_src "${WORK_DIR}/${case}/src")
  file(MAKE_DIRECTORY "${_src}")
  file(COPY "${PP_FETCH_PIN}" DESTINATION "${_src}/cmake")
  string(REPLACE "@REPOS@" "${WORK_DIR}/repos" body "${body}")
  file(WRITE "${_src}/CMakeLists.txt" "cmake_minimum_required(VERSION 3.24)
project(root LANGUAGES NONE)
set(FETCHCONTENT_QUIET OFF)
list(APPEND CMAKE_MODULE_PATH \"\${CMAKE_CURRENT_SOURCE_DIR}/cmake\")
include(PpFetchPin)
${body}
foreach(_lib lib-a lib-b lib-top)
  pp_pin_source_dir(\${_lib} _dir)
  if(_dir)
    file(READ \"\${_dir}/VERSION\" _v)
    message(STATUS \"RESULT \${_lib}=\${_v}\")
  endif()
endforeach()
")
  set(_generator "")
  if(GENERATOR)
    set(_generator -G "${GENERATOR}")
  endif()
  if(MAKE_PROGRAM)
    list(APPEND _generator "-DCMAKE_MAKE_PROGRAM=${MAKE_PROGRAM}")
  endif()
  # The fetch cache is off unless a case turns it on (never the machine's own cache).
  set(_cache -DPP_FETCH_CACHE=)
  if("${ARGN}" MATCHES "PP_FETCH_CACHE=")
    set(_cache "")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -S "${_src}" -B "${WORK_DIR}/${case}/build" ${_generator} ${_cache} ${ARGN}
                  RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "${case}: configure failed\n${_out}\n${_err}")
  endif()
  # CMake wraps a message's lines: one line per message, words single-spaced.
  string(REGEX REPLACE "\n[ ]+" " " _log "${_out}\n${_err}")
  set(${out_log} "${_log}" PARENT_SCOPE)
endfunction()

function(expect case log what)
  string(FIND "${log}" "${what}" _at)
  if(_at EQUAL -1)
    message(SEND_ERROR "${case}: expected \"${what}\" in the configure output:\n${log}")
  endif()
endfunction()

function(expect_not case log what)
  string(FIND "${log}" "${what}" _at)
  if(NOT _at EQUAL -1)
    message(SEND_ERROR "${case}: did not expect \"${what}\" in the configure output:\n${log}")
  endif()
endfunction()

# The root's pin wins over a nested list's older one: a status line, no warning.
set(_nested "pp_pin(lib-a TAG @A@ REPOSITORY \"@REPOS@/lib-a\")
pp_pin(lib-top TAG v1.0.0 REPOSITORY \"@REPOS@/lib-top\")
pp_pin_make_available(lib-top)
pp_pin_make_available(lib-a)
pp_pin_make_available(lib-b)
")
string(REPLACE "@A@" "v1.1.0" _body "${_nested}")
configure_root(older "${_body}" _log)
expect(older "${_log}" "RESULT lib-a=v1.1.0")
expect(older "${_log}" "RESULT lib-b=v2.0.0")
expect(older "${_log}" "older tag than the one used: lib-a v1.0.0 by lib-top (")
expect_not(older "${_log}" "CMake Warning")

# A nested list asking for a newer tag than the one used warns, naming both and who asked for each.
string(REPLACE "@A@" "v1.0.0" _body "${_nested}")
file(WRITE "${_top}/cmake/PpPins.cmake" "include(PpFetchPin)
pp_pin(lib-a TAG v1.1.0 REPOSITORY \"${WORK_DIR}/repos/lib-a\")
pp_pin(lib-b TAG v2.0.0 REPOSITORY \"${WORK_DIR}/repos/lib-b\")
")
file(WRITE "${_top}/VERSION" "v1.1.0")
git("${_top}" add -A)
git("${_top}" commit -q -m v1.1.0)
git("${_top}" tag v1.1.0)
string(REPLACE "pp_pin(lib-top TAG v1.0.0" "pp_pin(lib-top TAG v1.1.0" _body "${_body}")
configure_root(newer "${_body}" _log)
expect(newer "${_log}" "RESULT lib-a=v1.0.0")
expect(newer "${_log}" "lib-a: lib-top (")
expect(newer "${_log}" "pins v1.1.0, but this build uses v1.0.0 (from root (CMakeLists.txt))")

# pp_pins_from: the set fills the gaps; a pin made before it still wins.
configure_root(pins_from [=[
pp_pin(lib-a TAG v1.0.0 REPOSITORY "@REPOS@/lib-a")
pp_pin(lib-top TAG v1.1.0 REPOSITORY "@REPOS@/lib-top")
pp_pins_from(lib-top)
pp_pin_make_available(lib-a)
pp_pin_make_available(lib-b)
pp_pin_make_available(lib-top)
]=] _log)
expect(pins_from "${_log}" "RESULT lib-a=v1.0.0")
expect(pins_from "${_log}" "RESULT lib-b=v2.0.0")
expect(pins_from "${_log}" "RESULT lib-top=v1.1.0")
expect(pins_from "${_log}" "lib-a: lib-top's pin list (pp_pins_from) pins v1.1.0")

# A -D tag wins on the first configure, and a reconfigure without it keeps it.
set(_plain [=[
pp_pin(lib-a TAG @A@ REPOSITORY "@REPOS@/lib-a")
pp_pin_make_available(lib-a)
]=])
string(REPLACE "@A@" "v1.0.0" _body "${_plain}")
configure_root(override "${_body}" _log -DLIB_A_GIT_TAG=v1.1.0)
expect(override "${_log}" "RESULT lib-a=v1.1.0")
configure_root(override "${_body}" _log)
expect(override "${_log}" "RESULT lib-a=v1.1.0")

# Without an override, a pin that moves is followed.
configure_root(moved "${_body}" _log)
expect(moved "${_log}" "RESULT lib-a=v1.0.0")
string(REPLACE "@A@" "v1.1.0" _body "${_plain}")
configure_root(moved "${_body}" _log)
expect(moved "${_log}" "RESULT lib-a=v1.1.0")

# A local source is the top-level build's choice, whichever list pinned the library.
string(REPLACE "@A@" "v1.1.0" _body "${_nested}")
configure_root(source_dir "${_body}" _log "-DLIB_B_SOURCE_DIR=${WORK_DIR}/repos/lib-b")
expect(source_dir "${_log}" "lib-b from ${WORK_DIR}/repos/lib-b (LIB_B_SOURCE_DIR; pin v2.0.0)")

# The fetch cache: a mirror per repository, made on first use; a pin it lacks is fetched into it; a pin it has is cloned
# from it even when the repository is gone.
set(_cache "-DPP_FETCH_CACHE=${WORK_DIR}/fetch-cache")
string(REPLACE "@A@" "v1.0.0" _body "${_plain}")
configure_root(cache_first "${_body}" _log "${_cache}")
expect(cache_first "${_log}" "RESULT lib-a=v1.0.0")
expect(cache_first "${_log}" "PpFetchPin: mirroring ${WORK_DIR}/repos/lib-a")
file(GLOB _mirrors "${WORK_DIR}/fetch-cache/*lib-a")
if(NOT _mirrors)
  message(SEND_ERROR "cache: no mirror of lib-a in ${WORK_DIR}/fetch-cache")
endif()

set(_a "${WORK_DIR}/repos/lib-a")
file(WRITE "${_a}/VERSION" "v1.2.0")
git("${_a}" add -A)
git("${_a}" commit -q -m v1.2.0)
git("${_a}" tag v1.2.0)
string(REPLACE "@A@" "v1.2.0" _body "${_plain}")
configure_root(cache_new_tag "${_body}" _log "${_cache}")
expect(cache_new_tag "${_log}" "RESULT lib-a=v1.2.0")
expect(cache_new_tag "${_log}" "PpFetchPin: fetching v1.2.0 into the mirror")
expect_not(cache_new_tag "${_log}" "PpFetchPin: mirroring")

file(RENAME "${_a}" "${_a}-away")
string(REPLACE "@A@" "v1.0.0" _body "${_plain}")
configure_root(cache_offline "${_body}" _log "${_cache}")
file(RENAME "${_a}-away" "${_a}")
expect(cache_offline "${_log}" "RESULT lib-a=v1.0.0")
expect_not(cache_offline "${_log}" "PpFetchPin: mirroring")
