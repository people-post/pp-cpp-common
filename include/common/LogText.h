#pragma once

/**
 * What a log line may say about a person (pp-specs cpp-source-layout CS029 and CS031, § 17): a log is written as if
 * it will be sent to someone else. An account, device or peer id goes through LogId; a network address through
 * LogAddress (or LogIpv4 / LogIpv6 for the bytes). scripts/check_log_text.py, the lint line, refuses a log line that
 * writes one without them.
 *
 *   log.info << "sent to " << logging::LogId(peer_id) << " via " << logging::LogAddress(endpoint_text);
 *
 * Never at any level, whatever helper: a secret (a key, a seed, a passphrase, a token, a link's secret) or content (a
 * message's text, a file's name or bytes, a name a person typed). An error's text ends up in logs and follows the same
 * rules. A screen the person reads on their own device is not a log.
 */

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace pp::logging {

/** How many characters of an id a log keeps: enough to follow one party through one log, not enough to name it. */
inline constexpr size_t kLogIdChars = 8;

/**
 * An account, device or peer id as a log line carries it: the first kLogIdChars characters that tell ids apart. A
 * prefix every id of a kind shares is kept whole and not counted, since it tells nothing of which one:
 *   - a kind word and a colon (`relay:`, `blob:`: 1 to 16 lowercase letters, digits or '-', the first a letter);
 *   - a libp2p peer id's key-type prefix in base58 (`12D3KooW` Ed25519, `16Uiu2HA` secp256k1, `Qm` SHA-256).
 * So `kind:0123456789` reads `kind:01234567`, and two peers apart in their ninth character read apart.
 */
std::string LogId(std::string_view id);

/**
 * Did the address's holder publish it for anyone to reach? The caller says. Published is a property of the address,
 * not of its holder: a public directory row, a seed or a service endpoint that ships in configuration, and such a
 * service's host name. An address learnt from a contact, a card, an invite or a DHT routing record is not published,
 * even a node's; nor is a listed node's address other than its published one. Not known means not published.
 */
enum class Published : uint8_t { kNo, kYes };

/**
 * An address as a log line carries it, by its kind:
 *   - published (the caller's word): whole, as given;
 *   - local (private IPv4, carrier NAT, link-local, loopback, multicast, unspecified; IPv6 unique local, link-local,
 *     loopback, multicast, unspecified): whole, zone included;
 *   - any other IP address: its network part and its port. IPv4 keeps three octets (`203.0.113.x:4711`), IPv6 its
 *     first 48 bits (`[2001:db8:85a3:x:x:x:x:x]:4711`); an IPv4-mapped IPv6 address goes by the IPv4 rule;
 *   - a host name not published: `unresolved` (with the port, if any), never the name. Text that is no address it
 *     knows reads as a host name.
 * Whatever it writes is printable ASCII: any other byte, a line break among them, reads `?`, published or not.
 * The text forms read: `a.b.c.d`, `a.b.c.d:port`, a bare IPv6 address (with `%zone`), `[v6]` or `[v6%zone]` with or
 * without `:port`, `host`, `host:port`, and a multiaddr (`/ip4/…/tcp/…/p2p/…`), whose addresses go by the same rules
 * and whose ids (/p2p/, /ipfs/, /certhash/) are shortened as LogId shortens them, published or not. A multiaddr part it does not
 * know ends the line with `/...` unless the address is published.
 * A URL (`scheme://authority/path?query#fragment`) keeps its scheme, and its authority goes by the same rules, what
 * follows it reading `/...`. Published or not, a user part (`user:pass@`) is never written, a query reads `?...` and a
 * fragment nothing: tokens and signed parameters travel there, and no caller vouches for them. A published URL keeps
 * its host, port and path only when its authority reads as a host and a numeric port (a path byte that is not
 * printable ASCII reads `?`, as everywhere); an '@' past the authority (`user:pa/ss@host`, a user part cut short) reads
 * the whole as `unresolved/...`, a published URL whose path holds an '@' among them: the safe side, and no relay origin
 * has such a path.
 */
std::string LogAddress(std::string_view address, Published published = Published::kNo);

/** A host and a port held apart (a bind setting, a socket's peer) by LogAddress's rules: an IPv6 host need not carry its
 *  brackets; port 0 is none. */
std::string LogHostPort(std::string_view host, uint16_t port, Published published = Published::kNo);
/** An IPv4 address (host byte order) and port (0: none) by LogAddress's rules. */
std::string LogIpv4(uint32_t host_order_addr, uint16_t port, Published published = Published::kNo);

/** An IPv6 address (16 network-order bytes) and port (0: none) by LogAddress's rules. */
std::string LogIpv6(std::span<const uint8_t, 16> addr, uint16_t port, Published published = Published::kNo);

/** How many bytes of outside text a log line keeps. */
inline constexpr size_t kLogOutsideTextBytes = 240;
/**
 * Text from outside (a server's own words in its answer, a peer's error text) as a log line carries it: one line of at
 * most `max_bytes` bytes, then `...`, cut between UTF-8 characters. A control character (line breaks and tabs among
 * them, C1 included) and a bidirectional or line-separator mark read as a space; a byte that is no UTF-8 reads `?`.
 * It makes the text safe to write in a line, not fit to write: a secret or content stays out whatever this does.
 */
std::string LogOutsideText(std::string_view text, size_t max_bytes = kLogOutsideTextBytes);

} // namespace pp::logging
