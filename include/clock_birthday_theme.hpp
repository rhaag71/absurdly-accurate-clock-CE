#pragma once

#include <cstdint>

#include "clock_dissolve.hpp"
#include "compact_clock_font.hpp"
#include "display_appearance.hpp"
#include "ws2812_pixels.hpp"

// Shared birthday presentation for Feb 28 (Mardell), Apr 22 (Easter egg), and
// Sep 8 (Dad). Composes three coordinated layers within the 32x8 matrix:
//   1. Persistent 2-px-wide flickering birthday candles at both ends (non-dithered).
//   2. Hourly compact tiered birthday cake (foreground over time, ~7.2 s).
//   3. Occasional floating balloons at deterministic non-top-of-hour minutes
//      (:12, :28, :45; ~6.5 s).
// All timings, colors, and shapes are subject to owner physical evaluation.
// Never mutates authoritative time or overlays.
namespace clock_birthday_theme {

// Persistent candle flicker cadence (non-dithered at brightness 2).
constexpr uint32_t kCandleStepIntervalUs = 160000U;  // ~6.25 Hz calm flicker.

// Hourly birthday cake timing (~7.2 s total; brief gap after major effects).
constexpr uint32_t kCakeDeferHoldUs = 600000U;
constexpr uint32_t kCakeRiseUs = 1500000U;
constexpr uint32_t kCakeHoldUs = 4500000U;
constexpr uint32_t kCakeDissolveBucketUs = 150000U;
constexpr uint8_t kCakeDissolveBuckets = 8U;
constexpr uint32_t kCakeDissolveUs =
    kCakeDissolveBucketUs * kCakeDissolveBuckets;  // 1,200 ms.
constexpr uint32_t kCakeFrameIntervalUs = 50000U;

// Occasional balloon scheduling (3 brief appearances per hour, away from :00).
constexpr uint8_t kBalloonMinutes[3] = {12U, 28U, 45U};
constexpr uint8_t kBalloonCount = 4U;
constexpr uint32_t kBalloonFrameIntervalUs = 40000U;
constexpr uint32_t kBalloonMaxDurationUs = 6800000U;

enum class Mode : uint8_t {
  inactive,
  candles,
  cake_rise,
  cake_hold,
  cake_dissolve,
  balloons,
};

struct Balloon {
  int8_t base_x;
  int8_t y;            // Center row of 3x3 oval; starts off-bottom (9) -> -3.
  uint8_t color_index;
  uint8_t sway_phase;
  uint16_t launch_delay_ms;
  uint16_t step_ms;    // Milliseconds per row ascent (~310..390 ms).
};

struct UpdateResult {
  UpdateResult(bool changed_value = false) : changed(changed_value) {}
  bool changed;
};

class State {
 public:
  void reset() {
    mode_ = Mode::inactive;
    active_ = false;
    cake_pending_ = false;
    cake_defer_waiting_ = false;
    cake_defer_timer_armed_ = false;
    has_last_minute_ = false;
    last_minute_ = 0U;
    has_last_cake_key_ = false;
    last_cake_key_ = 0U;
    has_last_balloon_key_ = false;
    last_balloon_key_ = 0U;
    mode_started_us_ = 0U;
    last_frame_us_ = 0U;
    cake_defer_started_us_ = 0U;
    candle_tick_ = 0U;
    last_candle_us_ = 0U;
    candle_visual_sig_ = 0U;
    elapsed_us_ = 0U;
    prng_state_ = 0x517cc1b7U;
  }

  // Call on time-correction discontinuity / requalification jump so a jump
  // onto :00 or a balloon minute does not fire a spurious celebration.
  void notifyDiscontinuity() {
    has_last_minute_ = false;
    cake_pending_ = false;
    cake_defer_waiting_ = false;
    cake_defer_timer_armed_ = false;
    if (mode_ == Mode::balloons) {
      mode_ = active_ ? Mode::candles : Mode::inactive;
    }
  }

  // Independent presentation-layer triggers (for dev console & future prod demo).
  bool triggerCake(uint32_t now_us) {
    active_ = true;
    cake_pending_ = false;
    cake_defer_waiting_ = false;
    cake_defer_timer_armed_ = false;
    startCake(now_us);
    return true;
  }

  bool triggerBalloons(uint32_t now_us, uint8_t seed_hour = 0U,
                       uint8_t seed_minute = 0U) {
    active_ = true;
    cake_pending_ = false;
    cake_defer_waiting_ = false;
    cake_defer_timer_armed_ = false;
    startBalloons(now_us, seed_hour, seed_minute);
    return true;
  }

