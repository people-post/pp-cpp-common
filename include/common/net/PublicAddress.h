#pragma once

#include <cstdint>

namespace pp::common::net {

/**
 * Is an address one of the public Internet's? Pure byte logic, no sockets: the post-DNS guard on peer-supplied URLs
 * (an HTTP client that may reach public hosts only) and a mesh's dial-back read it. Moved down here from a library
 * above this one, with the same rules.
 */

/** False for RFC 1918 / loopback / link-local / CGNAT / multicast / reserved / test ranges. */
bool IsPublicIPv4(uint32_t host_order_addr);

/**
 * `addr` is the 16 network-order bytes. False for ::, ::1, fe80::/10, fec0::/10, fc00::/7,
 * ff00::/8; IPv6 forms that embed an IPv4 address (::a.b.c.d, ::ffff:a.b.c.d, 64:ff9b::/96,
 * 2002::/16) are classified by the embedded address.
 */
bool IsPublicIPv6(const uint8_t* addr);

} // namespace pp::common::net
