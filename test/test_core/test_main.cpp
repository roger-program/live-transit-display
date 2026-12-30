#include "badge_contrast.h"
#include "brightness.h"
#include "brightness_configuration.h"
#include "brightness_preview.h"
#include "device_identity.h"
#include "feed_request.h"
#include "fixture.h"
#include "operator_symbols.h"
#include "regular_font.h"
#include "renderer.h"
#include <ArduinoJson.h>
#include <unity.h>

using namespace transit;
void setUp() {}
void tearDown() {}
namespace {
Feed fixture() {
  Feed feed;
  TEST_ASSERT_TRUE(parseFeed(FixtureJson, feed) == ParseResult::Ok);
  return feed;
}
Snapshot sample() {
  Snapshot snapshot;
  snapshot.feed = fixture();
  snapshot.hasFeed = true;
  snapshot.receivedAtMs = 1000;
  return snapshot;
}
std::string edited(void (*edit)(JsonDocument &)) {
  DynamicJsonDocument doc(128 * 1024);
  deserializeJson(doc, FixtureJson);
  edit(doc);
  std::string out;
  serializeJson(doc, out);
  return out;
}
void protocol_fixture() {
  const auto feed = fixture();
  TEST_ASSERT_EQUAL_INT64(1791030107985LL, feed.generatedAt);
  TEST_ASSERT_EQUAL(2, feed.stops.size());
  TEST_ASSERT_EQUAL_STRING("6660122", feed.stops[0].id.c_str());
  TEST_ASSERT_EQUAL(4, feed.stops[0].groups.size());
  TEST_ASSERT_EQUAL_INT64(1791030248000LL, feed.stops[0].groups[0].arrivals[0].arrivalAt);
}
void forward_compatibility() {
  Feed feed;
  auto json = edited([](JsonDocument &doc) {
    doc["extra"] = 2;
    doc["stops"][0]["mode"] = "new-provider";
    doc["stops"][0]["stop"] = "opaque:001A";
    doc["stops"][0]["status"] = "future-status";
    doc["stops"][0]["future"] = true;
    doc["stops"][0]["groups"][0]["extra"] = true;
    doc["stops"][0]["groups"][0]["arrivals"][0]["debug"]["anything"] = 1;
  });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Ok);
  TEST_ASSERT_TRUE(feed.stops[0].status == StopStatus::Unavailable);
  Snapshot snapshot{feed, true, 1000, RequestError::None};
  auto view = viewAt(snapshot, feed.generatedAt, 1000, true);
  TEST_ASSERT_EQUAL(0, view.stops[0].groups.size());
  TEST_ASSERT_EQUAL(2, view.stops[1].groups.size());
  TEST_ASSERT_EQUAL_STRING("opaque:001A", view.stops[0].id.c_str());
}
void legacy_fields() {
  Feed feed;
  auto json = edited([](JsonDocument &doc) {
    doc["stops"][0].remove("realtimeStatus");
    doc["stops"][0]["name"] = nullptr;
    doc["stops"][0]["groups"][0]["arrivals"][0].remove("provenance");
  });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Ok);
  TEST_ASSERT_FALSE(feed.stops[0].nameKnown);
  TEST_ASSERT_TRUE(feed.stops[0].groups[0].arrivals[0].provenance == Provenance::Unknown);
}
void reject_versions_transactionally() {
  auto feed = fixture();
  const auto before = feed.generatedAt;
  TEST_ASSERT_TRUE(parseFeed("{\"version\":2}", feed) == ParseResult::UnsupportedVersion);
  TEST_ASSERT_TRUE(parseFeed("[]", feed) == ParseResult::Invalid);
  TEST_ASSERT_TRUE(parseFeed("broken", feed) == ParseResult::Invalid);
  TEST_ASSERT_TRUE(parseFeed(std::string(FixtureJson) + " trailing", feed) == ParseResult::Invalid);
  TEST_ASSERT_TRUE(parseFeed(std::string(FixtureJson) + "\n\t ", feed) == ParseResult::Ok);
  TEST_ASSERT_EQUAL_INT64(before, feed.generatedAt);
}
void reject_bad_fields() {
  Feed feed;
  auto json = edited([](JsonDocument &d) {
    d["stops"][0]["groups"][0]["arrivals"][0]["arrivalAt"] = "1791030248000";
  });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Invalid);
  json = edited(
      [](JsonDocument &d) { d["stops"][0]["groups"][0]["arrivals"][0]["provenance"] = "assumed"; });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Invalid);
  json = edited([](JsonDocument &d) { d["stops"][0]["groups"][0]["lineColor"] = "#fff"; });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Invalid);
  json = edited([](JsonDocument &d) { d["stops"][0].remove("name"); });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Invalid);
  json =
      edited([](JsonDocument &d) { d["stops"][0]["groups"][0]["arrivals"][1]["arrivalAt"] = 1; });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Invalid);
  json = edited([](JsonDocument &d) { d["generatedAt"] = 9007199254740992.0; });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Invalid);
  json = edited([](JsonDocument &d) { d["generatedAt"] = 1.5; });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Invalid);
}
void bounded_resources() {
  Feed feed;
  TEST_ASSERT_TRUE(parseFeed(std::string(MaxBodyBytes + 1, ' '), feed) ==
                   ParseResult::ResourceLimit);
  auto json =
      edited([](JsonDocument &d) { d["stops"][0]["name"] = std::string(MaxStringBytes + 1, 'a'); });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Invalid);
  json = edited([](JsonDocument &d) {
    auto stops = d["stops"].as<JsonArray>();
    for (unsigned i = 0; i < 21; ++i)
      stops.add(stops[0]);
  });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::ResourceLimit);
}
void preserve_identifiers_and_color() {
  Feed feed;
  auto json = edited([](JsonDocument &d) {
    d["stops"][0]["groups"][0]["lineColor"] = "#Ab12ef";
    d["stops"][0]["groups"][0]["arrivals"][0]["sourceIdentifier"]["kind"] = "vehicle";
    d["stops"][0]["groups"][0]["arrivals"][0]["sourceIdentifier"]["id"] = "001-A";
  });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Ok);
  TEST_ASSERT_EQUAL_STRING("#Ab12ef", feed.stops[0].groups[0].lineColor.c_str());
  TEST_ASSERT_EQUAL_STRING("001-A", feed.stops[0].groups[0].arrivals[0].identifier.c_str());
}
void countdown_boundaries() {
  Arrival a{100000, Provenance::Realtime, {}, {}};
  TEST_ASSERT_EQUAL_STRING("1'", countdown(a, 40000).c_str());
  TEST_ASSERT_EQUAL_STRING("0'", countdown(a, 40001).c_str());
  TEST_ASSERT_EQUAL_STRING("0'", countdown(a, 99999).c_str());
  TEST_ASSERT_TRUE(countdown(a, 100000).empty());
  a.provenance = Provenance::Scheduled;
  TEST_ASSERT_EQUAL_STRING("S1'", countdown(a, 40000).c_str());
  a.provenance = Provenance::Unknown;
  TEST_ASSERT_EQUAL_STRING("?0'", countdown(a, 99999).c_str());
  a.provenance = Provenance::Realtime;
  a.arrivalAt = 119LL * 60000;
  TEST_ASSERT_EQUAL_STRING("119'", countdown(a, 0).c_str());
  a.arrivalAt += 59999;
  TEST_ASSERT_EQUAL_STRING("119'", countdown(a, 0).c_str());
  a.arrivalAt = 120LL * 60000;
  TEST_ASSERT_EQUAL_STRING(CountdownPlaceholder, countdown(a, 0).c_str());
  a.provenance = Provenance::Scheduled;
  TEST_ASSERT_EQUAL_STRING(CountdownPlaceholder, countdown(a, 0).c_str());
  a.provenance = Provenance::Unknown;
  TEST_ASSERT_EQUAL_STRING(CountdownPlaceholder, countdown(a, 0).c_str());
}
void freshness_boundary_and_monotonic_guard() {
  auto snapshot = sample();
  const auto n = snapshot.feed.generatedAt;
  TEST_ASSERT_TRUE(viewAt(snapshot, n + 119999, 120999, true).stops[0].status == StopStatus::Ok);
  auto stale = viewAt(snapshot, n + 120000, 121000, true);
  TEST_ASSERT_TRUE(stale.stops[0].status == StopStatus::Stale);
  TEST_ASSERT_EQUAL(0, stale.stops[0].groups.size());
  TEST_ASSERT_TRUE(viewAt(snapshot, n, 121000, true).stops[0].status == StopStatus::Stale);
  TEST_ASSERT_TRUE(viewAt(snapshot, n, 999, true).stops[0].status == StopStatus::Stale);
}
void clock_and_request_errors_suppress_arrivals() {
  auto snapshot = sample();
  TEST_ASSERT_EQUAL_STRING("CLOCK", viewAt(snapshot, 0, 1000, false).message.c_str());
  TEST_ASSERT_EQUAL_STRING(
      "CLOCK", viewAt(snapshot, snapshot.feed.generatedAt - 5001, 1000, true).message.c_str());
  for (auto error : {RequestError::Network, RequestError::Auth, RequestError::RateLimited,
                     RequestError::InvalidFeed}) {
    snapshot.error = error;
    auto view = viewAt(snapshot, snapshot.feed.generatedAt, 5000, true);
    TEST_ASSERT_TRUE(view.stops.empty());
    TEST_ASSERT_EQUAL_STRING(requestMessage(error), view.message.c_str());
  }
}
void partial_scheduled_and_expiry() {
  Feed feed;
  TEST_ASSERT_TRUE(parseFeed(StatesJson, feed) == ParseResult::Ok);
  Snapshot snapshot{feed, true, 1000, RequestError::None};
  auto view = viewAt(snapshot, feed.generatedAt, 1000, true);
  TEST_ASSERT_TRUE(view.stops[2].status == StopStatus::Partial);
  TEST_ASSERT_EQUAL_STRING(
      "S0'", countdown(view.stops[3].groups[0].arrivals[0], feed.generatedAt).c_str());
  TEST_ASSERT_EQUAL(0, view.stops[7].groups.size());
  TEST_ASSERT_EQUAL(0, view.stops[8].groups.size());
  snapshot.feed.stops[3].groups[0].arrivals.resize(1);
  auto expired = viewAt(snapshot, feed.generatedAt + 59000, 60000, true);
  TEST_ASSERT_TRUE(expired.stops[3].status == StopStatus::Unavailable);
  TEST_ASSERT_TRUE(expired.stops[2].status == StopStatus::Partial);
  TEST_ASSERT_EQUAL(1, expired.stops[2].groups[0].arrivals.size());
}
void expiry_is_local_and_does_not_mutate_feed() {
  auto snapshot = sample();
  auto &arrivals = snapshot.feed.stops[0].groups[0].arrivals;
  arrivals[0].arrivalAt = snapshot.feed.generatedAt;
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  TEST_ASSERT_EQUAL(1, view.stops[0].groups[0].arrivals.size());
  TEST_ASSERT_EQUAL(2, arrivals.size());
}
void request_path_and_credentials() {
  TEST_ASSERT_EQUAL_STRING("/v1/device/feed", DeviceFeedPath);
  TEST_ASSERT_TRUE(validOrigin("https://feed.example:443"));
  for (const auto &origin : {"http://example", "https://user@host", "https://host?a=1",
                             "https://host/", "https://host\n"})
    TEST_ASSERT_FALSE(validOrigin(origin));
  TEST_ASSERT_TRUE(validBearer("synthetic.token+abc/="));
  TEST_ASSERT_FALSE(validBearer(""));
  TEST_ASSERT_FALSE(validBearer("a\r\nInjected: header"));
  TEST_ASSERT_FALSE(validBearer("a=b"));
}
void http_failures_and_backoff() {
  TEST_ASSERT_TRUE(readResponse(401, FixtureJson, "").error == RequestError::Auth);
  TEST_ASSERT_TRUE(readResponse(403, "ignored error body", "").error == RequestError::Auth);
  TEST_ASSERT_EQUAL(60000, readResponse(429, "{}", "30").retryMs);
  TEST_ASSERT_EQUAL(90000, readResponse(429, "{}", "90").retryMs);
  TEST_ASSERT_EQUAL(3600000, readResponse(503, "{}", "99999999").retryMs);
  TEST_ASSERT_TRUE(readResponse(302, FixtureJson, "").error == RequestError::Http);
  TEST_ASSERT_TRUE(readResponse(204, "", "").error == RequestError::InvalidFeed);
  TEST_ASSERT_TRUE(readResponse(200, FixtureJson, "").error == RequestError::None);
}
void personalized_feed_states() {
  const auto response = readResponse(200, FixtureJson, "");
  TEST_ASSERT_TRUE(response.error == RequestError::None);
  const auto original = fixture();
  TEST_ASSERT_EQUAL(original.stops.size(), response.feed.stops.size());
  for (size_t i = 0; i < original.stops.size(); ++i)
    TEST_ASSERT_EQUAL_STRING(original.stops[i].id.c_str(), response.feed.stops[i].id.c_str());
  const auto empty = readResponse(200, R"({"version":1,"generatedAt":1000,"stops":[]})", "");
  TEST_ASSERT_TRUE(empty.error == RequestError::None);
  Snapshot snapshot = sample();
  Snapshot unconfigured;
  const auto missing = readResponse(409, "ignored", "");
  TEST_ASSERT_TRUE(missing.error == RequestError::Configuration);
  TEST_ASSERT_EQUAL(300000, missing.retryMs);
  unconfigured.error = missing.error;
  applySnapshot(snapshot, std::move(unconfigured));
  TEST_ASSERT_TRUE(snapshot.hasFeed);
  TEST_ASSERT_EQUAL_STRING("ADD STOPS", viewAt(snapshot, 1000, 1000, true).message.c_str());
  Snapshot cleared;
  cleared.hasFeed = true;
  cleared.feed = empty.feed;
  cleared.receivedAtMs = 1000;
  applySnapshot(snapshot, std::move(cleared));
  TEST_ASSERT_TRUE(snapshot.feed.stops.empty());
  TEST_ASSERT_EQUAL_STRING("ADD STOPS", viewAt(snapshot, 1000, 1000, true).message.c_str());
  TEST_ASSERT_EQUAL(300000, readResponse(401, "ignored", "").retryMs);
}
void persistent_identity_validation() {
  const std::string token = "dev1_" + std::string(64, 'a');
  const std::string valid =
      "{\"deviceId\":\"12345678-1234-1234-1234-123456789abc\",\"token\":\"" + token + "\"}";
  DeviceIdentity identity;
  TEST_ASSERT_TRUE(parseDeviceIdentity(valid, identity));
  TEST_ASSERT_EQUAL_STRING(token.c_str(), identity.token.c_str());
  for (const auto &bad : {std::string("{}"), std::string("null"), std::string(257, 'x'),
                          std::string("{\"deviceId\":\"bad\",\"token\":\"bad\"}")}) {
    TEST_ASSERT_FALSE(parseDeviceIdentity(bad, identity));
    TEST_ASSERT_EQUAL_STRING(token.c_str(), identity.token.c_str());
  }
  auto bad = valid;
  bad.replace(bad.find("dev1_"), 5, "oops_");
  TEST_ASSERT_FALSE(parseDeviceIdentity(bad, identity));
}
void pagination_capacity_and_order() {
  auto snapshot = sample();
  const auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  const auto small = pagesFor(view, 32);
  const auto large = pagesFor(view, 64);
  TEST_ASSERT_EQUAL(6, small.size());
  TEST_ASSERT_EQUAL(3, large.size());
  TEST_ASSERT_EQUAL(0, small[3].stopIndex);
  TEST_ASSERT_EQUAL(1, small[4].stopIndex);
  TEST_ASSERT_EQUAL(3, small[3].groupStart);
  TEST_ASSERT_EQUAL(2, large[1].groupCount);
  TEST_ASSERT_EQUAL(4, small[0].servicePages);
}
void label_reveal_and_utf8() {
  TEST_ASSERT_EQUAL_STRING("ESTACIO GRACIA ?", pixelText("Estació Gràcia 🚆").c_str());
  TEST_ASSERT_EQUAL_STRING("ESTACIO", pixelText("Estacio\xcc\x81").c_str());
  TEST_ASSERT_EQUAL(0, overflowOffset(80, 60, 700));
  TEST_ASSERT_EQUAL(20, overflowOffset(80, 60, 1300));
  TEST_ASSERT_EQUAL(20, overflowOffset(80, 60, 2000));
  TEST_ASSERT_EQUAL(0, overflowOffset(80, 60, 2600));
  TEST_ASSERT_EQUAL(0, overflowOffset(40, 60, 1500));
}
uint64_t pixelsHash(const Framebuffer &frame) {
  uint64_t hash = 14695981039346656037ULL;
  for (int y = 0; y < frame.height(); ++y)
    for (int x = 0; x < frame.width(); ++x) {
      hash ^= frame.pixel(x, y);
      hash *= 1099511628211ULL;
    }
  return hash;
}
void raster_determinism_and_paging() {
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  ArrivalRenderer renderer;
  Framebuffer a(64, 32), b(64, 32);
  renderer.render(a, view, snapshot.feed.generatedAt, 0);
  renderer.render(b, view, snapshot.feed.generatedAt, 0);
  TEST_ASSERT_EQUAL_UINT64(pixelsHash(a), pixelsHash(b));
  const auto initial = pixelsHash(a);
  renderer.render(b, view, snapshot.feed.generatedAt, 3300);
  TEST_ASSERT_NOT_EQUAL(initial, pixelsHash(b));
  for (int x = 0; x < 64; ++x) {
    TEST_ASSERT_EQUAL(0, a.pixel(x, 0));
    TEST_ASSERT_EQUAL(0, a.pixel(x, 31));
  }
  renderer.render(b, view, snapshot.feed.generatedAt, 3150);
  for (int y = 0; y < 10; ++y)
    for (int x = 0; x < 64; ++x)
      TEST_ASSERT_EQUAL(a.pixel(x, y), b.pixel(x, y));
  renderer.render(b, view, snapshot.feed.generatedAt, 3 * 3300 + 1500);
  TEST_ASSERT_NOT_EQUAL(initial, pixelsHash(b));
  renderer.render(b, view, snapshot.feed.generatedAt, 6 * 3300);
  TEST_ASSERT_EQUAL_UINT64(initial, pixelsHash(b));
}
void diagnostics_and_clipping() {
  Framebuffer frame(64, 32);
  TEST_ASSERT_EQUAL(4, renderDiagnostic(frame, Diagnostic::Red, 0));
  TEST_ASSERT_EQUAL_HEX32(0xff0000, frame.pixel(63, 31));
  renderDiagnostic(frame, Diagnostic::Green, 0);
  TEST_ASSERT_EQUAL_HEX32(0x00ff00, frame.pixel(0, 0));
  renderDiagnostic(frame, Diagnostic::Blue, 0);
  TEST_ASSERT_EQUAL_HEX32(0x0000ff, frame.pixel(0, 0));
  renderDiagnostic(frame, Diagnostic::Rows, 200);
  TEST_ASSERT_EQUAL_HEX32(0xffffff, frame.pixel(63, 1));
  renderDiagnostic(frame, Diagnostic::Columns, 200);
  TEST_ASSERT_EQUAL_HEX32(0xffffff, frame.pixel(1, 31));
  for (unsigned i = 0; i < 4; ++i)
    TEST_ASSERT_EQUAL(8 << i, renderDiagnostic(frame, Diagnostic::Brightness, i * 2000));
  frame.pixel(-1, 0, 0xffffff);
  frame.pixel(64, 32, 0xffffff);
  TEST_ASSERT_EQUAL(0, frame.pixel(-1, 0));
  TEST_ASSERT_EQUAL(0, frame.pixel(64, 32));
}
void fixture_line_colors() {
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  ArrivalRenderer renderer;
  Framebuffer frame(64, 32);
  constexpr Color expected[] = {0xce1126, 0xce1126, 0x1eb53a, 0x1eb53a, 0xc62a0f, 0x2d4191};
  for (size_t page = 0; page < 6; ++page) {
    renderer.render(frame, view, snapshot.feed.generatedAt, page * PageDurationMs);
    TEST_ASSERT_EQUAL_HEX32(expected[page], frame.pixel(1, 11));
  }
  TEST_ASSERT_EQUAL_STRING("#C62A0F", snapshot.feed.stops[1].groups[0].lineColor.c_str());
  TEST_ASSERT_EQUAL_STRING("#FFFFFF", view.stops[1].groups[0].lineTextColor.c_str());
}
void explicit_color_precedes_fallback() {
  auto snapshot = sample();
  const auto json = edited([](JsonDocument &doc) {
    doc["stops"][0]["mode"] = "future-mode";
    doc["stops"][0]["groups"][0]["lineColor"] = "#Ab12ef";
    doc["stops"][1]["groups"][0]["lineColor"] = "#000000";
  });
  TEST_ASSERT_TRUE(parseFeed(json, snapshot.feed) == ParseResult::Ok);
  const auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  ArrivalRenderer renderer;
  Framebuffer frame(64, 32);
  renderer.render(frame, view, snapshot.feed.generatedAt, 0);
  TEST_ASSERT_EQUAL_HEX32(0xab12ef, frame.pixel(1, 11));
  renderer.render(frame, view, snapshot.feed.generatedAt, 4 * PageDurationMs);
  TEST_ASSERT_EQUAL_HEX32(0x000000, frame.pixel(1, 11));
}
void missing_color_stays_neutral() {
  auto snapshot = sample();
  const auto json = edited([](JsonDocument &doc) {
    doc["stops"][0]["groups"][0].remove("lineColor");
    doc["stops"][1]["mode"] = "future-mode";
    doc["stops"][1]["groups"][0].remove("lineColor");
  });
  TEST_ASSERT_TRUE(parseFeed(json, snapshot.feed) == ParseResult::Ok);
  const auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  ArrivalRenderer renderer;
  Framebuffer frame(64, 32);
  renderer.render(frame, view, snapshot.feed.generatedAt, 0);
  TEST_ASSERT_EQUAL_HEX32(0x777777, frame.pixel(1, 11));
  renderer.render(frame, view, snapshot.feed.generatedAt, 4 * PageDurationMs);
  TEST_ASSERT_EQUAL_HEX32(0x777777, frame.pixel(1, 11));
  TEST_ASSERT_EQUAL_HEX32(0x777777, frame.pixel(1, 1));
}
void framebuffer_preserves_rgb() {
  Framebuffer frame(64, 32);
  frame.clear(0x123456);
  frame.pixel(2, 3, 0xab12ef);
  frame.rect(4, 5, 2, 2, 0x42ac52);
  TEST_ASSERT_EQUAL_HEX32(0x123456, frame.pixel(63, 31));
  TEST_ASSERT_EQUAL_HEX32(0xab12ef, frame.pixel(2, 3));
  TEST_ASSERT_EQUAL_HEX32(0x42ac52, frame.pixel(5, 6));
  TEST_ASSERT_EQUAL_HEX32(0x123456, frame.pixel(3, 5));
}
void badge_contrast_pairs() {
  Framebuffer frame(64, 32);
  constexpr Color backgrounds[] = {0xce1126, 0x93248f, 0x1eb53a, 0xf7a30e,
                                   0x005a97, 0xfb712b, 0x00a6d6, 0x89b94c};
  TEST_ASSERT_EQUAL(8, badgecontrast::Count);
  for (unsigned index = 0; index < badgecontrast::Count; ++index) {
    for (bool swapped : {false, true}) {
      badgecontrast::render(frame, index, swapped);
      unsigned glyphPixels = 0;
      for (int y = 10; y < 21; ++y)
        for (int dx = 0; dx < 29; ++dx) {
          const auto left = frame.pixel(1 + dx, y);
          const auto right = frame.pixel(34 + dx, y);
          if (left == backgrounds[index]) {
            TEST_ASSERT_EQUAL_HEX32(backgrounds[index], right);
          } else {
            TEST_ASSERT_EQUAL_HEX32(swapped ? 0xffffff : 0, left);
            TEST_ASSERT_EQUAL_HEX32(swapped ? 0 : 0xffffff, right);
            ++glyphPixels;
          }
        }
      TEST_ASSERT_TRUE(glyphPixels > 0);
      TEST_ASSERT_EQUAL_HEX32(backgrounds[index], frame.pixel(1, 10));
      for (int y = 0; y < 32; ++y) {
        TEST_ASSERT_EQUAL(0, frame.pixel(0, y));
        TEST_ASSERT_EQUAL(0, frame.pixel(63, y));
      }
    }
  }
}
void badge_typography_comparisons() {
  using namespace badgecontrast;
  Framebuffer frame(64, 32), regular(64, 32);
  constexpr Comparison pairs[] = {Comparison::BlackWhite, Comparison::BlackBold,
                                  Comparison::WhiteBold};
  constexpr Face expected[][2] = {{Face::BlackRegular, Face::WhiteRegular},
                                  {Face::BlackRegular, Face::WhiteBold},
                                  {Face::WhiteRegular, Face::WhiteBold}};
  for (unsigned index = 0; index < Count; ++index) {
    for (unsigned pair = 0; pair < 3; ++pair) {
      render(regular, index);
      for (bool swapped : {false, true}) {
        render(frame, index, swapped, pairs[pair]);
        for (int side = 0; side < 2; ++side) {
          const Face face = expected[pair][swapped ? 1 - side : side];
          TEST_ASSERT_TRUE(faceFor(pairs[pair], side, swapped) == face);
          const int x = side ? 34 : 1;
          unsigned inkPixels = 0, regularPixels = 0;
          for (int y = 10; y < 21; ++y)
            for (int dx = 0; dx < 29; ++dx) {
              const auto pixel = frame.pixel(x + dx, y);
              const bool regularInk = regular.pixel(34 + dx, y) == 0xffffff;
              if (regularInk)
                ++regularPixels;
              if (face != Face::WhiteBold)
                TEST_ASSERT_EQUAL_HEX32(regularInk ? (face == Face::BlackRegular ? 0 : 0xffffff)
                                                   : Samples[index].background,
                                        pixel);
              TEST_ASSERT_TRUE(pixel == Samples[index].background ||
                               pixel == (face == Face::BlackRegular ? 0 : 0xffffff));
              if (pixel != Samples[index].background)
                ++inkPixels;
            }
          TEST_ASSERT_TRUE(inkPixels > 0);
          if (face == Face::WhiteBold) {
            TEST_ASSERT_TRUE(inkPixels > regularPixels);
            TEST_ASSERT_TRUE(boldWidth(Samples[index].label) <= 29);
          }
          for (int dx = 0; dx < 29; ++dx) {
            TEST_ASSERT_EQUAL_HEX32(Samples[index].background, frame.pixel(x + dx, 10));
            TEST_ASSERT_EQUAL_HEX32(Samples[index].background, frame.pixel(x + dx, 20));
          }
        }
        for (int y = 0; y < 32; ++y) {
          TEST_ASSERT_EQUAL(0, frame.pixel(0, y));
          TEST_ASSERT_EQUAL(0, frame.pixel(63, y));
          if (y >= 10 && y < 21)
            TEST_ASSERT_EQUAL(0, frame.pixel(31, y));
        }
      }
    }
  }
  // The bold zero retains a two-pixel-wide open counter rather than filling it in.
  frame.clear(0xfb712b);
  drawBold(frame, "0", 1, 12);
  for (int y = 13; y <= 17; ++y) {
    TEST_ASSERT_EQUAL_HEX32(0xfb712b, frame.pixel(3, y));
    TEST_ASSERT_EQUAL_HEX32(0xfb712b, frame.pixel(4, y));
    TEST_ASSERT_EQUAL_HEX32(0xffffff, frame.pixel(1, y));
    TEST_ASSERT_EQUAL_HEX32(0xffffff, frame.pixel(6, y));
  }
}
void pagination_without_indicators() {
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  for (auto &stop : view.stops)
    for (auto &group : stop.groups)
      group.destination = "FONDO";
  const auto pages = pagesFor(view, 32);
  TEST_ASSERT_EQUAL(6, pages.size());
  Framebuffer first(64, 32), next(64, 32), repeat(64, 32);
  ArrivalRenderer renderer;
  renderer.render(first, view, snapshot.feed.generatedAt, 0);
  renderer.render(next, view, snapshot.feed.generatedAt, PageDurationMs);
  renderer.render(repeat, view, snapshot.feed.generatedAt, pages.size() * PageDurationMs);
  for (int x = 0; x < 64; ++x) {
    TEST_ASSERT_EQUAL(0, first.pixel(x, 30));
    TEST_ASSERT_EQUAL(0, next.pixel(x, 30));
  }
  TEST_ASSERT_EQUAL_UINT64(pixelsHash(first), pixelsHash(repeat));
  TEST_ASSERT_NOT_EQUAL(pixelsHash(first), pixelsHash(next));
}
void destination_wrapping_and_geometry() {
  const auto hospital = destinationLines("Hospital de Bellvitge", 62);
  TEST_ASSERT_EQUAL(2, hospital.size());
  TEST_ASSERT_EQUAL_STRING("HOSPITAL DE", hospital[0].c_str());
  TEST_ASSERT_EQUAL_STRING("BELLVITGE", hospital[1].c_str());
  const auto zona = destinationLines("Zona Universitària", 62);
  TEST_ASSERT_EQUAL(2, zona.size());
  TEST_ASSERT_EQUAL_STRING("ZONA", zona[0].c_str());
  TEST_ASSERT_EQUAL_STRING("UNIVERSITARIA", zona[1].c_str());
  TEST_ASSERT_EQUAL(1, destinationLines("Trinitat Nova", 62).size());
  TEST_ASSERT_EQUAL(1, destinationLines("WWWWWWWWWWWWWWWWWWWWWW", 62).size());
  TEST_ASSERT_EQUAL(1, destinationLines("Zona Universitària", 60).size());
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  view.stops.resize(1);
  view.stops[0].groups.resize(1);
  ArrivalRenderer renderer;
  for (int width : {64, 128}) {
    const std::string label =
        width == 64 ? "Hospital de Bellvitge" : "Hospital de Bellvitge Hospital de Bellvitge";
    view.stops[0].groups[0].destination = label;
    const auto lines = destinationLines(label, width - 2);
    TEST_ASSERT_EQUAL(2, lines.size());
    Framebuffer frame(width, width / 2), later(width, width / 2), expected(width, width / 2);
    renderer.render(frame, view, snapshot.feed.generatedAt, 0);
    renderer.render(later, view, snapshot.feed.generatedAt, 1500);
    TEST_ASSERT_EQUAL_UINT64(pixelsHash(frame), pixelsHash(later));
    typography::drawC2(expected, lines[0], 1, 20, 0xe8eee8, 1, width - 1);
    typography::drawC2(expected, lines[1], 1, 26, 0xe8eee8, 1, width - 1);
    for (int y = 18; y < width / 2; ++y)
      for (int x = 0; x < width; ++x)
        TEST_ASSERT_EQUAL_HEX32(expected.pixel(x, y), frame.pixel(x, y));
    TEST_ASSERT_EQUAL_HEX32(0xe8eee8, frame.pixel(1, 20));
  }
  for (const char *label : {"FONDO", "WWWWWWWWWWWWWWWWWWWWWW"}) {
    view.stops[0].groups[0].destination = label;
    Framebuffer frame(64, 32), expected(64, 32);
    renderer.render(frame, view, snapshot.feed.generatedAt, 1500);
    typography::drawC2(expected, label, 1, 20, 0xe8eee8, 1, 63,
                       overflowOffset(typography::c2Width(label), 62, 1500));
    for (int y = 18; y < 32; ++y)
      for (int x = 0; x < 64; ++x)
        TEST_ASSERT_EQUAL_HEX32(expected.pixel(x, y), frame.pixel(x, y));
  }
}
void explicit_destination_rows_scroll_and_reset() {
  const auto moli = destinationLines("MOLI NOU\nCIUTAT COOPERATIVA", 62);
  TEST_ASSERT_EQUAL(2, moli.size());
  TEST_ASSERT_EQUAL_STRING("MOLI NOU", moli[0].c_str());
  TEST_ASSERT_EQUAL(37, typography::c2Width(moli[0]));
  TEST_ASSERT_EQUAL(85, typography::c2Width(moli[1]));
  TEST_ASSERT_EQUAL(65, typography::c2Width("NACIONS UNIDES"));
  TEST_ASSERT_EQUAL(59, typography::c2Width("PL. CATALUNYA"));
  for (const auto &label : {"TERRASSA\nNACIONS UNIDES", "BARCELONA\nPL. CATALUNYA"})
    TEST_ASSERT_EQUAL(2, destinationLines(label, 62).size());
  const auto sabadell = destinationLines("Sabadell Parc del Nord", 62);
  TEST_ASSERT_EQUAL(2, sabadell.size());
  TEST_ASSERT_EQUAL_STRING("SABADELL", sabadell[0].c_str());
  TEST_ASSERT_EQUAL_STRING("PARC DEL NORD", sabadell[1].c_str());
  TEST_ASSERT_EQUAL_STRING("TWO THREE", destinationLines("ONE\nTWO\nTHREE", 62)[1].c_str());
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  view.stops.resize(1);
  view.stops[0].groups.resize(1);
  for (const auto &label :
       {"MOLI NOU\nCIUTAT COOPERATIVA", "FIRST LONG DESTINATION\nSECOND LONG DESTINATION"}) {
    view.stops[0].groups[0].destination = label;
    const auto lines = destinationLines(label, 62);
    ArrivalRenderer renderer;
    Framebuffer baseline(64, 32);
    renderer.render(baseline, view, snapshot.feed.generatedAt, 0);
    for (uint64_t elapsed : {700ULL, 1050ULL, 1300ULL, 2000ULL, 2600ULL}) {
      Framebuffer actual(64, 32), expected(64, 32);
      renderer.render(actual, view, snapshot.feed.generatedAt, elapsed);
      for (size_t line = 0; line < 2; ++line)
        typography::drawC2(expected, lines[line], 1, 20 + line * 6, 0xe8eee8, 1, 63,
                           overflowOffset(typography::c2Width(lines[line]), 62, elapsed));
      for (int y = 18; y < 32; ++y)
        for (int x = 0; x < 64; ++x)
          TEST_ASSERT_EQUAL_HEX32(expected.pixel(x, y), actual.pixel(x, y));
      for (int y = 10; y < 18; ++y)
        for (int x = 0; x < 64; ++x)
          TEST_ASSERT_EQUAL_HEX32(baseline.pixel(x, y), actual.pixel(x, y));
    }
    // An in-place destination change starts at the leading pause, not midway.
    view.stops[0].groups[0].destination = "CHANGED LONG NAME\nANOTHER LONG DESTINATION";
    Framebuffer changed(64, 32), fresh(64, 32);
    renderer.render(changed, view, snapshot.feed.generatedAt, 2700);
    ArrivalRenderer freshRenderer;
    freshRenderer.render(fresh, view, snapshot.feed.generatedAt, 0);
    for (int y = 18; y < 32; ++y)
      for (int x = 0; x < 64; ++x)
        TEST_ASSERT_EQUAL_HEX32(fresh.pixel(x, y), changed.pixel(x, y));
  }
}
void explicit_badge_foregrounds() {
  for (const char *ink : {"#000000", "#FFFFFF"}) {
    auto snapshot = sample();
    DynamicJsonDocument doc(128 * 1024);
    deserializeJson(doc, FixtureJson);
    doc["stops"][0]["mode"] = "opaque";
    doc["stops"][0]["groups"][0]["lineColor"] = "#CE1126";
    doc["stops"][0]["groups"][0]["lineTextColor"] = ink;
    std::string json;
    serializeJson(doc, json);
    TEST_ASSERT_TRUE(parseFeed(json, snapshot.feed) == ParseResult::Ok);
    TEST_ASSERT_EQUAL_STRING(ink, snapshot.feed.stops[0].groups[0].lineTextColor.c_str());
    auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
    ArrivalRenderer renderer;
    Framebuffer frame(64, 32);
    renderer.render(frame, view, snapshot.feed.generatedAt, 0);
    // L's top-left stroke and badge padding: explicit ink, unchanged background.
    TEST_ASSERT_EQUAL_HEX32(ink[1] == '0' ? 0 : 0xffffff, frame.pixel(2, 12));
    TEST_ASSERT_EQUAL_HEX32(0xce1126, frame.pixel(1, 11));
  }
  for (const char *invalid : {"#fff", "red", "#12345z"}) {
    DynamicJsonDocument doc(128 * 1024);
    deserializeJson(doc, FixtureJson);
    doc["stops"][0]["groups"][0]["lineTextColor"] = invalid;
    std::string json;
    serializeJson(doc, json);
    Feed output;
    TEST_ASSERT_TRUE(parseFeed(json, output) == ParseResult::Invalid);
  }
  auto snapshot = sample();
  TEST_ASSERT_TRUE(parseFeed(StatesJson, snapshot.feed) == ParseResult::Ok);
  const auto &stop = snapshot.feed.stops[snapshot.feed.stops.size() - 2];
  constexpr Color colors[] = {0x547b31, 0x894796, 0x2d4191, 0x000000, 0xc62a0f};
  View view;
  view.stops.push_back(stop);
  Framebuffer frame(64, 32);
  ArrivalRenderer renderer;
  for (unsigned i = 0; i < 5; ++i) {
    renderer.render(frame, view, snapshot.feed.generatedAt, i * PageDurationMs);
    TEST_ASSERT_EQUAL_HEX32(colors[i], frame.pixel(1, 11));
    bool whiteInk = false;
    for (int y = 12; y < 17; ++y)
      for (int x = 2; x < 15; ++x)
        whiteInk = whiteInk || frame.pixel(x, y) == 0xffffff;
    TEST_ASSERT_TRUE(whiteInk);
  }
  // Every verified Metro policy fixture uses its explicit foreground, independent of label.
  view.stops[0] = snapshot.feed.stops[snapshot.feed.stops.size() - 3];
  for (size_t i = 0; i < view.stops[0].groups.size(); ++i) {
    const auto &group = view.stops[0].groups[i];
    renderer.render(frame, view, snapshot.feed.generatedAt, i * PageDurationMs);
    TEST_ASSERT_EQUAL_HEX32(group.lineTextColor == "#000000" ? 0 : 0xffffff, frame.pixel(2, 12));
  }
  // A legacy colourless bus keeps its existing green fallback without inferring V family.
  view.stops[0] = snapshot.feed.stops.back();
  renderer.render(frame, view, snapshot.feed.generatedAt, 0);
  TEST_ASSERT_EQUAL_HEX32(0x42ac52, frame.pixel(1, 11));
}
void bus_stop_badge_is_independent_of_line_colors() {
  auto snapshot = sample();
  TEST_ASSERT_TRUE(parseFeed(StatesJson, snapshot.feed) == ParseResult::Ok);
  View view;
  view.stops.push_back(snapshot.feed.stops[snapshot.feed.stops.size() - 2]);
  Framebuffer frame(64, 32);
  ArrivalRenderer renderer;
  constexpr Color lineColors[] = {0x547b31, 0x894796, 0x2d4191, 0x000000, 0xc62a0f};
  for (unsigned page = 0; page < 5; ++page) {
    renderer.render(frame, view, snapshot.feed.generatedAt, page * PageDurationMs);
    TEST_ASSERT_EQUAL_HEX32(0xc62a0f, frame.pixel(1, 1));
    TEST_ASSERT_EQUAL_HEX32(0xffffff, frame.pixel(2, 2));
    TEST_ASSERT_EQUAL_HEX32(lineColors[page], frame.pixel(1, 11));
  }
  // Explicit backend foreground still wins on a line, independently of header ink.
  view.stops[0].groups[0].lineTextColor = "#000000";
  renderer.render(frame, view, snapshot.feed.generatedAt, 0);
  TEST_ASSERT_EQUAL_HEX32(0, frame.pixel(2, 12));
  TEST_ASSERT_EQUAL_HEX32(0xffffff, frame.pixel(2, 2));
}
void operational_badge_uses_regular_x() {
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  view.stops.front().groups.front().line = "X";
  view.stops.front().groups.front().lineColor = "#123456";
  view.stops.front().groups.front().lineTextColor = "#FFFFFF";
  Framebuffer frame(64, 32);
  ArrivalRenderer renderer;
  renderer.render(frame, view, snapshot.feed.generatedAt, 0);
  const uint8_t rows[] = {9, 9, 6, 9, 9};
  for (int y = 0; y < 5; ++y)
    for (int x = 0; x < 4; ++x)
      TEST_ASSERT_EQUAL_HEX32(rows[y] & (1 << (3 - x)) ? 0xffffff : 0x123456,
                              frame.pixel(2 + x, 12 + y));
}
void brightness_presets_are_bounded() {
  uint8_t value = 16;
  for (const auto preset : {4, 8, 16, 32}) {
    TEST_ASSERT_TRUE(brightnessPreset("b" + std::to_string(preset), value));
    TEST_ASSERT_EQUAL(preset, value);
  }
  for (const auto *invalid : {"b0", "b255", "b-1", "b16extra", "", "16"}) {
    TEST_ASSERT_FALSE(brightnessPreset(invalid, value));
    TEST_ASSERT_EQUAL(32, value);
  }
}
void v23_contrast_uses_operational_c2() {
  constexpr Color inks[] = {0xd9d9d9, 0xd9d9d9, 0xd9d9d9, 0xd9d9d9};
  constexpr Color backgrounds[] = {0x385322, 0x286b12, 0x207a10, 0x185c08};
  for (unsigned variant = 0; variant < 4; ++variant) {
    Framebuffer frame(64, 32);
    badgecontrast::renderV23(frame, variant);
    TEST_ASSERT_EQUAL_HEX32(backgrounds[variant], frame.pixel(1, 11));
    Framebuffer expected(64, 32);
    typography::drawC2(expected, "V23", 2, 12, 1, 1, 63);
    for (int y = 12; y < 17; ++y)
      for (int x = 2; x < 17; ++x)
        if (expected.pixel(x, y))
          TEST_ASSERT_EQUAL_HEX32(inks[variant], frame.pixel(x, y));
        else
          TEST_ASSERT_EQUAL_HEX32(backgrounds[variant], frame.pixel(x, y));
  }
}
void reviewed_raster_regression() {
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  ArrivalRenderer renderer;
  Framebuffer frame(64, 32);
  // Keep the reviewed neutral-colour geometry baseline; separate tests cover new colours.
  for (auto &stop : view.stops)
    for (auto &group : stop.groups) {
      group.lineColor = "#777777";
      group.lineTextColor.clear();
    }
  // Active C2 typography raster baselines; exact glyph masks are checked separately.
  renderer.render(frame, view, snapshot.feed.generatedAt, 0);
  TEST_ASSERT_EQUAL_UINT64(16407060266703154628ULL, pixelsHash(frame));
  renderer.render(frame, view, snapshot.feed.generatedAt, 5 * PageDurationMs);
  TEST_ASSERT_EQUAL_UINT64(14666369046108617792ULL, pixelsHash(frame));
  // A header background-only substitution keeps text and geometry fixed.
  auto legacyHeader = frame;
  for (int y = 1; y < 8; ++y)
    for (int x = 1; x < 8; ++x)
      if (legacyHeader.pixel(x, y) == 0xc62a0f)
        legacyHeader.pixel(x, y, 0x42ac52);
  TEST_ASSERT_EQUAL_UINT64(16916934630398909737ULL, pixelsHash(legacyHeader));
  TEST_ASSERT_TRUE(parseFeed(StatesJson, snapshot.feed) == ParseResult::Ok);
  view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  renderer.render(frame, view, snapshot.feed.generatedAt, 2 * PageDurationMs);
  // No coverage indicator in the header; markers follow individual arrivals.
  TEST_ASSERT_EQUAL_UINT64(1992041351887480902ULL, pixelsHash(frame));
  renderer.render(frame, view, snapshot.feed.generatedAt, 3 * PageDurationMs);
  TEST_ASSERT_EQUAL_UINT64(17576780809417510470ULL, pixelsHash(frame));
}
} // namespace
void interruption_retains_feed_and_recovers() {
  for (auto error : {RequestError::Network, RequestError::Http, RequestError::InvalidFeed,
                     RequestError::RateLimited}) {
    auto snapshot = sample();
    const auto generatedAt = snapshot.feed.generatedAt;
    Snapshot failed;
    failed.error = error;
    failed.receivedAtMs = 90000;
    applySnapshot(snapshot, std::move(failed));
    TEST_ASSERT_TRUE(snapshot.hasFeed);
    TEST_ASSERT_EQUAL(1000, snapshot.receivedAtMs);
    TEST_ASSERT_EQUAL_INT64(generatedAt, snapshot.feed.generatedAt);
    const auto warning = viewAt(snapshot, generatedAt + 4000, 5000, true);
    TEST_ASSERT_TRUE(warning.stops.empty());
    TEST_ASSERT_EQUAL_STRING(requestMessage(error), warning.message.c_str());
    const auto retained = viewAt(snapshot, generatedAt + 5000, 6000, true);
    TEST_ASSERT_EQUAL(2, retained.stops.size());
    TEST_ASSERT_EQUAL(4, retained.stops[0].groups.size());
    TEST_ASSERT_EQUAL(2, retained.stops[1].groups.size());
    const auto expired = viewAt(snapshot, generatedAt + 120000, 121000, true);
    TEST_ASSERT_TRUE(expired.stops[0].status == StopStatus::Stale);
    TEST_ASSERT_TRUE(expired.stops[0].groups.empty());
    auto recovered = sample();
    recovered.feed.generatedAt += 120000;
    recovered.receivedAtMs = 121000;
    applySnapshot(snapshot, std::move(recovered));
    const auto healthy = viewAt(snapshot, generatedAt + 120000, 121000, true);
    TEST_ASSERT_TRUE(snapshot.error == RequestError::None);
    TEST_ASSERT_TRUE(healthy.message.empty());
    TEST_ASSERT_TRUE(healthy.stops[0].status == StopStatus::Ok);
  }
}
void interruption_still_expires_predictions() {
  auto snapshot = sample();
  snapshot.feed.stops[0].groups[0].arrivals[0].arrivalAt = snapshot.feed.generatedAt + 2000;
  Snapshot failed;
  failed.error = RequestError::Network;
  applySnapshot(snapshot, std::move(failed));
  const auto view = viewAt(snapshot, snapshot.feed.generatedAt + 5000, 6000, true);
  TEST_ASSERT_EQUAL(1, view.stops[0].groups[0].arrivals.size());
  TEST_ASSERT_EQUAL(2, snapshot.feed.stops[0].groups[0].arrivals.size());
  TEST_ASSERT_EQUAL_STRING("CLOCK", viewAt(snapshot, 0, 6000, false).message.c_str());
}
void three_prediction_rows() {
  Group group;
  auto set = [&](std::initializer_list<int> minutes) {
    group.arrivals.clear();
    for (int minute : minutes)
      group.arrivals.push_back({1001 + minute * 60000LL, Provenance::Realtime, "", ""});
  };
  set({0});
  TEST_ASSERT_EQUAL_STRING("0'", arrivalText(group, 1000, 49).c_str());
  set({2, 8});
  TEST_ASSERT_EQUAL_STRING("2' 8'", arrivalText(group, 1000, 49).c_str());
  set({0, 10, 19, 24});
  TEST_ASSERT_EQUAL_STRING("0' 10' 19'", arrivalText(group, 1000, 49).c_str());
  TEST_ASSERT_EQUAL_STRING("9' 18' 23'", arrivalText(group, 61001, 49).c_str());
  set({12, 24, 38});
  TEST_ASSERT_EQUAL_STRING("12' 24' 38'", arrivalText(group, 1000, 49).c_str());
  TEST_ASSERT_EQUAL_STRING("12' 24'", arrivalText(group, 1000, 30).c_str());
  TEST_ASSERT_TRUE(arrivalText(group, 1000, 10).empty());
  set({99, 99, 99});
  TEST_ASSERT_EQUAL_STRING("99' 99' 99'", arrivalText(group, 1000, 44).c_str());
  TEST_ASSERT_EQUAL_STRING("99' 99'", arrivalText(group, 1000, 43).c_str());
}
void three_prediction_framebuffer() {
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  view.stops.resize(1);
  view.stops[0].groups.resize(1);
  auto &group = view.stops[0].groups[0];
  group.destination = "FONDO";
  ArrivalRenderer renderer;
  const std::vector<std::vector<int>> cases = {{0, 10, 19}, {2, 8, 15}, {12, 24, 38}};
  const char *labels[] = {"0' 10' 19'", "2' 8' 15'", "12' 24' 38'"};
  for (const char *line : {"L3", "LONG LINE"}) {
    group.line = line;
    const int badgeWidth = std::min(30, typography::c2Width(line) + 2);
    const int slotLeft = 1 + badgeWidth + 2;
    for (size_t i = 0; i < cases.size(); ++i) {
      group.arrivals.clear();
      Framebuffer baseline(64, 32), actual(64, 32), expected(64, 32);
      renderer.render(baseline, view, 1000, 0);
      for (int minute : cases[i])
        group.arrivals.push_back({1001 + minute * 60000LL, Provenance::Realtime, "", ""});
      const std::string label = badgeWidth == 30 ? (i == 0   ? "0' 10'"
                                                    : i == 1 ? "2' 8'"
                                                             : "12' 24'")
                                                 : labels[i];
      TEST_ASSERT_EQUAL_STRING(label.c_str(), arrivalText(group, 1000, 63 - slotLeft).c_str());
      const int width = typography::c2Width(label);
      TEST_ASSERT_TRUE(63 - width >= slotLeft);
      // Draw the expected glyphs without clipping: missing minute-mark pixels or
      // a clipped right edge in the actual renderer must fail this comparison.
      typography::drawC2(expected, label, 63 - width, 12, 0xaaff66, 0, 64);
      renderer.render(actual, view, 1000, 0);
      for (int y = 11; y <= 17; ++y) {
        for (int x = 0; x < slotLeft; ++x)
          TEST_ASSERT_EQUAL_HEX32(baseline.pixel(x, y), actual.pixel(x, y));
        for (int x = slotLeft; x < 64; ++x)
          TEST_ASSERT_EQUAL_HEX32(expected.pixel(x, y), actual.pixel(x, y));
      }
    }
  }
}
void optional_operator_presentation() {
  Feed feed;
  TEST_ASSERT_TRUE(fixture().stops[0].operatorId.empty());
  const auto json = edited([](JsonDocument &doc) {
    doc["stops"][0]["operator"] = "FGC";
    doc["stops"][0]["mode"] = "rail";
  });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Ok);
  TEST_ASSERT_EQUAL_STRING("FGC", feed.stops[0].operatorId.c_str());
  TEST_ASSERT_EQUAL_STRING("rail", feed.stops[0].mode.c_str());
  const auto before = feed.stops[0].operatorId;
  for (const auto &bad : {edited([](JsonDocument &doc) { doc["stops"][0]["operator"] = 7; }),
                          edited([](JsonDocument &doc) { doc["stops"][0]["operator"] = nullptr; }),
                          edited([](JsonDocument &doc) { doc["stops"][0]["operator"] = true; }),
                          edited([](JsonDocument &doc) {
                            doc["stops"][0]["operator"] = std::string(MaxStringBytes + 1, 'x');
                          })}) {
    TEST_ASSERT_TRUE(parseFeed(bad, feed) == ParseResult::Invalid);
    TEST_ASSERT_EQUAL_STRING(before.c_str(), feed.stops[0].operatorId.c_str());
  }
  TEST_ASSERT_NULL(operatorSymbolFor("not-registered"));
}
void generic_operator_symbol_and_fallback() {
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  view.stops.resize(1);
  ArrivalRenderer renderer;
  for (const char *mode : {"metro", "bus", "rail"}) {
    view.stops[0].mode = mode;
    view.stops[0].operatorId.clear();
    Framebuffer legacy(64, 32), unknown(64, 32);
    renderer.render(legacy, view, snapshot.feed.generatedAt, 0);
    view.stops[0].operatorId = "future-operator";
    renderer.render(unknown, view, snapshot.feed.generatedAt, 0);
    for (int y = 0; y < 32; ++y)
      for (int x = 0; x < 64; ++x)
        TEST_ASSERT_EQUAL_HEX32(legacy.pixel(x, y), unknown.pixel(x, y));
  }
  view.stops[0].mode = "rail";
  view.stops[0].operatorId.clear();
  Framebuffer baseline(64, 32), symbolFrame(64, 32);
  renderer.render(baseline, view, snapshot.feed.generatedAt, 0);
  view.stops[0].operatorId = "FGC";
  renderer.render(symbolFrame, view, snapshot.feed.generatedAt, 0);
  const auto *symbol = operatorSymbolFor(view.stops[0].operatorId);
  TEST_ASSERT_NOT_NULL(symbol);
  const uint8_t expected[] = {22, 41, 85, 74, 52};
  for (int y = 0; y < 32; ++y)
    for (int x = 0; x < 64; ++x) {
      if (x >= 1 && x < 8 && y >= 1 && y < 8) {
        const bool ink = y >= 2 && y < 7 && (expected[y - 2] & (1U << (7 - x)));
        TEST_ASSERT_EQUAL_HEX32(ink ? 0xffffff : 0x00834a, symbolFrame.pixel(x, y));
      } else
        TEST_ASSERT_EQUAL_HEX32(baseline.pixel(x, y), symbolFrame.pixel(x, y));
    }
}
void tram_identity_uses_existing_parser_and_renderer() {
  Feed feed;
  const auto json = edited([](JsonDocument &doc) {
    doc["stops"][0]["operator"] = "TRAM";
    doc["stops"][0]["mode"] = "tram";
    doc["stops"][0]["stop"] = "TBX:ST-172";
    doc["stops"][0]["groups"][0]["line"] = "T3";
  });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Ok);
  TEST_ASSERT_EQUAL_STRING("TRAM", feed.stops[0].operatorId.c_str());
  TEST_ASSERT_EQUAL_STRING("tram", feed.stops[0].mode.c_str());
  const auto *symbol = operatorSymbolFor("TRAM");
  TEST_ASSERT_NOT_NULL(symbol);
  TEST_ASSERT_EQUAL_UINT8(31, symbol->rows[0]);
  auto snapshot = sample();
  auto view = viewAt(snapshot, snapshot.feed.generatedAt, 1000, true);
  view.stops.resize(1);
  view.stops[0].mode = "tram";
  ArrivalRenderer renderer;
  Framebuffer baseline(64, 32), actual(64, 32);
  renderer.render(baseline, view, snapshot.feed.generatedAt, 0);
  view.stops[0].operatorId = "TRAM";
  renderer.render(actual, view, snapshot.feed.generatedAt, 0);
  for (int y = 0; y < 32; ++y)
    for (int x = 0; x < 64; ++x) {
      if (x >= 1 && x < 8 && y >= 1 && y < 8) {
        const bool ink =
            x >= 2 && x < 7 && y >= 2 && y < 7 && (symbol->rows[y - 2] & (1U << (6 - x)));
        TEST_ASSERT_EQUAL_HEX32(ink ? 0xffffff : 0x007e84, actual.pixel(x, y));
      } else
        TEST_ASSERT_EQUAL_HEX32(baseline.pixel(x, y), actual.pixel(x, y));
    }
}
void fgc_local_fixture_uses_normal_state_and_renderer() {
  Snapshot snapshot;
  TEST_ASSERT_TRUE(parseFeed(FgcFixtureJson, snapshot.feed) == ParseResult::Ok);
  snapshot.hasFeed = true;
  snapshot.receivedAtMs = 1000;
  TEST_ASSERT_EQUAL(2, snapshot.feed.stops.size());
  const char *backgrounds[] = {"#867EC4", "#AE621C", "#E27AB4", "#B6B3E1", "#DC6F2D", "#93BC44"};
  const auto now = snapshot.feed.generatedAt;
  const auto live = viewAt(snapshot, now, 1000, true);
  const auto pages = pagesFor(live, 32);
  TEST_ASSERT_EQUAL(8, pages.size());
  const auto &pc = snapshot.feed.stops[0];
  const auto &pd = snapshot.feed.stops[1];
  TEST_ASSERT_EQUAL_STRING("PL. CATALUNYA", pc.name.c_str());
  TEST_ASSERT_EQUAL(6, pc.groups.size());
  TEST_ASSERT_EQUAL(2, pd.groups.size());
  for (size_t g = 0; g < 6; ++g) {
    TEST_ASSERT_EQUAL_STRING(backgrounds[g], pc.groups[g].lineColor.c_str());
    TEST_ASSERT_EQUAL_STRING(g < 2 ? "#FFFFFF" : "#000000", pc.groups[g].lineTextColor.c_str());
    TEST_ASSERT_EQUAL(0, pages[g].stopIndex);
    TEST_ASSERT_EQUAL(g, pages[g].groupStart);
  }
  for (const auto &g : pd.groups) {
    TEST_ASSERT_EQUAL_STRING("#AE621C", g.lineColor.c_str());
    TEST_ASSERT_EQUAL_STRING("#FFFFFF", g.lineTextColor.c_str());
  }
  TEST_ASSERT_EQUAL_STRING("Av. Tibidabo", pd.groups[0].destination.c_str());
  TEST_ASSERT_EQUAL_STRING("BARCELONA\nPL. CATALUNYA", pd.groups[1].destination.c_str());
  for (const auto &stop : snapshot.feed.stops) {
    TEST_ASSERT_EQUAL_STRING("FGC", stop.operatorId.c_str());
    for (const auto &group : stop.groups) {
      TEST_ASSERT_EQUAL(3, group.arrivals.size());
      TEST_ASSERT_EQUAL_STRING("3' 7' 12'", arrivalText(group, now, 53).c_str());
      for (const auto &arrival : group.arrivals)
        TEST_ASSERT_TRUE(arrival.provenance == Provenance::Realtime);
    }
  }
  TEST_ASSERT_EQUAL(2, sizeof(OperatorSymbols) / sizeof(OperatorSymbols[0]));
  const auto stale = viewAt(snapshot, now + StaleAfterMs, 1000 + StaleAfterMs, true);
  TEST_ASSERT_TRUE(stale.stops[0].status == StopStatus::Stale);
  TEST_ASSERT_TRUE(stale.stops[0].groups.empty());
  TEST_ASSERT_EQUAL_STRING("FGC", stale.stops[0].operatorId.c_str());
}
void fgc_scheduled_markers_are_hidden_in_all_layouts() {
  for (const auto layout : {DisplayLayout::Standard, DisplayLayout::TwoArrivals,
                            DisplayLayout::Minimal, DisplayLayout::MinimalOutline,
                            DisplayLayout::MinimalBand}) {
    Stop stop;
    stop.mode = "rail";
    stop.operatorId = "FGC";
    stop.name = "TEST";
    stop.nameKnown = true;
    Group group;
    group.line = "L7";
    group.destination = "Barcelona";
    group.arrivals = {{121000, Provenance::Realtime, {}, {}},
                      {421000, Provenance::Realtime, {}, {}}};
    stop.groups = {group};
    View view;
    view.stops = {stop};
    ArrivalRenderer renderer;
    renderer.setLayout(layout);
    Framebuffer realtime(64, 32), scheduled(64, 32);
    renderer.render(realtime, view, 1000, 0);
    view.stops[0].groups[0].arrivals[0].provenance = Provenance::Scheduled;
    view.stops[0].groups[0].arrivals[1].provenance = Provenance::Scheduled;
    renderer.render(scheduled, view, 1000, 0);
    for (int y = 0; y < 32; ++y)
      for (int x = 0; x < 64; ++x)
        TEST_ASSERT_EQUAL_HEX32(realtime.pixel(x, y), scheduled.pixel(x, y));

    view.stops[0].operatorId = "TRAM";
    view.stops[0].mode = "tram";
    renderer.render(scheduled, view, 1000, 0);
    unsigned amber = 0;
    for (int y = 0; y < 32; ++y)
      for (int x = 0; x < 64; ++x)
        if (scheduled.pixel(x, y) == 0xffaa00)
          ++amber;
    TEST_ASSERT_TRUE(amber > 0);
  }
}
void scheduled_markers_follow_arrivals_for_every_operator() {
  for (const int height : {32, 64}) {
    const int width = height * 2;
    for (const std::string mode : {"metro", "bus", "rail", "tram"}) {
      Stop stop;
      stop.mode = mode;
      stop.operatorId = mode == "rail" ? "RAIL" : mode == "tram" ? "TRAM" : "";
      stop.name = "TEST";
      stop.nameKnown = true;
      Group group;
      group.line = mode == "bus" ? "94" : mode == "rail" ? "L7" : mode == "tram" ? "T3" : "L1";
      group.destination = "TEST";
      group.lineColor = "#123456";
      group.arrivals = {{121000, Provenance::Realtime, {}, {}},
                        {421000, Provenance::Realtime, {}, {}},
                        {721000, Provenance::Realtime, {}, {}}};
      stop.groups = {group};
      View view;
      view.stops = {stop};
      Framebuffer actual(width, height), realtime(width, height);
      ArrivalRenderer renderer;
      view.stops[0].status = StopStatus::Ok;
      renderer.render(realtime, view, 1000, 0);
      // Global state never supplies arrival provenance, even if it disagrees.
      for (auto status : {StopStatus::Ok, StopStatus::Partial, StopStatus::Scheduled}) {
        view.stops[0].status = status;
        renderer.render(actual, view, 1000, 0);
        for (int y = 0; y < height; ++y)
          for (int x = 0; x < width; ++x)
            TEST_ASSERT_EQUAL_HEX32(realtime.pixel(x, y), actual.pixel(x, y));
      }
      for (const bool allScheduled : {false, true}) {
        view.stops[0].status = allScheduled ? StopStatus::Scheduled : StopStatus::Partial;
        auto &arrivals = view.stops[0].groups[0].arrivals;
        arrivals[0].provenance = allScheduled ? Provenance::Scheduled : Provenance::Realtime;
        arrivals[1].provenance = Provenance::Scheduled;
        arrivals[2].provenance = allScheduled ? Provenance::Scheduled : Provenance::Realtime;
        renderer.render(actual, view, 1000, 0);
        // Independent positions for 2', 7', 12': mixed width 37, scheduled width 45.
        const std::vector<int> lefts = allScheduled
                                           ? std::vector<int>{width - 46, width - 31, width - 16}
                                           : std::vector<int>{width - 27};
        unsigned amber = 0;
        for (int y = 0; y < height; ++y)
          for (int x = 0; x < width; ++x) {
            if (actual.pixel(x, y) == 0xffaa00)
              ++amber;
            if (y < 10)
              TEST_ASSERT_NOT_EQUAL(0xffaa00, actual.pixel(x, y));
          }
        TEST_ASSERT_EQUAL_UINT(lefts.size() * 5, amber);
        for (int left : lefts)
          for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 3; ++x)
              TEST_ASSERT_EQUAL_HEX32(x == y || x + y == 2 ? 0xffaa00 : 0,
                                      actual.pixel(left + x, 13 + y));
      }
      // Unknown is not inferred as realtime or scheduled; retain its ? text.
      auto &arrivals = view.stops[0].groups[0].arrivals;
      arrivals[0].provenance = Provenance::Unknown;
      arrivals[1].provenance = Provenance::Realtime;
      arrivals[2].provenance = Provenance::Realtime;
      renderer.render(actual, view, 1000, 0);
      for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
          TEST_ASSERT_NOT_EQUAL(0xffaa00, actual.pixel(x, y));
      TEST_ASSERT_EQUAL_STRING("?2' 7' 12'",
                               arrivalText(view.stops[0].groups[0], 1000, 100).c_str());
      // Expired/invalid views continue to suppress all arrival markers and values.
      Snapshot snapshot;
      snapshot.hasFeed = true;
      snapshot.receivedAtMs = 1000;
      snapshot.feed.generatedAt = 1000;
      snapshot.feed.stops = view.stops;
      for (auto status : {StopStatus::Stale, StopStatus::Unavailable}) {
        snapshot.feed.stops[0].status = status;
        const auto hidden = viewAt(snapshot, 1000, 1000, true);
        TEST_ASSERT_TRUE(hidden.stops[0].groups.empty());
        renderer.render(actual, hidden, 1000, 0);
        for (int y = 0; y < height; ++y)
          for (int x = 0; x < width; ++x)
            TEST_ASSERT_NOT_EQUAL(0xffaa00, actual.pixel(x, y));
      }

      if (height == 32) {
        ArrivalRenderer twoArrivalRenderer;
        twoArrivalRenderer.setLayout(DisplayLayout::TwoArrivals);
        for (size_t scheduledIndex = 0; scheduledIndex < 2; ++scheduledIndex) {
          Stop tileStop = stop;
          tileStop.groups[0].arrivals = {
              {scheduledIndex == 0 ? 119LL * 60000 + 1000 : 121000,
               scheduledIndex == 0 ? Provenance::Scheduled : Provenance::Realtime, {}, {}},
              {scheduledIndex == 1 ? 119LL * 60000 + 1000 : 421000,
               scheduledIndex == 1 ? Provenance::Scheduled : Provenance::Realtime, {}, {}}};
          View tileView;
          tileView.stops = {tileStop};
          Framebuffer tileFrame(64, 32);
          twoArrivalRenderer.render(tileFrame, tileView, 1000, 0);
          const int markerX = (scheduledIndex == 0 ? 1 : 33) + 26;
          unsigned amber = 0;
          for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 64; ++x)
              if (tileFrame.pixel(x, y) == 0xffaa00)
                ++amber;
          TEST_ASSERT_EQUAL_UINT(5, amber);
          for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 3; ++x)
              if (x == y || x + y == 2)
                TEST_ASSERT_EQUAL_HEX32(0xffaa00, tileFrame.pixel(markerX + x, 20 + y));
        }
        Stop unknownStop = stop;
        unknownStop.groups[0].arrivals = {{121000, Provenance::Unknown, {}, {}},
                                          {421000, Provenance::Realtime, {}, {}}};
        View unknownView;
        unknownView.stops = {unknownStop};
        Framebuffer unknownFrame(64, 32);
        twoArrivalRenderer.render(unknownFrame, unknownView, 1000, 0);
        for (int y = 0; y < 32; ++y)
          for (int x = 0; x < 64; ++x)
            TEST_ASSERT_NOT_EQUAL(0xffaa00, unknownFrame.pixel(x, y));
      }
    }
  }
}
void missing_arrivals_use_shared_placeholder() {
  const std::vector<StopStatus> statuses = {StopStatus::Ok, StopStatus::Empty, StopStatus::Partial,
                                            StopStatus::Scheduled, StopStatus::Stale,
                                            StopStatus::Unavailable, StopStatus::Unknown,
                                            StopStatus::UpstreamError};
  for (const auto layout : {DisplayLayout::Standard, DisplayLayout::TwoArrivals}) {
    ArrivalRenderer renderer;
    renderer.setLayout(layout);
    for (const auto status : statuses) {
      Stop stop;
      stop.mode = "metro";
      stop.name = "TEST";
      stop.nameKnown = true;
      stop.status = status;
      View view;
      view.stops = {stop};
      Framebuffer actual(64, 32), expected(64, 32);
      renderer.render(actual, view, 0, 0);
      for (int y = 0; y < 10; ++y)
        for (int x = 0; x < 64; ++x)
          expected.pixel(x, y, actual.pixel(x, y));
      if (layout == DisplayLayout::Standard) {
        typography::drawC2(expected, CountdownPlaceholder, 2, 16, 0xaaff66, 1, 63);
      } else {
        expected.rect(1, 19, 30, 12, 0x181818);
        expected.rect(33, 19, 30, 12, 0x181818);
        for (const int x : {1, 33}) {
          const int width = typography::c2Width(CountdownPlaceholder);
          typography::drawC2(expected, CountdownPlaceholder, x + (30 - width) / 2, 23,
                             0x777777, x, x + 30);
        }
      }
      for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 64; ++x)
          TEST_ASSERT_EQUAL_HEX32(expected.pixel(x, y), actual.pixel(x, y));
    }
  }
}
void minimal_layouts_keep_maximum_arrivals_large_and_badge_padding_even() {
  struct Bounds {
    int left = 64, top = 32, right = -1, bottom = -1;
  };
  const auto bounds = [](const Framebuffer &frame, Color color, int left, int top, int right,
                         int bottom) {
    Bounds result;
    for (int y = top; y < bottom; ++y)
      for (int x = left; x < right; ++x)
        if (frame.pixel(x, y) == color) {
          result.left = std::min(result.left, x);
          result.top = std::min(result.top, y);
          result.right = std::max(result.right, x);
          result.bottom = std::max(result.bottom, y);
        }
    return result;
  };
  for (const auto layout : {DisplayLayout::Minimal, DisplayLayout::MinimalOutline}) {
    Stop stop;
    stop.mode = "metro";
    Group group;
    group.line = "L7";
    group.lineColor = "#22AA44";
    group.arrivals = {{119LL * 60000 + 1000, Provenance::Realtime, {}, {}},
                      {119LL * 60000 + 1000, Provenance::Realtime, {}, {}}};
    stop.groups = {group};
    View view;
    view.stops = {stop};
    ArrivalRenderer renderer;
    renderer.setLayout(layout);
    Framebuffer frame(64, 32);
    renderer.render(frame, view, 1000, 0);

    const auto badgeInk = bounds(frame, 0xe8eee8, 0, 0, 64, 18);
    const auto badgeColor = bounds(frame, 0x22aa44, 0, 0, 64, 18);
    TEST_ASSERT_TRUE(badgeInk.right >= badgeInk.left);
    TEST_ASSERT_EQUAL(10, badgeInk.bottom - badgeInk.top + 1);
    const int expectedInset = layout == DisplayLayout::Minimal ? 1 : 3;
    TEST_ASSERT_EQUAL(expectedInset, badgeInk.left - badgeColor.left);
    TEST_ASSERT_EQUAL(expectedInset, badgeColor.right - badgeInk.right);
    TEST_ASSERT_EQUAL(expectedInset, badgeInk.top - badgeColor.top);
    TEST_ASSERT_EQUAL(expectedInset, badgeColor.bottom - badgeInk.bottom);

    for (const int left : {1, 32}) {
      const auto timeInk = bounds(frame, 0xe8eee8, left, 19, left + 31, 31);
      TEST_ASSERT_TRUE(timeInk.right >= timeInk.left);
      TEST_ASSERT_TRUE(timeInk.left >= left);
      TEST_ASSERT_TRUE(timeInk.right < left + 31);
      TEST_ASSERT_EQUAL(10, timeInk.bottom - timeInk.top + 1);
      TEST_ASSERT_EQUAL(30, timeInk.right - timeInk.left + 1);
    }

    auto scheduledStop = stop;
    scheduledStop.groups[0].arrivals[0].provenance = Provenance::Scheduled;
    View scheduledView;
    scheduledView.stops = {scheduledStop};
    renderer.render(frame, scheduledView, 1000, 0);
    unsigned amber = 0;
    for (int y = 0; y < 32; ++y)
      for (int x = 0; x < 64; ++x)
        if (frame.pixel(x, y) == 0xffaa00)
          ++amber;
    TEST_ASSERT_EQUAL_UINT(5, amber);
    for (int y = 0; y < 3; ++y)
      for (int x = 0; x < 3; ++x)
        if (x == y || x + y == 2)
          TEST_ASSERT_EQUAL_HEX32(0xffaa00, frame.pixel(28 + x, 16 + y));
  }
}
void scheduled_marker_fitting_and_parser_provenance() {
  Feed feed;
  const auto json = edited([](JsonDocument &doc) {
    auto group = doc["stops"][0]["groups"][0];
    doc["stops"][0]["status"] = "partial";
    group["arrivals"][0]["provenance"] = "realtime";
    group["arrivals"][1]["provenance"] = "scheduled";
  });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Ok);
  TEST_ASSERT_TRUE(feed.stops[0].groups[0].arrivals[0].provenance == Provenance::Realtime);
  TEST_ASSERT_TRUE(feed.stops[0].groups[0].arrivals[1].provenance == Provenance::Scheduled);
  const auto legacy = edited([](JsonDocument &doc) {
    doc["stops"][0]["status"] = "scheduled";
    doc["stops"][0]["groups"][0]["arrivals"][0].remove("provenance");
    doc["stops"][0]["groups"][0]["arrivals"][1]["provenance"] = "unknown";
  });
  TEST_ASSERT_TRUE(parseFeed(legacy, feed) == ParseResult::Ok);
  TEST_ASSERT_TRUE(feed.stops[0].groups[0].arrivals[0].provenance == Provenance::Unknown);
  TEST_ASSERT_TRUE(feed.stops[0].groups[0].arrivals[1].provenance == Provenance::Unknown);
  Group group;
  group.arrivals = {{121000, Provenance::Scheduled, {}, {}},
                    {421000, Provenance::Realtime, {}, {}}};
  // Marker is reserved atomically with its time: 3 pixels, gap, then 2' (7 pixels).
  TEST_ASSERT_TRUE(arrivalText(group, 1000, 10).empty());
  TEST_ASSERT_EQUAL_STRING("2'", arrivalText(group, 1000, 11).c_str());
  TEST_ASSERT_EQUAL_STRING("2' 7'", arrivalText(group, 1000, 22).c_str());
  TEST_ASSERT_EQUAL_STRING("5'", arrivalText(group, 121000, 22).c_str());
  group.arrivals = {{1000000000LL * 60000 + 1000, Provenance::Scheduled, {}, {}}};
  TEST_ASSERT_EQUAL_STRING(CountdownPlaceholder, arrivalText(group, 1000, 30).c_str());
  group.arrivals.clear();
  TEST_ASSERT_EQUAL_STRING(CountdownPlaceholder, arrivalText(group, 1000, 30).c_str());
}
void preview_deadlines_supersession_and_disconnect() {
  transit::BrightnessPreview preview;
  transit::PreviewCommand command{1, 15000, 0, true};
  TEST_ASSERT_TRUE(preview.receive(command, 100, 200));
  TEST_ASSERT_EQUAL(0, preview.brightness(200, 4));
  TEST_ASSERT_FALSE(preview.receive(command, 1000, 1100));
  TEST_ASSERT_EQUAL(4, preview.brightness(15100, 4));
  TEST_ASSERT_FALSE(preview.receive(command, 16000, 16100));
  TEST_ASSERT_EQUAL(4, preview.brightness(16100, 4));
  command.generation = 2;
  command.raw = 8;
  TEST_ASSERT_TRUE(preview.receive(command, 17000, 17100));
  TEST_ASSERT_EQUAL(8, preview.brightness(17100, 4));
  preview.disconnect();
  TEST_ASSERT_FALSE(preview.receive(command, 18000, 18100));
  TEST_ASSERT_EQUAL(4, preview.brightness(18100, 4));
  TEST_ASSERT_FALSE(preview.receive({1, 15000, 16, true}, 19000, 19100));
  TEST_ASSERT_TRUE(preview.receive({3, 0, 0, false}, 20000, 20100));
  TEST_ASSERT_EQUAL(4, preview.brightness(20100, 4));
  TEST_ASSERT_TRUE(preview.receive({4, 100, 16, true}, 21000, 22000));
  TEST_ASSERT_EQUAL(4, preview.brightness(22000, 4));
  transit::BrightnessPreview reboot;
  TEST_ASSERT_EQUAL(4, reboot.brightness(0, 4));
}
void preview_parser_is_bounded_and_transactional() {
  transit::PreviewCommand command;
  const std::string boot = "0123456789abcdef0123456789abcdef";
  const std::string json = "{\"boot\":\"" + boot +
                           "\",\"generation\":1,\"serverNow\":100,\"expiresAt\":15100,\"raw\":16}";
  TEST_ASSERT_TRUE(transit::parsePreview(json, boot, command));
  TEST_ASSERT_EQUAL(15000, command.remainingMs);
  TEST_ASSERT_EQUAL(16, command.raw);
  TEST_ASSERT_FALSE(transit::parsePreview(json, "wrong", command));
  TEST_ASSERT_FALSE(transit::parsePreview("{}", boot, command));
  TEST_ASSERT_FALSE(transit::parsePreview(std::string(4097, 'x'), boot, command));
  auto bad = json;
  bad.replace(bad.find("16}"), 3, "65}");
  TEST_ASSERT_FALSE(transit::parsePreview(bad, boot, command));
  TEST_ASSERT_EQUAL(16, command.raw);
  TEST_ASSERT_TRUE(transit::parsePreview(
      "{\"boot\":\"" + boot + "\",\"generation\":2,\"serverNow\":100,\"expiresAt\":0,\"raw\":null}",
      boot, command));
  TEST_ASSERT_FALSE(command.active);
}
void preview_thirty_second_lease_and_calibration_steps() {
  TEST_ASSERT_EQUAL(30000, transit::PreviewTtlMs);
  TEST_ASSERT_EQUAL(64, transit::PreviewMaximumRaw);
  transit::BrightnessPreview preview;
  uint64_t generation = 0;
  for (const auto raw : {16, 32, 48, 64}) {
    TEST_ASSERT_TRUE(
        preview.receive({++generation, 30000, static_cast<uint8_t>(raw), true}, 100, 200));
    TEST_ASSERT_TRUE(preview.active(30099));
    TEST_ASSERT_EQUAL(raw, preview.brightness(30099, 4));
    TEST_ASSERT_FALSE(preview.active(30100));
    TEST_ASSERT_EQUAL(4, preview.brightness(30100, 4));
  }
  // Source matters even when normal and preview both produce raw 4.
  TEST_ASSERT_TRUE(preview.receive({++generation, 30000, 4, true}, 31000, 31100));
  TEST_ASSERT_TRUE(preview.active(31100));
  TEST_ASSERT_EQUAL(4, preview.brightness(31100, 4));
  preview.disconnect();
  TEST_ASSERT_FALSE(preview.active(31101));
  TEST_ASSERT_EQUAL(4, preview.brightness(31101, 4));
  TEST_ASSERT_TRUE(preview.receive({++generation, 30000, 0, true}, 32000, 32100));
  TEST_ASSERT_EQUAL(0, preview.brightness(32100, 4));
  TEST_ASSERT_TRUE(preview.receive({++generation, 0, 0, false}, 33000, 33100));
  TEST_ASSERT_EQUAL(4, preview.brightness(33100, 4));
  transit::BrightnessPreview reboot;
  TEST_ASSERT_EQUAL(4, reboot.brightness(0, 4));
}
void saved_brightness_validation_mapping_and_reboot_cache() {
  transit::BrightnessSettings settings;
  TEST_ASSERT_TRUE(
      transit::parseBrightnessSettings("{\"configurationRevision\":8,\"maximumRaw\":36,"
                                       "\"brightness\":{\"mode\":\"manual\",\"level\":100}}",
                                       settings));
  TEST_ASSERT_EQUAL(36, transit::effectiveBrightness(settings, 0, false, 4));
  TEST_ASSERT_EQUAL(0, transit::brightnessRaw(0, 36));
  TEST_ASSERT_EQUAL(36, transit::brightnessRaw(100, 36));
  const auto cache = transit::brightnessRecord(settings);
  transit::BrightnessSettings reboot;
  TEST_ASSERT_TRUE(transit::parseBrightnessSettings(cache, reboot));
  TEST_ASSERT_EQUAL(36, transit::effectiveBrightness(reboot, 0, false, 4));
  TEST_ASSERT_FALSE(transit::parseBrightnessSettings("corrupt", reboot));
  TEST_ASSERT_EQUAL(36, transit::effectiveBrightness(reboot, 0, false, 4));
  TEST_ASSERT_FALSE(
      transit::parseBrightnessSettings("{\"configurationRevision\":8,\"maximumRaw\":36,"
                                       "\"brightness\":{\"mode\":\"manual\",\"level\":101}}",
                                       settings));
}
void optional_display_direction_parses() {
  Feed feed;
  const auto json = edited([](JsonDocument &doc) {
    doc["stops"][0]["groups"][0]["direction"] = "left";
    doc["stops"][0]["groups"][1]["direction"] = "future";
  });
  TEST_ASSERT_TRUE(parseFeed(json, feed) == ParseResult::Ok);
  TEST_ASSERT_TRUE(feed.stops[0].groups[0].direction == DisplayDirection::Left);
  TEST_ASSERT_TRUE(feed.stops[0].groups[1].direction == DisplayDirection::None);
}
void minimal_band_direction_cutouts() {
  ArrivalRenderer renderer;
  Framebuffer frame(64, 32);
  View view;
  view.stops.resize(1);
  view.stops[0].groups.resize(1);
  auto &group = view.stops[0].groups.front();
  group.line = "H4";
  group.lineColor = "#00A6D6";
  group.arrivals = {{601000, Provenance::Realtime, {}, {}},
                    {961000, Provenance::Scheduled, {}, {}}};
  renderer.setLayout(DisplayLayout::MinimalBand);
  renderer.render(frame, view, 1000, 0);
  const auto baseline = frame;
  group.direction = DisplayDirection::Left;
  renderer.render(frame, view, 1000, 0);
  TEST_ASSERT_EQUAL_HEX32(0, frame.pixel(53, 6));
  for (int y = 16; y < 32; ++y)
    for (int x = 0; x < 64; ++x)
      TEST_ASSERT_EQUAL_HEX32(baseline.pixel(x, y), frame.pixel(x, y));
  for (auto layout : {DisplayLayout::Standard, DisplayLayout::TwoArrivals,
                      DisplayLayout::Minimal, DisplayLayout::MinimalOutline}) {
    renderer.setLayout(layout);
    group.direction = DisplayDirection::None;
    renderer.render(frame, view, 1000, 0);
    const auto without = frame;
    group.direction = DisplayDirection::Down;
    renderer.render(frame, view, 1000, 0);
    for (int y = 0; y < 32; ++y)
      for (int x = 0; x < 64; ++x)
        TEST_ASSERT_EQUAL_HEX32(without.pixel(x, y), frame.pixel(x, y));
  }
}
void minimal_band_keeps_units_and_marker_aligned() {
  ArrivalRenderer renderer;
  renderer.setLayout(DisplayLayout::MinimalBand);
  Framebuffer frame(64, 32);
  View view;
  view.stops.resize(1);
  view.stops[0].groups.resize(1);
  auto &group = view.stops[0].groups.front();
  group.line = "L7";
  group.lineColor = "#AE621C";
  group.arrivals = {{1001, Provenance::Realtime, {}, {}},
                    {1000 + 9 * 60000, Provenance::Scheduled, {}, {}},
                    {1000 + 119 * 60000, Provenance::Scheduled, {}, {}}};
  renderer.render(frame, view, 1000, 0);
  for (int y = 2; y <= 10; ++y) {
    for (int x = 16; x < 19; ++x)
      TEST_ASSERT_EQUAL(0, frame.pixel(x, y));
    for (int x = 19; x <= 61; ++x)
      TEST_ASSERT_EQUAL_HEX32(0xae621c, frame.pixel(x, y));
  }
  TEST_ASSERT_EQUAL_HEX32(0xe8eee8, frame.pixel(27, 19));
  TEST_ASSERT_EQUAL_HEX32(0xe8eee8, frame.pixel(59, 19));
  TEST_ASSERT_EQUAL_HEX32(0xffaa00, frame.pixel(59, 29));
  TEST_ASSERT_EQUAL_HEX32(0xffaa00, frame.pixel(60, 28));
  group.line = "H16";
  group.arrivals.clear();
  renderer.render(frame, view, 1000, 0);
  TEST_ASSERT_EQUAL_HEX32(0, frame.pixel(22, 2));
  TEST_ASSERT_EQUAL_HEX32(0xae621c, frame.pixel(25, 2));
  TEST_ASSERT_EQUAL_HEX32(0x777777, frame.pixel(14, 22));
  TEST_ASSERT_EQUAL_HEX32(0x777777, frame.pixel(46, 22));
  group.line = "LONGIDENTIFIER123456";
  for (int minutes = 0; minutes <= 120; ++minutes) {
    group.arrivals = {{1001 + minutes * 60000, Provenance::Scheduled, {}, {}},
                      {1001 + minutes * 60000, Provenance::Scheduled, {}, {}}};
    renderer.render(frame, view, 1000, 0);
    TEST_ASSERT_EQUAL_HEX32(0xae621c, frame.pixel(54, 10));
    for (int y = 0; y < 32; ++y) {
      TEST_ASSERT_EQUAL(0, frame.pixel(1, y));
      TEST_ASSERT_EQUAL(0, frame.pixel(62, y));
    }
    for (int y = 16; y < 32; ++y)
      for (int x : {0, 1, 30, 31, 32, 33, 62, 63})
        TEST_ASSERT_EQUAL(0, frame.pixel(x, y));
  }
}