  // Update birthday state against local civil date/time and active transition
  // arbitration flags.
  // - theme_active: true when effective special-day theme is Theme::birthday.
  // - primary_transition_busy: true while dissolve/SixAM/Noon/SixPM/Midnight
  //   primary transition is running (takes full visual priority).
  // - recenter_busy: true while layout recenter slide is running (defers
  //   launching a pending hourly cake until glyphs settle at their final x).
  // - midnight_starfield_active: true during 00:00..00:04 Midnight starfield.
  UpdateResult update(bool time_valid, bool theme_active, uint8_t local_month,
                      uint8_t local_day, uint8_t local_hour,
                      uint8_t local_minute, bool primary_transition_busy,
                      bool recenter_busy, bool midnight_starfield_active,
                      uint32_t now_us) {
    if (!time_valid || !theme_active) {
      const bool was_active = active_ || mode_ != Mode::inactive;
      if (was_active) {
        active_ = false;
        mode_ = Mode::inactive;
        cake_pending_ = false;
        cake_defer_waiting_ = false;
        cake_defer_timer_armed_ = false;
      }
      if (!time_valid) {
        has_last_minute_ = false;
      } else {
        // Track minute even on ordinary days so 23:59 -> 00:00 entering a
        // birthday is recognized as a genuine top-of-hour boundary!
        last_minute_ = local_minute;
        has_last_minute_ = true;
      }
      return {was_active};
    }

    bool changed = false;
    if (!active_) {
      active_ = true;
      mode_ = Mode::candles;
      last_candle_us_ = now_us;
      candle_tick_ = 0U;
      candle_visual_sig_ = computeCandleSignature(0U);
      changed = true;
    }

    const bool genuine_hour_rollover =
        has_last_minute_ && last_minute_ == 59U && local_minute == 0U;
    const bool genuine_minute_step =
        has_last_minute_ && local_minute != last_minute_;
    last_minute_ = local_minute;
    has_last_minute_ = true;

    // Schedule hourly cake once per unique (month, day, hour) on genuine :59->:00.
    if (genuine_hour_rollover) {
      const uint32_t key = makeHourKey(local_month, local_day, local_hour);
      if (!has_last_cake_key_ || key != last_cake_key_) {
        has_last_cake_key_ = true;
        last_cake_key_ = key;
        cake_pending_ = true;
        cake_defer_waiting_ = false;
        cake_defer_timer_armed_ = false;
      }
    }

    // Primary time transitions (dissolve, SixAM, Noon, SixPM, Midnight) always
    // take full precedence. Balloons and any active cake yield immediately; a
    // pending hourly cake waits until the primary transition finishes.
    if (primary_transition_busy) {
      if (mode_ == Mode::balloons || isCakeMode(mode_)) {
        mode_ = Mode::candles;
        changed = true;
      }
      if (cake_pending_) {
        cake_defer_waiting_ = true;
        cake_defer_timer_armed_ = false;
      }
      return {changed};
    }

    // Launch pending hourly cake after primary transition and layout recenter
    // complete (with brief 600 ms settle gap after a transition).
    if (cake_pending_ && !isCakeMode(mode_)) {
      if (recenter_busy) {
        cake_defer_waiting_ = true;
        cake_defer_timer_armed_ = false;
      } else if (cake_defer_waiting_) {
        if (!cake_defer_timer_armed_) {
          cake_defer_started_us_ = now_us;
          cake_defer_timer_armed_ = true;
        } else if (static_cast<uint32_t>(now_us - cake_defer_started_us_) >=
                   kCakeDeferHoldUs) {
          cake_pending_ = false;
          cake_defer_waiting_ = false;
          cake_defer_timer_armed_ = false;
          startCake(now_us);
          return {true};
        }
      } else {
        cake_pending_ = false;
        cake_defer_timer_armed_ = false;
        startCake(now_us);
        return {true};
      }
    }

    // Schedule occasional balloons at deterministic non-top-of-hour minutes
    // when no cake, primary transition, or midnight starfield is active.
    if (genuine_minute_step && mode_ == Mode::candles && !cake_pending_ &&
        !midnight_starfield_active && isBalloonMinute(local_minute)) {
      const uint32_t bkey =
          makeMinuteKey(local_month, local_day, local_hour, local_minute);
      if (!has_last_balloon_key_ || bkey != last_balloon_key_) {
        has_last_balloon_key_ = true;
        last_balloon_key_ = bkey;
        startBalloons(now_us, local_hour, local_minute);
        return {true};
      }
    }

    // Advance currently running birthday mode.
    if (isCakeMode(mode_)) {
      return {advanceCake(now_us) || changed};
    }
    if (mode_ == Mode::balloons) {
      return {advanceBalloons(now_us) || changed};
    }

    // Persistent candles: update only when quantized flame appearance changes.
    if (!midnight_starfield_active &&
        static_cast<uint32_t>(now_us - last_candle_us_) >=
            kCandleStepIntervalUs) {
      const uint32_t steps =
          static_cast<uint32_t>(now_us - last_candle_us_) /
          kCandleStepIntervalUs;
      last_candle_us_ += steps * kCandleStepIntervalUs;
      candle_tick_ += steps;
      const uint16_t sig = computeCandleSignature(candle_tick_);
      if (sig != candle_visual_sig_) {
        candle_visual_sig_ = sig;
        changed = true;
      }
    }
    return {changed};
  }

