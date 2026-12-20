#include <cassert>
#include <cstdint>
#include <cstring>

#include "ce_config.hpp"
#include "clock_birthday_theme.hpp"
#include "clock_presentation_transition.hpp"
#include "clock_state.hpp"
#include "clock_text_renderer.hpp"
#include "compact_clock_font.hpp"
#include "display_time.hpp"
#include "informational_overlay.hpp"
#include "presentation_state.hpp"
#include "special_day.hpp"
#include "ws2812_pixels.hpp"

#if defined(AAC_BUILD_PROFILE_DEVELOPMENT) && defined(AAC_DISPLAY_WS2812)
#include "dev_console.hpp"
#endif

namespace {

ws2812_display::Rgb pixelAt(const ws2812_display::Pixels& pixels, int x,
                             int y) {
  uint16_t raw = 0U;
  assert(ws2812_display::logicalToRaw(x, y, raw));
  return pixels.at(raw);
}

bool sameRgb(const ws2812_display::Rgb& a, const ws2812_display::Rgb& b) {
  return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

bool isBlack(const ws2812_display::Rgb& c) {
  return c.red == 0U && c.green == 0U && c.blue == 0U;
}

nmea::Utc makeUtc(uint16_t y, uint8_t mo, uint8_t d, uint8_t h, uint8_t mi,
                  uint8_t s) {
  nmea::Utc u;
  u.year = y;
  u.month = mo;
  u.day = d;
  u.hour = h;
  u.minute = mi;
  u.second = s;
  return u;
}

presentation::State makePresentation(
    const nmea::Utc& utc, clock_model::TimeQuality quality, uint32_t now_us,
    presentation::DisplayZone zone = presentation::DisplayZone::eastern) {
  clock_model::State clock;
  clock.quality = quality;
  clock.satellites.valid = true;
  clock.satellites.used = 8U;
  if (quality == clock_model::TimeQuality::locked) {
    clock.gps_valid = true;
    clock.pps_present = true;
    clock.pps_locked = true;
    clock.utc_valid = true;
    clock.utc = utc;
    clock.utc_seconds = clock_model::toUnix(utc);
  } else if (quality == clock_model::TimeQuality::holdover ||
             quality == clock_model::TimeQuality::holdover_expired) {
    clock.holdover_utc = utc;
    clock.holdover_utc_seconds = clock_model::toUnix(utc);
    clock.holdover_elapsed_s =
        quality == clock_model::TimeQuality::holdover_expired ? 86400U : 120U;
  }
  clock_model::Pulse pulse;
  pulse.seen = (quality == clock_model::TimeQuality::locked);
  pulse.sequence = 10U;
  pulse.at_us = now_us;
  presentation::State state;
  state.clock = clock;
  state.pulse = pulse;
  state.now_us = now_us;
  state.zone = zone;
  return state;
}

void assertRow7AndCol31Clear(const ws2812_display::Pixels& pixels) {
  for (int x = 0; x < ws2812_display::logical_width; ++x) {
    assert(isBlack(pixelAt(pixels, x, 7)));
  }
  for (int y = 0; y < ws2812_display::logical_height; ++y) {
    assert(isBlack(pixelAt(pixels, 31, y)));
  }
}

void testCalendarDatesAndUtcBoundaries() {
  // All three birthdays (Feb 28, Apr 22 Easter egg, Sep 8) resolve to
  // Theme::birthday with distinct occasions and match ce_config::birthdays.
  assert(ce_config::birthdays.count == 3U);
  assert(special_day::resolveTheme(2, 28) == special_day::Theme::birthday);
  assert(special_day::resolveOccasion(2, 28) ==
         special_day::Occasion::birthday_mardell);
  assert(special_day::resolveTheme(4, 22) == special_day::Theme::birthday);
  assert(special_day::resolveOccasion(4, 22) ==
         special_day::Occasion::birthday_easter_egg);
  assert(special_day::resolveTheme(9, 8) == special_day::Theme::birthday);
  assert(special_day::resolveOccasion(9, 8) ==
         special_day::Occasion::birthday_dad);

  // Adjacent dates resolve to Theme::none.
  assert(special_day::resolveTheme(2, 27) == special_day::Theme::none);
  assert(special_day::resolveTheme(2, 29) == special_day::Theme::none);
  assert(special_day::resolveTheme(3, 1) == special_day::Theme::none);
  assert(special_day::resolveTheme(4, 21) == special_day::Theme::none);
  assert(special_day::resolveTheme(4, 23) == special_day::Theme::none);
  assert(special_day::resolveTheme(9, 7) == special_day::Theme::none);
  assert(special_day::resolveTheme(9, 9) == special_day::Theme::none);

  // Annual holidays resolve to their dedicated themes (not birthday).
  assert(special_day::resolveOccasion(7, 4) ==
         special_day::Occasion::independence_day);
  assert(special_day::resolveTheme(7, 4) ==
         special_day::Theme::independence_day);
  assert(special_day::resolveOccasion(10, 31) == special_day::Occasion::halloween);
  assert(special_day::resolveTheme(10, 31) == special_day::Theme::halloween);
  assert(special_day::resolveOccasion(12, 25) == special_day::Occasion::christmas);
  assert(special_day::resolveTheme(12, 25) == special_day::Theme::christmas);

  // Local Eastern (EST = UTC-5) date boundary for February 28:
  // 2026-02-28 04:59:59 UTC == 2026-02-27 23:59:59 EST -> NOT birthday yet.
  auto st = makePresentation(makeUtc(2026, 2, 28, 4, 59, 59),
                             clock_model::TimeQuality::locked, 1000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::none);

  // 2026-02-28 05:00:00 UTC == 2026-02-28 00:00:00 EST -> birthday starts!
  st = makePresentation(makeUtc(2026, 2, 28, 5, 0, 0),
                        clock_model::TimeQuality::locked, 2000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::birthday);

  // 2026-03-01 04:59:59 UTC == 2026-02-28 23:59:59 EST -> still birthday!
  st = makePresentation(makeUtc(2026, 3, 1, 4, 59, 59),
                        clock_model::TimeQuality::locked, 3000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::birthday);

  // 2026-03-01 05:00:00 UTC == 2026-03-01 00:00:00 EST -> birthday ended!
  st = makePresentation(makeUtc(2026, 3, 1, 5, 0, 0),
                        clock_model::TimeQuality::locked, 4000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::none);

  // Local Eastern (EDT = UTC-4) date boundary for April 22:
  st = makePresentation(makeUtc(2026, 4, 22, 3, 59, 59),
                        clock_model::TimeQuality::locked, 4500U);
  assert(special_day::resolveTheme(st) == special_day::Theme::none);
  st = makePresentation(makeUtc(2026, 4, 22, 4, 0, 0),
                        clock_model::TimeQuality::locked, 4600U);
  assert(special_day::resolveTheme(st) == special_day::Theme::birthday);
  st = makePresentation(makeUtc(2026, 4, 23, 3, 59, 59),
                        clock_model::TimeQuality::locked, 4700U);
  assert(special_day::resolveTheme(st) == special_day::Theme::birthday);
  st = makePresentation(makeUtc(2026, 4, 23, 4, 0, 0),
                        clock_model::TimeQuality::locked, 4800U);
  assert(special_day::resolveTheme(st) == special_day::Theme::none);

  // Local Eastern (EDT = UTC-4) date boundary for September 8:
  st = makePresentation(makeUtc(2026, 9, 8, 3, 59, 59),
                        clock_model::TimeQuality::locked, 5000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::none);
  st = makePresentation(makeUtc(2026, 9, 8, 4, 0, 0),
                        clock_model::TimeQuality::locked, 6000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::birthday);
  st = makePresentation(makeUtc(2026, 9, 9, 3, 59, 59),
                        clock_model::TimeQuality::locked, 7000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::birthday);
  st = makePresentation(makeUtc(2026, 9, 9, 4, 0, 0),
                        clock_model::TimeQuality::locked, 8000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::none);

  // Unsynced state never activates a theme.
  st = makePresentation(makeUtc(2026, 2, 28, 12, 0, 0),
                        clock_model::TimeQuality::unsynced, 9000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::none);

  // Holdover and holdover-expired preserve local-date special-day selection.
  st = makePresentation(makeUtc(2026, 2, 28, 5, 0, 0),
                        clock_model::TimeQuality::holdover, 10000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::birthday);
  st = makePresentation(makeUtc(2026, 9, 8, 4, 0, 0),
                        clock_model::TimeQuality::holdover_expired, 11000U);
  assert(special_day::resolveTheme(st) == special_day::Theme::birthday);
}

void testStartupNoSpuriousCelebration() {
  clock_birthday_theme::State bday;
  // Startup directly on Feb 28 at 12:00 must show persistent candles, NOT cake.
  auto res = bday.update(true, true, 2, 28, 12, 0, false, false, false, 1000U);
  assert(res.changed);
  assert(bday.candlesActive());
  assert(!bday.cakeActive());
  assert(!bday.cakePending());
  assert(!bday.balloonsActive());
  assert(!bday.ditherRequested());

  // Startup directly on Sep 8 at 15:12 must show persistent candles, NOT balloons.
  bday.reset();
  res = bday.update(true, true, 9, 8, 15, 12, false, false, false, 1000U);
  assert(res.changed);
  assert(bday.candlesActive());
  assert(!bday.balloonsActive());
  assert(!bday.ditherRequested());
}

void testMidnightActivationAndExpiration() {
  clock_presentation_transition::State trans;
  clock_birthday_theme::State bday;

  uint32_t now = 1000000U;
  // Settle on Feb 27 23:59 ("11:59").
  const int x_1159 = (32 - compact_clock_font::textWidth("11:59")) / 2;
  const int x_1200 = (32 - compact_clock_font::textWidth("12:00")) / 2;
  trans.update(true, 23, 59, "11:59", x_1159, now);
  bday.update(true, false, 2, 27, 23, 59, trans.primaryBusy(),
              trans.recenterActive(), trans.midnightStarfieldActive(), now);
  assert(!bday.active());

  // Advance to Feb 28 00:00 ("12:00"): Midnight transition starts first;
  // birthday activates and queues 00:00 cake behind Midnight primary!
  now += 1000000U;
  trans.update(true, 0, 0, "12:00", x_1200, now);
  assert(trans.midnightActive());
  assert(trans.primaryBusy());
  bday.update(true, true, 2, 28, 0, 0, trans.primaryBusy(),
              trans.recenterActive(), trans.midnightStarfieldActive(), now);
  assert(bday.active());
  assert(bday.cakePending());
  assert(!bday.cakeActive());  // Must NOT interrupt Midnight primary.

  // Step through Midnight primary transition until it finishes.
  unsigned safety = 0U;
  while (trans.primaryBusy() && safety < 400U) {
    now += 50000U;
    trans.update(true, 0, 0, "12:00", x_1200, now);
    bday.update(true, true, 2, 28, 0, 0, trans.primaryBusy(),
                trans.recenterActive(), trans.midnightStarfieldActive(), now);
    assert(!bday.cakeActive());
    ++safety;
  }
  assert(!trans.primaryBusy());
  assert(trans.midnightStarfieldActive());
  assert(bday.cakePending());

  // Defer gap (600 ms) arms on first post-primary tick, then launches cake.
  now += 50000U;
  trans.update(true, 0, 0, "12:00", x_1200, now);
  bday.update(true, true, 2, 28, 0, 0, trans.primaryBusy(),
              trans.recenterActive(), trans.midnightStarfieldActive(), now);
  assert(!bday.cakeActive());

  now += clock_birthday_theme::kCakeDeferHoldUs;
  trans.update(true, 0, 0, "12:00", x_1200, now);
  bday.update(true, true, 2, 28, 0, 0, trans.primaryBusy(),
              trans.recenterActive(), trans.midnightStarfieldActive(), now);
  assert(bday.cakeActive());
  assert(bday.mode() == clock_birthday_theme::Mode::cake_rise);
  assert(bday.ditherRequested());

  // Run full cake (rise -> hold -> dissolve -> candles).
  bool saw_hold = false;
  bool saw_dissolve = false;
  for (unsigned i = 0U; i < 300U && bday.cakeActive(); ++i) {
    now += 50000U;
    trans.update(true, 0, 0, "12:00", x_1200, now);
    bday.update(true, true, 2, 28, 0, 0, trans.primaryBusy(),
                trans.recenterActive(), trans.midnightStarfieldActive(), now);
    if (bday.mode() == clock_birthday_theme::Mode::cake_hold) saw_hold = true;
    if (bday.mode() == clock_birthday_theme::Mode::cake_dissolve)
      saw_dissolve = true;
  }
  assert(saw_hold);
  assert(saw_dissolve);
  assert(!bday.cakeActive());
  assert(bday.candlesActive());
  assert(!bday.ditherRequested());
  assert(trans.midnightStarfieldActive());

  // At 00:05 Midnight starfield ends; candles continue normally.
  const int x_1205 = (32 - compact_clock_font::textWidth("12:05")) / 2;
  now += 500000U;
  trans.update(true, 0, 5, "12:05", x_1205, now);
  bday.update(true, true, 2, 28, 0, 5, trans.primaryBusy(),
              trans.recenterActive(), trans.midnightStarfieldActive(), now);
  assert(!trans.midnightStarfieldActive());
  assert(bday.candlesActive());

  // End of birthday: Feb 28 23:59 -> Mar 1 00:00 cleanly returns to normal.
  now += 500000U;
  trans.update(true, 23, 59, "11:59", x_1159, now);
  bday.update(true, true, 2, 28, 23, 59, trans.primaryBusy(),
              trans.recenterActive(), trans.midnightStarfieldActive(), now);
  assert(bday.active());

  now += 1000000U;
  trans.update(true, 0, 0, "12:00", x_1200, now);
  const auto exit_res =
      bday.update(true, false, 3, 1, 0, 0, trans.primaryBusy(),
                  trans.recenterActive(), trans.midnightStarfieldActive(), now);
  assert(exit_res.changed);
  assert(!bday.active());
  assert(!bday.cakePending());
  assert(!bday.cakeActive());
  assert(!bday.candlesActive());
  assert(!bday.ditherRequested());
}

void testMajorTransitionsAndDuplicatePrevention() {
  // Check SixAM, Noon, SixPM, and ordinary hour (9:59 -> 10:00) coordination.
  const struct {
    uint8_t prev_h;
    const char* prev_txt;
    uint8_t next_h;
    const char* next_txt;
  } cases[] = {
      {5, "5:59", 6, "6:00"},
      {9, "9:59", 10, "10:00"},
      {11, "11:59", 12, "12:00"},
      {17, "5:59", 18, "6:00"},
  };
  for (const auto& c : cases) {
    clock_presentation_transition::State trans;
    clock_birthday_theme::State bday;
    uint32_t now = 100000U;
    const int x0 = (32 - compact_clock_font::textWidth(c.prev_txt)) / 2;
    const int x1 = (32 - compact_clock_font::textWidth(c.next_txt)) / 2;
    trans.update(true, c.prev_h, 59, c.prev_txt, x0, now);
    bday.update(true, true, 9, 8, c.prev_h, 59, trans.primaryBusy(),
                trans.recenterActive(), trans.midnightStarfieldActive(), now);
    assert(bday.candlesActive());

    now += 1000000U;
    trans.update(true, c.next_h, 0, c.next_txt, x1, now);
    assert(trans.primaryBusy());
    bday.update(true, true, 9, 8, c.next_h, 0, trans.primaryBusy(),
                trans.recenterActive(), trans.midnightStarfieldActive(), now);
    assert(bday.cakePending());
    assert(!bday.cakeActive());

    // Wait for primary transition + recenter to finish.
    unsigned guard = 0U;
    while ((trans.primaryBusy() || trans.recenterActive()) && guard < 500U) {
      now += 50000U;
      trans.update(true, c.next_h, 0, c.next_txt, x1, now);
      bday.update(true, true, 9, 8, c.next_h, 0, trans.primaryBusy(),
                  trans.recenterActive(), trans.midnightStarfieldActive(), now);
      assert(!bday.cakeActive());
      ++guard;
    }
    assert(!trans.primaryBusy());
    assert(!trans.recenterActive());

    // Arm defer timer, then cross 600 ms -> cake starts.
    now += 10000U;
    bday.update(true, true, 9, 8, c.next_h, 0, false, false, false, now);
    now += clock_birthday_theme::kCakeDeferHoldUs;
    bday.update(true, true, 9, 8, c.next_h, 0, false, false, false, now);
    assert(bday.cakeActive());

    // Finish cake.
    for (unsigned i = 0U; i < 300U && bday.cakeActive(); ++i) {
      now += 50000U;
      bday.update(true, true, 9, 8, c.next_h, 0, false, false, false, now);
    }
    assert(bday.candlesActive());

    // Duplicate prevention: jittering 59 -> 0 again for same (9, 8, next_h)
    // must NOT trigger a second cake.
    now += 100000U;
    bday.update(true, true, 9, 8, c.prev_h, 59, false, false, false, now);
    now += 100000U;
    bday.update(true, true, 9, 8, c.next_h, 0, false, false, false, now);
    assert(!bday.cakePending());
    assert(!bday.cakeActive());
  }

  // Discontinuity (requalification jump) onto :00 or :12 must NOT trigger.
  clock_birthday_theme::State bday;
  uint32_t now = 500000U;
  bday.update(true, true, 2, 28, 13, 59, false, false, false, now);
  bday.notifyDiscontinuity();
  now += 1000000U;
  bday.update(true, true, 2, 28, 14, 0, false, false, false, now);
  assert(!bday.cakePending());
  assert(!bday.cakeActive());

  bday.notifyDiscontinuity();
  now += 1000000U;
  bday.update(true, true, 2, 28, 14, 12, false, false, false, now);
  assert(!bday.balloonsActive());
}

void testBalloonsSchedulingAndArbitration() {
  clock_birthday_theme::State bday;
  uint32_t now = 100000U;
  bday.update(true, true, 2, 28, 10, 11, false, false, false, now);
  assert(bday.candlesActive());

  // :11 -> :12 triggers balloons.
  now += 1000000U;
  bday.update(true, true, 2, 28, 10, 12, false, false, false, now);
  assert(bday.balloonsActive());
  assert(bday.ditherRequested());

  // Complete balloons -> returns to candles, dither off.
  for (unsigned i = 0U; i < 300U && bday.balloonsActive(); ++i) {
    now += 40000U;
    bday.update(true, true, 2, 28, 10, 12, false, false, false, now);
  }
  assert(bday.candlesActive());
  assert(!bday.ditherRequested());

  // :12 -> :13 does NOT trigger balloons.
  now += 1000000U;
  bday.update(true, true, 2, 28, 10, 13, false, false, false, now);
  assert(bday.candlesActive());

  // :27 -> :28 triggers balloons, and primary transition immediately yields them.
  now += 1000000U;
  bday.update(true, true, 2, 28, 10, 27, false, false, false, now);
  now += 1000000U;
  bday.update(true, true, 2, 28, 10, 28, false, false, false, now);
  assert(bday.balloonsActive());
  now += 100000U;
  bday.update(true, true, 2, 28, 10, 28, true, false, false, now);
  assert(bday.candlesActive());
  assert(!bday.balloonsActive());

  // :44 -> :45 suppressed if midnight_starfield_active is true.
  now += 1000000U;
  bday.update(true, true, 2, 28, 0, 44, false, false, true, now);
  now += 1000000U;
  bday.update(true, true, 2, 28, 0, 45, false, false, true, now);
  assert(!bday.balloonsActive());

  // :44 -> :45 in normal daytime triggers balloons.
  now += 1000000U;
  bday.update(true, true, 2, 28, 15, 44, false, false, false, now);
  now += 1000000U;
  bday.update(true, true, 2, 28, 15, 45, false, false, false, now);
  assert(bday.balloonsActive());
}

void testReadabilityAndOverlayProtection() {
  const ws2812_display::Rgb bg{0U, 0U, 0U};
  const ws2812_display::Rgb warm_white{255U, 255U, 220U};

  // Build an overlay frame for Feb 28 with active health & holdover.
  auto st = makePresentation(makeUtc(2026, 2, 28, 17, 34, 0),
                             clock_model::TimeQuality::holdover, 1000U);
  informational_overlay::ProofOverrides proof;
  const informational_overlay::Frame overlay =
      informational_overlay::makeFrame(st, true, 6U, proof);
  assert(overlay.day == 28U);
  assert(overlay.holdover);

  // 1. Two-pixel-wide candles across narrow ("1:11"), medium ("9:59"), and
  //    widest ("12:34"): outer bounds preserved, second column inward, 1-px
  //    flame shifting independently between both columns.
  const struct {
    const char* txt;
    int left_a;
    int left_b;
    int right_a;
    int right_b;
  } candle_cases[] = {
      {"1:11", 2, 3, 27, 28},
      {"9:59", 2, 3, 27, 28},
      {"12:34", 1, 2, 28, 29},
  };
  clock_birthday_theme::State bday;
  uint32_t candle_now = 1000U;
  bday.update(true, true, 2, 28, 12, 34, false, false, false, candle_now);
  for (const auto& cc : candle_cases) {
    const int x = (32 - compact_clock_font::textWidth(cc.txt)) / 2;
    ws2812_display::Pixels pixels;
    pixels.fill(bg);
    compact_clock_font::drawText(pixels, cc.txt, x, 0, warm_white);
    bday.renderCandles(pixels, cc.txt, x);
    assertRow7AndCol31Clear(pixels);

    // Every glyph pixel must stay exact warm_white.
    clock_dissolve::ClockMask mask;
    assert(clock_dissolve::buildMask(mask, cc.txt, x));
    for (uint8_t y = 0U; y < 7U; ++y) {
      for (uint8_t col = 0U; col < 31U; ++col) {
        if (mask.contains(col, y)) {
          assert(sameRgb(pixelAt(pixels, col, y), warm_white));
        }
      }
    }
    // Both candle bodies must be 2 pixels wide across y=3..6 with striping.
    for (int y = 3; y <= 6; ++y) {
      assert(!isBlack(pixelAt(pixels, cc.left_a, y)));
      assert(!isBlack(pixelAt(pixels, cc.left_b, y)));
      assert(!sameRgb(pixelAt(pixels, cc.left_a, y),
                      pixelAt(pixels, cc.left_b, y)));
      assert(!isBlack(pixelAt(pixels, cc.right_a, y)));
      assert(!isBlack(pixelAt(pixels, cc.right_b, y)));
      assert(!sameRgb(pixelAt(pixels, cc.right_a, y),
                      pixelAt(pixels, cc.right_b, y)));
    }
    // Each flame core on y=2 must be strictly 1 pixel wide.
    const bool lf_a = !isBlack(pixelAt(pixels, cc.left_a, 2));
    const bool lf_b = !isBlack(pixelAt(pixels, cc.left_b, 2));
    const bool rf_a = !isBlack(pixelAt(pixels, cc.right_a, 2));
    const bool rf_b = !isBlack(pixelAt(pixels, cc.right_b, 2));
    assert(lf_a != lf_b);
    assert(rf_a != rf_b);

    // Dark separation column(s) between candles and time glyphs.
    assert(isBlack(pixelAt(pixels, cc.left_b + 1, 4)));
    assert(isBlack(pixelAt(pixels, cc.right_a - 1, 4)));

    // Informational overlays remain intact after apply().
    informational_overlay::apply(pixels, overlay);
    assert(!isBlack(pixelAt(pixels, 27, 7)));  // Day 28 -> (27, 7)
    assert(!isBlack(pixelAt(pixels, 31, 4)));  // Health
  }

  // Verify both flames periodically shift across both columns independently.
  bool saw_left_a = false, saw_left_b = false;
  bool saw_right_a = false, saw_right_b = false;
  bool saw_asymmetric_shift = false;
  const int x_959 = (32 - compact_clock_font::textWidth("9:59")) / 2;
  for (unsigned t = 0U; t < 20U; ++t) {
    candle_now += clock_birthday_theme::kCandleStepIntervalUs;
    bday.update(true, true, 2, 28, 9, 59, false, false, false, candle_now);
    ws2812_display::Pixels p;
    p.fill(bg);
    bday.renderCandles(p, "9:59", x_959);
    const bool la = !isBlack(pixelAt(p, 2, 2));
    const bool lb = !isBlack(pixelAt(p, 3, 2));
    const bool ra = !isBlack(pixelAt(p, 27, 2));
    const bool rb = !isBlack(pixelAt(p, 28, 2));
    assert(la != lb);
    assert(ra != rb);
    if (la) saw_left_a = true;
    if (lb) saw_left_b = true;
    if (ra) saw_right_a = true;
    if (rb) saw_right_b = true;
    if (la != ra) saw_asymmetric_shift = true;
  }
  assert(saw_left_a && saw_left_b);
  assert(saw_right_a && saw_right_b);
  assert(saw_asymmetric_shift);

  // 2. Compact tiered cake silhouette (x=8..22), generous negative space, and
  //    artwork priority over overlapping digits (including candles & flames;
  //    NO negative-space black glyph masking).
  const char* wide_txt = "12:00";
  const int wide_x = (32 - compact_clock_font::textWidth(wide_txt)) / 2;
  clock_dissolve::ClockMask wide_mask;
  assert(clock_dissolve::buildMask(wide_mask, wide_txt, wide_x));

  uint32_t now = 10000U;
  bday.triggerCake(now);
  now += clock_birthday_theme::kCakeRiseUs + 100000U;
  bday.update(true, true, 2, 28, 12, 0, false, false, false, now);
  assert(bday.mode() == clock_birthday_theme::Mode::cake_hold);

  ws2812_display::Pixels pixels;
  bday.renderCake(pixels, bg, wide_txt, wide_x, warm_white);
  assertRow7AndCol31Clear(pixels);

  // Non-glyph pixels outside x=8..22 must remain dark negative space.
  for (uint8_t y = 0U; y < 7U; ++y) {
    for (uint8_t col = 0U; col < 31U; ++col) {
      if ((col < 8U || col > 22U) && !wide_mask.contains(col, y)) {
        assert(isBlack(pixelAt(pixels, col, y)));
      }
    }
  }
  // All three candles & flames (x=12, 15, 18) take priority even where "12:00"
  // overlaps (e.g. (12,1) is cyan candle, (18,0) is golden flame, not warm_white).
  const int candle_xs[3] = {12, 15, 18};
  for (int cx : candle_xs) {
    const auto flame = pixelAt(pixels, cx, 0);
    assert(flame.red == 255U && flame.blue <= 40U);  // Warm golden/orange flame
    const auto stick = pixelAt(pixels, cx, 1);
    assert(stick.green >= 215U && stick.red <= 110U);  // Cyan/mint candle stick
  }
  // Tiered silhouette shoulders: bottom tier extends beyond top tier.
  assert(!isBlack(pixelAt(pixels, 10, 4)));  // Bottom tier shoulder lit
  assert(isBlack(pixelAt(pixels, 10, 2)));   // Negative space above shoulder

  unsigned cake_over_glyphs = 0U;
  unsigned lit_outside_glyphs = 0U;
  for (uint8_t y = 0U; y < 7U; ++y) {
    for (uint8_t col = 0U; col < 31U; ++col) {
      if (!wide_mask.contains(col, y)) continue;
      const bool in_cake_art =
          ((y == 0U || y == 1U) && (col == 12U || col == 15U || col == 18U)) ||
          ((y == 2U || y == 3U) && col >= 11U && col <= 19U) ||
          ((y == 4U || y == 5U) && col >= 9U && col <= 21U) ||
          (y == 6U && col >= 8U && col <= 22U);
      if (in_cake_art) {
        // Cake artwork wins over overlapping glyph (non-black cake pixel, not
        // warm_white and not black cutout).
        assert(!isBlack(pixelAt(pixels, col, y)));
        assert(!sameRgb(pixelAt(pixels, col, y), warm_white));
        ++cake_over_glyphs;
      } else {
        assert(sameRgb(pixelAt(pixels, col, y), warm_white));
        ++lit_outside_glyphs;
      }
    }
  }
  assert(cake_over_glyphs > 15U);
  assert(lit_outside_glyphs > 20U);
  informational_overlay::apply(pixels, overlay);
  assert(!isBlack(pixelAt(pixels, 27, 7)));
  assert(!isBlack(pixelAt(pixels, 31, 4)));

  // Cake dissolve reveals warm_white digits as cake buckets disappear.
  now += clock_birthday_theme::kCakeHoldUs + 200000U;
  bday.update(true, true, 2, 28, 12, 0, false, false, false, now);
  assert(bday.mode() == clock_birthday_theme::Mode::cake_dissolve);
  bday.renderCake(pixels, bg, wide_txt, wide_x, warm_white);
  assertRow7AndCol31Clear(pixels);
  for (uint8_t y = 0U; y < 7U; ++y) {
    for (uint8_t col = 0U; col < 31U; ++col) {
      if (wide_mask.contains(col, y)) {
        // Every glyph pixel is either still covered by an undissolved cake
        // pixel OR already revealed in warm_white (never black cutout).
        assert(!isBlack(pixelAt(pixels, col, y)));
      }
    }
  }

  // 3. Balloons never overwrite glyphs, row 7, or col 31.
  bday.triggerBalloons(now, 14, 12);
  bool saw_balloon_pixel = false;
  for (unsigned step = 0U; step < 160U && bday.balloonsActive(); ++step) {
    now += 50000U;
    bday.update(true, true, 2, 28, 14, 12, false, false, false, now);
    if (!bday.balloonsActive()) break;
    pixels.fill(bg);
    bday.renderBalloons(pixels, wide_txt, wide_x);
    assertRow7AndCol31Clear(pixels);
    for (uint8_t y = 0U; y < 7U; ++y) {
      for (uint8_t col = 0U; col < 31U; ++col) {
        if (wide_mask.contains(col, y)) {
          assert(isBlack(pixelAt(pixels, col, y)));
        } else if (!isBlack(pixelAt(pixels, col, y))) {
          saw_balloon_pixel = true;
        }
      }
    }
    compact_clock_font::drawText(pixels, wide_txt, wide_x, 0, warm_white);
    informational_overlay::apply(pixels, overlay);
    assert(!isBlack(pixelAt(pixels, 27, 7)));
    assert(!isBlack(pixelAt(pixels, 31, 4)));
  }
  assert(saw_balloon_pixel);
  assert(bday.candlesActive());
}

void testTimerRollover() {
  clock_birthday_theme::State bday;
  uint32_t now = UINT32_MAX - 200000U;

  // Candles across uint32_t wrap.
  bday.update(true, true, 2, 28, 11, 59, false, false, false, now);
  bool candle_flickered = false;
  for (unsigned i = 0U; i < 20U; ++i) {
    now += 160000U;  // Wraps across 0xFFFFFFFF -> 0!
    if (bday.update(true, true, 2, 28, 11, 59, false, false, false, now)
            .changed) {
      candle_flickered = true;
    }
  }
  assert(candle_flickered);

  // Cake defer timer armed at exact now == 0U across wrap.
  bday.reset();
  now = UINT32_MAX - 100000U;
  bday.update(true, true, 2, 28, 13, 59, false, false, false, now);
  now = UINT32_MAX - 50000U;
  bday.update(true, true, 2, 28, 14, 0, true, false, false, now);
  assert(bday.cakePending());
  now = 0U;  // Exact zero timestamp must arm defer timer properly.
  bday.update(true, true, 2, 28, 14, 0, false, false, false, now);
  assert(!bday.cakeActive());
  now = clock_birthday_theme::kCakeDeferHoldUs;
  bday.update(true, true, 2, 28, 14, 0, false, false, false, now);
  assert(bday.cakeActive());

  // Cake and balloons across UINT32_MAX wrap.
  now = UINT32_MAX - 1000000U;
  bday.triggerCake(now);
  for (unsigned i = 0U; i < 250U && bday.cakeActive(); ++i) {
    now += 50000U;
    bday.update(true, true, 2, 28, 14, 0, false, false, false, now);
  }
  assert(bday.candlesActive());

  now = UINT32_MAX - 1000000U;
  bday.triggerBalloons(now, 14, 12);
  for (unsigned i = 0U; i < 250U && bday.balloonsActive(); ++i) {
    now += 40000U;
    bday.update(true, true, 2, 28, 14, 12, false, false, false, now);
  }
  assert(bday.candlesActive());
}

void testDemoControlsAndConsole() {
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT) && defined(AAC_DISPLAY_WS2812)
  struct Capture {
    unsigned status_calls = 0U;
    unsigned set_calls = 0U;
    int64_t last_arg = -1;
  } cap;
  auto cb = [](void* opaque, dev_console::Command cmd, int64_t arg,
               dev_console::Console& c) {
    auto& s = *static_cast<Capture*>(opaque);
    if (cmd == dev_console::Command::birthday_status) {
      ++s.status_calls;
      c.writeLine("BDAY_STATUS");
    } else if (cmd == dev_console::Command::birthday_set) {
      ++s.set_calls;
      s.last_arg = arg;
      c.writeLine("BDAY_SET");
    }
  };
  auto runCmd = [&](dev_console::Console& c, const char* cmd, char* out,
                    size_t cap_sz) {
    while (*cmd) c.receive(*cmd++, cb, &cap);
    size_t n = 0U;
    char ch;
    while (c.nextOutput(ch)) {
      if (n + 1U < cap_sz) out[n++] = ch;
    }
    out[n] = '\0';
  };

  dev_console::Console console;
  char out[2048];
  runCmd(console, "\n", out, sizeof(out));
  runCmd(console, "help\r\n", out, sizeof(out));
  assert(std::strstr(out, "bday       Birthday theme demo") != nullptr);

  runCmd(console, "bday\r\n", out, sizeof(out));
  assert(cap.status_calls == 1U);
  runCmd(console, "bday on\r\n", out, sizeof(out));
  assert(cap.set_calls == 1U && cap.last_arg == 1);
  runCmd(console, "bday cake\r\n", out, sizeof(out));
  assert(cap.set_calls == 2U && cap.last_arg == 2);
  runCmd(console, "bday balloons\r\n", out, sizeof(out));
  assert(cap.set_calls == 3U && cap.last_arg == 3);
  runCmd(console, "bday off\r\n", out, sizeof(out));
  assert(cap.set_calls == 4U && cap.last_arg == 4);
  runCmd(console, "bday live\r\n", out, sizeof(out));
  assert(cap.set_calls == 5U && cap.last_arg == 0);
  runCmd(console, "bday bogus\r\n", out, sizeof(out));
  assert(cap.set_calls == 5U);
  assert(std::strstr(out, "Usage: bday {on|cake|balloons|off|live}") != nullptr);

  // Verify special_day demo state transitions and return to normal presentation.
  special_day::setDemoMode(special_day::DemoMode::live);
  assert(special_day::effectiveTheme(special_day::Theme::none,
                                     special_day::demoMode()) ==
         special_day::Theme::none);
  special_day::setDemoMode(special_day::DemoMode::birthday);
  assert(special_day::effectiveTheme(special_day::Theme::none,
                                     special_day::demoMode()) ==
         special_day::Theme::birthday);
  special_day::requestDemoTrigger(special_day::DemoTrigger::birthday_cake);
  assert(special_day::consumeDemoTrigger() ==
         special_day::DemoTrigger::birthday_cake);
  assert(special_day::consumeDemoTrigger() == special_day::DemoTrigger::none);
  special_day::setDemoMode(special_day::DemoMode::off);
  assert(special_day::effectiveTheme(special_day::Theme::birthday,
                                     special_day::demoMode()) ==
         special_day::Theme::none);
  special_day::setDemoMode(special_day::DemoMode::live);
#else
  // Production builds keep demo controls compiled to inert no-ops.
  special_day::setDemoMode(special_day::DemoMode::birthday);
  special_day::requestDemoTrigger(special_day::DemoTrigger::birthday_cake);
  assert(special_day::demoMode() == special_day::DemoMode::live);
  assert(special_day::demoGeneration() == 0U);
  assert(special_day::consumeDemoTrigger() == special_day::DemoTrigger::none);
#endif
}

}  // namespace

int main() {
  testCalendarDatesAndUtcBoundaries();
  testStartupNoSpuriousCelebration();
  testMidnightActivationAndExpiration();
  testMajorTransitionsAndDuplicatePrevention();
  testBalloonsSchedulingAndArbitration();
  testReadabilityAndOverlayProtection();
  testTimerRollover();
  testDemoControlsAndConsole();
  return 0;
}
