#include "common/ShareableLine.h"

#include "internal/OsRandom.h"
#include "internal/SipHash.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace pp::logging {

namespace {

std::string_view WithoutScheme(std::string_view id) {
  for (const std::string_view scheme : {"account:", "peer:", "call:"}) {
    if (id.substr(0, scheme.size()) == scheme) {
      id.remove_prefix(scheme.size());
      break;
    }
  }
  return id;
}

/** Random per process, in memory only. */
const std::array<uint8_t, 16>& RefKey() {
  static const std::array<uint8_t, 16> key = [] {
    std::array<uint8_t, 16> k{};
    try {
      internal::FillRandomBytes(k.data(), k.size());
    } catch (...) {
      std::abort(); // no randomness: never fall back to a guessable key
    }
    return k;
  }();
  return key;
}

} // namespace

std::string ShareableRef(std::string_view id) {
  id = WithoutScheme(id);
  if (id.empty()) {
    return "-";
  }
  const std::array<uint8_t, 8> out =
      internal::SipHash24(RefKey(), reinterpret_cast<const uint8_t*>(id.data()), id.size());
  char hex[9];
  std::snprintf(hex, sizeof(hex), "%02x%02x%02x%02x", out[0], out[1], out[2], out[3]);
  return hex;
}

std::string ShortRandomId(std::string_view id) {
  id = WithoutScheme(id);
  return std::string(id.substr(0, 8));
}

ShareableLine::ShareableLine(Logger& sink, const ShareWord event) : sink_(&sink) {
  text_ = "event=";
  text_ += event.view();
}

ShareableLine& ShareableLine::AddRaw(const ShareWord key, const std::string_view value) {
  text_ += ' ';
  text_ += key.view();
  text_ += '=';
  text_ += value.empty() ? std::string_view("-") : value;
  return *this;
}

ShareableLine& ShareableLine::Add(const ShareWord key, const ShareWord value) {
  return AddRaw(key, value.view());
}

ShareableLine& ShareableLine::AddInt(const ShareWord key, const int64_t value) {
  return AddRaw(key, std::to_string(value));
}

ShareableLine& ShareableLine::AddUint(const ShareWord key, const uint64_t value) {
  return AddRaw(key, std::to_string(value));
}

ShareableLine& ShareableLine::AddDouble(const ShareWord key, const double value) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.1f", value);
  return AddRaw(key, buf);
}

ShareableLine& ShareableLine::Pick(const ShareWord key, const std::string_view value,
                                   const std::span<const ShareWord> words) {
  if (value.empty()) {
    return AddRaw(key, "-");
  }
  for (const ShareWord& word : words) {
    if (word.view() == value) {
      return AddRaw(key, word.view());
    }
  }
  return AddRaw(key, "other");
}

ShareableLine& ShareableLine::Ref(const ShareWord key, const std::string_view id) {
  return AddRaw(key, ShareableRef(id));
}

ShareableLine& ShareableLine::RandomId(const ShareWord key, const std::string_view id) {
  // Hex only: a random id is hex, and anything else must not slip through as one.
  std::string short_id = ShortRandomId(id);
  for (const char c : short_id) {
    const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!hex) {
      return AddRaw(key, "?");
    }
  }
  return AddRaw(key, short_id);
}

ShareableLine& ShareableLine::Fail(const ShareWord key, const Error& error) {
  return AddRaw(key, std::to_string(error.category) + "." + std::to_string(error.code));
}

void ShareableLine::Emit() const {
  sink_->info << text_;
}

} // namespace pp::logging