  // Render persistent 2-pixel-wide side candles around the rendered time glyphs.
  // Outer horizontal bounds stay at x=2/1 (left) and x=28/29 (right), with the
  // second wax column added inward toward center. Never paints over time
  // pixels, row 7, or column 31 status pixels.
  template <typename Pixels>
  void renderCandles(Pixels& pixels, const char* current_text,
                     int current_x) const {
    if (!active_ || mode_ != Mode::candles) return;
    const int width = compact_clock_font::textWidth(current_text);
    if (width <= 0) return;
    const int time_left = current_x;
    const int time_right = current_x + width - 1;

    // Preserve outer horizontal bounds; add second column inward.
    // Narrow/medium times (time_left>=6, time_right<=24): left 2..3, right 27..28.
    // Widest times (e.g. 12:34 at 4..26): left 1..2, right 28..29 (1-col gap).
    const int left_outer_x = time_left >= 6 ? 2 : (time_left >= 4 ? 1 : 0);
    const int left_inner_x = left_outer_x + 1;
    const int right_outer_x = time_right <= 24 ? 28 : (time_right <= 26 ? 29 : 30);
    const int right_inner_x = right_outer_x - 1;

    clock_dissolve::ClockMask mask;
    const bool has_mask =
        clock_dissolve::buildMask(mask, current_text, current_x);
    if (left_inner_x + 1 < time_left) {
      drawCandle(pixels, left_outer_x, left_inner_x, true, has_mask, mask);
    }
    if (right_inner_x > time_right + 1 && right_outer_x < 31) {
      drawCandle(pixels, right_inner_x, right_outer_x, false, has_mask, mask);
    }
  }

  // Render compact tiered hourly birthday cake (x=8..22, y=0..6) with generous
  // negative space around the silhouette. Cake artwork (including its three
  // candles and flames) paints on top of overlapping time glyphs with no
  // negative-space glyph masking; non-overlapping time pixels stay illuminated.
  template <typename Pixels>
  void renderCake(Pixels& pixels, const ws2812_display::Rgb& background,
                  const char* current_text, int current_x,
                  const ws2812_display::Rgb& normal_color) const {
    pixels.fill(background);
    compact_clock_font::drawText(pixels, current_text, current_x, 0,
                                 normal_color);

    int rise_offset = 0;
    uint8_t dissolve_progress = 0U;
    if (mode_ == Mode::cake_rise) {
      const uint32_t lifted =
          (elapsed_us_ * 7U) / (kCakeRiseUs > 0U ? kCakeRiseUs : 1U);
      rise_offset = lifted >= 7U ? 0 : static_cast<int>(7U - lifted);
    } else if (mode_ == Mode::cake_dissolve) {
      const uint32_t progress = elapsed_us_ / kCakeDissolveBucketUs;
      dissolve_progress = progress >= kCakeDissolveBuckets
                              ? kCakeDissolveBuckets
                              : static_cast<uint8_t>(progress);
    }

    const uint8_t shimmer = static_cast<uint8_t>((elapsed_us_ / 140000U) & 7U);

    // Paint compact tiered cake (including candles & flames) on top of time.
    for (uint8_t y = 0U; y < 7U; ++y) {
      const int cake_row = static_cast<int>(y) - rise_offset;
      if (cake_row < 0 || cake_row > 6) continue;
      for (uint8_t x = 0U; x < 31U; ++x) {
        if (mode_ == Mode::cake_dissolve &&
            clock_dissolve::bucketFor(x, y) < dissolve_progress) {
          continue;
        }
        const ws2812_display::Rgb c = cakePixelColor(x, cake_row, shimmer);
        if (c.red == 0U && c.green == 0U && c.blue == 0U) continue;
        pixels.setLogical(x, y, c);
      }
    }
  }

