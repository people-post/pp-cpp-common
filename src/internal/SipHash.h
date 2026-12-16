#pragma once

// SipHash-2-4 (Aumasson and Bernstein, "SipHash: a fast short-input PRF", 2012), written from the paper. Private to
// this repository: the shareable line's Ref uses it as a keyed hash; nothing else should rely on it.

#include <array>
#include <cstddef>
#include <cstdint>

namespace pp::internal {

/** SipHash-2-4 of `data` under the 128-bit `key`, as its 8 output bytes (little-endian, as the paper writes them). */
inline std::array<uint8_t, 8> SipHash24(const std::array<uint8_t, 16>& key, const uint8_t* data, std::size_t size) {
  const auto load = [](const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; --i) {
      v = (v << 8) | p[i];
    }
    return v;
  };
  const auto rotl = [](uint64_t x, int b) { return (x << b) | (x >> (64 - b)); };
  const uint64_t k0 = load(key.data());
  const uint64_t k1 = load(key.data() + 8);
  uint64_t v0 = k0 ^ 0x736f6d6570736575ULL;
  uint64_t v1 = k1 ^ 0x646f72616e646f6dULL;
  uint64_t v2 = k0 ^ 0x6c7967656e657261ULL;
  uint64_t v3 = k1 ^ 0x7465646279746573ULL;
  const auto round = [&] {
    v0 += v1;
    v1 = rotl(v1, 13);
    v1 ^= v0;
    v0 = rotl(v0, 32);
    v2 += v3;
    v3 = rotl(v3, 16);
    v3 ^= v2;
    v0 += v3;
    v3 = rotl(v3, 21);
    v3 ^= v0;
    v2 += v1;
    v1 = rotl(v1, 17);
    v1 ^= v2;
    v2 = rotl(v2, 32);
  };
  const std::size_t whole = size - size % 8;
  for (std::size_t i = 0; i < whole; i += 8) {
    const uint64_t m = load(data + i);
    v3 ^= m;
    round();
    round();
    v0 ^= m;
  }
  // The last block: the remaining bytes, and the length's low byte in the top byte.
  uint64_t last = static_cast<uint64_t>(size & 0xff) << 56;
  for (std::size_t i = 0; i < size % 8; ++i) {
    last |= static_cast<uint64_t>(data[whole + i]) << (8 * i);
  }
  v3 ^= last;
  round();
  round();
  v0 ^= last;
  v2 ^= 0xff;
  round();
  round();
  round();
  round();
  const uint64_t h = v0 ^ v1 ^ v2 ^ v3;
  std::array<uint8_t, 8> out{};
  for (int i = 0; i < 8; ++i) {
    out[i] = static_cast<uint8_t>(h >> (8 * i));
  }
  return out;
}

} // namespace pp::internal
