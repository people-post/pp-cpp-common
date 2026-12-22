#include "common/LogText.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <utility>
#include <vector>

namespace pp::logging {

namespace {

constexpr std::string_view kUnresolved = "unresolved";

bool IsDigit(char c) {
  return c >= '0' && c <= '9';
}

/** An ASCII letter, whatever the locale. */
bool IsAsciiLetter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/** An ASCII letter or digit, whatever the locale. */
bool IsAsciiAlnum(char c) {
  return IsAsciiLetter(c) || IsDigit(c);
}

int HexValue(char c) {
  if (IsDigit(c)) {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

/** One to five digits: a port as text. */
bool IsPort(std::string_view text) {
  return !text.empty() && text.size() <= 5 && std::all_of(text.begin(), text.end(), IsDigit);
}

std::optional<uint32_t> ParseIpv4(std::string_view text) {
  uint32_t addr = 0;
  size_t at = 0;
  for (int part = 0; part < 4; ++part) {
    if (part > 0) {
      if (at >= text.size() || text[at] != '.') {
        return std::nullopt;
      }
      ++at;
    }
    const size_t start = at;
    uint32_t octet = 0;
    while (at < text.size() && IsDigit(text[at]) && at - start < 3) {
      octet = octet * 10 + static_cast<uint32_t>(text[at] - '0');
      ++at;
    }
    if (at == start || octet > 255) {
      return std::nullopt;
    }
    addr = (addr << 8) | octet;
  }
  if (at != text.size()) {
    return std::nullopt;
  }
  return addr;
}

/** Groups of one side of an IPv6 address (no "::" in it); the last part may be a dotted IPv4 address. */
bool ParseIpv6Groups(std::string_view side, bool ipv4_tail, std::vector<uint16_t>& groups) {
  if (side.empty()) {
    return true;
  }
  size_t at = 0;
  while (true) {
    const size_t colon = side.find(':', at);
    const std::string_view part =
        side.substr(at, colon == std::string_view::npos ? std::string_view::npos : colon - at);
    if (colon == std::string_view::npos && ipv4_tail && part.find('.') != std::string_view::npos) {
      const auto v4 = ParseIpv4(part);
      if (!v4) {
        return false;
      }
      groups.push_back(static_cast<uint16_t>(*v4 >> 16));
      groups.push_back(static_cast<uint16_t>(*v4 & 0xffff));
      return true;
    }
    if (part.empty() || part.size() > 4) {
      return false;
    }
    uint16_t group = 0;
    for (const char c : part) {
      const int digit = HexValue(c);
      if (digit < 0) {
        return false;
      }
      group = static_cast<uint16_t>((group << 4) | digit);
    }
    groups.push_back(group);
    if (colon == std::string_view::npos) {
      return true;
    }
    at = colon + 1;
  }
}

std::optional<std::array<uint8_t, 16>> ParseIpv6(std::string_view text) {
  if (text.empty()) {
    return std::nullopt;
  }
  std::vector<uint16_t> head;
  std::vector<uint16_t> tail;
  const size_t gap = text.find("::");
  if (gap == std::string_view::npos) {
    if (!ParseIpv6Groups(text, true, head) || head.size() != 8) {
      return std::nullopt;
    }
  } else {
    if (text.find("::", gap + 1) != std::string_view::npos || !ParseIpv6Groups(text.substr(0, gap), false, head) ||
        !ParseIpv6Groups(text.substr(gap + 2), true, tail) || head.size() + tail.size() > 7) {
      return std::nullopt;
    }
  }
  std::array<uint16_t, 8> groups{};
  std::copy(head.begin(), head.end(), groups.begin());
  std::copy(tail.begin(), tail.end(), groups.end() - static_cast<std::ptrdiff_t>(tail.size()));
  std::array<uint8_t, 16> addr{};
  for (size_t i = 0; i < 8; ++i) {
    addr[2 * i] = static_cast<uint8_t>(groups[i] >> 8);
    addr[2 * i + 1] = static_cast<uint8_t>(groups[i] & 0xff);
  }
  return addr;
}

bool IsLocalIpv4(uint32_t addr) {
  return (addr >> 24) == 10                   // 10.0.0.0/8
         || (addr >> 20) == 0xac1             // 172.16.0.0/12
         || (addr >> 16) == 0xc0a8            // 192.168.0.0/16
         || (addr & 0xffc00000) == 0x64400000 // 100.64.0.0/10, carrier NAT
         || (addr >> 16) == 0xa9fe            // 169.254.0.0/16, link-local
         || (addr >> 24) == 127               // loopback
         || (addr >> 28) == 0xe               // 224.0.0.0/4, multicast
         || (addr >> 24) == 0                 // 0.0.0.0/8, unspecified
         || addr == 0xffffffff;               // limited broadcast
}

bool IsMappedIpv4(std::span<const uint8_t, 16> addr) {
  return std::all_of(addr.begin(), addr.begin() + 10, [](uint8_t b) { return b == 0; }) && addr[10] == 0xff &&
         addr[11] == 0xff;
}

uint32_t MappedIpv4(std::span<const uint8_t, 16> addr) {
  return (uint32_t{addr[12]} << 24) | (uint32_t{addr[13]} << 16) | (uint32_t{addr[14]} << 8) | uint32_t{addr[15]};
}

bool IsLocalIpv6(std::span<const uint8_t, 16> addr) {
  const bool zero_to_15 = std::all_of(addr.begin(), addr.begin() + 15, [](uint8_t b) { return b == 0; });
  return (zero_to_15 && addr[15] <= 1)                    // :: and ::1
         || (addr[0] == 0xfe && (addr[1] & 0xc0) == 0x80) // fe80::/10, link-local
         || (addr[0] & 0xfe) == 0xfc                      // fc00::/7, unique local
         || addr[0] == 0xff;                              // ff00::/8, multicast
}

std::string Ipv4Text(uint32_t addr, bool whole) {
  char text[16];
  if (whole) {
    std::snprintf(text, sizeof text, "%u.%u.%u.%u", addr >> 24, (addr >> 16) & 0xff, (addr >> 8) & 0xff, addr & 0xff);
  } else {
    std::snprintf(text, sizeof text, "%u.%u.%u.x", addr >> 24, (addr >> 16) & 0xff, (addr >> 8) & 0xff);
  }
  return text;
}

uint16_t Group(std::span<const uint8_t, 16> addr, size_t i) {
  return static_cast<uint16_t>((addr[2 * i] << 8) | addr[2 * i + 1]);
}

/** RFC 5952 text: lower-case hex, the longest run of two or more zero groups as "::". */
std::string Ipv6WholeText(std::span<const uint8_t, 16> addr) {
  size_t best_at = 8;
  size_t best_len = 1;
  for (size_t i = 0; i < 8;) {
    size_t j = i;
    while (j < 8 && Group(addr, j) == 0) {
      ++j;
    }
    if (j - i > best_len) {
      best_at = i;
      best_len = j - i;
    }
    i = j == i ? i + 1 : j;
  }
  std::string text;
  char group[8];
  for (size_t i = 0; i < 8; ++i) {
    if (i == best_at) {
      text += "::";
      i += best_len - 1;
      continue;
    }
    if (!text.empty() && text.back() != ':') {
      text += ':';
    }
    std::snprintf(group, sizeof group, "%x", static_cast<unsigned>(Group(addr, i)));
    text += group;
  }
  return text;
}

/** An address that is no local one and not published, by the rule: its network part. */
std::string Ipv6ShortText(std::span<const uint8_t, 16> addr) {
  if (IsMappedIpv4(addr)) {
    return "::ffff:" + Ipv4Text(MappedIpv4(addr), false);
  }
  char text[40];
  std::snprintf(text, sizeof text, "%x:%x:%x:x:x:x:x:x", static_cast<unsigned>(Group(addr, 0)),
                static_cast<unsigned>(Group(addr, 1)), static_cast<unsigned>(Group(addr, 2)));
  return text;
}

bool Ipv6IsWhole(std::span<const uint8_t, 16> addr, Published published) {
  if (published == Published::kYes) {
    return true;
  }
  return IsMappedIpv4(addr) ? IsLocalIpv4(MappedIpv4(addr)) : IsLocalIpv6(addr);
}

std::string WithPort(std::string host, std::string_view port, bool bracket) {
  if (port.empty()) {
    return host;
  }
  if (bracket) {
    host = "[" + host + "]";
  }
  host += ':';
  host += port;
  return host;
}

std::string Unresolved(std::string_view port) {
  return WithPort(std::string(kUnresolved), port, false);
}

/** IPv6 text (`inner` may hold a %zone), not published. */
std::string Ipv6TextAddress(std::string_view inner, std::string_view port) {
  const std::string_view addr_text = inner.substr(0, inner.find('%'));
  const auto addr = ParseIpv6(addr_text);
  if (!addr) {
    return Unresolved(port);
  }
  if (Ipv6IsWhole(*addr, Published::kNo)) {
    return WithPort(std::string(inner), port, true);
  }
  return WithPort(Ipv6ShortText(*addr), port, true);
}

enum class Part : uint8_t { kName, kIp4, kIp6, kHost, kId, kValue, kPath, kUnknown };

/** What follows a multiaddr protocol's name. */
Part PartOf(std::string_view name) {
  static constexpr std::string_view kNames[] = {"tcp", "udp", "sctp", "dccp", "ip6zone", "ipcidr"};
  if (name == "ip4") {
    return Part::kIp4;
  }
  if (name == "ip6") {
    return Part::kIp6;
  }
  if (name == "dns" || name == "dns4" || name == "dns6" || name == "dnsaddr" || name == "sni" || name == "onion" ||
      name == "onion3" || name == "garlic64" || name == "garlic32") {
    return Part::kHost;
  }
  if (name == "p2p" || name == "ipfs" || name == "certhash") {
    return Part::kId;
  }
  if (name == "unix" || name == "http-path" || name == "memory") {
    return Part::kPath;
  }
  for (const auto value_name : kNames) {
    if (name == value_name) {
      return Part::kValue;
    }
  }
  static constexpr std::string_view kBare[] = {"quic",
                                               "quic-v1",
                                               "webtransport",
                                               "p2p-circuit",
                                               "ws",
                                               "wss",
                                               "tls",
                                               "http",
                                               "https",
                                               "webrtc",
                                               "webrtc-direct",
                                               "noise",
                                               "yamux",
                                               "mplex",
                                               "utp",
                                               "udt",
                                               "p2p-webrtc-star",
                                               "p2p-webrtc-direct",
                                               "p2p-websocket-star",
                                               "plaintextv2",
                                               "x-parity-webrtc-direct"};
  for (const auto bare : kBare) {
    if (name == bare) {
      return Part::kName;
    }
  }
  return Part::kUnknown;
}

std::string Multiaddr(std::string_view text, Published published) {
  std::vector<std::string_view> parts;
  for (size_t at = 1; at <= text.size();) {
    const size_t slash = std::min(text.find('/', at), text.size());
    parts.push_back(text.substr(at, slash - at));
    at = slash + 1;
  }
  const bool whole = published == Published::kYes;
  std::string out;
  for (size_t i = 0; i < parts.size(); ++i) {
    const std::string_view name = parts[i];
    Part part = PartOf(name);
    if (part == Part::kUnknown) {
      if (!whole) {
        out += "/...";
        return out;
      }
      part = Part::kName;
    }
    out += '/';
    out += name;
    if (part == Part::kName || i + 1 >= parts.size()) {
      continue;
    }
    const std::string_view value = parts[++i];
    out += '/';
    switch (part) {
      case Part::kIp4:
        if (const auto addr = ParseIpv4(value)) {
          out += whole ? std::string(value) : Ipv4Text(*addr, IsLocalIpv4(*addr));
        } else {
          out += whole ? std::string(value) : std::string(kUnresolved);
        }
        break;
      case Part::kIp6:
        if (const auto addr = ParseIpv6(value)) {
          out += Ipv6IsWhole(*addr, published) ? std::string(value) : Ipv6ShortText(*addr);
        } else {
          out += whole ? std::string(value) : std::string(kUnresolved);
        }
        break;
      case Part::kHost:
        out += whole ? std::string(value) : std::string(kUnresolved);
        break;
      case Part::kId:
        out += LogId(value);
        break;
      case Part::kPath:
        // The rest of the text is the path.
        if (!whole) {
          out += "...";
          return out;
        }
        out += text.substr(static_cast<size_t>(value.data() - text.data()));
        return out;
      case Part::kValue:
        out += value;
        break;
      case Part::kName:
      case Part::kUnknown:
        break;
    }
  }
  return out;
}

/** Where a URL's `scheme://` ends (the index of its ':'), or npos: a scheme is a letter, then letters, digits, '+',
 *  '-' or '.'. */
size_t UrlSchemeEnd(std::string_view text) {
  const size_t colon = text.find("://");
  if (colon == std::string_view::npos || colon == 0 || !IsAsciiLetter(text.front())) {
    return std::string_view::npos;
  }
  for (size_t i = 1; i < colon; ++i) {
    const char c = text[i];
    if (!IsAsciiAlnum(c) && c != '+' && c != '-' && c != '.') {
      return std::string_view::npos;
    }
  }
  return colon;
}

/** Whether a URL's authority, its user part gone, reads as a host and an optional numeric port: a name of letters,
 *  digits, '.', '-' and '_' (an IPv4 address among them), or an IPv6 address in brackets. */
bool AuthorityReads(std::string_view authority) {
  if (authority.empty()) {
    return false;
  }
  if (authority.front() == '[') {
    const size_t close = authority.find(']');
    if (close == std::string_view::npos) {
      return false;
    }
    const std::string_view after = authority.substr(close + 1);
    if (!after.empty() && (after.front() != ':' || !IsPort(after.substr(1)))) {
      return false;
    }
    const std::string_view inner = authority.substr(1, close - 1);
    return ParseIpv6(inner.substr(0, inner.find('%'))).has_value();
  }
  const size_t colon = authority.find(':');
  if (colon != std::string_view::npos && !IsPort(authority.substr(colon + 1))) {
    return false;
  }
  const std::string_view host = authority.substr(0, colon);
  return !host.empty() && std::all_of(host.begin(), host.end(),
                                      [](const char c) { return IsAsciiAlnum(c) || c == '.' || c == '-' || c == '_'; });
}

/**
 * A URL: its scheme, and its authority by LogAddress's rules. Published or not, a user part (`user:pass@`) is never
 * written, a query reads `?...` and a fragment nothing; a published URL keeps its host, port and path only when its
 * authority reads as a host and a port. An '@' past the authority reads the whole as `unresolved`: the authority may be
 * a user part cut short by a '/', '?' or '#' in it (`user:pa/ss@host`).
 */
std::string Url(std::string_view text, size_t scheme_end, Published published) {
  const std::string_view rest = text.substr(scheme_end + 3);
  const size_t authority_end = std::min(rest.find_first_of("/?#"), rest.size());
  const std::string_view after = rest.substr(authority_end);
  std::string out(text.substr(0, scheme_end + 3));
  if (after.find('@') != std::string_view::npos) {
    out += kUnresolved;
    out += "/...";
    return out;
  }
  std::string_view authority = rest.substr(0, authority_end);
  if (const size_t at = authority.rfind('@'); at != std::string_view::npos) {
    authority = authority.substr(at + 1);
  }
  if (published == Published::kYes && AuthorityReads(authority)) {
    const size_t query_at = std::min(after.find_first_of("?#"), after.size());
    out += authority;
    out += after.substr(0, query_at);
    if (query_at < after.size() && after[query_at] == '?') {
      out += "?...";
    }
    return out;
  }
  if (!authority.empty()) {
    std::string host = LogAddress(authority, Published::kNo);
    if (authority.front() == '[' && !host.empty() && host.front() != '[' && !host.starts_with(kUnresolved)) {
      host = "[" + host + "]"; // a URL keeps an IPv6 host in brackets, port or not
    }
    out += host;
  }
  if (!after.empty()) {
    out += "/...";
  }
  return out;
}

/** The libp2p peer ids' base58 key-type prefixes: the same for every id of that key type. */
constexpr std::string_view kPeerIdPrefixes[] = {"12D3KooW", "16Uiu2HA", "Qm"};

/** How long `id`'s shared kind prefix is (LogId): a kind word and its colon, or a peer id's key-type prefix; else 0. */
size_t KindPrefixLength(std::string_view id) {
  constexpr size_t kMaxKindWord = 16;
  if (!id.empty() && id.front() >= 'a' && id.front() <= 'z') {
    for (size_t at = 1; at < id.size() && at <= kMaxKindWord; ++at) {
      const char c = id[at];
      if (c == ':') {
        return at + 1;
      }
      if (!((c >= 'a' && c <= 'z') || IsDigit(c) || c == '-')) {
        break;
      }
    }
  }
  for (const std::string_view prefix : kPeerIdPrefixes) {
    if (id.size() > prefix.size() && id.substr(0, prefix.size()) == prefix) {
      return prefix.size();
    }
  }
  return 0;
}

} // namespace

std::string LogId(std::string_view id) {
  return std::string(id.substr(0, KindPrefixLength(id) + kLogIdChars));
}

namespace {

/** LogAddress before its last rule. */
std::string AddressText(std::string_view address, Published published);

/** An address is printable ASCII (a URL percent-encodes the rest): any other byte, a line break among them, reads '?',
 *  so no text given as an address, published or not, breaks or forges a line. */
std::string Printable(std::string text) {
  for (char& c : text) {
    if (c <= ' ' || c >= 0x7F) {
      c = '?';
    }
  }
  return text;
}

} // namespace

std::string LogAddress(std::string_view address, Published published) {
  return Printable(AddressText(address, published));
}

namespace {

std::string AddressText(std::string_view address, Published published) {
  if (address.empty()) {
    return {};
  }
  if (address.front() == '/') {
    return Multiaddr(address, published);
  }
  if (const size_t scheme_end = UrlSchemeEnd(address); scheme_end != std::string_view::npos) {
    return Url(address, scheme_end, published);
  }
  if (published == Published::kYes) {
    return std::string(address);
  }
  if (address.front() == '[') {
    const size_t close = address.find(']');
    if (close == std::string_view::npos) {
      return Unresolved({});
    }
    const std::string_view rest = address.substr(close + 1);
    std::string_view port;
    if (!rest.empty()) {
      if (rest.front() != ':' || !IsPort(rest.substr(1))) {
        return Unresolved({});
      }
      port = rest.substr(1);
    }
    return Ipv6TextAddress(address.substr(1, close - 1), port);
  }
  const size_t colons = static_cast<size_t>(std::count(address.begin(), address.end(), ':'));
  if (colons >= 2) {
    return Ipv6TextAddress(address, {});
  }
  std::string_view host = address;
  std::string_view port;
  if (colons == 1) {
    const size_t colon = address.find(':');
    if (!IsPort(address.substr(colon + 1))) {
      return Unresolved({});
    }
    host = address.substr(0, colon);
    port = address.substr(colon + 1);
  }
  if (const auto addr = ParseIpv4(host)) {
    return WithPort(Ipv4Text(*addr, IsLocalIpv4(*addr)), port, false);
  }
  return Unresolved(port);
}

} // namespace

std::string LogHostPort(std::string_view host, uint16_t port, Published published) {
  const bool v6 = host.find(':') != std::string_view::npos && host.front() != '[';
  std::string text = v6 ? "[" + std::string(host) + "]" : std::string(host);
  if (port != 0) {
    text += ':';
    text += std::to_string(port);
  }
  return LogAddress(text, published);
}

std::string LogIpv4(uint32_t host_order_addr, uint16_t port, Published published) {
  const bool whole = published == Published::kYes || IsLocalIpv4(host_order_addr);
  const std::string port_text = port == 0 ? std::string() : std::to_string(port);
  return WithPort(Ipv4Text(host_order_addr, whole), port_text, false);
}

std::string LogIpv6(std::span<const uint8_t, 16> addr, uint16_t port, Published published) {
  std::string text = Ipv6IsWhole(addr, published) ? Ipv6WholeText(addr) : Ipv6ShortText(addr);
  if (port == 0) {
    return text;
  }
  return WithPort(std::move(text), std::to_string(port), true);
}

namespace {

/** A code point a log line does not carry as it is: a control (C0, DEL, C1), a bidirectional mark or override, or a
 *  line or paragraph separator. */
bool IsLineBreaking(const uint32_t cp) {
  return cp < 0x20 || cp == 0x7F || (cp >= 0x80 && cp <= 0x9F) || cp == 0x061C || cp == 0x200E || cp == 0x200F ||
         (cp >= 0x2028 && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069);
}

/** The UTF-8 character at `text`'s start: its length and code point; length 0 when the bytes are no UTF-8. */
std::pair<size_t, uint32_t> Utf8At(std::string_view text) {
  const auto lead = static_cast<unsigned char>(text.front());
  size_t length = 0;
  uint32_t cp = 0;
  if (lead < 0x80) {
    return {1, lead};
  }
  if ((lead & 0xE0) == 0xC0) {
    length = 2;
    cp = lead & 0x1F;
  } else if ((lead & 0xF0) == 0xE0) {
    length = 3;
    cp = lead & 0x0F;
  } else if ((lead & 0xF8) == 0xF0) {
    length = 4;
    cp = lead & 0x07;
  } else {
    return {0, 0};
  }
  if (text.size() < length) {
    return {0, 0};
  }
  for (size_t k = 1; k < length; ++k) {
    const auto next = static_cast<unsigned char>(text[k]);
    if ((next & 0xC0) != 0x80) {
      return {0, 0};
    }
    cp = (cp << 6) | (next & 0x3F);
  }
  static constexpr uint32_t kShortest[] = {0, 0, 0x80, 0x800, 0x10000};
  if (cp < kShortest[length] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
    return {0, 0};
  }
  return {length, cp};
}

} // namespace

std::string LogOutsideText(std::string_view text, const size_t max_bytes) {
  std::string out;
  out.reserve(std::min(text.size(), max_bytes) + 3);
  while (!text.empty()) {
    const auto [length, cp] = Utf8At(text);
    const char replacement = length == 0 ? '?' : IsLineBreaking(cp) ? ' ' : '\0';
    const size_t taken = length == 0 ? 1 : length;
    const size_t adds = replacement != '\0' ? 1 : length;
    if (out.size() + adds > max_bytes) {
      out += "...";
      return out;
    }
    if (replacement != '\0') {
      out += replacement;
    } else {
      out.append(text.substr(0, length));
    }
    text.remove_prefix(taken);
  }
  return out;
}

} // namespace pp::logging