void orientation_record_and_live_changes() {
  // Control shape from feed 5fd877e, before the optional orientation field.
  const std::string prefix =
      R"({"boot":"abc","generation":1,"serverNow":10,"raw":null,"expiresAt":0,"acceptedAt":0,)"
      R"("configurationRevision":2,"maximumRaw":36,"layout":"minimal-outline",)"
      R"("brightness":{"mode":"manual","level":50})";
  BrightnessSettings s;
  PreviewCommand command;
  TEST_ASSERT_TRUE(parsePreview(prefix + "}", "abc", command));
  TEST_ASSERT_TRUE(parseBrightnessSettings(prefix + "}", s));
  TEST_ASSERT_EQUAL(0, s.orientation);
  TEST_ASSERT_TRUE(s.layout == DisplayLayout::MinimalOutline);
  TEST_ASSERT_TRUE(restoreBrightnessSettings(prefix + "}", s));
  TEST_ASSERT_EQUAL(0, s.orientation);
  const auto legacy = brightnessRecord(s);
  for (int degrees : {0, 180, 0}) {
    const auto response = prefix + ",\"orientation\":" + std::to_string(degrees) + "}";
    TEST_ASSERT_TRUE(parsePreview(response, "abc", command));
    TEST_ASSERT_TRUE(parseBrightnessSettings(response, s));
    TEST_ASSERT_EQUAL(degrees, s.orientation);
    const auto record = brightnessRecord(s);
    TEST_ASSERT_EQUAL(degrees == 0, legacy == record);
    BrightnessSettings restored;
    TEST_ASSERT_TRUE(restoreBrightnessSettings(record, restored));
    TEST_ASSERT_EQUAL(degrees, restored.orientation);
    TEST_ASSERT_EQUAL(18, effectiveBrightness(restored, 0, false, 4));
    TEST_ASSERT_TRUE(record == brightnessRecord(restored));
    for (const char *bad : {"90", "270", "-180", "180.5", "true", "null", "\"180\"", "[]"}) {
      TEST_ASSERT_FALSE(parseBrightnessSettings(prefix + ",\"orientation\":" + bad + "}", s));
      TEST_ASSERT_TRUE(record == brightnessRecord(s));
    }
  }
}

