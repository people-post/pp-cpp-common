// Fuzz target (pp-specs cpp-source-layout CS027): JSON text from outside (a server's answer, a peer's message, a
// card) through io::valueFromJsonString, the parser every pp JSON read goes through. What parses encodes, and the
// encoding parses back to itself.

#include "common/io/Json.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string text(reinterpret_cast<const char*>(data), size);
  auto parsed = pp::common::io::valueFromJsonString(text);
  if (!parsed) {
    return 0;
  }
  auto once = pp::common::io::valueToJsonString(*parsed);
  if (!once) {
    std::abort(); // a parsed value that cannot be written
  }
  auto again = pp::common::io::valueFromJsonString(*once);
  if (!again) {
    std::abort(); // the writer's own text does not parse
  }
  auto twice = pp::common::io::valueToJsonString(*again);
  if (!twice || *twice != *once) {
    std::abort(); // the value changed on the way round
  }
  return 0;
}
