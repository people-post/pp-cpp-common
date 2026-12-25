#pragma once

#include <cstdint>
#include <string>

namespace pp::util {

std::string GenerateUuid();
/** Wall clock, Unix epoch ms (UTC): for a moment that is stored, sent, or compared with another device's. */
int64_t NowUnixMs();
/**
 * Monotonic ms from an arbitrary start: for durations, timeouts, backoffs and "how long ago" within this process. It
 * never jumps when the wall clock is set (network time, a manual change), and it goes on counting while the device
 * sleeps, so a gap that spans a suspend shows as one (code that detects "the app slept" relies on that):
 * CLOCK_BOOTTIME on Linux and Android, CLOCK_MONOTONIC on Apple, the precise interrupt time on Windows 10 and later
 * (GetTickCount64 before that, in 10-16 ms steps).
 * std::chrono::steady_clock does not count a Linux / Android suspend. Never store or send it.
 */
int64_t MonotonicNowMs();

/** Strip leading/trailing ASCII whitespace (isspace). */
std::string Trim(const std::string& text);

/** ASCII lowercase (A–Z only). */
std::string ToLowerAscii(std::string text);

} // namespace pp::util
