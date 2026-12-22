// What a log line may say about a person (common/LogText.h; pp-specs cpp-source-layout CS029, CS031).

#include "common/LogText.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>

namespace {

using pp::logging::LogAddress;
using pp::logging::LogHostPort;
using pp::logging::LogId;
using pp::logging::LogIpv4;
using pp::logging::LogIpv6;
using pp::logging::LogOutsideText;
using pp::logging::Published;

TEST(LogTextTest, AnIdKeepsItsFirstEightCharacters) {
  EXPECT_EQ(LogId("0123456789abcdef"), "01234567");
  EXPECT_EQ(LogId("ABCDEFGHIJ"), "ABCDEFGH");
  EXPECT_EQ(LogId("short"), "short");
  EXPECT_EQ(LogId(""), "");
}

TEST(LogTextTest, AnIdsKindPrefixIsKeptAndNotCounted) {
  EXPECT_EQ(LogId("account:0123456789abcdef"), "account:01234567");
  EXPECT_EQ(LogId("relay:abcdefghijk"), "relay:abcdefgh");
  EXPECT_EQ(LogId("pp-node-1:abcdefghijk"), "pp-node-1:abcdefgh");
  EXPECT_EQ(LogId("12D3KooWQYhTNQdmr3ArTeUHRYzFg94BKyTkoWBDWez9kSCVe2Xo"), "12D3KooWQYhTNQdm");
  EXPECT_EQ(LogId("16Uiu2HAmPLe7Mzm8TsYUubgCAW1aJoeFScxrLj8ppHFivPo97bUZ"), "16Uiu2HAmPLe7Mzm");
  EXPECT_EQ(LogId("QmdyKbzCabcdefghijklmnop"), "QmdyKbzCab");
  EXPECT_EQ(LogId("account:01234567X"), LogId("account:01234567Y")) << "only 8 after the kind are kept";
  EXPECT_NE(LogId("account:0123456789"), LogId("account:1123456789")) << "apart in the first after the kind";
  EXPECT_EQ(LogId("account:"), "account:") << "a kind with nothing after it";
  EXPECT_EQ(LogId("12D3KooW"), "12D3KooW") << "a bare prefix is the id itself";
}

TEST(LogTextTest, TextThatIsNoKindWordCountsFromItsStart) {
  EXPECT_EQ(LogId("Account:0123456789"), "Account:") << "a kind word is lowercase";
  EXPECT_EQ(LogId("1kind:0123456789"), "1kind:01") << "a kind word starts with a letter";
  EXPECT_EQ(LogId("abcdefghijklmnopq:0123"), "abcdefgh") << "a kind word is at most 16 characters";
  EXPECT_EQ(LogId("a b:0123456789"), "a b:0123");
  EXPECT_EQ(LogId("Qx0123456789"), "Qx012345");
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
            "/ip4/203.0.113.x/tcp/4001/p2p/QmdyKbzCab");
  EXPECT_EQ(LogAddress("/ip4/192.168.1.2/udp/4001/quic-v1/p2p/12D3KooWAbcdefgh"),
            "/ip4/192.168.1.2/udp/4001/quic-v1/p2p/12D3KooWAbcdefgh");
  EXPECT_EQ(LogAddress("/ip6/2001:db8:85a3::1/tcp/4001"), "/ip6/2001:db8:85a3:x:x:x:x:x/tcp/4001");
  EXPECT_EQ(LogAddress("/dns4/alice.example.net/tcp/443/wss/p2p/QmAbcdefghijk"),
            "/dns4/unresolved/tcp/443/wss/p2p/QmAbcdefgh");
  EXPECT_EQ(LogAddress("/ip4/198.51.100.7/tcp/4001/p2p/QmRelay1234567/p2p-circuit/p2p/QmTarget1234567"),
            "/ip4/198.51.100.x/tcp/4001/p2p/QmRelay123/p2p-circuit/p2p/QmTarget12");
}

TEST(LogTextTest, APublishedMultiaddrIsWholeButItsIds) {
  EXPECT_EQ(LogAddress("/ip4/50.18.237.202/tcp/4001/p2p/QmdyKbzCabcdefghijklmnop", Published::kYes),
            "/ip4/50.18.237.202/tcp/4001/p2p/QmdyKbzCab");
  EXPECT_EQ(LogAddress("/dns4/relay.example.org/tcp/443/wss", Published::kYes), "/dns4/relay.example.org/tcp/443/wss");
  EXPECT_EQ(LogAddress("/ip4/50.18.237.202/x-new/7/p2p/QmdyKbzCabcdef", Published::kYes),
            "/ip4/50.18.237.202/x-new/7/p2p/QmdyKbzCab");
}

