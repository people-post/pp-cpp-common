#pragma once

#if defined(_WIN32)

#include <cstdint>

namespace pp::internal {

/**
 * QueryInterruptTimePrecise's shape: interrupt time since boot in 100 ns units, read from the performance counter, sleep
 * and hibernation included (the "unbiased" interrupt time leaves them out). Windows 10 and later; declared here because
 * realtimeapiset.h declares it only for a `_WIN32_WINNT` of Windows 10 and up, and a build for Windows 7 is allowed.
 */
using QueryInterruptTimePreciseFn = void(__stdcall*)(unsigned long long* interrupt_time_100ns);

/** The system's QueryInterruptTimePrecise, or null where it has none (Windows 7 and 8.1). */
QueryInterruptTimePreciseFn LookUpQueryInterruptTimePrecise();

/**
 * Milliseconds since boot, sleep included: from `precise` when it is given, else from GetTickCount64 (10-16 ms steps).
 * The two count from the same boot but are not interchangeable to the millisecond, so a process reads one of them only.
 */
int64_t WindowsMonotonicMs(QueryInterruptTimePreciseFn precise);

} // namespace pp::internal

#endif
