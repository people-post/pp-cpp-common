#pragma once

#include "common/Logger.h"

#include <chrono>
#include <string>
#include <string_view>

namespace pp::logging {

// Startup timers: marks and phases since the process's first use of them, on the "startup" channel at INFO. Grep a
// log for "[startup]". The lines reach the log when its root level is INFO or lower (EnableStartupTimingLogs).
inline Logger& StartupLog() {
  static Logger log = getLogger("startup");
  return log;
}

inline std::chrono::steady_clock::time_point& StartupEpoch() {
  static std::chrono::steady_clock::time_point epoch = std::chrono::steady_clock::now();
  return epoch;
}

/** Raise root log level to INFO so StartupMark/Phase INFO lines reach the platform sink. */
inline void EnableStartupTimingLogs() {
  auto root = getRootLogger();
  if (root.getLevel() > Level::INFO) {
    root.setLevel(Level::INFO);
  }
  StartupLog().setLevel(Level::INFO);
}

inline void StartupMark(std::string_view name) {
  const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - StartupEpoch()).count();
  StartupLog().info << "[startup] +" << ms << " ms mark=" << name;
}

class StartupPhase {
public:
  explicit StartupPhase(std::string_view name) : name_(name), start_(std::chrono::steady_clock::now()) {}

  ~StartupPhase() {
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count();
    const auto total =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - StartupEpoch()).count();
    StartupLog().info << "[startup] +" << total << " ms phase=" << name_ << " duration_ms=" << ms;
  }

  StartupPhase(const StartupPhase&) = delete;
  StartupPhase& operator=(const StartupPhase&) = delete;

private:
  std::string name_;
  std::chrono::steady_clock::time_point start_;
};

} // namespace pp::logging
