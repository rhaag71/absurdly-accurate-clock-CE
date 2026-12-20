#include <cassert>
#include <cstdint>
#include <cstring>

#include "ce_config.hpp"
#include "clock_holiday_theme.hpp"
#include "clock_presentation_transition.hpp"
#include "clock_state.hpp"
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

void testHolidayCalendarAndLocalEasternBoundaries() {
  assert(ce_config::holidays.count == 5U);
  assert(ce_config::birthdays.count == 3U);

  // July 4 & adjacent dates.
  assert(special_day::resolveTheme(7, 3) == special_day::Theme::none);
  assert(special_day::resolveTheme(7, 4) ==
         special_day::Theme::independence_day);
  assert(special_day::resolveTheme(7, 5) == special_day::Theme::none);

  // October 31 & adjacent dates.
  assert(special_day::resolveTheme(10, 30) == special_day::Theme::none);
  assert(special_day::resolveTheme(10, 31) == special_day::Theme::halloween);
  assert(special_day::resolveTheme(11, 1) == special_day::Theme::none);

  // Christmas December 24-26 inclusive & adjacent dates.
  assert(special_day::resolveTheme(12, 23) == special_day::Theme::none);
  assert(special_day::resolveTheme(12, 24) == special_day::Theme::christmas);
  assert(special_day::resolveTheme(12, 25) == special_day::Theme::christmas);
  assert(special_day::resolveTheme(12, 26) == special_day::Theme::christmas);
  assert(special_day::resolveTheme(12, 27) == special_day::Theme::none);

  // Eastern EDT boundary for July 4 (UTC-4):
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 7, 4, 3, 59, 59),
                              clock_model::TimeQuality::locked, 100U)) ==
         special_day::Theme::none);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 7, 4, 4, 0, 0),
                              clock_model::TimeQuality::locked, 200U)) ==
         special_day::Theme::independence_day);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 7, 5, 3, 59, 59),
                              clock_model::TimeQuality::locked, 300U)) ==
         special_day::Theme::independence_day);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 7, 5, 4, 0, 0),
                              clock_model::TimeQuality::locked, 400U)) ==
         special_day::Theme::none);

  // Eastern EDT boundary for Halloween Oct 31 (UTC-4):
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 10, 31, 3, 59, 59),
                              clock_model::TimeQuality::locked, 500U)) ==
         special_day::Theme::none);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 10, 31, 4, 0, 0),
                              clock_model::TimeQuality::locked, 600U)) ==
         special_day::Theme::halloween);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 11, 1, 3, 59, 59),
                              clock_model::TimeQuality::locked, 700U)) ==
         special_day::Theme::halloween);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 11, 1, 4, 0, 0),
                              clock_model::TimeQuality::locked, 800U)) ==
         special_day::Theme::none);

  // Eastern EST boundary for Christmas Dec 24..26 inclusive (UTC-5):
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 12, 24, 4, 59, 59),
                              clock_model::TimeQuality::locked, 900U)) ==
         special_day::Theme::none);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 12, 24, 5, 0, 0),
                              clock_model::TimeQuality::locked, 1000U)) ==
         special_day::Theme::christmas);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 12, 25, 12, 0, 0),
                              clock_model::TimeQuality::holdover, 1100U)) ==
         special_day::Theme::christmas);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 12, 26, 18, 0, 0),
                              clock_model::TimeQuality::holdover_expired,
                              1200U)) == special_day::Theme::christmas);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 12, 27, 4, 59, 59),
                              clock_model::TimeQuality::locked, 1300U)) ==
         special_day::Theme::christmas);
  assert(special_day::resolveTheme(
             makePresentation(makeUtc(2026, 12, 27, 5, 0, 0),
                              clock_model::TimeQuality::locked, 1400U)) ==
         special_day::Theme::none);
}

