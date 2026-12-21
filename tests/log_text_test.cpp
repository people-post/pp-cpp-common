// What a log line may say about a person (common/LogText.h; pp-specs cpp-source-layout CS029, CS031).

#include "common/LogText.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>

namespace {

using pp::logging::LogAddress;
using pp::logging::LogId;
using pp::logging::LogIpv4;
using pp::logging::LogIpv6;
using pp::logging::Published;

TEST(LogTextTest, AnIdKeepsItsFirstEightCharacters) {
  EXPECT_EQ(LogId("QmdyKbzCabcdefghijklmnop"), "QmdyKbzC");
  EXPECT_EQ(LogId("0123456789abcdef"), "01234567");
  EXPECT_EQ(LogId("short"), "short");
  EXPECT_EQ(LogId(""), "");
}

TEST(LogTextTest, AnIpv4AddressKeepsThreeOctetsAndItsPort) {
  EXPECT_EQ(LogAddress("203.0.113.57:4711"), "203.0.113.x:4711");
  EXPECT_EQ(LogAddress("8.8.4.4"), "8.8.4.x");
  EXPECT_EQ(LogIpv4(0xcb007139, 4711, Published::kNo), "203.0.113.x:4711");
  EXPECT_EQ(LogIpv4(0x08080404, 0, Published::kNo), "8.8.4.x");
}

TEST(LogTextTest, ALocalAddressIsWhole) {
  for (const char* local :
       {"10.1.2.3:80", "172.16.0.9", "172.31.255.1", "192.168.1.20:4001", "100.64.0.1", "100.127.255.254",
        "169.254.3.4", "127.0.0.1:8080", "224.0.0.251:5353", "0.0.0.0:0", "255.255.255.255"}) {
    EXPECT_EQ(LogAddress(local), local);
  }
  EXPECT_EQ(LogAddress("172.32.0.1"), "172.32.0.x") << "outside 172.16.0.0/12";
  EXPECT_EQ(LogAddress("100.128.0.1"), "100.128.0.x") << "outside carrier NAT";
  EXPECT_EQ(LogIpv4(0xc0a80114, 4001, Published::kNo), "192.168.1.20:4001");
}

TEST(LogTextTest, APublishedAddressIsWhole) {
  EXPECT_EQ(LogAddress("50.18.237.202:4001", Published::kYes), "50.18.237.202:4001");
  EXPECT_EQ(LogAddress("relay.example.org:443", Published::kYes), "relay.example.org:443");
  EXPECT_EQ(LogIpv4(0x3212edca, 4001, Published::kYes), "50.18.237.202:4001");
}

TEST(LogTextTest, AHostNameNotPublishedIsNeverWritten) {
  EXPECT_EQ(LogAddress("alices-laptop.local"), "unresolved");
  EXPECT_EQ(LogAddress("home.example.net:4001"), "unresolved:4001");
  EXPECT_EQ(LogAddress("not an address at all"), "unresolved");
  EXPECT_EQ(LogAddress("host:notaport"), "unresolved");
  EXPECT_EQ(LogAddress("1.2.3.4.5"), "unresolved");
  EXPECT_EQ(LogAddress("1.2.3.256"), "unresolved");
  EXPECT_EQ(LogAddress(""), "");
}

TEST(LogTextTest, AnIpv6AddressKeepsFortyEightBits) {
  EXPECT_EQ(LogAddress("2001:db8:85a3:8d3:1319:8a2e:370:7348"), "2001:db8:85a3:x:x:x:x:x");
  EXPECT_EQ(LogAddress("[2001:db8:85a3::1]:4711"), "[2001:db8:85a3:x:x:x:x:x]:4711");
  EXPECT_EQ(LogAddress("[2001:db8::1]"), "2001:db8:0:x:x:x:x:x");
  EXPECT_EQ(LogAddress("[2001:db8::1%eth0]:443"), "[2001:db8:0:x:x:x:x:x]:443") << "the zone goes with the host part";
  EXPECT_EQ(LogAddress("::ffff:203.0.113.57"), "::ffff:203.0.113.x") << "IPv4-mapped: the IPv4 rule";
  EXPECT_EQ(LogAddress("[::ffff:192.168.1.2]:80"), "[::ffff:192.168.1.2]:80");
  const std::array<uint8_t, 16> addr{0x20, 0x01, 0x0d, 0xb8, 0x85, 0xa3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
  EXPECT_EQ(LogIpv6(addr, 4711, Published::kNo), "[2001:db8:85a3:x:x:x:x:x]:4711");
  EXPECT_EQ(LogIpv6(addr, 0, Published::kYes), "2001:db8:85a3::1");
}

TEST(LogTextTest, ALocalIpv6AddressIsWholeWithItsZone) {
  for (const char* local :
       {"::1", "::", "fe80::1%en0", "[fe80::aa:bb%eth0]:4001", "fd12:3456:789a::1", "ff02::fb", "[::1]:8080"}) {
    EXPECT_EQ(LogAddress(local), local);
  }
  const std::array<uint8_t, 16> link_local{0xfe, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
  EXPECT_EQ(LogIpv6(link_local, 4001, Published::kNo), "[fe80::1]:4001");
}

TEST(LogTextTest, AnIpv6TextThatDoesNotParseIsUnresolved) {
  for (const char* bad : {"1:2:3:4:5:6:7:8:9", "1:::2", "12345::1", "g::1", "[2001:db8::1", "[::1]x", "[::1]:port",
                          "::ffff:1.2.3", "1:2:3:4:5:6:7::8:9"}) {
    EXPECT_EQ(LogAddress(bad).rfind("unresolved", 0), 0u) << bad;
  }
}

TEST(LogTextTest, AMultiaddrShortensItsAddressAndItsIds) {
  EXPECT_EQ(LogAddress("/ip4/203.0.113.57/tcp/4001/p2p/QmdyKbzCabcdefghijklmnop"),
            "/ip4/203.0.113.x/tcp/4001/p2p/QmdyKbzC");
  EXPECT_EQ(LogAddress("/ip4/192.168.1.2/udp/4001/quic-v1/p2p/12D3KooWAbcdefgh"),
            "/ip4/192.168.1.2/udp/4001/quic-v1/p2p/12D3KooW");
  EXPECT_EQ(LogAddress("/ip6/2001:db8:85a3::1/tcp/4001"), "/ip6/2001:db8:85a3:x:x:x:x:x/tcp/4001");
  EXPECT_EQ(LogAddress("/dns4/alice.example.net/tcp/443/wss/p2p/QmAbcdefghijk"),
            "/dns4/unresolved/tcp/443/wss/p2p/QmAbcdef");
  EXPECT_EQ(LogAddress("/ip4/198.51.100.7/tcp/4001/p2p/QmRelay1234567/p2p-circuit/p2p/QmTarget1234567"),
            "/ip4/198.51.100.x/tcp/4001/p2p/QmRelay1/p2p-circuit/p2p/QmTarget");
}

TEST(LogTextTest, APublishedMultiaddrIsWholeButItsIds) {
  EXPECT_EQ(LogAddress("/ip4/50.18.237.202/tcp/4001/p2p/QmdyKbzCabcdefghijklmnop", Published::kYes),
            "/ip4/50.18.237.202/tcp/4001/p2p/QmdyKbzC");
  EXPECT_EQ(LogAddress("/dns4/relay.example.org/tcp/443/wss", Published::kYes), "/dns4/relay.example.org/tcp/443/wss");
  EXPECT_EQ(LogAddress("/ip4/50.18.237.202/x-new/7/p2p/QmdyKbzCabcdef", Published::kYes),
            "/ip4/50.18.237.202/x-new/7/p2p/QmdyKbzC");
}

TEST(LogTextTest, AMultiaddrPartItDoesNotKnowEndsTheLine) {
  EXPECT_EQ(LogAddress("/ip4/203.0.113.57/x-new/secret/tcp/1"), "/ip4/203.0.113.x/...");
  EXPECT_EQ(LogAddress("/unix/home/alice/sock"), "/unix/...");
  EXPECT_EQ(LogAddress("/unix/run/node.sock", Published::kYes), "/unix/run/node.sock");
  EXPECT_EQ(LogAddress("/ip4/not-an-ip/tcp/1"), "/ip4/unresolved/tcp/1");
  EXPECT_EQ(LogAddress("/"), "/...");
  EXPECT_EQ(LogAddress("/ip4"), "/ip4");
}

} // namespace
