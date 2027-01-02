# pp-cpp-common

Shared C++ foundation for People Post apps (`namespace pp`).

## Contents

- Logging (`pp::logging`), and **shareable lines** (`common/ShareableLine.h`, `common/Diag.h`, `common/Metrics.h`): `DiagLine` / `MetricsLine` write one `event=<name> k=v…` line to the always-on "Diag" / "Metrics" channel, for files a user may send. A line takes no free text: keys and words are compile-time `ShareWord`s, a runtime string only as one of a fixed list (`Pick`), an id only as 8 hex of a keyed hash (`Ref`: SipHash-2-4 under a key random per process and never written, so lines of one run can be joined and nothing else), a random id as its first 8 hex (`RandomId`), an error as `category.code` (`Fail`). The format is pinned by `tests/shareable_line_test.cpp`
- **What a log line may say about a person** (`common/LogText.h`, `pp::logging`; [pp-specs cpp-source-layout CS029, CS031](https://github.com/people-post/pp-specs/blob/main/programs/cpp-source-layout/README.md#17-logs)): `LogId` keeps an account, device or peer id's first 8 characters after a prefix every id of its kind shares (`kind:`, a peer id's `12D3KooW`), which it keeps whole; `LogAddress` (text or multiaddr) and `LogIpv4` / `LogIpv6` (bytes) write an address by its kind: whole when the caller says it is published or it is local, otherwise IPv4's three octets or IPv6's first 48 bits with the port; a host name not published reads `unresolved`, and a multiaddr's ids are shortened
- Startup timing (`common/StartupTiming.h`, `pp::logging`): `StartupMark` and `StartupPhase` write `[startup] +<ms> ms mark=…` / `phase=… duration_ms=…` on the "startup" channel; `EnableStartupTimingLogs` lets them through at INFO
- `Module`, `Error` / `Roe`, `ResultOrError`
- `WorkerPool`, `SequencedTaskRunner`
- `Executor` (where tasks run: `ThreadExecutor`, `WorkerLaneExecutor`, `SequencedTaskRunner`) — libraries take the executors they run on from the app
- `SerialExecutor` (one thread: `PostAfter` timers, `RunAndWait` for lifecycle edges) — `ThreadExecutor`, and `ManualExecutor` for deterministic tests (a queue and a clock the test drives)
- `ValueJson` (parse / dump / typed reads / deep merge over `Value`), `AtomicFileWrite` (a temp of its own + fsync + rename, or `Sync::None` without the fsync; owner-only on POSIX; Windows waits briefly for an open handle), `RemoveFiles` (each entry of a tree on its own, links as themselves, held files waited for once per call; returns how many files stayed), `SettledWait` (one-shot cross-thread result), `CodedFailure` (a layer's coded error enum in `Roe`; [how it escalates](docs/CODED_FAILURE.md)), `MetricsRegistry` (counters / gauges / histograms, Prometheus text)
- `Lifetime` — keeps posted work from reaching an object that stopped or went away (`Bind` / `Invalidate`; `InvalidateAndWait` across threads; `CloseAndWait` at the end, after which nothing bound runs)
- **Process runtime** (`common/runtime/`): `AppRuntime` — worker pool, coordinator (mailbox + timer wheel), UI mailbox, a teardown gate (`QuiesceForTeardown`; `TeardownEpoch` and the `Post*` results tell a waiter its post was dropped), and **owner threads** the app registers (`AppRuntimeConfig::owners`: id + thread name; Dedicated, or Manual for tests). On an owner: `OwnerExecutor` / `RuntimeOwnerExecutor` (where a runner runs), `OwnerTasks` (one object's posts and timers, dropped with it), `OwnerOutbox` (a child's typed report to its parent), `OwnerSteps` (continuations waiting for an event); `QueueOwnerExecutor` for tests. `PP_ASSERT_ON_OWNER` checks affinity in debug builds
- `CivilTime`, `Utilities` (clocks: `NowUnixMs` for a stored or shared moment, `MonotonicNowMs` for durations; it counts time asleep and never jumps)
- Binary wire helpers (`Serialize`, `BinaryPack`)
- `ExtArea` — the signed extension area: the last field of every signed object's signed bytes, `u64 BE length ‖ entries`, each entry `u16 BE type ‖ u32 BE length ‖ value`, bit 15 of the type = critical, strictly ascending types, at most 4 KiB of entries; decode (whole buffer, embedded at an offset, or the entries alone for JSON's `ext_b64`), encode, and the "unknown critical entry" query
- Human document tree: `Value` / `Object`, `FiFoMap`
- Hand-written UTF-8 JSON IO (`common/io/Json.h`)
- `PublicAddress` (`common/net/PublicAddress.h`, `pp::common::net`) — is an IPv4 / IPv6 address one of the public Internet's (private, loopback, link-local, CGNAT, multicast, reserved and test ranges are not; IPv6 forms that embed IPv4 follow the embedded address). Pure byte logic, no sockets; moved down from a library above this one with the same rules

Public headers live under `include/common/` so consumers keep `#include "common/…"`.
(`Meta` remains a typedef shim over `Object`, kept for one consumer's call sites.)

## Build

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

CI (`.github/workflows/build.yml`) builds and tests on Ubuntu 24.04, Windows 2022, and macOS 14 for every PR to `main`.

### Frozen vectors

[`ext_area_vectors.json`](https://github.com/people-post/pp-specs/blob/main/vectors/ext_area_vectors.json) is the extension area's cross-implementation set. It lives in [pp-specs](https://github.com/people-post/pp-specs/blob/main/vectors/README.md), which every implementation reads at a pinned tag: the tests fetch it ([`cmake/PpSpecs.cmake`](cmake/PpSpecs.cmake); `-DPP_SPECS_SOURCE_DIR=<checkout>` for a local one). Its shape is described at the top of [`tests/ext_area_test.cpp`](tests/ext_area_test.cpp), which builds the file by hand-written bytes and fails when pp-specs' file differs. After a deliberate change (new cases only), write a fresh file and bring it to pp-specs by pull request, then move the pin:

```bash
PP_WRITE_EXT_AREA_VECTORS=/tmp/ext_area_vectors.json ./build/pp_common_test --gtest_filter='ExtAreaVectorsTest.*'
```

### Pins (`cmake/PpFetchPin.cmake`)

[`cmake/PpFetchPin.cmake`](cmake/PpFetchPin.cmake) is the mechanism every pp repository uses to pin the libraries it builds against (`pp_pin`, `pp_pins_from`, `pp_pin_make_available`), and this is its canonical copy: each repository that keeps a pin list carries a byte-for-byte copy, which its lint checks against this one at its pin ([pp-specs cpp-source-layout CS012, CS016](https://github.com/people-post/pp-specs/blob/main/programs/cpp-source-layout/DECISIONS.md)). A fix lands here first. In one configure the first pin of a library wins, a `-D<PREFIX>_GIT_TAG` wins over every list, and a later list asking for a newer tag gets a warning; the file's header has the details. A machine fetches each pinned repository once: `PpFetchPin` keeps a mirror per repository in `PP_FETCH_CACHE` (default: the user's cache folder, `pp-fetch/`; empty turns it off), clones pins from it, and goes to the network only to create a mirror or fetch a tag it lacks (CS021); CI keeps the folder between runs, keyed by the pin list. The `pp_fetch_pin` test checks all of it against local git repositories.

### Third-party notices (`scripts/check_third_party_notices.py`)

[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) says what third-party code this repository carries: none that ships,
and GoogleTest for the tests. [`scripts/check_third_party_notices.py`](scripts/check_third_party_notices.py) is the
canonical check of such a file ([pp-specs cpp-source-layout CS023](https://github.com/people-post/pp-specs/blob/main/programs/cpp-source-layout/DECISIONS.md)):
every pp repository copies it unchanged and runs it in its lint. A repository lists its components in `UPSTREAM.json`
(the format is the script's docstring), and the check holds the notices to that list, to the licence files' text, to
the folders under `third_party/`, `vendor/` and `extern/`, and to every third-party `FetchContent_Declare`. A fix lands
here first, with a case in its test (`tests/scripts/check_third_party_notices_test.sh`).

### Fuzz targets (`cmake/PpFuzz.cmake`)

[`cmake/PpFuzz.cmake`](cmake/PpFuzz.cmake) defines `pp_fuzz_target()`, the one helper every pp repository builds its
fuzz targets with ([pp-specs cpp-source-layout CS027](https://github.com/people-post/pp-specs/blob/main/programs/cpp-source-layout/README.md#15-bytes-from-outside)):
libFuzzer under clang with `-DPP_FUZZ=ON`, a replay of the seeds in every other build. Including this repository
defines it. [docs/FUZZ.md](docs/FUZZ.md) has how a target is written, the two builds, the scheduled search, and what
makes a pull request's run repeat (and where that stops). This repository's own targets are in `tests/fuzz/`: JSON
(`valueFromJsonString`, `TryParseObject`), the extension area (`Decode` / `DecodeAt`, `DecodeEntries`), the binary
wire archive, and `LogAddress`.

### Log lines (`scripts/check_log_text.py`)

[`scripts/check_log_text.py`](scripts/check_log_text.py) is the canonical lint line of CS029 and CS031: it fails on a
stream log statement that writes an id or an address without `LogId` / `LogAddress` / `LogIpv4` / `LogIpv6`. Every pp
repository copies it unchanged; `--report` lists the lines and passes (the survey before a repository turns it on), and
`--self-test` checks its reading. A fix lands here first, with a case in its self-test.

## Consume

Add the repository's root at a release tag cut from `main` (do not track floating branch tips such as `main`). [docs/BUILD.md](docs/BUILD.md#inside-another-project) has the snippet and what a consumer needs (CMake, languages, Windows settings, the options it reads); inside another project its tests stay off.

Release flow: land on `main` (the only branch; there is no `develop`). A release bumps the version (`project(… VERSION)` in [`CMakeLists.txt`](CMakeLists.txt)) as the last commit of the feature PR (`release: vX.Y.Z` or `chore: vX.Y.Z`), not in a separate PR; once every check of that PR has passed, its merge commit on `main` is tagged `vX.Y.Z`.

## Formatting

Every first-party C/C++ source is formatted with [`.clang-format`](.clang-format) by exactly clang-format 23.1.5 (`pip install clang-format==23.1.5`; other versions format differently). Run `./scripts/check_format.sh --fix` before committing; CI fails on an unformatted file. Vendored code is left as it came.
