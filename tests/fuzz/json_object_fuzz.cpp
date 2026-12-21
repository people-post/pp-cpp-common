// Fuzz target (pp-specs cpp-source-layout CS027): a JSON object from outside through TryParseObject
// (common/ValueJson.h), where most of pp's wire and server answers are read. What parses writes, and the writing parses
// back to itself.

#include "common/ValueJson.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string text(reinterpret_cast<const char*>(data), size);
  auto object = pp::common::TryParseObject(text);
  if (!object) {
    return 0;
  }
  const std::string once = pp::common::DumpJson(*object);
  auto again = pp::common::TryParseObject(once);
  if (!again || pp::common::DumpJson(*again) != once) {
    std::abort();
  }
  return 0;
}
