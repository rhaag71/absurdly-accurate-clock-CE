#include <cassert>
#include <cstdint>
#include <cstring>

#include "clock_midnight_effect.hpp"
#include "clock_presentation_transition.hpp"
#include "clock_state.hpp"
#include "clock_text_renderer.hpp"
#include "compact_clock_font.hpp"
#include "display_time.hpp"
#include "informational_overlay.hpp"
#include "ws2812_pixels.hpp"

namespace {
using clock_midnight_effect::Phase;
using display_appearance::Rgb;
using presentation_time_event::Event;
using ws2812_display::Pixels;

constexpr Rgb kBlack{0, 0, 0};
constexpr Rgb kWarmWhite = display_appearance::normal_clock_white;

int centeredX(const char* text) {
  return (ws2812_display::logical_width - compact_clock_font::textWidth(text)) /
         2;
}

Rgb pixelAt(const Pixels& pixels, int x, int y) {
  uint16_t raw = 0U;
  assert(ws2812_display::logicalToRaw(x, y, raw));
  return pixels.at(raw);
}

bool same(Rgb a, Rgb b) {
  return a.red == b.red && a.green == b.green && a.blue == b.blue;
}

bool isBlack(Rgb c) { return c.red == 0U && c.green == 0U && c.blue == 0U; }

unsigned countLitPixels(const Pixels& pixels) {
  unsigned count = 0U;
  for (std::size_t i = 0U; i < ws2812_display::pixel_count; ++i) {
    if (!isBlack(pixels.at(i))) ++count;
  }
  return count;
}

void advancePrimaryToStarfield(clock_presentation_transition::State& state,
                               uint32_t& now_us) {
  const int final_x = centeredX("12:00");
  // Step through collapse.
  while (state.midnightEffect().phase() == Phase::collapse) {
    now_us += clock_midnight_effect::kCollapseFrameIntervalUs;
    state.update(true, 0U, 0U, "12:00", final_x, now_us);
  }
  assert(state.midnightEffect().phase() == Phase::blackout);
  assert(!state.effectDitherRequested());

  // Blackout stays dark until full duration elapses.
  assert(!state.update(true, 0U, 0U, "12:00", final_x,
                       now_us + clock_midnight_effect::kBlackoutUs - 1U)
              .changed);
  now_us += clock_midnight_effect::kBlackoutUs;
  assert(state.update(true, 0U, 0U, "12:00", final_x, now_us).changed);
  assert(state.midnightEffect().phase() == Phase::scan_left);

  // R->L scan across final mask columns without permanent paint.
  while (state.midnightEffect().phase() == Phase::scan_left) {
    now_us += clock_midnight_effect::kScanLeftColumnIntervalUs;
    state.update(true, 0U, 0U, "12:00", final_x, now_us);
  }
  assert(state.midnightEffect().phase() == Phase::left_hold);
  assert(state.midnightEffect().sweepX() == state.midnightEffect().leftX());

  // Hold at visual LEFT edge for 300-500 ms.
  assert(!state.update(true, 0U, 0U, "12:00", final_x,
                       now_us + clock_midnight_effect::kLeftHoldUs - 1U)
              .changed);
  now_us += clock_midnight_effect::kLeftHoldUs;
  assert(state.update(true, 0U, 0U, "12:00", final_x, now_us).changed);
  assert(state.midnightEffect().phase() == Phase::reveal_right);

  // L->R permanent warm-white reveal.
  while (state.midnightActive()) {
    now_us += clock_midnight_effect::kRevealRightColumnIntervalUs;
    state.update(true, 0U, 0U, "12:00", final_x, now_us);
  }
  assert(!state.midnightActive());
  assert(state.midnightStarfieldActive());
}

void testPrecedenceAndPrimaryChoreography() {
  static_assert(clock_midnight_effect::kBlackoutUs >= 1000000U &&
                    clock_midnight_effect::kBlackoutUs <= 1500000U,
                "Midnight blackout must stay within 1,000-1,500 ms");
  static_assert(clock_midnight_effect::kLeftHoldUs >= 300000U &&
                    clock_midnight_effect::kLeftHoldUs <= 500000U,
                "Midnight left hold must stay within 300-500 ms");

  clock_presentation_transition::State state;
  Pixels frame;
  uint32_t now = 1000U;

  // Startup at 00:00, direct entry at 00:02, or jump 23:58 -> 00:00 never
  // trigger Midnight or its starfield.
  auto res = state.update(true, 0U, 0U, "12:00", centeredX("12:00"), now);
  assert(res.event == Event::none && !state.midnightActive() &&
         !state.midnightStarfieldActive());
  state.reset();
  res = state.update(true, 0U, 2U, "12:02", centeredX("12:02"), now);
  assert(res.event == Event::none && !state.midnightActive() &&
         !state.midnightStarfieldActive());
  state.reset();
  state.update(true, 23U, 58U, "11:58", centeredX("11:58"), now);
  res = state.update(true, 0U, 0U, "12:00", centeredX("12:00"), ++now);
  assert(res.event == Event::none && !state.midnightActive() &&
         !state.midnightStarfieldActive());

  // Genuine 23:59 -> 00:00 triggers Midnight, suppresses dissolve/recenter,
  // and absorbs the x=5 ("11:59") -> x=4 ("12:00") centering shift.
  state.reset();
  now = 5000U;
  state.update(true, 23U, 59U, "11:59", centeredX("11:59"), now);
  assert(state.currentX() == 5);
  now += 1000U;
  res = state.update(true, 0U, 0U, "12:00", centeredX("12:00"), now);
  assert(res.event == Event::midnight);
  assert(state.midnightActive());
  assert(!state.dissolveActive() && !state.recenterActive());
  assert(state.currentX() == 4 && state.targetX() == 4);
  assert(state.midnightEffect().phase() == Phase::collapse);
  assert(state.effectDitherRequested());

  // Collapse starts from exact outgoing 11:59 pixels at x=5.
  state.render(frame, kBlack, kWarmWhite);
  clock_dissolve::ClockMask old_mask;
  assert(clock_dissolve::buildMask(old_mask, "11:59", 5));
  for (uint8_t y = 0U; y < ws2812_display::logical_height; ++y) {
    for (uint8_t x = 0U; x < ws2812_display::logical_width; ++x) {
      assert(same(pixelAt(frame, x, y),
                  old_mask.contains(x, y) ? kWarmWhite : kBlack));
    }
  }

  // Mid-collapse pulls inward and dims toward darkness.
  now += clock_midnight_effect::kCollapseUs / 2U;
  assert(state.update(true, 0U, 0U, "12:00", 4, now).changed);
  state.render(frame, kBlack, kWarmWhite);
  assert(countLitPixels(frame) > 0U);
  assert(isBlack(pixelAt(frame, 5, 0)));  // Outer left edge pulled inward.

  // Blackout is completely dark and releases dither request.
  now += clock_midnight_effect::kCollapseUs;
  assert(state.update(true, 0U, 0U, "12:00", 4, now).changed);
  assert(state.midnightEffect().phase() == Phase::blackout);
  assert(!state.effectDitherRequested());
  state.render(frame, kBlack, kWarmWhite);
  assert(countLitPixels(frame) == 0U);

  // Enter scan_left: starts at visual right edge and leaves no trail.
  now += clock_midnight_effect::kBlackoutUs;
  assert(state.update(true, 0U, 0U, "12:00", 4, now).changed);
  assert(state.midnightEffect().phase() == Phase::scan_left);
  const int right_x = state.midnightEffect().rightX();
  const int left_x = state.midnightEffect().leftX();
  assert(state.midnightEffect().sweepX() == right_x);
  assert(right_x > left_x);
  int prev_x = right_x;
  while (state.midnightEffect().phase() == Phase::scan_left) {
    state.render(frame, kBlack, kWarmWhite);
    const int sx = state.midnightEffect().sweepX();
    // Only the active column slice may be lit during R->L scan.
    for (uint8_t y = 0U; y < ws2812_display::logical_height; ++y) {
      for (uint8_t x = 0U; x < ws2812_display::logical_width; ++x) {
        const bool expected_lit =
            static_cast<int>(x) == sx &&
            state.midnightEffect().finalMask().contains(x, y);
        assert(isBlack(pixelAt(frame, x, y)) == !expected_lit);
      }
    }
    now += clock_midnight_effect::kScanLeftColumnIntervalUs;
    state.update(true, 0U, 0U, "12:00", 4, now);
    if (state.midnightEffect().phase() == Phase::scan_left) {
      assert(state.midnightEffect().sweepX() == prev_x - 1);
      prev_x = state.midnightEffect().sweepX();
    }
  }
  assert(state.midnightEffect().phase() == Phase::left_hold);
  assert(state.midnightEffect().sweepX() == left_x);

  // Enter reveal_right: paints permanent normal warm white LEFT->RIGHT.
  now += clock_midnight_effect::kLeftHoldUs;
  assert(state.update(true, 0U, 0U, "12:00", 4, now).changed);
  assert(state.midnightEffect().phase() == Phase::reveal_right);
  assert(state.midnightEffect().sweepX() == left_x);
  while (state.midnightActive()) {
    state.render(frame, kBlack, kWarmWhite);
    const int sx = state.midnightEffect().sweepX();
    for (uint8_t y = 0U; y < ws2812_display::logical_height; ++y) {
      for (uint8_t x = 0U; x < ws2812_display::logical_width; ++x) {
        const bool painted = static_cast<int>(x) <= sx &&
                             state.midnightEffect().finalMask().contains(x, y);
        assert(same(pixelAt(frame, x, y), painted ? kWarmWhite : kBlack));
      }
    }
    now += clock_midnight_effect::kRevealRightColumnIntervalUs;
    state.update(true, 0U, 0U, "12:00", 4, now);
  }
  assert(!state.midnightActive() && !state.recenterActive() &&
         !state.dissolveActive());
  assert(state.midnightStarfieldActive());
  assert(state.currentX() == 4);
}

void testStarfieldMinutesMaskingAndRemovalAt0005() {
  clock_presentation_transition::State state;
  Pixels frame;
  uint32_t now = 10000U;

  state.update(true, 23U, 59U, "11:59", centeredX("11:59"), now);
  now += 1000U;
  state.update(true, 0U, 0U, "12:00", centeredX("12:00"), now);
  advancePrimaryToStarfield(state, now);

  // Exercise starfield across 00:00..00:04 including normal minute transitions
  // and 12:00 (x=4) -> 12:01 (x=5) -> 12:02 (x=4) recenter slides.
  const char* minutes[5] = {"12:00", "12:01", "12:02", "12:03", "12:04"};
  uint8_t max_stars_seen = 0U;
  bool saw_target_range = false;
  for (uint8_t minute = 0U; minute < 5U; ++minute) {
    const int target_x = centeredX(minutes[minute]);
    for (unsigned tick = 0U; tick < 120U; ++tick) {  // 6 s per minute sample.
      now += clock_midnight_effect::kStarfieldFrameIntervalUs;
      state.update(true, 0U, minute, minutes[minute], target_x, now);
      assert(state.midnightStarfieldActive());
      assert(state.midnightEffect().visibleStarCount() <=
             clock_midnight_effect::kStarSlotCount);
      if (state.midnightEffect().visibleStarCount() > max_stars_seen) {
        max_stars_seen = state.midnightEffect().visibleStarCount();
      }
      if (state.midnightEffect().visibleStarCount() >= 3U &&
          state.midnightEffect().visibleStarCount() <= 7U) {
        saw_target_range = true;
      }

      state.render(frame, kBlack, kWarmWhite);
      clock_dissolve::ClockMask active_mask;
      assert(clock_dissolve::buildMask(active_mask, minutes[minute],
                                       state.currentX()));
      unsigned bg_stars = 0U;
      for (uint8_t y = 0U; y < ws2812_display::logical_height; ++y) {
        for (uint8_t x = 0U; x < ws2812_display::logical_width; ++x) {
          const Rgb c = pixelAt(frame, x, y);
          if (active_mask.contains(x, y)) {
            // Clock glyphs are never obscured or recolored by stars.
            assert(same(c, kWarmWhite));
          } else {
            // Row 7 and status pixels (31,3)/(31,4) stay clear for overlays.
            if (y == 7U || (x == 31U && (y == 3U || y == 4U))) {
              assert(isBlack(c));
            } else if (!isBlack(c)) {
              // Every star must stay markedly dimmer than normal clock white.
              assert(c.red < 140U && c.green < 140U && c.blue < 140U);
              ++bg_stars;
            }
          }
        }
      }
      assert(bg_stars <= clock_midnight_effect::kStarSlotCount);
    }
    // Verify normal recenter slide completed for 12:01 (x=5) and 12:02 (x=4).
    assert(state.currentX() == target_x && !state.recenterActive());
  }
  assert(saw_target_range && max_stars_seen >= 3U && max_stars_seen <= 7U);

  // At 00:05 starfield is fully removed and non-dithered warm white resumes.
  now += clock_midnight_effect::kStarfieldFrameIntervalUs;
  const auto end_res =
      state.update(true, 0U, 5U, "12:05", centeredX("12:05"), now);
  assert(end_res.changed);
  assert(!state.midnightStarfieldActive() && !state.midnightActive());
  assert(!state.effectDitherRequested());
  state.render(frame, kBlack, kWarmWhite);
  clock_dissolve::ClockMask mask_0005;
  assert(clock_dissolve::buildMask(mask_0005, "12:05", centeredX("12:05")));
  for (uint8_t y = 0U; y < ws2812_display::logical_height; ++y) {
    for (uint8_t x = 0U; x < ws2812_display::logical_width; ++x) {
      assert(same(pixelAt(frame, x, y),
                  mask_0005.contains(x, y) ? kWarmWhite : kBlack));
    }
  }
}

void testLocalDateRolloverAndPersistentOverlays() {
  // 2026-12-20 04:59:59 UTC -> Eastern 2026-12-19 23:59 (day 19, "11:59")
  // 2026-12-20 05:00:00 UTC -> Eastern 2026-12-20 00:00 (day 20, "12:00")
  presentation::State before;
  before.zone = presentation::DisplayZone::eastern;
  before.clock.utc_valid = true;
  before.clock.gps_valid = true;
  before.clock.pps_present = true;
  before.clock.pps_locked = true;
  before.clock.satellites.valid = true;
  before.clock.satellites.used = 9U;
  before.clock.utc.year = 2026U;
  before.clock.utc.month = 12U;
  before.clock.utc.day = 20U;
  before.clock.utc.hour = 4U;
  before.clock.utc.minute = 59U;
  before.clock.utc.second = 59U;

  presentation::State at_midnight = before;
  at_midnight.clock.utc.hour = 5U;
  at_midnight.clock.utc.minute = 0U;
  at_midnight.clock.utc.second = 0U;

  char text_before[6] = {};
  char text_midnight[6] = {};
  assert(clock_text_renderer::formatHHMM(before, text_before));
  assert(std::strcmp(text_before, "11:59") == 0);
  assert(clock_text_renderer::formatHHMM(at_midnight, text_midnight));
  assert(std::strcmp(text_midnight, "12:00") == 0);

  const auto local_before =
      presentation::convertUtcForDisplay(before.clock.utc, before.zone);
  const auto local_midnight =
      presentation::convertUtcForDisplay(at_midnight.clock.utc, at_midnight.zone);
  assert(local_before.civil.day == 19U && local_before.civil.hour == 23U &&
         local_before.civil.minute == 59U);
  assert(local_midnight.civil.day == 20U && local_midnight.civil.hour == 0U &&
         local_midnight.civil.minute == 0U);

  const auto overlay_before = informational_overlay::makeFrame(before, false, 0);
  const auto overlay_midnight =
      informational_overlay::makeFrame(at_midnight, false, 0);
  assert(overlay_before.has_day && overlay_before.day == 19U);
  assert(overlay_midnight.has_day && overlay_midnight.day == 20U);
  assert(overlay_midnight.health_state == informational_overlay::Health::green);

  clock_presentation_transition::State state;
  Pixels frame;
  uint32_t now = 100U;
  state.update(true, local_before.civil.hour, local_before.civil.minute,
               text_before, centeredX(text_before), now);
  now += 1000U;
  state.update(true, local_midnight.civil.hour, local_midnight.civil.minute,
               text_midnight, centeredX(text_midnight), now);
  assert(state.midnightActive());

  // Persistent overlays remain intact through every Midnight phase & starfield.
  for (unsigned step = 0U; step < 300U; ++step) {
    now += 50000U;
    state.update(true, 0U, 0U, "12:00", centeredX("12:00"), now);
    state.render(frame, kBlack, kWarmWhite);
    assert(informational_overlay::apply(frame, overlay_midnight));
    assert(same(pixelAt(frame, 19, 7), display_appearance::calendar_blue));
    assert(isBlack(pixelAt(frame, 18, 7)));
    assert(same(pixelAt(frame, 31, 4), display_appearance::health_green));
    assert(isBlack(pixelAt(frame, 31, 3)));
  }
  assert(state.midnightStarfieldActive());
}

void testDiscontinuitiesAndTimerRollover() {
  clock_presentation_transition::State state;

  // Time discontinuity during primary settles immediately.
  state.update(true, 23U, 59U, "11:59", centeredX("11:59"), 0U);
  state.update(true, 0U, 0U, "12:00", centeredX("12:00"), 100U);
  assert(state.midnightActive());
  auto res = state.update(true, 3U, 15U, "3:15", centeredX("3:15"), 200U);
  assert(res.changed && !state.midnightActive() &&
         !state.midnightStarfieldActive() && !state.effectDitherRequested());
  assert(std::strcmp(state.text(), "3:15") == 0);

  // Invalid UTC clears Midnight cleanly; subsequent 00:00 does not trigger.
  state.reset();
  state.update(true, 23U, 59U, "11:59", centeredX("11:59"), 0U);
  state.update(true, 0U, 0U, "12:00", centeredX("12:00"), 100U);
  assert(state.midnightActive());
  res = state.update(false, 0U, 0U, "", 0, 200U);
  assert(res.changed && !state.midnightActive() && !state.hasText());
  res = state.update(true, 0U, 0U, "12:00", centeredX("12:00"), 300U);
  assert(res.event == Event::none && !state.midnightActive() &&
         !state.midnightStarfieldActive());

  // Non-monotonic minute jump during starfield cancels starfield immediately.
  state.reset();
  uint32_t now = 1000U;
  state.update(true, 23U, 59U, "11:59", centeredX("11:59"), now);
  now += 1000U;
  state.update(true, 0U, 0U, "12:00", centeredX("12:00"), now);
  advancePrimaryToStarfield(state, now);
  assert(state.midnightStarfieldActive());
  res = state.update(true, 0U, 3U, "12:03", centeredX("12:03"), now + 50000U);
  assert(res.changed && !state.midnightStarfieldActive() &&
         !state.effectDitherRequested());

  // Monotonic uint32_t micros() rollover across UINT32_MAX during all phases
  // and starfield.
  state.reset();
  now = UINT32_MAX - 500000U;
  state.update(true, 23U, 59U, "11:59", centeredX("11:59"), now);
  now += 1000U;
  state.update(true, 0U, 0U, "12:00", centeredX("12:00"), now);
  assert(state.midnightActive());
  advancePrimaryToStarfield(state, now);
  assert(state.midnightStarfieldActive());
  // Rollover again during starfield.
  now = UINT32_MAX - 20000U;
  state.update(true, 0U, 0U, "12:00", centeredX("12:00"), now);
  now += clock_midnight_effect::kStarfieldFrameIntervalUs;
  assert(state.update(true, 0U, 0U, "12:00", centeredX("12:00"), now).changed);
  assert(state.midnightStarfieldActive());
}
}  // namespace

int main() {
  testPrecedenceAndPrimaryChoreography();
  testStarfieldMinutesMaskingAndRemovalAt0005();
  testLocalDateRolloverAndPersistentOverlays();
  testDiscontinuitiesAndTimerRollover();
}
