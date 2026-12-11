# A minimal project that adds pp-cpp-common the documented way (docs/BUILD.md), after its own googletest, as a project
# outside pp would (pp-specs cpp-source-layout CS019). CI configures and builds it; with -DPP_COMMON_BUILD_TESTS=ON
# it also checks that pp-cpp-common's tests take this googletest instead of adding a second one.
#
#   cmake -S cmake/consumers/basic -B build-consumer [-DPP_CPP_COMMON_DIR=<checkout>]

cmake_minimum_required(VERSION 3.24)
project(pp_common_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The consumer's own googletest, made available before pp-cpp-common.
include(FetchContent)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git GIT_TAG v1.14.0)
FetchContent_MakeAvailable(googletest)

get_filename_component(_default_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(PP_CPP_COMMON_DIR "${_default_dir}" CACHE PATH "The pp-cpp-common checkout to add")
add_subdirectory("${PP_CPP_COMMON_DIR}" pp-cpp-common)

if(TARGET pp_common_test AND NOT PP_COMMON_BUILD_TESTS)
  message(FATAL_ERROR "pp-cpp-common added its tests inside another project's build")
endif()

add_executable(pp_common_consumer main.cpp)
target_link_libraries(pp_common_consumer PRIVATE pp::common)
