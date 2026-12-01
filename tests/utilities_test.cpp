#include "common/Utilities.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <regex>
#include <thread>
#include <unordered_set>

using pp::util::GenerateUuid;
using pp::util::MonotonicNowMs;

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
  EXPECT_GE(elapsed, 150) << "it advanced with time (Windows counts in 10-16 ms steps)";
  // Read one after the other, the two can differ by the step of the coarser one and a scheduler slice, never more.
  EXPECT_LE(std::abs(elapsed - steady_elapsed), 50) << elapsed << " vs " << steady_elapsed;
}

