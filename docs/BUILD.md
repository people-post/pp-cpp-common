# Building pp-cpp-common

## On its own

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

As the top-level project it builds its tests (`PP_COMMON_BUILD_TESTS`, on by default there), which fetch googletest
and read [pp-specs](https://github.com/people-post/pp-specs)' frozen vectors at the pin in
[`cmake/PpPins.cmake`](../cmake/PpPins.cmake).

## Inside another project

Add the repository's root, at a release tag (pp-specs
[cpp-source-layout § 8](https://github.com/people-post/pp-specs/blob/main/programs/cpp-source-layout/README.md)):

```cmake
include(FetchContent)
FetchContent_Declare(pp_cpp_common
  GIT_REPOSITORY https://github.com/people-post/pp-cpp-common.git
  GIT_TAG v1.11.0)
FetchContent_MakeAvailable(pp_cpp_common)   # or add_subdirectory(<checkout>), or pp_pin + pp_pin_make_available
target_link_libraries(your_target PRIVATE pp::common)
```

What it needs and what it reads:

- **CMake** 3.24 or newer.
- **Languages:** C++ (`project()` must enable `CXX`). **C++20**, which it requires of its own target only.
- **Windows:** `pp::common` carries `NOMINMAX` (its public headers include `windows.h`) and links `bcrypt`. It does
  not choose the MSVC runtime library: the consumer's setting applies to it.
- **Options:** `PP_COMMON_BUILD_TESTS` (default: on only as the top-level project). With the tests on:
  `PP_SPECS_GIT_TAG` and `PP_SPECS_SOURCE_DIR` (pp-specs' tag or a local checkout), and googletest. A googletest the
  build already has (`GTest::gtest`) is used as it is; otherwise googletest 1.14.0 comes in under this repository's
  binary folder.
- It sets no cache value of anyone else's and no directory-wide definitions.

CI's `consumer` job configures and builds [`cmake/consumers/basic`](../cmake/consumers/basic/CMakeLists.txt), a project
that defines its own googletest first and then adds this repository this way, and configures it again with the tests
on.

## Pins

[`cmake/PpFetchPin.cmake`](../cmake/PpFetchPin.cmake) is the canonical copy of the pin mechanism every pp repository
copies; see the [README](../README.md#pins-cmakeppfetchpincmake).
