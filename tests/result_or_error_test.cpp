#include "common/ResultOrError.hpp"

#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace {

struct Point {
  int x = 0;
  int y = 0;
  int Sum() const { return x + y; }
  void Shift() { ++x; }
};

using PointRoe = pp::ResultOrError<Point, pp::RoeErrorBase>;

PointRoe Make() {
  return Point{2, 3};
}

} // namespace

TEST(ResultOrErrorTest, ArrowReachesTheValueOfAConstResult) {
  const PointRoe result = Make();
  ASSERT_TRUE(static_cast<bool>(result));
  EXPECT_EQ(result->x, 2);
  EXPECT_EQ(result->Sum(), 5);
  static_assert(std::is_same_v<decltype(result.operator->()), const Point*>, "a const result gives a const pointer");
}

TEST(ResultOrErrorTest, ArrowOfAMutableResultStillMutates) {
  PointRoe result = Make();
  result->Shift();
  EXPECT_EQ(result->x, 3);
  static_assert(std::is_same_v<decltype(result.operator->()), Point*>);
}

TEST(ResultOrErrorTest, ArrowOnATemporary) {
  EXPECT_EQ(Make()->Sum(), 5);
}

namespace {

// An error that counts its live copies and can be told to throw when copied.
struct CountedError : pp::RoeErrorBase {
  static inline int live = 0;
  static inline bool throw_on_copy = false;

  CountedError() : pp::RoeErrorBase(7, "counted") { ++live; }
  CountedError(const CountedError& other) : pp::RoeErrorBase(other) {
    if (throw_on_copy) {
      throw std::runtime_error("copy refused");
    }
    ++live;
  }
  CountedError(CountedError&& other) noexcept : pp::RoeErrorBase(std::move(other)) { ++live; }
  CountedError& operator=(const CountedError&) = default;
  CountedError& operator=(CountedError&&) = default;
  ~CountedError() { --live; }
};

struct CopyRefusal {
  CopyRefusal() { CountedError::throw_on_copy = true; }
  ~CopyRefusal() { CountedError::throw_on_copy = false; }
};

using CountedRoe = pp::ResultOrError<int, CountedError>;
using CountedVoidRoe = pp::ResultOrError<void, CountedError>;

} // namespace

TEST(ResultOrErrorTest, AnErrorWhoseCopyThrowsIsNotDestroyed) {
  {
    const CountedError err;
    CopyRefusal refusal;
    EXPECT_THROW((void)CountedRoe::error(err), std::runtime_error);
    EXPECT_THROW((void)CountedVoidRoe::error(err), std::runtime_error);
    EXPECT_EQ(CountedError::live, 1);
  }
  EXPECT_EQ(CountedError::live, 0);
}

TEST(ResultOrErrorTest, ACopyAssignmentThatThrowsLeavesTheResultAsItWas) {
  {
    CountedRoe result(5);
    CountedVoidRoe done;
    const CountedRoe failed = CountedRoe::error(CountedError());
    const CountedVoidRoe failed_void = CountedVoidRoe::error(CountedError());
    {
      CopyRefusal refusal;
      EXPECT_THROW(result = failed, std::runtime_error);
      EXPECT_THROW(done = failed_void, std::runtime_error);
    }
    ASSERT_TRUE(result.isOk());
    EXPECT_EQ(result.value(), 5);
    EXPECT_TRUE(done.isOk());
    EXPECT_EQ(CountedError::live, 2);

    result = failed;
    done = failed_void;
    EXPECT_EQ(result.error().code, 7);
    EXPECT_EQ(done.error().code, 7);
    EXPECT_EQ(CountedError::live, 4);
  }
  EXPECT_EQ(CountedError::live, 0);
}

TEST(ResultOrErrorTest, AMovedFromVoidResultDestroysItsError) {
  {
    CountedVoidRoe failed = CountedVoidRoe::error(CountedError());
    CountedVoidRoe moved(std::move(failed));
    EXPECT_TRUE(failed.isOk());
    EXPECT_EQ(CountedError::live, 1);

    CountedVoidRoe other;
    other = std::move(moved);
    EXPECT_TRUE(moved.isOk());
    EXPECT_FALSE(other.isOk());
    EXPECT_EQ(CountedError::live, 1);
  }
  EXPECT_EQ(CountedError::live, 0);
}
