// Fuzz target (pp-specs cpp-source-layout CS027): the extension area's entries alone, as a JSON object carries them in
// `ext_b64` (common/ExtArea.h: DecodeEntries). Decoded entries encode back to the bytes they came from.

#include "common/ExtArea.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::span<const uint8_t> bytes(data, size);
  auto entries = pp::ExtArea::DecodeEntries(bytes);
  if (entries && entries->EncodeEntries() != std::vector<uint8_t>(bytes.begin(), bytes.end())) {
    std::abort();
  }
  return 0;
}