void testStartupDiscontinuityAndArbitration() {
  const struct {
    special_day::Theme theme;
    uint8_t month;
    uint8_t day;
    clock_holiday_theme::Mode first_hourly_mode;
  } cases[] = {
      {special_day::Theme::independence_day, 7, 4,
       clock_holiday_theme::Mode::flag_unfurl},
      {special_day::Theme::halloween, 10, 31,
       clock_holiday_theme::Mode::pumpkin_in},
      {special_day::Theme::christmas, 12, 25,
       clock_holiday_theme::Mode::christmas_scroll},
  };

  for (const auto& c : cases) {
    // 1. Startup at :00 enters persistent without spurious hourly animation.
    clock_holiday_theme::State hol;
    uint32_t now = 100000U;
    hol.update(true, c.theme, c.month, c.day, 12, 0, false, false, false, now);
    assert(hol.persistentActive());
    assert(!hol.hourlyActive());
    assert(!hol.hourlyPending());
    assert(!hol.ditherRequested());

    // 2. Discontinuity onto :00 suppresses hourly celebration.
    now += 1000000U;
    hol.update(true, c.theme, c.month, c.day, 13, 59, false, false, false, now);
    hol.notifyDiscontinuity();
    now += 1000000U;
    hol.update(true, c.theme, c.month, c.day, 14, 0, false, false, false, now);
    assert(!hol.hourlyActive());
    assert(!hol.hourlyPending());

    // 3. Genuine 11:59 -> 12:00 coordinates cleanly behind Noon primary.
    clock_presentation_transition::State trans;
    hol.reset();
    now = 500000U;
    const int x_1159 = (32 - compact_clock_font::textWidth("11:59")) / 2;
    const int x_1200 = (32 - compact_clock_font::textWidth("12:00")) / 2;
    trans.update(true, 11, 59, "11:59", x_1159, now);
    hol.update(true, c.theme, c.month, c.day, 11, 59, trans.primaryBusy(),
               trans.recenterActive(), trans.midnightStarfieldActive(), now);
    now += 1000000U;
    trans.update(true, 12, 0, "12:00", x_1200, now);
    assert(trans.primaryBusy());
    hol.update(true, c.theme, c.month, c.day, 12, 0, trans.primaryBusy(),
               trans.recenterActive(), trans.midnightStarfieldActive(), now);
    assert(hol.hourlyPending());
    assert(!hol.hourlyActive());

    unsigned guard = 0U;
    while ((trans.primaryBusy() || trans.recenterActive()) && guard < 400U) {
      now += 50000U;
      trans.update(true, 12, 0, "12:00", x_1200, now);
      hol.update(true, c.theme, c.month, c.day, 12, 0, trans.primaryBusy(),
                 trans.recenterActive(), trans.midnightStarfieldActive(), now);
      assert(!hol.hourlyActive());
      ++guard;
    }
    assert(!trans.primaryBusy());

    // Arm 600 ms defer gap, then launch hourly animation.
    now += 20000U;
    hol.update(true, c.theme, c.month, c.day, 12, 0, false, false, false, now);
    now += clock_holiday_theme::kHourlyDeferHoldUs;
    hol.update(true, c.theme, c.month, c.day, 12, 0, false, false, false, now);
    assert(hol.hourlyActive());
    assert(hol.mode() == c.first_hourly_mode);
    assert(hol.ditherRequested());

    // Complete full hourly animation -> returns to persistent, dither off.
    for (unsigned step = 0U; step < 300U && hol.hourlyActive(); ++step) {
      now += 50000U;
      hol.update(true, c.theme, c.month, c.day, 12, 0, false, false, false, now);
    }
    assert(hol.persistentActive());
    assert(!hol.ditherRequested());

    // Duplicate prevention: jittering 59 -> 0 for same (month, day, 12) blocked.
    now += 100000U;
    hol.update(true, c.theme, c.month, c.day, 11, 59, false, false, false, now);
    now += 100000U;
    hol.update(true, c.theme, c.month, c.day, 12, 0, false, false, false, now);
    assert(!hol.hourlyActive());
    assert(!hol.hourlyPending());
  }
}

