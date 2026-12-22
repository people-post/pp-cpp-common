// Fuzz target (pp-specs cpp-source-layout CS027): text from outside (a server's words in its answer, a peer's error
// text) through LogOutsideText (common/LogText.h) before a log line writes it. Whatever the bytes, the result is one line
// of valid UTF-8 within its bound, with no control character and no bidirectional mark.

#include "common/LogText.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

namespace {

/** Valid UTF-8 with nothing a line must not carry; aborts otherwise. */
void CheckLine(const std::string& line) {
  for (size_t i = 0; i < line.size();) {
    const auto lead = static_cast<unsigned char>(line[i]);
    size_t length = lead < 0x80             ? 1
                    : (lead & 0xE0) == 0xC0 ? 2
                    : (lead & 0xF0) == 0xE0 ? 3
                    : (lead & 0xF8) == 0xF0 ? 4
                                            : 0;
    if (length == 0 || i + length > line.size()) {
      std::abort();
    }
    uint32_t cp = length == 1 ? lead : lead & (0x7F >> length);
    for (size_t k = 1; k < length; ++k) {
      const auto next = static_cast<unsigned char>(line[i + k]);
      if ((next & 0xC0) != 0x80) {
        std::abort();
      }
      cp = (cp << 6) | (next & 0x3F);
    }
    if (cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F) || cp == 0x061C || cp == 0x200E || cp == 0x200F ||
        (cp >= 0x2028 && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069)) {
      std::abort();
    }
    i += length;
  }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string_view text(reinterpret_cast<const char*>(data), size);
  const std::string line = pp::logging::LogOutsideText(text);
  if (line.size() > pp::logging::kLogOutsideTextBytes + 3) {
    std::abort();
  }
  CheckLine(line);
  const size_t small = size == 0 ? 0 : data[0] % 16;
  const std::string short_line = pp::logging::LogOutsideText(text, small);
  if (short_line.size() > small + 3) {
    std::abort();
  }
  CheckLine(short_line);
  return 0;
}
