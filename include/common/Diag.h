#pragma once

#include "common/Logger.h"
#include "common/ShareableLine.h"

namespace pp::logging {

/**
 * The "Diag" channel: troubleshooting events, in a file of their own (only these lines), which an app may let its
 * user send. Always on, whatever the developer log's level. What may go in a line: ShareableLine.
 */
inline Logger& DiagLog() {
  static Logger log = [] {
    Logger l = getLogger("Diag");
    l.setLevel(Level::INFO); // always on, whatever the developer log level
    return l;
  }();
  return log;
}

/** `DiagLine("relay.http_failed").Add("action", "send").Add("status", status).Emit();` */
class DiagLine : public ShareableLine {
public:
  explicit DiagLine(ShareWord event) : ShareableLine(DiagLog(), event) {}
};

} // namespace pp::logging