  // Render floating balloons into unused background pixels (rows 0..6, x<31),
  // masked out of active clock glyphs; caller paints time digits on top.
  template <typename Pixels>
  void renderBalloons(Pixels& pixels, const char* current_text,
                      int current_x) const {
    if (mode_ != Mode::balloons) return;
    clock_dissolve::ClockMask glyph_mask;
    const bool has_mask =
        clock_dissolve::buildMask(glyph_mask, current_text, current_x);
    for (uint8_t i = 0U; i < kBalloonCount; ++i) {
      const Balloon& b = balloons_[i];
      if (b.y > 9 || b.y < -3) continue;
      const int sway = balloonSwayOffset(b);
      const int cx = static_cast<int>(b.base_x) + sway;
      const ws2812_display::Rgb body = balloonColor(b.color_index);
      const ws2812_display::Rgb highlight{
          static_cast<uint8_t>(body.red > 205U ? 255U : body.red + 50U),
          static_cast<uint8_t>(body.green > 205U ? 255U : body.green + 50U),
          static_cast<uint8_t>(body.blue > 205U ? 255U : body.blue + 50U)};
      const ws2812_display::Rgb string_color{110U, 110U, 115U};

      // 3x3 oval head centered at (cx, b.y) + 1-pixel string at (cx, b.y + 2).
      paintBalloonPixel(pixels, cx, b.y - 1, highlight, has_mask, glyph_mask);
      paintBalloonPixel(pixels, cx - 1, b.y, body, has_mask, glyph_mask);
      paintBalloonPixel(pixels, cx, b.y, body, has_mask, glyph_mask);
      paintBalloonPixel(pixels, cx + 1, b.y, body, has_mask, glyph_mask);
      paintBalloonPixel(pixels, cx, b.y + 1, body, has_mask, glyph_mask);
      paintBalloonPixel(pixels, cx, b.y + 2, string_color, has_mask, glyph_mask);
    }
  }

  bool active() const { return active_; }
  Mode mode() const { return mode_; }
  bool candlesActive() const { return active_ && mode_ == Mode::candles; }
  bool cakeActive() const { return isCakeMode(mode_); }
  bool cakePending() const { return cake_pending_; }
  bool balloonsActive() const { return mode_ == Mode::balloons; }

  // Effect-owned perceptual dithering only during short-lived Cake and Balloon
  // animations; all-day persistent candles stay non-dithered.
  bool ditherRequested() const {
    return isCakeMode(mode_) || mode_ == Mode::balloons;
  }

  static const char* modeName(Mode m) {
    switch (m) {
      case Mode::inactive:
        return "inactive";
      case Mode::candles:
        return "candles";
      case Mode::cake_rise:
        return "cake_rise";
      case Mode::cake_hold:
        return "cake_hold";
      case Mode::cake_dissolve:
        return "cake_dissolve";
      case Mode::balloons:
        return "balloons";
    }
    return "inactive";
  }

 private:
  static bool isCakeMode(Mode m) {
    return m == Mode::cake_rise || m == Mode::cake_hold ||
           m == Mode::cake_dissolve;
  }

  static bool isBalloonMinute(uint8_t minute) {
    return minute == kBalloonMinutes[0] || minute == kBalloonMinutes[1] ||
           minute == kBalloonMinutes[2];
  }

  static uint32_t makeHourKey(uint8_t month, uint8_t day, uint8_t hour) {
    return (static_cast<uint32_t>(month) << 10U) |
           (static_cast<uint32_t>(day) << 5U) | hour;
  }

  static uint32_t makeMinuteKey(uint8_t month, uint8_t day, uint8_t hour,
                                uint8_t minute) {
    return (static_cast<uint32_t>(month) << 16U) |
           (static_cast<uint32_t>(day) << 11U) |
           (static_cast<uint32_t>(hour) << 6U) | minute;
  }

