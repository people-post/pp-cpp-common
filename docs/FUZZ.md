# Fuzz targets

Every decoder of bytes someone else wrote has a fuzz target in its own repository (pp-specs cpp-source-layout
[CS027, § 15](https://github.com/people-post/pp-specs/blob/main/programs/cpp-source-layout/README.md#15-bytes-from-outside)).
This file is the helper's: how a target is built, how it runs, and what its runs can and cannot promise.

## A target

A target is one source file that defines `LLVMFuzzerTestOneInput` and nothing else. It calls the decoder as its
caller does, and fails (`std::abort()`) where the format promises something the input broke: what decodes encodes
back to the same value. Its seeds are files: the repository's test inputs and the pp-specs vectors of that format,
one input per file.

```cmake
pp_fuzz_target(pp_common_fuzz_json_object
  SOURCES tests/fuzz/json_object_fuzz.cpp
  LINK pp_common
  SEEDS tests/fuzz/json)
```

`cmake/PpFuzz.cmake` has every argument. pp-cpp-common's `CMakeLists.txt` includes it, so any project that adds
pp-cpp-common can call `pp_fuzz_target()`. Seed and kept-input directories are bytes: mark them `-text` in
`.gitattributes`, or a Windows checkout changes their line endings.

## Two builds

- **The fuzz build** (`-DPP_FUZZ=ON`, clang on Linux) links libFuzzer. Everything in it is compiled with
  `-fsanitize=fuzzer-no-link` and the sanitizers, in `CMAKE_C_FLAGS` / `CMAKE_CXX_FLAGS`:

  ```sh
  CC=clang CXX=clang++ cmake -S . -B build-fuzz -DCMAKE_BUILD_TYPE=Release -DPP_FUZZ=ON \
    -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined,fuzzer-no-link -fno-sanitize-recover=undefined -fno-omit-frame-pointer"
  cmake --build build-fuzz --target pp_fuzz_targets
  ctest --test-dir build-fuzz -L fuzz --output-on-failure
  ```

  Each target's test, `fuzz.<name>`, runs the seeds and then a fixed number of inputs from the fixed seed 1: a pull
  request's run.
- **Every other build** (any compiler, any system) makes each target a replay: its test runs every seed once. An
  input kept after a fault is then an ordinary test on every platform.

A **scheduled search** sets `PP_FUZZ_SEARCH_SECONDS=<n>` for `ctest -L fuzz` in the fuzz build: each test searches
for n seconds from a new seed. In either mode a fault fails the test and leaves its input in
`<build>/fuzz/<name>/`. Once the fault is fixed, the input is kept among the target's seeds.

## What makes a run repeat

A pull request's run must give the same result for the same code, so that a fault belongs to the change that made
it. A fixed seed and a fixed number of runs are not enough for that. These were measured with clang 17's libFuzzer on
this repository's targets, under ASan and UBSan, at 20 000 runs:

1. **Seeds as one ordered list, and no corpus directory.** libFuzzer reads a directory in the order the file system
   lists it, which differs between machines, and then shuffles from its seed. The helper hands the seeds over as
   one list in path order (`-seed_inputs`) and names no directory, so nothing is written back among the seeds
   either.
2. **Address space layout randomisation off.** The sanitizers' checks branch on addresses: alignment, shadow
   memory, and the vptr check's cache. The coverage the search follows therefore moves with where memory lies. With
   ASLR on, runs of a pure decoder with no time and no threads differed: every run under UBSan, some runs under
   ASan. Without sanitizers they repeated. The helper runs the target under `setarch -R`.
3. **A fixed environment.** The environment's size moves the stack. The helper runs the target with an empty
   environment, except the sanitizers' `*_OPTIONS`.
4. **Relative paths.** The binary's path and the seed list's paths also move the stack. The helper runs the target
   from its own directory and names everything relative to it.

With all four, five targets gave byte-identical libFuzzer progress across repeated runs, with a 4 KB environment
variable added, from another working directory, and from a second build directory.

A target can still break this by itself: one that reads the time, starts threads, or keeps state from one input to
the next. Reach the decoder below that level. A target that cannot be made to repeat is taken to the pp-specs owner
before it lands.

### The limit, and what follows from it

A run repeats for **one build layout on one kernel**. A CI rerun repeats. A local build in another layout repeats
against itself, not against CI.

So when a runner image or the compiler changes, a target can turn red on a fault that was already there: the same
seed now walks other inputs. Check the first red after such a change against `main` before blaming a pull request.
What it found is still a real fault, and it gets fixed (and its input kept).