TEST(LogTextTest, AMultiaddrPartItDoesNotKnowEndsTheLine) {
  EXPECT_EQ(LogAddress("/ip4/203.0.113.57/x-new/secret/tcp/1"), "/ip4/203.0.113.x/...");
  EXPECT_EQ(LogAddress("/unix/home/alice/sock"), "/unix/...");
  EXPECT_EQ(LogAddress("/unix/run/node.sock", Published::kYes), "/unix/run/node.sock");
  EXPECT_EQ(LogAddress("/ip4/not-an-ip/tcp/1"), "/ip4/unresolved/tcp/1");
  EXPECT_EQ(LogAddress("/"), "/...");
  EXPECT_EQ(LogAddress("/ip4"), "/ip4");
}

TEST(LogTextTest, AUrlKeepsItsSchemeAndShortensItsAuthority) {
  EXPECT_EQ(LogAddress("https://relay.example.org"), "https://unresolved");
  EXPECT_EQ(LogAddress("https://relay.example.org:8443/api/relay/v1?token=abc"), "https://unresolved:8443/...");
  EXPECT_EQ(LogAddress("http://203.0.113.57:18518/status"), "http://203.0.113.x:18518/...");
  EXPECT_EQ(LogAddress("http://127.0.0.1:18518"), "http://127.0.0.1:18518");
  EXPECT_EQ(LogAddress("http://192.168.1.20:8080/"), "http://192.168.1.20:8080/...");
  EXPECT_EQ(LogAddress("https://[2001:db8:85a3::1]:443"), "https://[2001:db8:85a3:x:x:x:x:x]:443");
  EXPECT_EQ(LogAddress("https://[fe80::1%eth0]"), "https://[fe80::1%eth0]");
  EXPECT_EQ(LogAddress("https://[2001:db8:85a3::1]/x"), "https://[2001:db8:85a3:x:x:x:x:x]/...");
  EXPECT_EQ(LogAddress("https://[not-v6]:443"), "https://unresolved:443");
  EXPECT_EQ(LogAddress("wss://relay.example.org/ws"), "wss://unresolved/...");
  EXPECT_EQ(LogAddress("https://"), "https://");
}

TEST(LogTextTest, APublishedUrlKeepsItsAddressButNotItsUserPartOrQuery) {
  EXPECT_EQ(LogAddress("https://relay.example.org/api", Published::kYes), "https://relay.example.org/api");
  EXPECT_EQ(LogAddress("https://alice:secret@relay.example.org/api", Published::kYes), "https://relay.example.org/api");
  EXPECT_EQ(LogAddress("https://alice:secret@203.0.113.57:443/"), "https://203.0.113.x:443/...");
  EXPECT_EQ(LogAddress("https://relay.example.org/api?token=abc#part", Published::kYes),
            "https://relay.example.org/api?...");
  EXPECT_EQ(LogAddress("https://relay.example.org:8443#part", Published::kYes), "https://relay.example.org:8443");
  EXPECT_EQ(LogAddress("https://[2001:db8::1]:443/x", Published::kYes), "https://[2001:db8::1]:443/x");
}

TEST(LogTextTest, AUserPartCutShortIsNeverWritten) {
  // The password holds a '/': the authority reads `user:pa`, and the rest still holds the '@'.
  EXPECT_EQ(LogAddress("https://user:pa/ss@relay.example.org/x", Published::kYes), "https://unresolved/...");
  EXPECT_EQ(LogAddress("https://user:1234/ss@relay.example.org/x", Published::kYes), "https://unresolved/...");
  EXPECT_EQ(LogAddress("https://user:12?ss@relay.example.org", Published::kYes), "https://unresolved/...");
  EXPECT_EQ(LogAddress("https://user:pa/ss@relay.example.org/x"), "https://unresolved/...");
  // An authority that is no host and port is not written whole, whatever the caller says.
  EXPECT_EQ(LogAddress("https://user:pass/x", Published::kYes), "https://unresolved/...");
  EXPECT_EQ(LogAddress("https://host name/x", Published::kYes), "https://unresolved/...");
}

TEST(LogTextTest, TextThatOnlyLooksLikeAUrlIsNotOne) {
  EXPECT_EQ(LogAddress("1http://203.0.113.57"), "unresolved");
  EXPECT_EQ(LogAddress("://203.0.113.57"), "unresolved");
  EXPECT_EQ(LogAddress("relay.example.org:443"), "unresolved:443");
}