  // Deterministic gentle candle flame state (0..3) and horizontal column shift
  // (0 or 1 across the 2-px body), asynchronous with coprime periods so left
  // and right candles animate independently.
  static uint8_t flameState(uint32_t tick, bool left) {
    static constexpr uint8_t kLeftSeq[16] = {
        2, 2, 3, 2, 1, 2, 2, 3, 3, 2, 2, 1, 0, 1, 2, 2};
    static constexpr uint8_t kRightSeq[13] = {
        2, 3, 2, 2, 1, 2, 0, 1, 2, 2, 3, 2, 2};
    return left ? kLeftSeq[tick % 16U] : kRightSeq[(tick + 5U) % 13U];
  }

  static uint8_t flameColumnOffset(uint32_t tick, bool left) {
    static constexpr uint8_t kLeftShift[11] = {
        0, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0};
    static constexpr uint8_t kRightShift[14] = {
        1, 1, 0, 0, 0, 1, 1, 1, 0, 0, 1, 0, 0, 1};
    return left ? kLeftShift[tick % 11U] : kRightShift[(tick + 3U) % 14U];
  }

  static uint16_t computeCandleSignature(uint32_t tick) {
    return static_cast<uint16_t>(
        (flameState(tick, true) << 6U) |
        (flameColumnOffset(tick, true) << 5U) |
        (flameState(tick, false) << 1U) |
        flameColumnOffset(tick, false));
  }

  template <typename Pixels>
  void drawCandle(Pixels& pixels, int col_a, int col_b, bool left,
                  bool has_mask, const clock_dissolve::ClockMask& mask) const {
    const uint8_t f = flameState(candle_tick_, left);
    const int flame_x = flameColumnOffset(candle_tick_, left) == 0U ? col_a : col_b;

    // Quantization-friendly warm flame colors at brightness 2 (non-dithered).
    ws2812_display::Rgb tip{0U, 0U, 0U};
    ws2812_display::Rgb core{255U, 130U, 0U};
    if (f == 3U) {
      tip = {255U, 130U, 0U};
      core = {255U, 210U, 0U};
    } else if (f == 2U) {
      tip = {160U, 80U, 0U};
      core = {255U, 130U, 0U};
    } else if (f == 1U) {
      tip = {150U, 0U, 0U};
      core = {255U, 130U, 0U};
    } else {
      tip = {0U, 0U, 0U};
      core = {160U, 80U, 0U};
    }

    // 1-pixel-wide flame on y=1..2 shifting between the two candle columns.
    if ((tip.red != 0U || tip.green != 0U || tip.blue != 0U) &&
        !(has_mask && mask.contains(static_cast<uint8_t>(flame_x), 1U))) {
      pixels.setLogical(flame_x, 1, tip);
    }
    if (!(has_mask && mask.contains(static_cast<uint8_t>(flame_x), 2U))) {
      pixels.setLogical(flame_x, 2, core);
    }

    // 2-pixel-wide diagonally striped candle wax body on y=3..6.
    const ws2812_display::Rgb stripe =
        left ? ws2812_display::Rgb{0U, 120U, 255U}
             : ws2812_display::Rgb{255U, 40U, 120U};
    const ws2812_display::Rgb ivory{150U, 130U, 90U};
    for (int y = 3; y <= 6; ++y) {
      const bool flip = ((y - 3) & 1) != 0;
      const ws2812_display::Rgb c_a = (left != flip) ? stripe : ivory;
      const ws2812_display::Rgb c_b = (left != flip) ? ivory : stripe;
      if (!(has_mask && mask.contains(static_cast<uint8_t>(col_a),
                                      static_cast<uint8_t>(y)))) {
        pixels.setLogical(col_a, y, c_a);
      }
      if (!(has_mask && mask.contains(static_cast<uint8_t>(col_b),
                                      static_cast<uint8_t>(y)))) {
        pixels.setLogical(col_b, y, c_b);
      }
    }
  }