void physical_output_rotates_both_axes() {
  for (int w : {64, 7}) {
    const int h = w == 64 ? 32 : 3;
    Framebuffer original(w, h), normal(w, h), rotated(w, h), twice(w, h);
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        original.pixel(x, y, 1 + x + w * y);
    const auto output = [](const Framebuffer &input, int degrees, Framebuffer &dest) {
      outputPixels(input, degrees, [&](int x, int y, Color c) { dest.pixel(x, y, c); });
    };
    output(original, 0, normal);
    output(original, 180, rotated);
    output(rotated, 180, twice);
    TEST_ASSERT_EQUAL(1, rotated.pixel(w - 1, h - 1));
    TEST_ASSERT_EQUAL(w, rotated.pixel(0, h - 1));
    TEST_ASSERT_EQUAL(w * (h - 1) + 1, rotated.pixel(w - 1, 0));
    TEST_ASSERT_EQUAL(w * h, rotated.pixel(0, 0));
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        const Color expected = 1 + x + w * y;
        TEST_ASSERT_EQUAL(expected, original.pixel(x, y));
        TEST_ASSERT_EQUAL(expected, normal.pixel(x, y));
        TEST_ASSERT_EQUAL(expected, rotated.pixel(w - 1 - x, h - 1 - y));
        TEST_ASSERT_EQUAL(expected, twice.pixel(x, y));
      }
  }
}

