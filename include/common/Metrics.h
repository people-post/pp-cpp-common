#pragma once

#include "common/Logger.h"
#include "common/ShareableLine.h"

namespace pp::logging {

/**
 * Operational metrics: one line per event on its own "Metrics" channel — `event=<name> k=v k=v…`, stable names and
 * keys. Timings, rates and device load. The line is a ShareableLine: it cannot carry content, names, raw ids or
 * addresses, so its file can be part of the diagnostics a user sends. (Operator counters for `/metrics` are
 * common/metrics/MetricsRegistry.h.)
 */
inline Logger& MetricsLog() {
  static Logger log = [] {
    Logger l = getLogger("Metrics");
    l.setLevel(Level::INFO); // always on, whatever the developer log level
    return l;
  }();
  return log;
}

class MetricsLine : public ShareableLine {
public:
  explicit MetricsLine(ShareWord event) : ShareableLine(MetricsLog(), event) {}
};

} // namespace pp::logging