void testChristmasThreeDayContinuityAndSnowfall() {
  clock_holiday_theme::State hol;
  uint32_t now = 100000U;

  // Enter Christmas on Dec 24.
  hol.update(true, special_day::Theme::christmas, 12, 24, 23, 58, false, false,
             false, now);
  assert(hol.persistentActive());
  assert(hol.snowInitialized());

  // Advance snow ~5 s so particles move away from their initial seed rows.
  int8_t initial_y[clock_holiday_theme::kSnowCount];
  for (uint8_t i = 0U; i < clock_holiday_theme::kSnowCount; ++i) {
    initial_y[i] = hol.snowFlake(i).y;
  }
  bool snow_moved = false;
  for (unsigned step = 0U; step < 125U; ++step) {
    now += 40000U;
    if (hol.update(true, special_day::Theme::christmas, 12, 24, 23, 59, false,
                   false, false, now)
            .changed) {
      snow_moved = true;
    }
  }
  assert(snow_moved);
  bool any_y_changed = false;
  for (uint8_t i = 0U; i < clock_holiday_theme::kSnowCount; ++i) {
    if (hol.snowFlake(i).y != initial_y[i]) any_y_changed = true;
  }
  assert(any_y_changed);

  // Snapshot flake positions immediately before Dec 24 -> Dec 25 midnight.
  clock_holiday_theme::SnowFlake before_midnight[clock_holiday_theme::kSnowCount];
  for (uint8_t i = 0U; i < clock_holiday_theme::kSnowCount; ++i) {
    before_midnight[i] = hol.snowFlake(i);
  }

  // Cross midnight into Dec 25 while primary transition runs: snowfall state
  // must NOT reset back to initial seed positions!
  now += 20000U;
  hol.update(true, special_day::Theme::christmas, 12, 25, 0, 0, true, false,
             false, now);
  assert(hol.snowInitialized());
  assert(hol.hourlyPending());
  for (uint8_t i = 0U; i < clock_holiday_theme::kSnowCount; ++i) {
    assert(hol.snowFlake(i).x == before_midnight[i].x);
    assert(hol.snowFlake(i).y == before_midnight[i].y);
    assert(hol.snowFlake(i).step_ms == before_midnight[i].step_ms);
  }

  // Cross Dec 25 -> Dec 26 midnight too: still active, no reset.
  now += 100000U;
  hol.update(true, special_day::Theme::christmas, 12, 25, 23, 59, false, false,
             false, now);
  now += 20000U;
  hol.update(true, special_day::Theme::christmas, 12, 26, 0, 0, true, false,
             false, now);
  assert(hol.active());
  assert(hol.activeTheme() == special_day::Theme::christmas);

  // Exit cleanly at Dec 27 00:00.
  now += 100000U;
  const auto exit_res = hol.update(true, special_day::Theme::none, 12, 27, 0, 0,
                                   false, false, false, now);
  assert(exit_res.changed);
  assert(!hol.active());
  assert(!hol.snowInitialized());
}

