// Fuzz target (pp-specs cpp-source-layout CS027): the signed extension area in its area form, the last field of every
// signed object's bytes (common/ExtArea.h: Decode, DecodeAt). A decoded area encodes back to the bytes it came from.

#include "common/ExtArea.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::span<const uint8_t> bytes(data, size);
  const std::vector<uint8_t> input(bytes.begin(), bytes.end());

  if (auto area = pp::ExtArea::Decode(bytes); area && area->Encode() != input) {
    std::abort();
  }
  size_t offset = 0;
  auto at = pp::ExtArea::DecodeAt(bytes, &offset);
  if (!at) {
    if (offset != 0) {
      std::abort(); // a refusal leaves the offset where it was
    }
    return 0;
  }
  if (offset > size ||
      at->Encode() != std::vector<uint8_t>(input.begin(), input.begin() + static_cast<std::ptrdiff_t>(offset))) {
    std::abort();
  }
  return 0;
}
