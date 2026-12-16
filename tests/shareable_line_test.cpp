// The shareable line's format, pinned byte for byte: these lines are written to files a user may send, and their
// readers parse them. A change here is a format change.
#include "common/Diag.h"
#include "common/Metrics.h"
#include "common/ShareableLine.h"
#include "internal/SipHash.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pp::logging {
namespace {

// What leaves the device cannot be free text: no runtime string goes in as a value or a key.
template <class T>
concept TakesAsValue = requires(ShareableLine& line, T value) { line.Add("key", value); };
template <class T>
concept TakesAsKey = requires(ShareableLine& line, T key) { line.Add(key, 1); };
static_assert(!TakesAsValue<std::string>);
static_assert(!TakesAsValue<std::string_view>);
static_assert(!TakesAsKey<std::string>);
static_assert(TakesAsValue<int> && TakesAsValue<bool> && TakesAsValue<ShareWord>);

TEST(ShareableLineTest, WritesEventThenKeyValuePairs) {
  const std::string text = DiagLine("relay.http_failed")
                               .Add("action", "send")
                               .Add("status", 503)
                               .Add("big", uint64_t{18446744073709551615u})
                               .Add("neg", int64_t{-7})
                               .Add("ok", false)
                               .Add("on", true)
                               .Add("rate", 2.25)
                               .Add("load", 0.06F)
                               .Add("waited", std::chrono::seconds(2))
                               .Add("took", std::chrono::microseconds(1999))
                               .str();
  EXPECT_EQ(text,
            "event=relay.http_failed action=send status=503 big=18446744073709551615 neg=-7 ok=0 on=1 rate=2.2 "
            "load=0.1 waited=2000 took=1");
}

constexpr ShareWord kRoutes[] = {"server", "local"};

TEST(ShareableLineTest, PickKeepsOnlyTheListedWords) {
  EXPECT_EQ(MetricsLine("ai.turn").Pick("route", "local", kRoutes).str(), "event=ai.turn route=local");
  EXPECT_EQ(MetricsLine("ai.turn").Pick("route", "Alice's phone", kRoutes).str(), "event=ai.turn route=other");
  EXPECT_EQ(MetricsLine("ai.turn").Pick("route", "", kRoutes).str(), "event=ai.turn route=-");
}

TEST(ShareableLineTest, RefJoinsOneRunWithoutShowingTheId) {
  const std::string id = "account:Q2xhcmEgaXMgbm90IGEgcmVhbCBhY2NvdW50IGlkIGF0IGFsbA";
  const std::string ref = ShareableRef(id);
  ASSERT_EQ(ref.size(), 8u);
  EXPECT_EQ(ref.find_first_not_of("0123456789abcdef"), std::string::npos);
  EXPECT_EQ(ShareableRef(id), ref) << "the same id gives the same ref within a run";
  EXPECT_EQ(ShareableRef(id.substr(8)), ref) << "with or without its scheme";
  EXPECT_EQ(ShareableRef("peer:abc"), ShareableRef("abc"));
  EXPECT_NE(ShareableRef("account:someone-else"), ref);
  const std::string text = DiagLine("x").Ref("peer", id).str();
  EXPECT_EQ(text, "event=x peer=" + ref);
  EXPECT_EQ(text.find("Q2xh"), std::string::npos);
  EXPECT_EQ(DiagLine("x").Ref("peer", "").str(), "event=x peer=-");
  EXPECT_EQ(DiagLine("x").Ref("peer", "call:").str(), "event=x peer=-");
}

// The keyed hash behind Ref, against the reference vectors of the SipHash paper (key 00 01 … 0f, message
// 00 01 … of each length; the paper's appendix and its vectors.h).
TEST(ShareableLineTest, RefHashIsSipHash24) {
  std::array<uint8_t, 16> key{};
  std::array<uint8_t, 64> message{};
  for (uint8_t i = 0; i < 64; ++i) {
    message[i] = i;
    if (i < 16) {
      key[i] = i;
    }
  }
  const auto hex = [&](std::size_t size) {
    const std::array<uint8_t, 8> out = internal::SipHash24(key, message.data(), size);
    std::string text;
    char byte[3];
    for (const uint8_t b : out) {
      std::snprintf(byte, sizeof(byte), "%02x", b);
      text += byte;
    }
    return text;
  };
  EXPECT_EQ(hex(0), "310e0edd47db6f72");
  EXPECT_EQ(hex(1), "fd67dc93c539f874");
  EXPECT_EQ(hex(2), "5a4fa9d909806c0d");
  EXPECT_EQ(hex(7), "37d1018bf50002ab");
  EXPECT_EQ(hex(8), "6224939a79f5f593");
  EXPECT_EQ(hex(15), "e545be4961ca29a1");
  EXPECT_EQ(hex(63), "724506eb4c328a95");
}

TEST(ShareableLineTest, CallKeepsEightHexOfARandomCallIdOnly) {
  EXPECT_EQ(DiagLine("x").RandomId("call", "call:0123456789abcdef0123456789abcdef").str(), "event=x call=01234567");
  EXPECT_EQ(DiagLine("x").RandomId("call", "alice@example.com").str(), "event=x call=?");
  EXPECT_EQ(DiagLine("x").RandomId("call", "").str(), "event=x call=-");
  EXPECT_EQ(ShortRandomId("call:89abcdef01234567"), "89abcdef");
  EXPECT_EQ(ShortRandomId("abc"), "abc");
}

TEST(ShareableLineTest, FailWritesCategoryAndCodeNeverTheMessage) {
  const Error error = Error::Make(3, 17, "relay said: alice@example.com is unknown");
  EXPECT_EQ(DiagLine("x").Fail("error", error).str(), "event=x error=3.17");
}

TEST(ShareableLineTest, EachLineWritesOnItsOwnChannel) {
  struct Capture : Handler {
    void emit(Level, const std::string& name, const std::string& message) override {
      lines.emplace_back(name, message);
    }
    std::vector<std::pair<std::string, std::string>> lines;
  };
  auto capture = std::make_shared<Capture>();
  DiagLog().addHandler(capture);
  MetricsLog().addHandler(capture);
  DiagLine("unlock.done").Add("unlocked", true).Emit();
  MetricsLine("ui.frame").Add("ms", 16).Emit();
  ASSERT_GE(capture->lines.size(), 2u);
  const auto& diag = capture->lines[capture->lines.size() - 2];
  const auto& metrics = capture->lines.back();
  EXPECT_EQ(diag.first, "Diag");
  EXPECT_NE(diag.second.find("event=unlock.done unlocked=1"), std::string::npos);
  EXPECT_EQ(metrics.first, "Metrics");
  EXPECT_NE(metrics.second.find("event=ui.frame ms=16"), std::string::npos);
}

} // namespace
} // namespace pp::logging
