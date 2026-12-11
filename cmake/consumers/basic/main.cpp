#include "common/Utilities.h"

#include <cstdio>

int main() {
  std::printf("%lld\n", static_cast<long long>(pp::util::MonotonicNowMs()));
  return 0;
}
