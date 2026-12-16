# Third-party notices: pp-cpp-common

pp-cpp-common carries no third-party code that can reach a consumer's binary or package: nothing is vendored here, and
the library links no third-party library. What it fetches is used only to build its tests.

A product that pins this repository joins this file to its own notices, as for every repository it pins (pp-specs
cpp-source-layout CS023). `UPSTREAM.json` lists the components below, and `scripts/check_third_party_notices.py` keeps
this file in step with it and with what the build fetches. That script is the canonical copy, which every pp repository
copies unchanged.

## Build and test only

### GoogleTest

- **Version:** 1.14.0 (tag `v1.14.0`)
- **Source:** https://github.com/google/googletest
- **Licence:** `BSD-3-Clause`
- **In this repository:** `CMakeLists.txt`: fetched for the tests when the including project has no `GTest::gtest`; also `cmake/consumers/basic/CMakeLists.txt`, the CI consumer check's own
- **Changed by pp:** no
