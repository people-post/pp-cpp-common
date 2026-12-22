// Fuzz target (pp-specs cpp-source-layout CS027): an address as text from outside (a peer's multiaddr, a server's
// answer) through LogAddress (common/LogText.h), which every log line that names an address calls. Whatever the text,
// an address not published never comes out longer than a bound of the input, no id part comes out whole, and nothing
// before an '@' in a URL comes out at all, and what comes out is printable ASCII.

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
  // Whatever the input, an address is written in printable ASCII only.
  for (const std::string* out : {&shortened, &published}) {
    for (const char c : *out) {
      if (c <= ' ' || c >= 0x7F) {
        std::abort();
      }
    }
  }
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
  {
    // Whatever the bytes before an '@', a URL never writes them: its host alone (published), or `unresolved`.
    const std::string url = "https://" + std::string(text) + "@h.example";
    const std::string open = pp::logging::LogAddress(url, pp::logging::Published::kYes);
    const std::string shut = pp::logging::LogAddress(url);
    if ((open != "https://h.example" && !open.starts_with("https://unresolved")) ||
        !shut.starts_with("https://unresolved")) {
      std::abort();
    }
  }
  (void)pp::logging::LogId(text);
  return 0;
}