TEST(LogTextTest, AHostAndPortHeldApartGoByTheSameRules) {
  EXPECT_EQ(LogHostPort("203.0.113.57", 18518), "203.0.113.x:18518");
  EXPECT_EQ(LogHostPort("127.0.0.1", 18518), "127.0.0.1:18518");
  EXPECT_EQ(LogHostPort("0.0.0.0", 0), "0.0.0.0");
  EXPECT_EQ(LogHostPort("::1", 8080), "[::1]:8080");
  EXPECT_EQ(LogHostPort("[::1]", 8080), "[::1]:8080");
  EXPECT_EQ(LogHostPort("2001:db8:85a3::1", 443), "[2001:db8:85a3:x:x:x:x:x]:443");
  EXPECT_EQ(LogHostPort("localhost", 80), "unresolved:80");
  EXPECT_EQ(LogHostPort("relay.example.org", 443, Published::kYes), "relay.example.org:443");
  EXPECT_EQ(LogHostPort("", 0), "");
}

TEST(LogTextTest, OutsideTextIsOneLine) {
  EXPECT_EQ(LogOutsideText("quota exceeded"), "quota exceeded");
  EXPECT_EQ(LogOutsideText("line one\nline two\r\n\tx"), "line one line two   x");
  EXPECT_EQ(LogOutsideText(std::string("a\0b\x1b[31mc\x7f", 10)), "a b [31mc ");
  EXPECT_EQ(LogOutsideText(""), "");
}

TEST(LogTextTest, OutsideTextLosesItsBidiAndSeparatorMarks) {
  // U+202E, U+2066, U+2028, U+200F, U+061C, as UTF-8 bytes.
  EXPECT_EQ(LogOutsideText("ab\xe2\x80\xae"
                           "cd\xe2\x81\xa6"
                           "e\xe2\x80\xa8"
                           "f\xe2\x80\x8f"
                           "g\xd8\x9c"
                           "h"),
            "ab cd e f g h");
  // U+0085, a C1 line break, after U+00C2, an ordinary letter.
  EXPECT_EQ(LogOutsideText("\xc3\x82\xc2\x85x"), "\xc3\x82 x");
  // Letters and an emoji stay as they are.
  const std::string kept = "caf\xc3\xa9 \xe4\xb8\xad\xe6\x96\x87 \xf0\x9f\x98\x80";
  EXPECT_EQ(LogOutsideText(kept), kept);
}

TEST(LogTextTest, OutsideTextThatIsNoUtf8ReadsAQuestionMark) {
  EXPECT_EQ(LogOutsideText("a\xff\xfe"
                           "b"),
            "a??b");
  EXPECT_EQ(LogOutsideText("\xc0\xafx"), "??x");      // overlong '/'
  EXPECT_EQ(LogOutsideText("\xed\xa0\x80x"), "???x"); // a surrogate
  EXPECT_EQ(LogOutsideText("\xe4\xb8"), "??");        // cut short
}

TEST(LogTextTest, OutsideTextIsCutBetweenCharacters) {
  EXPECT_EQ(LogOutsideText(std::string(300, 'x')), std::string(240, 'x') + "...");
  EXPECT_EQ(LogOutsideText("abcdef", 4), "abcd...");
  EXPECT_EQ(LogOutsideText("abcd", 4), "abcd");
  EXPECT_EQ(LogOutsideText("ab\xe4\xb8\xad", 4), "ab..."); // the 3-byte character does not fit whole
  EXPECT_EQ(LogOutsideText("x", 0), "...");
}

TEST(LogTextTest, AnAddressIsWrittenInPrintableAsciiOnly) {
  // A line break or a raw byte, wherever it sits and whatever the caller says, reads '?': no address forges a line.
  EXPECT_EQ(LogAddress("https://relay.example.org/a\nb", Published::kYes), "https://relay.example.org/a?b");
  EXPECT_EQ(LogAddress("https://relay.example.org/caf\xc3\xa9", Published::kYes), "https://relay.example.org/caf??");
  EXPECT_EQ(LogAddress("relay.example.org:443\r\nINFO forged", Published::kYes), "relay.example.org:443??INFO?forged");
  EXPECT_EQ(LogAddress("/ip4/203.0.113.57/tcp/1\n2"), "/ip4/203.0.113.x/tcp/1?2");
  EXPECT_EQ(LogAddress("fe80::1%eth0\nX"), "fe80::1%eth0?X");
  EXPECT_EQ(LogHostPort("relay.example.org\n", 443, Published::kYes), "relay.example.org?:443");
}

} // namespace
