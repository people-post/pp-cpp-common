#include "common/net/PublicAddress.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>

namespace pp::common::net {
namespace {

uint32_t V4(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  return (uint32_t{a} << 24) | (uint32_t{b} << 16) | (uint32_t{c} << 8) | uint32_t{d};
}

using V6 = std::array<uint8_t, 16>;

/** ::ffff:a.b.c.d */
V6 Mapped(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  return V6{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, a, b, c, d};
}

// Peer-supplied fetch URLs must reach public Internet hosts only (the post-DNS guard). Every range the rules name, with
// the address just inside and, where there is one, the address just outside it.
TEST(PublicAddressTest, EveryIPv4RangeTheRulesNameIsNotPublic) {
  struct Range {
    uint32_t first;
    uint32_t last;
    const char* name;
  };
  const Range ranges[] = {
      {V4(0, 0, 0, 0), V4(0, 255, 255, 255), "0.0.0.0/8"},
      {V4(10, 0, 0, 0), V4(10, 255, 255, 255), "10.0.0.0/8"},
      {V4(127, 0, 0, 0), V4(127, 255, 255, 255), "127.0.0.0/8 loopback"},
      {V4(100, 64, 0, 0), V4(100, 127, 255, 255), "100.64.0.0/10 CGNAT"},
      {V4(169, 254, 0, 0), V4(169, 254, 255, 255), "169.254.0.0/16 link-local"},
      {V4(172, 16, 0, 0), V4(172, 31, 255, 255), "172.16.0.0/12"},
      {V4(192, 168, 0, 0), V4(192, 168, 255, 255), "192.168.0.0/16"},
      {V4(192, 0, 0, 0), V4(192, 0, 0, 255), "192.0.0.0/24 IETF"},
      {V4(192, 0, 2, 0), V4(192, 0, 2, 255), "192.0.2.0/24 TEST-NET-1"},
      {V4(198, 18, 0, 0), V4(198, 19, 255, 255), "198.18.0.0/15 benchmark"},
      {V4(198, 51, 100, 0), V4(198, 51, 100, 255), "198.51.100.0/24 TEST-NET-2"},
      {V4(203, 0, 113, 0), V4(203, 0, 113, 255), "203.0.113.0/24 TEST-NET-3"},
      {V4(224, 0, 0, 0), V4(239, 255, 255, 255), "224.0.0.0/4 multicast"},
      {V4(240, 0, 0, 0), V4(255, 255, 255, 255), "240.0.0.0/4 reserved and broadcast"},
  };
  for (const Range& r : ranges) {
    EXPECT_FALSE(IsPublicIPv4(r.first)) << r.name << " first";
    EXPECT_FALSE(IsPublicIPv4(r.last)) << r.name << " last";
  }
}

TEST(PublicAddressTest, IPv4JustOutsideEachRangeAndOrdinaryHostsArePublic) {
  for (const uint32_t addr :
       {V4(8, 8, 8, 8),      V4(1, 1, 1, 1),         V4(1, 0, 0, 0),     V4(9, 255, 255, 255),
        V4(11, 0, 0, 0),     V4(126, 255, 255, 255), V4(128, 0, 0, 0),   V4(100, 63, 255, 255),
        V4(100, 128, 0, 0),  V4(169, 253, 255, 255), V4(169, 255, 0, 0), V4(172, 15, 255, 255),
        V4(172, 32, 0, 0),   V4(192, 167, 255, 255), V4(192, 169, 0, 0), V4(192, 0, 1, 0),
        V4(192, 0, 3, 0),    V4(198, 17, 255, 255),  V4(198, 20, 0, 0),  V4(198, 51, 99, 255),
        V4(198, 51, 101, 0), V4(203, 0, 112, 255),   V4(203, 0, 114, 0), V4(223, 255, 255, 255)}) {
    EXPECT_TRUE(IsPublicIPv4(addr)) << addr;
  }
}

TEST(PublicAddressTest, IPv6LocalRangesAreNotPublic) {
  V6 any{};
  EXPECT_FALSE(IsPublicIPv6(any.data())) << "::";
  V6 loopback{};
  loopback[15] = 1;
  EXPECT_FALSE(IsPublicIPv6(loopback.data())) << "::1";
  for (const V6& addr : {V6{0xfc, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},       // fc00::/7 unique local
                         V6{0xfd, 0xff, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},    // its far half
                         V6{0xfe, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},    // fe80::/10 link-local
                         V6{0xfe, 0xbf, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},    // its last /16
                         V6{0xfe, 0xc0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},    // fec0::/10 site-local
                         V6{0xff, 0x02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}}) { // ff00::/8 multicast
    EXPECT_FALSE(IsPublicIPv6(addr.data())) << int{addr[0]} << ":" << int{addr[1]};
  }
}

TEST(PublicAddressTest, IPv6GlobalAddressesArePublic) {
  for (const V6& addr :
       {V6{0x20, 0x01, 0x48, 0x60, 0x48, 0x60, 0, 0, 0, 0, 0, 0, 0, 0, 0x88, 0x88}, // 2001:4860:4860::8888
        V6{0xfb, 0xff, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},                   // just below fc00::/7
        V6{0xfe, 0x7f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}}) {                // just below fe80::/10
    EXPECT_TRUE(IsPublicIPv6(addr.data()));
  }
}

// An IPv6 form that carries an IPv4 address is as public as that address.
TEST(PublicAddressTest, IPv6FormsThatEmbedIPv4FollowTheEmbeddedAddress) {
  EXPECT_FALSE(IsPublicIPv6(Mapped(10, 0, 0, 1).data())) << "::ffff:10.0.0.1";
  EXPECT_TRUE(IsPublicIPv6(Mapped(8, 8, 8, 8).data())) << "::ffff:8.8.8.8";
  EXPECT_FALSE(IsPublicIPv6(Mapped(127, 0, 0, 1).data())) << "::ffff:127.0.0.1";

  const V6 compat_private{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 192, 168, 0, 1};
  EXPECT_FALSE(IsPublicIPv6(compat_private.data())) << "::192.168.0.1";
  const V6 compat_public{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 8, 4, 4};
  EXPECT_TRUE(IsPublicIPv6(compat_public.data())) << "::8.8.4.4";

  const V6 nat64_private{0x00, 0x64, 0xff, 0x9b, 0, 0, 0, 0, 0, 0, 0, 0, 10, 1, 2, 3};
  EXPECT_FALSE(IsPublicIPv6(nat64_private.data())) << "64:ff9b::10.1.2.3";
  const V6 nat64_public{0x00, 0x64, 0xff, 0x9b, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1};
  EXPECT_TRUE(IsPublicIPv6(nat64_public.data())) << "64:ff9b::1.1.1.1";

  const V6 sixto4_private{0x20, 0x02, 192, 168, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
  EXPECT_FALSE(IsPublicIPv6(sixto4_private.data())) << "2002:c0a8:0001::1";
  const V6 sixto4_public{0x20, 0x02, 8, 8, 8, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
  EXPECT_TRUE(IsPublicIPv6(sixto4_public.data())) << "2002:0808:0808::1";
}

} // namespace
} // namespace pp::common::net
