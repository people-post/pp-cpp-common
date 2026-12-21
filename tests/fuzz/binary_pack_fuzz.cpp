// Fuzz target (pp-specs cpp-source-layout CS027): the binary wire profile (common/Serialize.hpp, read through
// binaryUnpack), which wire records are decoded with. A record using every kind of field the archive reads: what
// decodes encodes, and the encoding decodes to the same bytes again. A declared length cannot make it allocate more
// than the input could hold (PpFuzz's malloc limit).

#include "common/BinaryPack.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

struct Inner {
  uint32_t id = 0;
  std::string name;
  std::vector<uint8_t> bytes;

  template <typename Archive>
  void serialize(Archive& ar) {
    ar & id & name & bytes;
  }
};

struct Record {
  bool flag = false;
  char letter = 0;
  int8_t i8 = 0;
  uint8_t u8 = 0;
  int16_t i16 = 0;
  uint16_t u16 = 0;
  int32_t i32 = 0;
  uint32_t u32 = 0;
  int64_t i64 = 0;
  uint64_t u64 = 0;
  float f32 = 0;
  double f64 = 0;
  std::string text;
  std::vector<std::string> texts;
  std::array<uint8_t, 4> fixed{};
  std::map<std::string, uint64_t> counts;
  std::set<int64_t> marks;
  std::vector<Inner> inners;

  template <typename Archive>
  void serialize(Archive& ar) {
    ar & flag & letter & i8 & u8 & i16 & u16 & i32 & u32 & i64 & u64 & f32 & f64 & text & texts & fixed & counts &
        marks & inners;
  }
};

// Hashed containers: their order on the wire follows the hashing, so only the read is checked.
struct Hashed {
  std::unordered_map<uint32_t, std::string> by_id;
  std::unordered_set<std::string> names;

  template <typename Archive>
  void serialize(Archive& ar) {
    ar & by_id & names;
  }
};

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  const std::string bytes(reinterpret_cast<const char*>(data), size);
  if (auto record = pp::binaryUnpack<Record>(bytes)) {
    const std::string once = pp::binaryPack(*record);
    auto again = pp::binaryUnpack<Record>(once);
    if (!again || pp::binaryPack(*again) != once) {
      std::abort();
    }
  }
  (void)pp::binaryUnpack<Hashed>(bytes);
  return 0;
}
