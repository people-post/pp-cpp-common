#include "common/StartupTiming.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace pp::logging {
namespace {

struct Capture : Handler {
  void emit(Level, const std::string& name, const std::string& message) override { lines.emplace_back(name, message); }
  std::vector<std::pair<std::string, std::string>> lines;
};

TEST(StartupTimingTest, MarksAndPhasesGoToTheStartupChannel) {
  auto capture = std::make_shared<Capture>();
  StartupLog().addHandler(capture);
  EnableStartupTimingLogs();
  StartupMark("window_shown");
  {
    const StartupPhase phase("fonts");
  }
  ASSERT_GE(capture->lines.size(), 2u);
  const auto& mark = capture->lines[capture->lines.size() - 2];
  const auto& phase = capture->lines.back();
  EXPECT_EQ(mark.first, "startup");
  EXPECT_NE(mark.second.find("[startup] +"), std::string::npos) << mark.second;
  EXPECT_NE(mark.second.find(" ms mark=window_shown"), std::string::npos) << mark.second;
  EXPECT_EQ(phase.first, "startup");
  EXPECT_NE(phase.second.find(" ms phase=fonts duration_ms="), std::string::npos) << phase.second;
}

} // namespace
} // namespace pp::logging
