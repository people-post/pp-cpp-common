#include "common/Utilities.h"

#if defined(_WIN32)
#include "internal/WindowsMonotonic.h"

#include <windows.h>
#endif

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <regex>
#include <thread>
#include <unordered_set>

using pp::util::GenerateUuid;
using pp::util::MonotonicNowMs;

namespace {

// The smallest step `read` is seen to take, over its first 20 changes (or 2 s). A clock that counts in 10-16 ms steps
// never shows less than its step, however the reads are timed; a finer one shows 1-2 ms between two changes read close
// together, and a busy machine only spaces some reads further apart, so the smallest of 20 still shows it.
int64_t SmallestStepMs(const std::function<int64_t()>& read) {
  const auto give_up = std::chrono::steady_clock::now() + std::chrono::seconds(2);
  int64_t smallest = INT64_MAX;
  int changes = 0;
  int64_t last = read();
  while (changes < 20 && std::chrono::steady_clock::now() < give_up) {
    const int64_t now = read();
    if (now != last) {
      smallest = std::min(smallest, now - last);
      ++changes;
      last = now;
    }
  }
  return smallest;
}

} // namespace

TEST(UtilitiesTest, GenerateUuidMatchesRfc4122Version4) {
  // 8-4-4-4-12 hex, version nibble 4, variant nibble 8/9/a/b.
  static const std::regex kUuidV4("^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$");
  for (int i = 0; i < 100; ++i) {
    const std::string uuid = GenerateUuid();
    EXPECT_TRUE(std::regex_match(uuid, kUuidV4)) << uuid;
  }
}

TEST(UtilitiesTest, GenerateUuidIsNotRepeatedAcrossCalls) {
  // Predictable/seeded output (the pre-fix mt19937_64 seeded from a single
  // 32-bit random_device draw) would make collisions far more likely.
  std::unordered_set<std::string> seen;
  for (int i = 0; i < 1000; ++i) {
    EXPECT_TRUE(seen.insert(GenerateUuid()).second);
  }
}

// A suspend cannot be made in a test; what can be checked: it never goes back, and it keeps time with the process.
TEST(UtilitiesTest, MonotonicNowMsNeverGoesBack) {
  int64_t last = MonotonicNowMs();
  for (int i = 0; i < 10'000; ++i) {
    const int64_t now = MonotonicNowMs();
    ASSERT_GE(now, last);
    last = now;
  }
}

TEST(UtilitiesTest, MonotonicNowMsKeepsTimeWithASteadyClockWhileAwake) {
  const auto steady_start = std::chrono::steady_clock::now();
  const int64_t start = MonotonicNowMs();
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  const int64_t elapsed = MonotonicNowMs() - start;
  const int64_t steady_elapsed =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - steady_start).count();
  EXPECT_GE(elapsed, 150) << "it advanced with time";
  // Read one after the other, the two can differ by the step of the coarser one and a scheduler slice, never more.
  EXPECT_LE(std::abs(elapsed - steady_elapsed), 50) << elapsed << " vs " << steady_elapsed;
}

// It counts in steps well under the 10-16 ms of Windows' tick count. It fails on that old reading; the clocks of the other
// systems count in 1 ms steps already, so only the Windows job tells anything.
TEST(UtilitiesTest, MonotonicNowMsStepsAreWellUnderTenMs) {
  EXPECT_LE(SmallestStepMs(MonotonicNowMs), 4);
}

#if defined(_WIN32)
// Both of Windows' sources, through the seam: where the precise interrupt time is missing (Windows 7 and 8.1, which no CI
// job runs) the tick count is read; where it is there, the steps are fine.
TEST(UtilitiesTest, WithoutThePreciseInterruptTimeItReadsTheTickCount) {
  const auto before = static_cast<int64_t>(GetTickCount64());
  const int64_t read = pp::internal::WindowsMonotonicMs(nullptr);
  const auto after = static_cast<int64_t>(GetTickCount64());
  EXPECT_GE(read, before);
  EXPECT_LE(read, after);
}

TEST(UtilitiesTest, WithThePreciseInterruptTimeTheStepsAreFine) {
  const pp::internal::QueryInterruptTimePreciseFn precise = pp::internal::LookUpQueryInterruptTimePrecise();
  ASSERT_NE(precise, nullptr) << "Windows 10 and Server 2016 and later have it";
  EXPECT_LE(SmallestStepMs([precise] { return pp::internal::WindowsMonotonicMs(precise); }), 4);
}
#endif