  // Compact two-tier birthday cake silhouette centered at x=15 (max width 15,
  // x=8..22), leaving dark negative space on x=0..7 and x=23..30:
  //   y=0: 3 flickering flames (x=12, 15, 18)
  //   y=1: 3 vertical candle sticks (x=12, 15, 18)
  //   y=2: Top-tier vivid strawberry frosting (x=11..19, 9 cols)
  //   y=3: Top-tier warm golden sponge (x=11..19, 9 cols)
  //   y=4: Bottom-tier strawberry frosting (x=9..21, 13 cols)
  //   y=5: Bottom-tier warm golden sponge (x=9..21, 13 cols)
  //   y=6: Cool silver-blue cake platter / stand (x=8..22, 15 cols)
  static ws2812_display::Rgb cakePixelColor(uint8_t x, int cake_row,
                                            uint8_t shimmer) {
    if (cake_row == 0) {
      if (x == 12U || x == 15U || x == 18U) {
        const uint8_t phase = static_cast<uint8_t>((x + shimmer) & 3U);
        if (phase == 0U || phase == 1U) return {255U, 225U, 40U};
        if (phase == 2U) return {255U, 155U, 15U};
        return {255U, 115U, 10U};
      }
      return {0U, 0U, 0U};
    }
    if (cake_row == 1) {
      if (x == 12U || x == 18U) return {80U, 215U, 255U};   // Crisp sky-cyan candle
      if (x == 15U) return {110U, 255U, 170U};              // Festive mint center candle
      return {0U, 0U, 0U};
    }
    if (cake_row == 2) {
      if (x < 11U || x > 19U) return {0U, 0U, 0U};
      return {255U, 65U, 150U};   // Top-tier strawberry frosting
    }
    if (cake_row == 3) {
      if (x < 11U || x > 19U) return {0U, 0U, 0U};
      return {255U, 185U, 55U};   // Top-tier warm golden sponge
    }
    if (cake_row == 4) {
      if (x < 9U || x > 21U) return {0U, 0U, 0U};
      return {255U, 65U, 150U};   // Bottom-tier strawberry frosting
    }
    if (cake_row == 5) {
      if (x < 9U || x > 21U) return {0U, 0U, 0U};
      return {255U, 175U, 50U};   // Bottom-tier warm golden sponge
    }
    if (cake_row == 6) {
      if (x < 8U || x > 22U) return {0U, 0U, 0U};
      return {115U, 195U, 255U};  // Silver-blue cake platter
    }
    return {0U, 0U, 0U};
  }

  static ws2812_display::Rgb balloonColor(uint8_t idx) {
    switch (idx % 5U) {
      case 0U:
        return {255U, 45U, 45U};    // Festive red
      case 1U:
        return {50U, 155U, 255U};   // Sky blue
      case 2U:
        return {45U, 235U, 85U};    // Bright green
      case 3U:
        return {215U, 60U, 255U};   // Vivid purple
      default:
        return {255U, 165U, 25U};   // Warm gold-orange
    }
  }

  static int balloonSwayOffset(const Balloon& b) {
    const uint8_t s = static_cast<uint8_t>((b.sway_phase + (b.y + 4)) & 3U);
    if (s == 1U) return 1;
    if (s == 3U) return -1;
    return 0;
  }

  template <typename Pixels>
  static void paintBalloonPixel(Pixels& pixels, int x, int y,
                                ws2812_display::Rgb color, bool has_mask,
                                const clock_dissolve::ClockMask& mask) {
    if (x < 0 || x >= 31 || y < 0 || y >= 7) return;  // Protect row 7 & col 31.
    if (has_mask && mask.contains(static_cast<uint8_t>(x),
                                  static_cast<uint8_t>(y))) {
      return;
    }
    pixels.setLogical(x, y, color);
  }

  uint32_t nextRandom() {
    uint32_t x = prng_state_;
    x ^= x << 13U;
    x ^= x >> 17U;
    x ^= x << 5U;
    prng_state_ = x == 0U ? 0x517cc1b7U : x;
    return prng_state_;
  }

  void startCake(uint32_t now_us) {
    mode_ = Mode::cake_rise;
    mode_started_us_ = now_us;
    last_frame_us_ = now_us;
    elapsed_us_ = 0U;
  }

