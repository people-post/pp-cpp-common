#pragma once

#include <chrono>

namespace pp::internal {

/**
 * A rename or remove refused for a handle someone else has open is tried again this many times, waiting 2, 4 … 64 ms
 * (about 0.13 s in all).
 */
inline constexpr int kFileRetries = 6;

/** The wait before try `retry` (0-based): 2, 4 … 64 ms. */
constexpr std::chrono::milliseconds FileRetryWait(const int retry) {
  return std::chrono::milliseconds(2 << retry);
}

#if defined(_WIN32)
/**
 * The rename or remove was refused for a handle someone else has open (a reader, a virus scanner looking at a file
 * just written) — one that closes soon, unlike a missing directory.
 */
constexpr bool TransientFileError(const unsigned long error) {
  // ERROR_ACCESS_DENIED, ERROR_SHARING_VIOLATION, ERROR_LOCK_VIOLATION (winerror.h), without windows.h here.
  return error == 5UL || error == 32UL || error == 33UL;
}
#endif

} // namespace pp::internal