void physical_output_preserves_all_layouts() {
  const auto snapshot = sample();
  const auto now = snapshot.feed.generatedAt;
  const auto view = viewAt(snapshot, now, 1000, true);
  for (auto layout : {DisplayLayout::Standard, DisplayLayout::TwoArrivals, DisplayLayout::Minimal,
                      DisplayLayout::MinimalOutline, DisplayLayout::MinimalBand}) {
    ArrivalRenderer renderer;
    renderer.setLayout(layout);
    Framebuffer frame(64, 32);
    renderer.render(frame, view, now, 0);
    for (int degrees : {0, 180}) {
      int count = 0;
      outputPixels(frame, degrees, [&](int x, int y, Color color) {
        ++count;
        const int sx = degrees == 180 ? frame.width() - 1 - x : x;
        const int sy = degrees == 180 ? frame.height() - 1 - y : y;
        TEST_ASSERT_EQUAL_HEX32(frame.pixel(sx, sy), color);
      });
      TEST_ASSERT_EQUAL(frame.width() * frame.height(), count);
    }
  }
}

void display_layout_configuration_roundtrips() {
  const std::string names[] = {"standard", "two-arrivals", "minimal", "minimal-outline", "minimal-band"};
  const DisplayLayout layouts[] = {DisplayLayout::Standard, DisplayLayout::TwoArrivals,
                                   DisplayLayout::Minimal, DisplayLayout::MinimalOutline,
                                   DisplayLayout::MinimalBand};
  for (size_t i = 0; i < 5; ++i) {
    const std::string input = "{\"configurationRevision\":1,\"maximumRaw\":36,\"layout\":\"" +
                              names[i] + "\",\"brightness\":null}";
    BrightnessSettings settings;
    TEST_ASSERT_TRUE(parseBrightnessSettings(input, settings));
    TEST_ASSERT_TRUE(settings.layout == layouts[i]);
    const auto record = brightnessRecord(settings);
    TEST_ASSERT_TRUE(record.find(std::string("\"layout\":\"") + names[i] + "\"") !=
                     std::string::npos);
  }
}
void daily_brightness_schedule_madrid_dst_and_preview_restore() {
  transit::BrightnessSettings s;
  const std::string record = "{\"configurationRevision\":9,\"maximumRaw\":36,\"brightness\":{"
                             "\"mode\":\"automatic\",\"timezone\":\"Europe/"
                             "Madrid\",\"entries\":[{\"start\":\"22:00\",\"level\":0},{\"start\":"
                             "\"07:00\",\"level\":100}]}}";
  TEST_ASSERT_TRUE(transit::parseBrightnessSettings(record, s));
  TEST_ASSERT_EQUAL(420, s.entries[0].minute);
  // 2026-11-21 06:00 UTC = 07:00 Madrid; cached policy operates without a backend.
  TEST_ASSERT_EQUAL(0, transit::effectiveBrightness(s, 1795237200, true, 4));
  TEST_ASSERT_EQUAL(36, transit::effectiveBrightness(s, 1795240800, true, 4));
  TEST_ASSERT_EQUAL(4, transit::effectiveBrightness(s, 1795240800, false, 4));
  TEST_ASSERT_EQUAL(119, transit::madridMinuteAt(1774745940)); // Mar29 00:59 UTC ->01:59
  TEST_ASSERT_EQUAL(180, transit::madridMinuteAt(1774746000)); // Mar29 01:00 UTC ->03:00
  TEST_ASSERT_EQUAL(179, transit::madridMinuteAt(1792889940)); // Oct25 00:59 UTC ->02:59
  TEST_ASSERT_EQUAL(120, transit::madridMinuteAt(1792890000)); // Oct25 01:00 UTC ->02:00
  transit::BrightnessPreview preview;
  preview.receive({1, 30000, 0, true}, 0, 10);
  TEST_ASSERT_EQUAL(0,
                    preview.brightness(20, transit::effectiveBrightness(s, 1795240800, true, 4)));
  TEST_ASSERT_EQUAL(
      36, preview.brightness(30000, transit::effectiveBrightness(s, 1795240800, true, 4)));
  preview.receive({2, 30000, 10, true}, 31000, 31010);
  preview.disconnect();
  TEST_ASSERT_EQUAL(
      0, preview.brightness(31020, transit::effectiveBrightness(s, 1795237200, true, 4)));
  transit::BrightnessSettings reboot;
  TEST_ASSERT_TRUE(transit::parseBrightnessSettings(transit::brightnessRecord(s), reboot));
  TEST_ASSERT_EQUAL(36, transit::effectiveBrightness(reboot, 1795240800, true, 4));
}