void testArtworkBoundsReadabilityAndOverlays() {
  const ws2812_display::Rgb bg{0U, 0U, 0U};
  auto st = makePresentation(makeUtc(2026, 12, 25, 17, 34, 0),
                             clock_model::TimeQuality::holdover, 1000U);
  informational_overlay::ProofOverrides proof;
  const informational_overlay::Frame overlay =
      informational_overlay::makeFrame(st, true, 6U, proof);
  assert(overlay.day == 25U);

  const char* times[] = {"1:11", "9:59", "12:34"};

  // 1. July 4 persistent + hourly flag.
  {
    clock_holiday_theme::State hol;
    uint32_t now = 10000U;
    hol.update(true, special_day::Theme::independence_day, 7, 4, 12, 34, false,
               false, false, now);
    for (const char* txt : times) {
      const int x = (32 - compact_clock_font::textWidth(txt)) / 2;
      ws2812_display::Pixels pixels;
      hol.renderPersistent(pixels, bg, txt, x);
      assertRow7AndCol31Clear(pixels);
      clock_dissolve::ClockMask mask;
      assert(clock_dissolve::buildMask(mask, txt, x));
      // All clock glyph pixels must be non-black (red, white, or blue).
      for (uint8_t y = 0U; y < 7U; ++y) {
        for (uint8_t col = 0U; col < 31U; ++col) {
          if (mask.contains(col, y)) assert(!isBlack(pixelAt(pixels, col, y)));
        }
      }
      informational_overlay::apply(pixels, overlay);
      assert(!isBlack(pixelAt(pixels, 24, 7)));  // Day 25 -> (24,7)
      assert(!isBlack(pixelAt(pixels, 31, 4)));
    }

    // Hourly flag wave phase: bounds x=7..23, dark margins outside, flag
    // obscures overlapping digits (NO negative-space black glyph masking).
    hol.triggerHourly(special_day::Theme::independence_day, now);
    now += clock_holiday_theme::kFlagUnfurlUs + 200000U;
    hol.update(true, special_day::Theme::independence_day, 7, 4, 12, 0, false,
               false, false, now);
    assert(hol.mode() == clock_holiday_theme::Mode::flag_wave);
    const int x_1200 = (32 - compact_clock_font::textWidth("12:00")) / 2;
    clock_dissolve::ClockMask mask;
    assert(clock_dissolve::buildMask(mask, "12:00", x_1200));
    ws2812_display::Pixels pixels;
    hol.renderHourly(pixels, bg, "12:00", x_1200);
    assertRow7AndCol31Clear(pixels);
    unsigned lit_outside = 0U, obscured_by_flag = 0U;
    for (uint8_t y = 0U; y < 7U; ++y) {
      for (uint8_t col = 0U; col < 31U; ++col) {
        const bool in_flag = col >= 7U && col <= 23U;
        if (!in_flag && !mask.contains(col, y)) {
          assert(isBlack(pixelAt(pixels, col, y)));
        }
        if (in_flag) {
          // Flag covers every pixel in x=7..23, y=0..6 with non-black flag art.
          assert(!isBlack(pixelAt(pixels, col, y)));
          if (mask.contains(col, y)) ++obscured_by_flag;
        } else if (mask.contains(col, y)) {
          assert(!isBlack(pixelAt(pixels, col, y)));
          ++lit_outside;
        }
      }
    }
    assert(lit_outside > 10U && obscured_by_flag > 15U);
    // Blue canton pixel (7,3) is predominantly blue; red stripe (15,0) is red.
    const auto canton = pixelAt(pixels, 7, 3);
    assert(canton.blue > canton.red && canton.blue > canton.green);
    const auto stripe = pixelAt(pixels, 15, 0);
    assert(stripe.red > stripe.blue && stripe.red > stripe.green);
    informational_overlay::apply(pixels, overlay);
    assert(!isBlack(pixelAt(pixels, 24, 7)));
    assert(!isBlack(pixelAt(pixels, 31, 4)));
  }

  // 2. Halloween persistent + hourly solid orange rounded pumpkin (y=0..7).
  {
    clock_holiday_theme::State hol;
    uint32_t now = 20000U;
    hol.update(true, special_day::Theme::halloween, 10, 31, 9, 59, false, false,
               false, now);
    for (const char* txt : times) {
      const int x = (32 - compact_clock_font::textWidth(txt)) / 2;
      ws2812_display::Pixels pixels;
      hol.renderPersistent(pixels, bg, txt, x);
      assertRow7AndCol31Clear(pixels);
      clock_dissolve::ClockMask mask;
      assert(clock_dissolve::buildMask(mask, txt, x));
      for (uint8_t y = 0U; y < 7U; ++y) {
        for (uint8_t col = 0U; col < 31U; ++col) {
          if (mask.contains(col, y)) assert(!isBlack(pixelAt(pixels, col, y)));
        }
      }
    }

    hol.triggerHourly(special_day::Theme::halloween, now);
    now += clock_holiday_theme::kPumpkinFadeInUs + 200000U;
    hol.update(true, special_day::Theme::halloween, 10, 31, 12, 0, false, false,
               false, now);
    assert(hol.mode() == clock_holiday_theme::Mode::pumpkin_hold);
    const int x_1200 = (32 - compact_clock_font::textWidth("12:00")) / 2;
    clock_dissolve::ClockMask mask;
    assert(clock_dissolve::buildMask(mask, "12:00", x_1200));
    ws2812_display::Pixels pixels;
    hol.renderHourly(pixels, bg, "12:00", x_1200);
    // Column 31 stays clear; row 7 is used by rounded pumpkin base (x=12..18).
    for (int y = 0; y < ws2812_display::logical_height; ++y) {
      assert(isBlack(pixelAt(pixels, 31, y)));
    }
    // Green stalk at (15,0), (16,0), (15,1).
    const int stem_pts[3][2] = {{15, 0}, {16, 0}, {15, 1}};
    for (const auto& pt : stem_pts) {
      const auto stem = pixelAt(pixels, pt[0], pt[1]);
      assert(stem.green > stem.red && stem.green > stem.blue);
    }
    // Solid orange rounded body with NO carved features & NO black glyph cutouts
    // (including overlapping glyph pixel (11,3), center (15,3), and row-7 base).
    assert(mask.contains(11, 3));
    const int body_pts[5][2] = {{11, 3}, {12, 2}, {15, 3}, {14, 5}, {15, 7}};
    for (const auto& pt : body_pts) {
      const auto body = pixelAt(pixels, pt[0], pt[1]);
      assert(body.red == 255U && body.green == 115U && body.blue == 0U);
    }
    // Rounded silhouette negative space outside x=10..20 stays dark (non-glyph).
    for (uint8_t y = 0U; y < 8U; ++y) {
      for (uint8_t col = 0U; col < 31U; ++col) {
        if ((col < 10U || col > 20U) && !mask.contains(col, y)) {
          assert(isBlack(pixelAt(pixels, col, y)));
        }
      }
    }
    // Informational overlay composited LAST overrides row-7 pumpkin base if day
    // falls inside x=12..18 (e.g., day 16 -> (15,7)) and protects (31,4).
    auto mid_month = makePresentation(makeUtc(2026, 10, 16, 16, 0, 0),
                                      clock_model::TimeQuality::locked, 1000U);
    const informational_overlay::Frame mid_overlay =
        informational_overlay::makeFrame(mid_month, false, 0U, proof);
    assert(mid_overlay.day == 16U);
    informational_overlay::apply(pixels, mid_overlay);
    const auto cal_dot = pixelAt(pixels, 15, 7);
    assert(cal_dot.blue > cal_dot.red);  // Calendar blue takes precedence!
    assert(!isBlack(pixelAt(pixels, 31, 4)));
  }

  // 3. Christmas persistent (fuller tree + snowflake + snow) & hourly scroll.
  {
    clock_holiday_theme::State hol;
    uint32_t now = 30000U;
    hol.update(true, special_day::Theme::christmas, 12, 25, 9, 59, false, false,
               false, now);
    for (const char* txt : times) {
      const int x = (32 - compact_clock_font::textWidth(txt)) / 2;
      ws2812_display::Pixels pixels;
      hol.renderPersistent(pixels, bg, txt, x);
      assertRow7AndCol31Clear(pixels);
      clock_dissolve::ClockMask mask;
      assert(clock_dissolve::buildMask(mask, txt, x));
      // Every clock glyph pixel must be illuminated red or white (never black).
      for (uint8_t y = 0U; y < 7U; ++y) {
        for (uint8_t col = 0U; col < 31U; ++col) {
          if (mask.contains(col, y)) assert(!isBlack(pixelAt(pixels, col, y)));
        }
      }
      // Verify fuller cone evergreen tree extended upward by one row.
      if (x >= 6) {
        // 5-col tree: y=3..5 all span x=0..4; y=2 spans x=1..3.
        assert(pixelAt(pixels, 0, 3).green > 150U);
        assert(pixelAt(pixels, 4, 3).green > 150U);
        assert(isBlack(pixelAt(pixels, 0, 2)));
        assert(pixelAt(pixels, 1, 2).green > 150U);
      } else {
        // 3-col compact tree: y=2..5 all span x=0..2; y=1 is apex x=1.
        assert(pixelAt(pixels, 0, 2).green > 150U);
        assert(pixelAt(pixels, 2, 2).green > 150U);
        assert(isBlack(pixelAt(pixels, 0, 1)));
        assert(pixelAt(pixels, 1, 1).green > 150U);
      }
      // Snowflake on right (x>=26).
      bool saw_snowflake = false;
      for (int y = 0; y < 7; ++y) {
        for (int c = 26; c <= 30; ++c) {
          const auto p = pixelAt(pixels, c, y);
          if (p.blue >= 160U) saw_snowflake = true;
        }
      }
      assert(saw_snowflake);
      informational_overlay::apply(pixels, overlay);
      assert(!isBlack(pixelAt(pixels, 24, 7)));
      assert(!isBlack(pixelAt(pixels, 31, 4)));
    }

    // Hourly Christmas scroll: verify trees and colorful bulbs take priority
    // over overlapping time glyphs (no negative-space black cutouts), preserve
    // row 7 / col 31 overlays, and restore persistent snowfall upon completion.
    hol.triggerHourly(special_day::Theme::christmas, now);
    const int x_1200 = (32 - compact_clock_font::textWidth("12:00")) / 2;
    clock_dissolve::ClockMask mask_1200;
    assert(clock_dissolve::buildMask(mask_1200, "12:00", x_1200));
    bool saw_scroll_green = false;
    bool saw_scroll_blue = false;
    bool saw_scroll_gold = false;
    bool saw_sprite_over_glyph = false;
    for (unsigned i = 0U; i < 100U && hol.hourlyActive(); ++i) {
      now += clock_holiday_theme::kChristmasScrollStepUs;
      hol.update(true, special_day::Theme::christmas, 12, 25, 12, 0, false,
                 false, false, now);
      if (!hol.hourlyActive()) break;
      ws2812_display::Pixels pixels;
      hol.renderHourly(pixels, bg, "12:00", x_1200);
      assertRow7AndCol31Clear(pixels);
      for (int y = 0; y < 7; ++y) {
        for (int c = 0; c < 31; ++c) {
          const auto p = pixelAt(pixels, c, y);
          // Every glyph pixel is either illuminated red/white time OR covered
          // by a lit scrolling sprite (never a black negative-space cutout).
          if (mask_1200.contains(static_cast<uint8_t>(c),
                                 static_cast<uint8_t>(y))) {
            assert(!isBlack(p));
            if (p.green > 180U && p.red < 40U) saw_sprite_over_glyph = true;
          }
          if (p.green > 180U && p.red < 40U) saw_scroll_green = true;
          if (p.blue > 200U && p.red < 80U) saw_scroll_blue = true;
          if (p.red > 200U && p.green > 170U && p.blue < 60U) {
            saw_scroll_gold = true;
          }
        }
      }
      informational_overlay::apply(pixels, overlay);
      assert(!isBlack(pixelAt(pixels, 24, 7)));
      assert(!isBlack(pixelAt(pixels, 31, 4)));
    }
    assert(saw_scroll_green && saw_scroll_blue && saw_scroll_gold);
    assert(saw_sprite_over_glyph);
    assert(hol.persistentActive());
    assert(hol.snowInitialized());
  }
}

