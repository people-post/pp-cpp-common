# Agent guide for pp-cpp-common

Read the [common agent guide](https://github.com/people-post/pp-specs/blob/main/agents/COMMON.md) first. This file adds
what is specific to this repository.

## What this repository is

The C++ foundation every pp library and app builds on (`pp::common`, headers under `include/common/`): logging,
`Error` / `Roe`, executors and the process runtime (`AppRuntime`, owner threads, `Lifetime`), the `Value` tree and its
JSON, binary wire helpers, the signed extension area (`ExtArea`), atomic file writes, metrics, and public-address
checks. It also holds the canonical copy of the pin mechanism, `cmake/PpFetchPin.cmake`. It owns no product logic,
networking or crypto.

## What it builds on

Only the C++ standard library at run time. Its tests use googletest (fetched, or the build's own `GTest::gtest`) and
pp-specs' frozen vectors, pinned in `cmake/PpPins.cmake`.

## Docs

- [README.md](README.md): what each part is for, the frozen vectors, pins and the release flow.
- [docs/BUILD.md](docs/BUILD.md): building alone and inside another project, and the options it reads.
- [docs/CODED_FAILURE.md](docs/CODED_FAILURE.md): how a layer's `CodedFailure` codes escalate through its parents.
- [docs/FUZZ.md](docs/FUZZ.md): fuzz targets (`pp_fuzz_target`), the fuzz and replay builds, and what makes a run repeat.

## Build, test and checks

```bash
cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure
./scripts/check_format.sh          # clang-format 23.1.5; --fix to format
python3 scripts/check_third_party_notices.py      # THIRD_PARTY_NOTICES.md in step with UPSTREAM.json and the fetches
./tests/scripts/check_third_party_notices_test.sh # that check's own test
```

CI builds and tests on Linux, Windows and macOS, and builds `cmake/consumers/basic` (another project that adds this
one) with the tests off and on.

## Rules here

- **The extension area is a signed format.** Its bytes and pp-specs' `ext_area_vectors.json` are frozen: only new
  cases, written with `PP_WRITE_EXT_AREA_VECTORS` (README) and brought to pp-specs first.
- **`cmake/PpFetchPin.cmake` is copied byte for byte** into every repository that keeps pins, and their lint compares
  it to this one at their pin. A fix lands here first, with the `pp_fetch_pin` test (`tests/cmake/`).
- **`scripts/check_third_party_notices.py` is the canonical notices check** (pp-specs cpp-source-layout CS023): every
  pp repository copies it unchanged and runs it in its lint. Its docstring is the format of `UPSTREAM.json` and
  `THIRD_PARTY_NOTICES.md`. A fix lands here first, with a case in `tests/scripts/check_third_party_notices_test.sh`.
- **Shareable lines leave the device.** `ShareableLine` (`Diag.h`, `Metrics.h`) never gains a way to take free text or
  a raw id, and its line format is pinned by `tests/shareable_line_test.cpp`: readers parse these files. The keyed
  hash behind `Ref` (`src/internal/SipHash.h`, its key from `src/internal/OsRandom.h`) is private; nothing else uses
  it. Choose between `ShareWord`s with plain `return`s, not a `?:` mixing a call and a literal (MSVC Release fails).
- **Every pp repository builds on this one, on every platform.** No POSIX-only names outside platform code (MSVC
  refuses `getpid`). Public headers may include `windows.h`: `pp::common` carries `NOMINMAX`, and its `ERROR` / `DEBUG`
  macros collide with enum names (see `Logger.h`).
- **Consumers build with warnings as errors:** deprecate in the doc comment, not with `[[deprecated]]`.
- **Executors and teardown:** a library takes the executors it runs on from the app; work posted to an object goes
  through its `Lifetime` or `OwnerTasks`, so nothing runs after it stops.

## Common tasks

| Task | Where to look |
|------|---------------|
| Add a utility | `include/common/`, `src/`, a test in `tests/` |
| Change the pin mechanism | `cmake/PpFetchPin.cmake`, `tests/cmake/pp_fetch_pin_test.cmake` |
| Change what a consumer sees | `CMakeLists.txt`, [docs/BUILD.md](docs/BUILD.md), `cmake/consumers/basic` |
| New extension-area cases | `tests/ext_area_test.cpp`, then pp-specs `vectors/` |
| Change the fuzz helper | `cmake/PpFuzz.cmake`, `cmake/PpFuzzRun.cmake`, `src/fuzz/ReplayMain.cpp`, [docs/FUZZ.md](docs/FUZZ.md) |
| Change what a log may carry | `common/LogText.h`, `scripts/check_log_text.py` (and its `--self-test` cases) |
| Release | README, "Consume": version bump last, tag the green merge commit |