  bool advanceCake(uint32_t now_us) {
    const uint32_t elapsed = static_cast<uint32_t>(now_us - mode_started_us_);
    if (mode_ == Mode::cake_rise) {
      if (elapsed >= kCakeRiseUs) {
        mode_ = Mode::cake_hold;
        mode_started_us_ = now_us;
        last_frame_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
    } else if (mode_ == Mode::cake_hold) {
      if (elapsed >= kCakeHoldUs) {
        mode_ = Mode::cake_dissolve;
        mode_started_us_ = now_us;
        last_frame_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
    } else if (mode_ == Mode::cake_dissolve) {
      if (elapsed >= kCakeDissolveUs) {
        mode_ = Mode::candles;
        last_candle_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
    }
    if (static_cast<uint32_t>(now_us - last_frame_us_) < kCakeFrameIntervalUs) {
      return false;
    }
    elapsed_us_ = elapsed;
    last_frame_us_ = now_us;
    return true;
  }

  void startBalloons(uint32_t now_us, uint8_t seed_hour, uint8_t seed_minute) {
    mode_ = Mode::balloons;
    mode_started_us_ = now_us;
    last_frame_us_ = now_us;
    elapsed_us_ = 0U;
    prng_state_ ^= (static_cast<uint32_t>(seed_hour) << 16U) ^
                   (static_cast<uint32_t>(seed_minute) << 8U) ^ 0x9e3779b9U;
    if (prng_state_ == 0U) prng_state_ = 0x517cc1b7U;

    // Spread 4 balloons across 4 distinct horizontal bands (avoiding col 31).
    static constexpr int8_t kBandBase[kBalloonCount] = {2, 10, 18, 25};
    static constexpr uint16_t kLaunchMs[kBalloonCount] = {0U, 650U, 1450U, 2200U};
    const uint8_t color_offset = static_cast<uint8_t>(nextRandom() % 5U);
    for (uint8_t i = 0U; i < kBalloonCount; ++i) {
      const uint32_t r = nextRandom();
      Balloon& b = balloons_[i];
      b.base_x = static_cast<int8_t>(kBandBase[i] + static_cast<int8_t>(r % 4U));
      if (b.base_x > 28) b.base_x = 28;
      b.y = 9;  // Just below visible rows 0..6.
      b.color_index = static_cast<uint8_t>((color_offset + i) % 5U);
      b.sway_phase = static_cast<uint8_t>((r >> 8U) & 3U);
      b.launch_delay_ms = kLaunchMs[i];
      b.step_ms = static_cast<uint16_t>(310U + ((r >> 12U) % 80U));
    }
  }

  bool advanceBalloons(uint32_t now_us) {
    const uint32_t elapsed = static_cast<uint32_t>(now_us - mode_started_us_);
    if (elapsed >= kBalloonMaxDurationUs) {
      mode_ = Mode::candles;
      last_candle_us_ = now_us;
      return true;
    }
    if (static_cast<uint32_t>(now_us - last_frame_us_) <
        kBalloonFrameIntervalUs) {
      return false;
    }
    last_frame_us_ = now_us;
    elapsed_us_ = elapsed;
    const uint32_t elapsed_ms = elapsed / 1000U;
    bool any_remaining = false;
    bool moved = false;
    for (uint8_t i = 0U; i < kBalloonCount; ++i) {
      Balloon& b = balloons_[i];
      if (elapsed_ms < b.launch_delay_ms) {
        any_remaining = true;
        continue;
      }
      const uint32_t rows_climbed =
          (elapsed_ms - b.launch_delay_ms) / b.step_ms;
      const int next_y = 9 - static_cast<int>(rows_climbed);
      const int8_t clamped = next_y < -4 ? static_cast<int8_t>(-4)
                                         : static_cast<int8_t>(next_y);
      if (clamped != b.y) {
        b.y = clamped;
        moved = true;
      }
      if (b.y >= -3) any_remaining = true;
    }
    if (!any_remaining) {
      mode_ = Mode::candles;
      last_candle_us_ = now_us;
      return true;
    }
    return moved;
  }

  Balloon balloons_[kBalloonCount]{};
  uint32_t mode_started_us_ = 0U;
  uint32_t last_frame_us_ = 0U;
  uint32_t cake_defer_started_us_ = 0U;
  uint32_t last_candle_us_ = 0U;
  uint32_t candle_tick_ = 0U;
  uint32_t elapsed_us_ = 0U;
  uint32_t last_cake_key_ = 0U;
  uint32_t last_balloon_key_ = 0U;
  uint32_t prng_state_ = 0x517cc1b7U;
  uint16_t candle_visual_sig_ = 0U;
  Mode mode_ = Mode::inactive;
  uint8_t last_minute_ = 0U;
  bool active_ = false;
  bool cake_pending_ = false;
  bool cake_defer_waiting_ = false;
  bool cake_defer_timer_armed_ = false;
  bool has_last_minute_ = false;
  bool has_last_cake_key_ = false;
  bool has_last_balloon_key_ = false;
};

}  // namespace clock_birthday_theme
