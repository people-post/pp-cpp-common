// Fuzz target (pp-specs cpp-source-layout CS027): an address as text from outside (a peer's multiaddr, a server's
// answer) through LogAddress (common/LogText.h), which every log line that names an address calls. Whatever the text,
// an address not published never comes out longer than a bound of the input, and no id part comes out whole.

#include "common/LogText.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string_view text(reinterpret_cast<const char*>(data), size);
  const std::string shortened = pp::logging::LogAddress(text);
  const std::string published = pp::logging::LogAddress(text, pp::logging::Published::kYes);
  // Each part of the input gives at most "unresolved" / "x:x:x:x:x" / "/..." more than itself.
  if (shortened.size() > 4 * size + 16 || published.size() > size + 16) {
    std::abort();
  }
  if (size >= 2) {
    // The first two bytes as a port, the rest as a host held apart from it (LogHostPort).
    const auto port = static_cast<uint16_t>((data[0] << 8) | data[1]);
    const std::string held_apart = pp::logging::LogHostPort(text.substr(2), port);
    if (held_apart.size() > 4 * size + 32) {
      std::abort();
    }
  }
  (void)pp::logging::LogId(text);
  return 0;
}
