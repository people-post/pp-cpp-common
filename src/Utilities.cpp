#include "common/Utilities.h"

#include "internal/OsRandom.h"
#include "internal/WindowsMonotonic.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <stdexcept>

#if !defined(_WIN32)
#include <ctime> // clock_gettime
#endif

#if defined(_WIN32)
// CRT/Windows shim (platform code is allowed in common/).
#include <windows.h>
#include <bcrypt.h>
#elif defined(__APPLE__) || defined(__ANDROID__)
// Android before __linux__ (bionic defines both): getrandom() is only declared from API 28, while
// arc4random_buf() is in bionic <stdlib.h> at every API level (apps build for android-24).
#include <cstdlib> // arc4random_buf
#elif defined(__linux__)
#include <cerrno>
#include <sys/random.h>
#else
#include <cstdio>
#endif

namespace pp::internal {

// Fills `bytes` with OS-CSPRNG output. GenerateUuid's callers use the result
// as a nonce/identifier, and the shareable line's Ref as a hash key, so a seeded
// PRNG (predictable given the seed) is not acceptable here.
void FillRandomBytes(uint8_t* bytes, size_t count) {
#if defined(_WIN32)
  const NTSTATUS status = BCryptGenRandom(nullptr, bytes, static_cast<ULONG>(count), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
  if (status != 0 /* STATUS_SUCCESS */) {
    throw std::runtime_error("BCryptGenRandom failed");
  }
#elif defined(__APPLE__) || defined(__ANDROID__)
  arc4random_buf(bytes, count);
#elif defined(__linux__)
  size_t filled = 0;
  while (filled < count) {
    const ssize_t n = getrandom(bytes + filled, count - filled, 0);
    if (n > 0) {
      filled += static_cast<size_t>(n);
      continue;
    }
    if (n < 0 && errno == EINTR) {
      continue;
    }
    throw std::runtime_error("getrandom failed");
  }
#else
  std::FILE* f = std::fopen("/dev/urandom", "rb");
  if (!f) {
    throw std::runtime_error("failed to open /dev/urandom");
  }
  const size_t n = std::fread(bytes, 1, count, f);
  std::fclose(f);
  if (n != count) {
    throw std::runtime_error("short read from /dev/urandom");
  }
#endif
}

#if defined(_WIN32)
QueryInterruptTimePreciseFn LookUpQueryInterruptTimePrecise() {
  // Microsoft's page names kernel32, but Windows Server 2022's kernel32 does not export it: KernelBase does. Both are
  // loaded in every process.
  for (const wchar_t* module_name : {L"kernelbase.dll", L"kernel32.dll"}) {
    const HMODULE module = GetModuleHandleW(module_name);
    if (module == nullptr) {
      continue;
    }
    // FARPROC to the function's own type: the cast GetProcAddress needs (the type is QueryInterruptTimePrecise's).
    const auto found = reinterpret_cast<QueryInterruptTimePreciseFn>(
        reinterpret_cast<void (*)()>(GetProcAddress(module, "QueryInterruptTimePrecise")));
    if (found != nullptr) {
      return found;
    }
  }
  return nullptr;
}

int64_t WindowsMonotonicMs(QueryInterruptTimePreciseFn precise) {
  if (precise == nullptr) {
    return static_cast<int64_t>(GetTickCount64());
  }
  unsigned long long interrupt_time_100ns = 0;
  precise(&interrupt_time_100ns);
  return static_cast<int64_t>(interrupt_time_100ns / 10'000);
}
#endif

} // namespace pp::internal

namespace pp::util {

std::string GenerateUuid() {
  std::array<uint8_t, 16> bytes{};
  internal::FillRandomBytes(bytes.data(), bytes.size());
  // RFC 4122 version 4 (random), variant 1 (10xx).
  bytes[6] = static_cast<uint8_t>((bytes[6] & 0x0F) | 0x40);
  bytes[8] = static_cast<uint8_t>((bytes[8] & 0x3F) | 0x80);

  static const char* kHex = "0123456789abcdef";
  std::string out;
  out.reserve(36);
  for (size_t i = 0; i < bytes.size(); ++i) {
    if (i == 4 || i == 6 || i == 8 || i == 10) {
      out.push_back('-');
    }
    out.push_back(kHex[(bytes[i] >> 4) & 0x0F]);
    out.push_back(kHex[bytes[i] & 0x0F]);
  }
  return out;
}

int64_t NowUnixMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
      .count();
}

int64_t MonotonicNowMs() {
#if defined(_WIN32)
  // One source for the whole process, chosen at the first read (a function-local static: safe when several threads
  // make that read at once). The precise interrupt time where the system has it, GetTickCount64 where it does not; the
  // two are never mixed in one process, so a duration never spans a change of source.
  static const internal::QueryInterruptTimePreciseFn precise = internal::LookUpQueryInterruptTimePrecise();
  return internal::WindowsMonotonicMs(precise);
#else
#if defined(__APPLE__)
  // Darwin's CLOCK_MONOTONIC goes on while the machine sleeps; CLOCK_UPTIME_RAW is the one that stops.
  constexpr clockid_t kClock = CLOCK_MONOTONIC;
#elif defined(__linux__) // Android too
  // CLOCK_MONOTONIC (std::chrono::steady_clock) stops while suspended; CLOCK_BOOTTIME is it plus the time suspended.
  constexpr clockid_t kClock = CLOCK_BOOTTIME;
#else
  constexpr clockid_t kClock = CLOCK_MONOTONIC;
#endif
  timespec ts{};
  if (clock_gettime(kClock, &ts) == 0) {
    return static_cast<int64_t>(ts.tv_sec) * 1000 + static_cast<int64_t>(ts.tv_nsec) / 1'000'000;
  }
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
      .count();
#endif
}

std::string Trim(const std::string& text) {
  const auto start = std::find_if_not(text.begin(), text.end(), [](unsigned char c) { return std::isspace(c); });
  const auto end = std::find_if_not(text.rbegin(), text.rend(), [](unsigned char c) { return std::isspace(c); }).base();
  if (start >= end) {
    return {};
  }
  return std::string(start, end);
}

std::string ToLowerAscii(std::string text) {
  for (char& c : text) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

} // namespace pp::util