void testTimerRollover() {
  clock_holiday_theme::State hol;
  uint32_t now = UINT32_MAX - 500000U;
  hol.update(true, special_day::Theme::christmas, 12, 25, 10, 15, false, false,
             false, now);
  bool moved = false;
  for (unsigned i = 0U; i < 40U; ++i) {
    now += 40000U;  // Wraps across UINT32_MAX -> 0
    if (hol.update(true, special_day::Theme::christmas, 12, 25, 10, 15, false,
                   false, false, now)
            .changed) {
      moved = true;
    }
  }
  assert(moved);

  now = UINT32_MAX - 800000U;
  hol.triggerHourly(special_day::Theme::independence_day, now);
  for (unsigned i = 0U; i < 250U && hol.hourlyActive(); ++i) {
    now += 50000U;
    hol.update(true, special_day::Theme::independence_day, 7, 4, 12, 0, false,
               false, false, now);
  }
  assert(hol.persistentActive());
}

void testHolidayConsoleCommands() {
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT) && defined(AAC_DISPLAY_WS2812)
  struct Capture {
    unsigned status = 0U;
    unsigned j4 = 0U, hw = 0U, xmas = 0U;
    int64_t last_arg = -1;
  } cap;
  auto cb = [](void* opaque, dev_console::Command cmd, int64_t arg,
               dev_console::Console& c) {
    auto& s = *static_cast<Capture*>(opaque);
    if (cmd == dev_console::Command::birthday_status) {
      ++s.status;
      c.writeLine("STATUS");
    } else if (cmd == dev_console::Command::july4_set) {
      ++s.j4;
      s.last_arg = arg;
      c.writeLine("J4");
    } else if (cmd == dev_console::Command::halloween_set) {
      ++s.hw;
      s.last_arg = arg;
      c.writeLine("HW");
    } else if (cmd == dev_console::Command::christmas_set) {
      ++s.xmas;
      s.last_arg = arg;
      c.writeLine("XMAS");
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
  assert(std::strstr(out, "july4      Independence Day demo") != nullptr);
  assert(std::strstr(out, "halloween  Halloween demo") != nullptr);
  assert(std::strstr(out, "christmas  Christmas demo") != nullptr);
  assert(console.responseBytesDropped() == 0U);

  runCmd(console, "july4 on\r\n", out, sizeof(out));
  assert(cap.j4 == 1U && cap.last_arg == 1);
  runCmd(console, "july4 flag\r\n", out, sizeof(out));
  assert(cap.j4 == 2U && cap.last_arg == 2);
  runCmd(console, "july4 off\r\n", out, sizeof(out));
  assert(cap.j4 == 3U && cap.last_arg == 4);
  runCmd(console, "july4 live\r\n", out, sizeof(out));
  assert(cap.j4 == 4U && cap.last_arg == 0);
  runCmd(console, "july4 nope\r\n", out, sizeof(out));
  assert(std::strstr(out, "Usage: july4 {on|flag|off|live}") != nullptr);

  runCmd(console, "halloween on\r\n", out, sizeof(out));
  assert(cap.hw == 1U && cap.last_arg == 1);
  runCmd(console, "halloween pumpkin\r\n", out, sizeof(out));
  assert(cap.hw == 2U && cap.last_arg == 2);
  runCmd(console, "halloween off\r\n", out, sizeof(out));
  assert(cap.hw == 3U && cap.last_arg == 4);
  runCmd(console, "halloween live\r\n", out, sizeof(out));
  assert(cap.hw == 4U && cap.last_arg == 0);

  runCmd(console, "christmas on\r\n", out, sizeof(out));
  assert(cap.xmas == 1U && cap.last_arg == 1);
  runCmd(console, "christmas scroll\r\n", out, sizeof(out));
  assert(cap.xmas == 2U && cap.last_arg == 2);
  runCmd(console, "christmas off\r\n", out, sizeof(out));
  assert(cap.xmas == 3U && cap.last_arg == 4);
  runCmd(console, "christmas live\r\n", out, sizeof(out));
  assert(cap.xmas == 4U && cap.last_arg == 0);

  special_day::requestDemoTrigger(special_day::DemoTrigger::july4_flag);
  assert(special_day::demoMode() == special_day::DemoMode::independence_day);
  assert(special_day::consumeDemoTrigger() ==
         special_day::DemoTrigger::july4_flag);
  special_day::requestDemoTrigger(special_day::DemoTrigger::halloween_pumpkin);
  assert(special_day::demoMode() == special_day::DemoMode::halloween);
  assert(special_day::consumeDemoTrigger() ==
         special_day::DemoTrigger::halloween_pumpkin);
  special_day::requestDemoTrigger(special_day::DemoTrigger::christmas_scroll);
  assert(special_day::demoMode() == special_day::DemoMode::christmas);
  assert(special_day::consumeDemoTrigger() ==
         special_day::DemoTrigger::christmas_scroll);
  special_day::setDemoMode(special_day::DemoMode::live);
#else
  special_day::setDemoMode(special_day::DemoMode::christmas);
  special_day::requestDemoTrigger(special_day::DemoTrigger::christmas_scroll);
  assert(special_day::demoMode() == special_day::DemoMode::live);
  assert(special_day::consumeDemoTrigger() == special_day::DemoTrigger::none);
#endif
}

}  // namespace

int main() {
  testHolidayCalendarAndLocalEasternBoundaries();
  testStartupDiscontinuityAndArbitration();
  testChristmasThreeDayContinuityAndSnowfall();
  testArtworkBoundsReadabilityAndOverlays();
  testTimerRollover();
  testHolidayConsoleCommands();
  return 0;
}