void brightness_schedule_validation_and_dst_policy() {
  const auto parse = [](const std::string &entries, transit::BrightnessSettings &out) {
    return transit::parseBrightnessSettings(
        "{\"configurationRevision\":10,\"maximumRaw\":36,\"brightness\":{\"mode\":\"automatic\","
        "\"timezone\":\"Europe/Madrid\",\"entries\":[" +
            entries + "]}}",
        out);
  };
  transit::BrightnessSettings s;
  std::string entries;
  for (int i = 0; i < 6; ++i) {
    if (i)
      entries += ",";
    entries += "{\"start\":\"0" + std::to_string(i) + ":00\",\"level\":50}";
    TEST_ASSERT_EQUAL(i < 5, parse(entries, s));
  }
  TEST_ASSERT_FALSE(parse("", s));
  TEST_ASSERT_FALSE(parse("{\"start\":\"24:00\",\"level\":0}", s));
  TEST_ASSERT_FALSE(
      parse("{\"start\":\"01:00\",\"level\":0},{\"start\":\"01:00\",\"level\":1}", s));
  TEST_ASSERT_TRUE(parse("{\"start\":\"01:00\",\"level\":0},{\"start\":\"02:30\",\"level\":100},{"
                         "\"start\":\"04:00\",\"level\":50}",
                         s));
  TEST_ASSERT_EQUAL(0, transit::effectiveBrightness(s, 1774745940, true, 4));
  TEST_ASSERT_EQUAL(36, transit::effectiveBrightness(s, 1774746000, true, 4));
  TEST_ASSERT_EQUAL(36, transit::effectiveBrightness(s, 1792889940, true, 4));
  TEST_ASSERT_EQUAL(0, transit::effectiveBrightness(s, 1792890000, true, 4));
  TEST_ASSERT_EQUAL(36, transit::effectiveBrightness(s, 1792891800, true, 4));
}
int main() {
  UNITY_BEGIN();
  RUN_TEST(brightness_schedule_validation_and_dst_policy);
  RUN_TEST(saved_brightness_validation_mapping_and_reboot_cache);
  RUN_TEST(orientation_record_and_live_changes);
  RUN_TEST(physical_output_rotates_both_axes);
  RUN_TEST(physical_output_preserves_all_layouts);
  RUN_TEST(display_layout_configuration_roundtrips);
  RUN_TEST(optional_display_direction_parses);
  RUN_TEST(minimal_band_direction_cutouts);
  RUN_TEST(minimal_band_keeps_units_and_marker_aligned);
  RUN_TEST(daily_brightness_schedule_madrid_dst_and_preview_restore);
  RUN_TEST(preview_thirty_second_lease_and_calibration_steps);
  RUN_TEST(preview_deadlines_supersession_and_disconnect);
  RUN_TEST(preview_parser_is_bounded_and_transactional);
  RUN_TEST(fgc_scheduled_markers_are_hidden_in_all_layouts);
  RUN_TEST(scheduled_markers_follow_arrivals_for_every_operator);
  RUN_TEST(missing_arrivals_use_shared_placeholder);
  RUN_TEST(minimal_layouts_keep_maximum_arrivals_large_and_badge_padding_even);
  RUN_TEST(scheduled_marker_fitting_and_parser_provenance);
  RUN_TEST(optional_operator_presentation);
  RUN_TEST(generic_operator_symbol_and_fallback);
  RUN_TEST(tram_identity_uses_existing_parser_and_renderer);
  RUN_TEST(fgc_local_fixture_uses_normal_state_and_renderer);
  RUN_TEST(interruption_retains_feed_and_recovers);
  RUN_TEST(interruption_still_expires_predictions);
  RUN_TEST(protocol_fixture);
  RUN_TEST(forward_compatibility);
  RUN_TEST(legacy_fields);
  RUN_TEST(reject_versions_transactionally);
  RUN_TEST(reject_bad_fields);
  RUN_TEST(bounded_resources);
  RUN_TEST(preserve_identifiers_and_color);
  RUN_TEST(countdown_boundaries);
  RUN_TEST(three_prediction_rows);
  RUN_TEST(three_prediction_framebuffer);
  RUN_TEST(freshness_boundary_and_monotonic_guard);
  RUN_TEST(clock_and_request_errors_suppress_arrivals);
  RUN_TEST(partial_scheduled_and_expiry);
  RUN_TEST(expiry_is_local_and_does_not_mutate_feed);
  RUN_TEST(request_path_and_credentials);
  RUN_TEST(http_failures_and_backoff);
  RUN_TEST(personalized_feed_states);
  RUN_TEST(persistent_identity_validation);
  RUN_TEST(pagination_capacity_and_order);
  RUN_TEST(label_reveal_and_utf8);
  RUN_TEST(raster_determinism_and_paging);
  RUN_TEST(diagnostics_and_clipping);
  RUN_TEST(fixture_line_colors);
  RUN_TEST(explicit_color_precedes_fallback);
  RUN_TEST(missing_color_stays_neutral);
  RUN_TEST(framebuffer_preserves_rgb);
  RUN_TEST(badge_contrast_pairs);
  RUN_TEST(badge_typography_comparisons);
  RUN_TEST(pagination_without_indicators);
  RUN_TEST(destination_wrapping_and_geometry);
  RUN_TEST(explicit_destination_rows_scroll_and_reset);
  RUN_TEST(explicit_badge_foregrounds);
  RUN_TEST(bus_stop_badge_is_independent_of_line_colors);
  RUN_TEST(operational_badge_uses_regular_x);
  RUN_TEST(brightness_presets_are_bounded);
  RUN_TEST(v23_contrast_uses_operational_c2);
  RUN_TEST(reviewed_raster_regression);
  return UNITY_END();
}
