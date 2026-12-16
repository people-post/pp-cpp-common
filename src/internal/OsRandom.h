#pragma once

#include <cstddef>
#include <cstdint>

namespace pp::internal {

/** Fills `bytes` from the OS's CSPRNG; throws std::runtime_error when it cannot. Private to this repository. */
void FillRandomBytes(uint8_t* bytes, std::size_t count);

} // namespace pp::internal
