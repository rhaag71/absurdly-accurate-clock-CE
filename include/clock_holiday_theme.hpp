#pragma once

#include <cstdint>

#include "clock_dissolve.hpp"
#include "compact_clock_font.hpp"
#include "display_appearance.hpp"
#include "special_day.hpp"
#include "ws2812_pixels.hpp"

// Annual holiday presentation engine for the 32x8 WS2812 matrix:
//   - Independence Day (July 4): patriotic red/white/blue time + side accents,
//     and hourly animated waving American flag (~7.2 s, foreground over time).
//   - Halloween (October 31): dark orange/purple atmosphere + spooky side glow,
//     and hourly solid orange rounded pumpkin silhouette with green stalk across
//     all 8 rows (~7.2 s, foreground over time).
//   - Christmas (December 24-26 inclusive): red/white alternating time, cone
//     evergreen tree, icy-blue/white snowflake, continuous independent gentle
//     snowfall (preserved across Dec 24->25->26 midnights), and hourly
//     scrolling procession of Christmas trees and colorful round bulbs (~8.2 s).
// Informational overlays (calendar dot, health, holdover) always composite last
// at their actual pixel coordinates. Never mutates authoritative time.
namespace clock_holiday_theme {

// Shared hourly animation arbitration & timing constants.
constexpr uint32_t kHourlyDeferHoldUs = 600000U;
constexpr uint32_t kDissolveBucketUs = 150000U;
constexpr uint8_t kDissolveBuckets = 8U;
constexpr uint32_t kDissolveUs = kDissolveBucketUs * kDissolveBuckets;  // 1.2 s

// July 4 flag timings (~7.2 s total).
constexpr uint32_t kFlagUnfurlUs = 1400000U;
constexpr uint32_t kFlagWaveUs = 4600000U;
constexpr uint32_t kFlagFrameIntervalUs = 60000U;

// Halloween jack-o'-lantern timings (~7.2 s total).
constexpr uint32_t kPumpkinFadeInUs = 1200000U;
constexpr uint32_t kPumpkinHoldUs = 4800000U;
constexpr uint32_t kPumpkinFrameIntervalUs = 60000U;

// Christmas scrolling procession timings (~8.2 s total).
constexpr int kChristmasParadeWidth = 47;   // 7 sprites (5 cols) + 6 gaps (2 cols)
constexpr int kChristmasScrollSteps = 31 + kChristmasParadeWidth;  // 78 steps
constexpr uint32_t kChristmasScrollStepUs = 105000U;  // ~8.19 s full parade

// Persistent animation cadences (non-dithered).
constexpr uint32_t kAccentStepIntervalUs = 220000U;
constexpr uint32_t kSnowTickUs = 40000U;  // 25 Hz check; flakes step 380..760 ms
constexpr uint8_t kSnowCount = 7U;

enum class Mode : uint8_t {
  inactive,
  persistent,
  flag_unfurl,
  flag_wave,
  flag_dissolve,
  pumpkin_in,
  pumpkin_hold,
  pumpkin_dissolve,
  christmas_scroll,
};

struct SnowFlake {
  int8_t x;
  int8_t y;
  uint16_t step_ms;
  uint16_t accum_ms;
  uint8_t shade;
};

struct UpdateResult {
  UpdateResult(bool changed_value = false) : changed(changed_value) {}
  bool changed;
};

class State {
 public:
  void reset() {
    active_theme_ = special_day::Theme::none;
    mode_ = Mode::inactive;
    hourly_pending_ = false;
    hourly_defer_waiting_ = false;
    hourly_defer_timer_armed_ = false;
    has_last_minute_ = false;
    last_minute_ = 0U;
    has_last_hourly_key_ = false;
    last_hourly_key_ = 0U;
    mode_started_us_ = 0U;
    last_frame_us_ = 0U;
    hourly_defer_started_us_ = 0U;
    last_accent_us_ = 0U;
    last_snow_us_ = 0U;
    accent_tick_ = 0U;
    accent_sig_ = 0U;
    elapsed_us_ = 0U;
    scroll_step_ = 0;
    snow_initialized_ = false;
    prng_state_ = 0x6c8e9cf5U;
  }

  // Call on time-correction discontinuity / requalification jump so a jump
  // onto :00 cannot fire a spurious hourly holiday animation.
  void notifyDiscontinuity() {
    has_last_minute_ = false;
    hourly_pending_ = false;
    hourly_defer_waiting_ = false;
    hourly_defer_timer_armed_ = false;
  }

  // Independent presentation-layer trigger (dev console & future prod demo).
  bool triggerHourly(special_day::Theme theme, uint32_t now_us) {
    if (!special_day::isHolidayTheme(theme)) return false;
    const bool same_theme = active_theme_ == theme;
    active_theme_ = theme;
    if (theme == special_day::Theme::christmas && (!same_theme || !snow_initialized_)) {
      initSnow(now_us);
    }
    hourly_pending_ = false;
    hourly_defer_waiting_ = false;
    hourly_defer_timer_armed_ = false;
    startHourly(theme, now_us);
    return true;
  }

  UpdateResult update(bool time_valid, special_day::Theme theme,
                      uint8_t local_month, uint8_t local_day,
                      uint8_t local_hour, uint8_t local_minute,
                      bool primary_transition_busy, bool recenter_busy,
                      bool midnight_starfield_active, uint32_t now_us) {
    const bool holiday_active = time_valid && special_day::isHolidayTheme(theme);
    if (!holiday_active) {
      const bool was_active =
          active_theme_ != special_day::Theme::none || mode_ != Mode::inactive;
      if (was_active) {
        active_theme_ = special_day::Theme::none;
        mode_ = Mode::inactive;
        hourly_pending_ = false;
        hourly_defer_waiting_ = false;
        hourly_defer_timer_armed_ = false;
        snow_initialized_ = false;
      }
      if (!time_valid) {
        has_last_minute_ = false;
      } else {
        // Track minute even on ordinary days so 23:59 -> 00:00 entering a
        // holiday is recognized as a genuine top-of-hour rollover.
        last_minute_ = local_minute;
        has_last_minute_ = true;
      }
      return {was_active};
    }

    bool changed = false;
    if (active_theme_ != theme) {
      // Switching onto a holiday (or between distinct holidays). Notice that
      // consecutive Christmas days (Dec 24 -> 25 -> 26) all map to
      // Theme::christmas, so this branch is NOT entered across those midnights
      // and persistent snowfall continues uninterrupted.
      active_theme_ = theme;
      mode_ = Mode::persistent;
      hourly_pending_ = false;
      hourly_defer_waiting_ = false;
      hourly_defer_timer_armed_ = false;
      last_accent_us_ = now_us;
      accent_tick_ = 0U;
      accent_sig_ = computeAccentSignature(theme, 0U);
      if (theme == special_day::Theme::christmas) {
        initSnow(now_us);
      } else {
        snow_initialized_ = false;
      }
      changed = true;
    }

    const bool genuine_hour_rollover =
        has_last_minute_ && last_minute_ == 59U && local_minute == 0U;
    last_minute_ = local_minute;
    has_last_minute_ = true;

    if (genuine_hour_rollover) {
      const uint32_t key = makeHourKey(local_month, local_day, local_hour);
      if (!has_last_hourly_key_ || key != last_hourly_key_) {
        has_last_hourly_key_ = true;
        last_hourly_key_ = key;
        hourly_pending_ = true;
        hourly_defer_waiting_ = false;
        hourly_defer_timer_armed_ = false;
      }
    }

    // Primary time transitions always take full visual precedence.
    if (primary_transition_busy) {
      if (isHourlyMode(mode_)) {
        mode_ = Mode::persistent;
        changed = true;
      }
      if (hourly_pending_) {
        hourly_defer_waiting_ = true;
        hourly_defer_timer_armed_ = false;
      }
      return {changed};
    }

    // Launch pending hourly holiday animation after primary transition and
    // layout recenter complete (with 600 ms settle gap after a transition).
    if (hourly_pending_ && !isHourlyMode(mode_)) {
      if (recenter_busy) {
        hourly_defer_waiting_ = true;
        hourly_defer_timer_armed_ = false;
      } else if (hourly_defer_waiting_) {
        if (!hourly_defer_timer_armed_) {
          hourly_defer_started_us_ = now_us;
          hourly_defer_timer_armed_ = true;
        } else if (static_cast<uint32_t>(now_us - hourly_defer_started_us_) >=
                   kHourlyDeferHoldUs) {
          hourly_pending_ = false;
          hourly_defer_waiting_ = false;
          hourly_defer_timer_armed_ = false;
          startHourly(active_theme_, now_us);
          return {true};
        }
      } else {
        hourly_pending_ = false;
        hourly_defer_timer_armed_ = false;
        startHourly(active_theme_, now_us);
        return {true};
      }
    }

    if (isHourlyMode(mode_)) {
      return {advanceHourly(now_us) || changed};
    }

    // Advance persistent holiday animations without disrupting Midnight's
    // 00:00..00:04 starfield.
    if (active_theme_ == special_day::Theme::christmas) {
      if (advanceSnow(now_us) && !midnight_starfield_active) changed = true;
    }
    if (!midnight_starfield_active &&
        static_cast<uint32_t>(now_us - last_accent_us_) >=
            kAccentStepIntervalUs) {
      const uint32_t steps =
          static_cast<uint32_t>(now_us - last_accent_us_) /
          kAccentStepIntervalUs;
      last_accent_us_ += steps * kAccentStepIntervalUs;
      accent_tick_ += steps;
      const uint16_t sig = computeAccentSignature(active_theme_, accent_tick_);
      if (sig != accent_sig_) {
        accent_sig_ = sig;
        changed = true;
      }
    }
    return {changed};
  }

  // Render full persistent holiday frame (background/snow + side artwork +
  // holiday-colored time digits). Caller always applies informational overlays
  // afterwards.
  template <typename Pixels>
  void renderPersistent(Pixels& pixels, const ws2812_display::Rgb& background,
                        const char* current_text, int current_x) const {
    pixels.fill(background);
    renderPersistentDecorations(pixels, current_text, current_x);
    drawHolidayTimeText(pixels, active_theme_, current_text, current_x);
  }

  // Render only persistent holiday background/side artwork around already-drawn
  // clock digits (used when SixAM/SixPM 5-minute color tint owns digit paint).
  template <typename Pixels>
  void renderPersistentDecorations(Pixels& pixels, const char* current_text,
                                   int current_x) const {
    if (mode_ != Mode::persistent) return;
    const int width = compact_clock_font::textWidth(current_text);
    if (width <= 0) return;
    clock_dissolve::ClockMask mask;
    const bool has_mask =
        clock_dissolve::buildMask(mask, current_text, current_x);

    if (active_theme_ == special_day::Theme::independence_day) {
      drawJuly4Accents(pixels, current_x, width, has_mask, mask);
    } else if (active_theme_ == special_day::Theme::halloween) {
      drawHalloweenAccents(pixels, current_x, width, has_mask, mask);
    } else if (active_theme_ == special_day::Theme::christmas) {
      drawChristmasSnow(pixels, current_x, width, has_mask, mask);
      drawChristmasTreeIcon(pixels, current_x, has_mask, mask);
      drawChristmasSnowflakeIcon(pixels, current_x + width - 1, has_mask, mask);
    }
  }

  // Render active hourly holiday animation in foreground over the holiday time
  // glyphs (no negative-space glyph masking); informational overlays always
  // composite last.
  template <typename Pixels>
  void renderHourly(Pixels& pixels, const ws2812_display::Rgb& background,
                    const char* current_text, int current_x) const {
    pixels.fill(background);
    if (active_theme_ == special_day::Theme::independence_day) {
      renderFlag(pixels, current_text, current_x);
    } else if (active_theme_ == special_day::Theme::halloween) {
      renderPumpkin(pixels, current_text, current_x);
    } else if (active_theme_ == special_day::Theme::christmas) {
      renderChristmasScroll(pixels, current_text, current_x);
    }
  }

  bool active() const { return active_theme_ != special_day::Theme::none; }
  special_day::Theme activeTheme() const { return active_theme_; }
  Mode mode() const { return mode_; }
  bool persistentActive() const {
    return active_theme_ != special_day::Theme::none &&
           mode_ == Mode::persistent;
  }
  bool hourlyActive() const { return isHourlyMode(mode_); }
  bool hourlyPending() const { return hourly_pending_; }

  // Effect-owned perceptual dithering only during short-lived hourly holiday
  // animations; all-day persistent themes (including snowfall) stay non-dithered.
  bool ditherRequested() const { return isHourlyMode(mode_); }

  // Read-only snow inspection for host verification.
  const SnowFlake& snowFlake(uint8_t index) const {
    return snow_[index < kSnowCount ? index : 0U];
  }
  bool snowInitialized() const { return snow_initialized_; }

 private:
  static bool isHourlyMode(Mode m) {
    return m == Mode::flag_unfurl || m == Mode::flag_wave ||
           m == Mode::flag_dissolve || m == Mode::pumpkin_in ||
           m == Mode::pumpkin_hold || m == Mode::pumpkin_dissolve ||
           m == Mode::christmas_scroll;
  }

  static uint32_t makeHourKey(uint8_t month, uint8_t day, uint8_t hour) {
    return (static_cast<uint32_t>(month) << 10U) |
           (static_cast<uint32_t>(day) << 5U) | hour;
  }

  static ws2812_display::Rgb scaleRgb(ws2812_display::Rgb c, uint8_t num,
                                      uint8_t den) {
    return {static_cast<uint8_t>((static_cast<uint16_t>(c.red) * num) / den),
            static_cast<uint8_t>((static_cast<uint16_t>(c.green) * num) / den),
            static_cast<uint8_t>((static_cast<uint16_t>(c.blue) * num) / den)};
  }

  uint32_t nextRandom() {
    uint32_t x = prng_state_;
    x ^= x << 13U;
    x ^= x >> 17U;
    x ^= x << 5U;
    prng_state_ = x == 0U ? 0x6c8e9cf5U : x;
    return prng_state_;
  }

  // Per-character holiday clock color palette (brightness-2 readable).
  static ws2812_display::Rgb charColorForTheme(special_day::Theme theme,
                                               const char* text,
                                               uint8_t index) {
    const char ch = text[index];
    if (theme == special_day::Theme::independence_day) {
      if (ch == ':') return {255U, 255U, 235U};  // Crisp white colon
      // Hours before colon = red; minutes after colon = royal blue.
      bool after_colon = false;
      for (uint8_t i = 0U; i < index; ++i) {
        if (text[i] == ':') after_colon = true;
      }
      return after_colon ? ws2812_display::Rgb{40U, 120U, 255U}
                         : ws2812_display::Rgb{255U, 25U, 25U};
    }
    if (theme == special_day::Theme::halloween) {
      if (ch == ':') return {255U, 185U, 0U};  // Warm eerie amber colon
      bool after_colon = false;
      for (uint8_t i = 0U; i < index; ++i) {
        if (text[i] == ':') after_colon = true;
      }
      return after_colon ? ws2812_display::Rgb{200U, 0U, 255U}
                         : ws2812_display::Rgb{255U, 115U, 0U};
    }
    if (theme == special_day::Theme::christmas) {
      // Alternating candy-cane red/white with zero adjacent same-color chars:
      // 3-digit "H:MM" -> R W R W; 4-digit "HH:MM" -> W R W R W.
      uint8_t len = 0U;
      while (text[len] != '\0' && len < 6U) ++len;
      const bool four_digit = len >= 5U;
      const bool red = four_digit ? ((index & 1U) == 1U) : ((index & 1U) == 0U);
      return red ? ws2812_display::Rgb{255U, 25U, 25U}
                 : ws2812_display::Rgb{255U, 255U, 220U};
    }
    return {255U, 255U, 220U};
  }

  template <typename Pixels>
  static void drawHolidayTimeText(Pixels& pixels, special_day::Theme theme,
                                  const char* text, int x) {
    if (!text) return;
    int cursor = x;
    for (uint8_t i = 0U; text[i] != '\0' && i < 6U; ++i) {
      const compact_clock_font::Glyph* g = compact_clock_font::lookup(text[i]);
      if (!g) return;
      const ws2812_display::Rgb c = charColorForTheme(theme, text, i);
      compact_clock_font::drawGlyph(pixels, text[i], cursor, 0, c);
      cursor += g->width + compact_clock_font::default_spacing;
    }
  }

  static uint16_t computeAccentSignature(special_day::Theme theme,
                                         uint32_t tick) {
    if (theme == special_day::Theme::independence_day) {
      return static_cast<uint16_t>(((tick / 5U) & 3U) |
                                   ((((tick + 2U) / 7U) & 3U) << 4U));
    }
    if (theme == special_day::Theme::halloween) {
      static constexpr uint8_t kLeft[11] = {0, 1, 1, 2, 1, 0, 1, 2, 2, 1, 0};
      static constexpr uint8_t kRight[13] = {1, 0, 1, 2, 1, 1, 0, 0, 1, 2, 1, 1, 0};
      return static_cast<uint16_t>((kLeft[tick % 11U] << 4U) |
                                   kRight[tick % 13U]);
    }
    if (theme == special_day::Theme::christmas) {
      return static_cast<uint16_t>((tick / 4U) & 1U);
    }
    return 0U;
  }

  // ---- Persistent Independence Day side banners (2 px wide, adaptive) ----
  template <typename Pixels>
  void drawJuly4Accents(Pixels& pixels, int time_left, int width, bool has_mask,
                        const clock_dissolve::ClockMask& mask) const {
    const int time_right = time_left + width - 1;
    const int left_a = time_left >= 6 ? 2 : (time_left >= 4 ? 1 : 0);
    const int left_b = left_a + 1;
    const int right_b = time_right <= 24 ? 28 : (time_right <= 26 ? 29 : 30);
    const int right_a = right_b - 1;

    const uint8_t l_star = static_cast<uint8_t>((accent_tick_ / 5U) & 3U);
    const uint8_t r_star = static_cast<uint8_t>(((accent_tick_ + 2U) / 7U) & 3U);

    if (left_b + 1 < time_left) {
      drawPatrioticStrip(pixels, left_a, left_b, l_star, has_mask, mask);
    }
    if (right_a > time_right + 1 && right_b < 31) {
      drawPatrioticStrip(pixels, right_a, right_b, r_star, has_mask, mask);
    }
  }

  template <typename Pixels>
  static void drawPatrioticStrip(Pixels& pixels, int col_a, int col_b,
                                 uint8_t star_pos, bool has_mask,
                                 const clock_dissolve::ClockMask& mask) {
    const ws2812_display::Rgb blue{25U, 85U, 255U};
    const ws2812_display::Rgb star{255U, 255U, 240U};
    const ws2812_display::Rgb red{255U, 20U, 20U};
    const ws2812_display::Rgb white{165U, 165U, 160U};
    for (int y = 1; y <= 6; ++y) {
      ws2812_display::Rgb c_a = blue;
      ws2812_display::Rgb c_b = blue;
      if (y <= 2) {
        const uint8_t idx_a = static_cast<uint8_t>((y - 1) * 2);
        const uint8_t idx_b = static_cast<uint8_t>(idx_a + 1U);
        if (star_pos == idx_a) c_a = star;
        if (star_pos == idx_b) c_b = star;
      } else {
        c_a = (y & 1) ? red : white;
        c_b = c_a;
      }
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

  // ---- Persistent Halloween spooky side wisps (2 px wide, adaptive) ----
  template <typename Pixels>
  void drawHalloweenAccents(Pixels& pixels, int time_left, int width,
                            bool has_mask,
                            const clock_dissolve::ClockMask& mask) const {
    const int time_right = time_left + width - 1;
    const int left_a = time_left >= 6 ? 2 : (time_left >= 4 ? 1 : 0);
    const int left_b = left_a + 1;
    const int right_b = time_right <= 24 ? 28 : (time_right <= 26 ? 29 : 30);
    const int right_a = right_b - 1;

    static constexpr uint8_t kLeft[11] = {0, 1, 1, 2, 1, 0, 1, 2, 2, 1, 0};
    static constexpr uint8_t kRight[13] = {1, 0, 1, 2, 1, 1, 0, 0, 1, 2, 1, 1, 0};
    const uint8_t ls = kLeft[accent_tick_ % 11U];
    const uint8_t rs = kRight[accent_tick_ % 13U];

    if (left_b + 1 < time_left) {
      drawSpookyWisp(pixels, left_a, left_b, ls, true, has_mask, mask);
    }
    if (right_a > time_right + 1 && right_b < 31) {
      drawSpookyWisp(pixels, right_a, right_b, rs, false, has_mask, mask);
    }
  }

  template <typename Pixels>
  static void drawSpookyWisp(Pixels& pixels, int col_a, int col_b,
                             uint8_t state, bool left, bool has_mask,
                             const clock_dissolve::ClockMask& mask) {
    const ws2812_display::Rgb purple_dim{110U, 0U, 150U};
    const ws2812_display::Rgb purple_hi{195U, 0U, 255U};
    const ws2812_display::Rgb ember =
        state == 2U ? ws2812_display::Rgb{255U, 120U, 0U}
                    : ws2812_display::Rgb{170U, 75U, 0U};
    const int ember_x = ((state == 1U) == left) ? col_b : col_a;
    // Soft vertical eerie purple glow (y=2..5) with shifting orange ember.
    auto put = [&](int x, int y, ws2812_display::Rgb c) {
      if (has_mask &&
          mask.contains(static_cast<uint8_t>(x), static_cast<uint8_t>(y))) {
        return;
      }
      pixels.setLogical(x, y, c);
    };
    put(col_a, 2, state == 2U ? purple_hi : purple_dim);
    put(col_b, 2, state == 0U ? purple_dim : purple_hi);
    put(col_a, 4, purple_dim);
    put(col_b, 4, purple_dim);
    put(col_a, 5, purple_dim);
    put(col_b, 5, purple_dim);
    put(ember_x, 3, ember);
  }

  // ---- Persistent Christmas: cone evergreen tree + snowflake + snowfall ----
  static bool isTreeRegion(int x, int time_left) {
    if (time_left >= 6) return x >= 0 && x <= 4;
    if (time_left >= 4) return x >= 0 && x <= 2;
    return false;
  }

  static bool isSnowflakeRegion(int x, int time_right) {
    if (time_right <= 24) return x >= 26 && x <= 30;
    if (time_right <= 26) return x >= 28 && x <= 30;
    return false;
  }

  void initSnow(uint32_t now_us) {
    last_snow_us_ = now_us;
    snow_initialized_ = true;
    static constexpr int8_t kInitX[kSnowCount] = {5, 9, 13, 17, 21, 25, 29};
    static constexpr int8_t kInitY[kSnowCount] = {0, 4, 2, 6, 1, 5, 3};
    static constexpr uint16_t kSpeedMs[kSnowCount] = {
        420U, 640U, 490U, 740U, 390U, 580U, 690U};
    for (uint8_t i = 0U; i < kSnowCount; ++i) {
      snow_[i].x = kInitX[i];
      snow_[i].y = kInitY[i];
      snow_[i].step_ms = kSpeedMs[i];
      snow_[i].accum_ms = static_cast<uint16_t>((i * 110U) % kSpeedMs[i]);
      snow_[i].shade = static_cast<uint8_t>(i & 1U);
    }
  }

  bool advanceSnow(uint32_t now_us) {
    if (!snow_initialized_) {
      initSnow(now_us);
      return true;
    }
    const uint32_t dt_us = static_cast<uint32_t>(now_us - last_snow_us_);
    if (dt_us < kSnowTickUs) return false;
    const uint32_t ticks = dt_us / kSnowTickUs;
    last_snow_us_ += ticks * kSnowTickUs;
    const uint32_t dt_ms = ticks * (kSnowTickUs / 1000U);
    const uint16_t bounded_ms =
        dt_ms > 2000U ? 2000U : static_cast<uint16_t>(dt_ms);

    bool moved = false;
    for (uint8_t i = 0U; i < kSnowCount; ++i) {
      SnowFlake& f = snow_[i];
      uint32_t total = static_cast<uint32_t>(f.accum_ms) + bounded_ms;
      if (total >= f.step_ms) {
        const uint32_t rows = total / f.step_ms;
        f.accum_ms = static_cast<uint16_t>(total % f.step_ms);
        int next_y = static_cast<int>(f.y) + static_cast<int>(rows);
        if (next_y >= 7) {
          const uint32_t r = nextRandom();
          f.y = 0;
          f.x = static_cast<int8_t>(r % 31U);  // Columns 0..30 only (col 31 clear)
          f.step_ms = static_cast<uint16_t>(380U + ((r >> 8U) % 381U));
          f.shade = static_cast<uint8_t>((r >> 16U) & 1U);
        } else {
          f.y = static_cast<int8_t>(next_y);
        }
        moved = true;
      } else {
        f.accum_ms = static_cast<uint16_t>(total);
      }
    }
    return moved;
  }

  template <typename Pixels>
  void drawChristmasSnow(Pixels& pixels, int time_left, int width,
                         bool has_mask,
                         const clock_dissolve::ClockMask& mask) const {
    const int time_right = time_left + width - 1;
    for (uint8_t i = 0U; i < kSnowCount; ++i) {
      const SnowFlake& f = snow_[i];
      if (f.x < 0 || f.x >= 31 || f.y < 0 || f.y >= 7) continue;
      if (isTreeRegion(f.x, time_left) || isSnowflakeRegion(f.x, time_right)) {
        continue;
      }
      if (has_mask && mask.contains(static_cast<uint8_t>(f.x),
                                    static_cast<uint8_t>(f.y))) {
        continue;
      }
      const ws2812_display::Rgb c =
          f.shade == 0U ? ws2812_display::Rgb{130U, 155U, 210U}
                        : ws2812_display::Rgb{130U, 130U, 145U};
      pixels.setLogical(f.x, f.y, c);
    }
  }

  template <typename Pixels>
  void drawChristmasTreeIcon(Pixels& pixels, int time_left, bool has_mask,
                             const clock_dissolve::ClockMask& mask) const {
    const ws2812_display::Rgb star{255U, 200U, 0U};
    const ws2812_display::Rgb green{0U, 210U, 40U};
    const ws2812_display::Rgb trunk{150U, 80U, 0U};
    auto put = [&](int x, int y, ws2812_display::Rgb c) {
      if (x < 0 || x >= 31 || y < 0 || y >= 7) return;
      if (has_mask &&
          mask.contains(static_cast<uint8_t>(x), static_cast<uint8_t>(y))) {
        return;
      }
      pixels.setLogical(x, y, c);
    };
    if (time_left >= 6) {
      // 5-column full cone evergreen tree at x=0..4 (dark gap at x=5).
      put(2, 0, star);
      put(2, 1, green);
      for (int x = 1; x <= 3; ++x) {
        put(x, 2, green);
      }
      for (int x = 0; x <= 4; ++x) {
        put(x, 3, green);
        put(x, 4, green);
        put(x, 5, green);
      }
      put(2, 6, trunk);
    } else if (time_left >= 4) {
      // 3-column fuller compact cone evergreen tree at x=0..2 (dark gap at x=3).
      put(1, 0, star);
      put(1, 1, green);
      for (int x = 0; x <= 2; ++x) {
        put(x, 2, green);
        put(x, 3, green);
        put(x, 4, green);
        put(x, 5, green);
      }
      put(1, 6, trunk);
    }
  }

  template <typename Pixels>
  void drawChristmasSnowflakeIcon(Pixels& pixels, int time_right, bool has_mask,
                                  const clock_dissolve::ClockMask& mask) const {
    const bool twinkle = ((accent_tick_ / 4U) & 1U) == 0U;
    const ws2812_display::Rgb white{225U, 240U, 255U};
    const ws2812_display::Rgb icy{80U, 165U, 255U};
    const ws2812_display::Rgb core = twinkle ? white : icy;
    auto put = [&](int x, int y, ws2812_display::Rgb c) {
      if (x < 0 || x >= 31 || y < 0 || y >= 7) return;
      if (has_mask &&
          mask.contains(static_cast<uint8_t>(x), static_cast<uint8_t>(y))) {
        return;
      }
      pixels.setLogical(x, y, c);
    };
    if (time_right <= 24) {
      // 5x5 8-point snowflake centered at (28, 3) on x=26..30, y=1..5.
      put(28, 1, white);
      put(26, 1, icy);
      put(30, 1, icy);
      put(27, 2, icy);
      put(28, 2, white);
      put(29, 2, icy);
      put(26, 3, white);
      put(27, 3, white);
      put(28, 3, core);
      put(29, 3, white);
      put(30, 3, white);
      put(27, 4, icy);
      put(28, 4, white);
      put(29, 4, icy);
      put(28, 5, white);
      put(26, 5, icy);
      put(30, 5, icy);
    } else if (time_right <= 26) {
      // 3x5 crisp snowflake centered at (29, 3) on x=28..30, y=1..5.
      put(29, 1, white);
      put(28, 2, icy);
      put(29, 2, white);
      put(30, 2, icy);
      put(28, 3, white);
      put(29, 3, core);
      put(30, 3, white);
      put(28, 4, icy);
      put(29, 4, white);
      put(30, 4, icy);
      put(29, 5, white);
    }
  }

  // ---- Hourly July 4 Animated Waving American Flag (x=7..23, y=0..6) ----
  static bool isFlagPixel(int x, int y) {
    return x >= 7 && x <= 23 && y >= 0 && y <= 6;
  }

  static ws2812_display::Rgb flagPixelColor(int x, int y, uint8_t wave_phase) {
    if (!isFlagPixel(x, y)) return {0U, 0U, 0U};
    // Subtle sinusoidal cloth ripple (68%..100%) traveling left-to-right.
    static constexpr uint8_t kWave[8] = {255, 235, 200, 175, 195, 225, 250, 240};
    const uint8_t shade = kWave[(static_cast<uint8_t>(x) + 8U - (wave_phase & 7U)) & 7U];

    // Blue canton: x=7..13 (7 cols), y=0..3 (4 rows) with 3-2-3 stars.
    if (x <= 13 && y <= 3) {
      const bool is_star =
          ((y == 0 || y == 2) && (x == 8 || x == 10 || x == 12)) ||
          (y == 1 && (x == 9 || x == 11));
      if (is_star) {
        const bool bright = ((x + y + (wave_phase >> 1U)) & 3U) != 0U;
        return bright ? ws2812_display::Rgb{255U, 255U, 245U}
                      : ws2812_display::Rgb{180U, 195U, 255U};
      }
      return scaleRgb({20U, 70U, 255U}, shade, 255U);
    }
    // 7 alternating red/white stripes (y=0,2,4,6 red; y=1,3,5 white).
    const ws2812_display::Rgb base =
        (y & 1) == 0 ? ws2812_display::Rgb{255U, 25U, 25U}
                     : ws2812_display::Rgb{255U, 255U, 235U};
    return scaleRgb(base, shade, 255U);
  }

  template <typename Pixels>
  void renderFlag(Pixels& pixels, const char* text, int current_x) const {
    int max_x = 23;
    uint8_t dissolve_progress = 0U;
    if (mode_ == Mode::flag_unfurl) {
      const uint32_t cols =
          (elapsed_us_ * 17U) / (kFlagUnfurlUs > 0U ? kFlagUnfurlUs : 1U);
      max_x = 7 + static_cast<int>(cols >= 17U ? 16U : cols);
    } else if (mode_ == Mode::flag_dissolve) {
      const uint32_t p = elapsed_us_ / kDissolveBucketUs;
      dissolve_progress =
          p >= kDissolveBuckets ? kDissolveBuckets : static_cast<uint8_t>(p);
    }
    const uint8_t wave_phase = static_cast<uint8_t>(elapsed_us_ / 120000U);

    // Draw time underneath; waving flag paints on top without negative-space
    // glyph masking, temporarily obscuring overlapping time pixels.
    drawHolidayTimeText(pixels, special_day::Theme::independence_day, text,
                        current_x);
    for (int y = 0; y < 7; ++y) {
      for (int x = 7; x <= max_x; ++x) {
        if (mode_ == Mode::flag_dissolve &&
            clock_dissolve::bucketFor(static_cast<uint8_t>(x),
                                      static_cast<uint8_t>(y)) <
                dissolve_progress) {
          continue;
        }
        pixels.setLogical(x, y, flagPixelColor(x, y, wave_phase));
      }
    }
  }

  // ---- Hourly Halloween Solid Rounded Pumpkin Silhouette (x=10..20, y=0..7) ----
  // Uses all 8 rows with generous dark margins on x=0..9 and x=21..30.
  //   y=0:   small curved green stalk (x=15..16)
  //   y=1:   rounded top lobes (x=12..14, 16..18) + green stem socket (x=15)
  //   y=2:   upper curve (x=11..19, 9 cols)
  //   y=3..5: full rounded belly (x=10..20, 11 cols)
  //   y=6:   lower curve (x=11..19, 9 cols)
  //   y=7:   rounded base (x=12..18, 7 cols; calendar dot still composites last)
  static bool isPumpkinStem(int x, int y) {
    return (y == 0 && (x == 15 || x == 16)) || (y == 1 && x == 15);
  }

  static bool isPumpkinOrangeBody(int x, int y) {
    if (y == 1) return (x >= 12 && x <= 14) || (x >= 16 && x <= 18);
    if (y == 2 || y == 6) return x >= 11 && x <= 19;
    if (y >= 3 && y <= 5) return x >= 10 && x <= 20;
    if (y == 7) return x >= 12 && x <= 18;
    return false;
  }

  static ws2812_display::Rgb pumpkinPixelColor(int x, int y, uint8_t fade_num) {
    if (isPumpkinStem(x, y)) {
      return scaleRgb({35U, 200U, 35U}, fade_num, 255U);
    }
    if (isPumpkinOrangeBody(x, y)) {
      return scaleRgb({255U, 115U, 0U}, fade_num, 255U);
    }
    return {0U, 0U, 0U};
  }

  template <typename Pixels>
  void renderPumpkin(Pixels& pixels, const char* text, int current_x) const {
    uint8_t fade_num = 255U;
    uint8_t dissolve_progress = 0U;
    if (mode_ == Mode::pumpkin_in) {
      const uint32_t scaled =
          (elapsed_us_ * 255U) / (kPumpkinFadeInUs > 0U ? kPumpkinFadeInUs : 1U);
      fade_num = scaled > 255U ? 255U : static_cast<uint8_t>(scaled);
      if (fade_num < 40U) fade_num = 40U;
    } else if (mode_ == Mode::pumpkin_dissolve) {
      const uint32_t p = elapsed_us_ / kDissolveBucketUs;
      dissolve_progress =
          p >= kDissolveBuckets ? kDissolveBuckets : static_cast<uint8_t>(p);
    }

    // Draw time underneath; solid rounded pumpkin paints on top without
    // negative-space glyph masking, obscuring overlapping time pixels.
    drawHolidayTimeText(pixels, special_day::Theme::halloween, text, current_x);
    for (int y = 0; y < 8; ++y) {
      for (int x = 10; x <= 20; ++x) {
        if (mode_ == Mode::pumpkin_dissolve &&
            clock_dissolve::bucketFor(static_cast<uint8_t>(x),
                                      static_cast<uint8_t>(y)) <
                dissolve_progress) {
          continue;
        }
        const ws2812_display::Rgb c = pumpkinPixelColor(x, y, fade_num);
        if (c.red == 0U && c.green == 0U && c.blue == 0U) continue;
        pixels.setLogical(x, y, c);
      }
    }
  }

  // ---- Hourly Christmas Scrolling Parade (Trees + Colorful Round Bulbs) ----
  static ws2812_display::Rgb christmasParadePixel(int u, int y) {
    if (u < 0 || u >= kChristmasParadeWidth || y < 0 || y >= 7) {
      return {0U, 0U, 0U};
    }
    // 7 sprites, each 5 cols wide + 2 dark gap cols = 7 cols stride.
    const int sprite = u / 7;
    const int sx = u % 7;
    if (sx >= 5) return {0U, 0U, 0U};  // 2-col dark negative space between sprites

    // Sprites 0, 3, 5 = Green Christmas Trees; 1, 2, 4, 6 = Round Bulbs.
    if (sprite == 0 || sprite == 3 || sprite == 5) {
      if (y == 0) return sx == 2 ? ws2812_display::Rgb{255U, 210U, 25U}
                                 : ws2812_display::Rgb{0U, 0U, 0U};
      if (y == 1) return sx == 2 ? ws2812_display::Rgb{0U, 215U, 45U}
                                 : ws2812_display::Rgb{0U, 0U, 0U};
      if (y == 2 || y == 3) {
        if (sx < 1 || sx > 3) return {0U, 0U, 0U};
        if (y == 3 && sx == 2) {
          return sprite == 3 ? ws2812_display::Rgb{45U, 150U, 255U}
                             : ws2812_display::Rgb{255U, 30U, 30U};
        }
        return {0U, 215U, 45U};
      }
      if (y == 4 || y == 5) {
        if (y == 4 && sx == 3) return {255U, 205U, 20U};  // Gold ornament
        if (y == 5 && sx == 1) {
          return sprite == 5 ? ws2812_display::Rgb{255U, 255U, 240U}
                             : ws2812_display::Rgb{255U, 30U, 30U};
        }
        return {0U, 200U, 40U};
      }
      if (y == 6) return sx == 2 ? ws2812_display::Rgb{150U, 80U, 0U}
                                 : ws2812_display::Rgb{0U, 0U, 0U};
      return {0U, 0U, 0U};
    }

    // Colorful round Christmas bulbs (5x6 on y=1..5):
    //   y=1: gold/white cap at sx=2
    //   y=2,5: rounded top/bottom at sx=1..3
    //   y=3,4: full round body at sx=0..4
    if (y == 1) {
      return sx == 2 ? ws2812_display::Rgb{255U, 215U, 45U}
                     : ws2812_display::Rgb{0U, 0U, 0U};
    }
    if (y < 2 || y > 5) return {0U, 0U, 0U};
    if ((y == 2 || y == 5) && (sx < 1 || sx > 3)) return {0U, 0U, 0U};
    // Specular white shine on upper-right curve (y=2, sx=2).
    if (y == 2 && sx == 2) return {255U, 255U, 245U};
    if (sprite == 1) return {255U, 25U, 30U};    // Festive red bulb
    if (sprite == 2) return {40U, 130U, 255U};   // Royal blue bulb
    if (sprite == 4) return {255U, 195U, 25U};   // Warm gold bulb
    // Sprite 6: festive red & white candy-striped round ornament.
    return (y == 3) ? ws2812_display::Rgb{255U, 255U, 235U}
                    : ws2812_display::Rgb{255U, 25U, 30U};
  }

  template <typename Pixels>
  void renderChristmasScroll(Pixels& pixels, const char* text,
                             int current_x) const {
    // Draw Christmas time underneath; scrolling trees and ornaments paint on
    // top without negative-space glyph masking, obscuring overlapping digits.
    drawHolidayTimeText(pixels, special_day::Theme::christmas, text, current_x);
    const int origin_x = 31 - scroll_step_;
    for (int y = 0; y < 7; ++y) {
      for (int x = 0; x < 31; ++x) {
        const ws2812_display::Rgb c = christmasParadePixel(x - origin_x, y);
        if (c.red == 0U && c.green == 0U && c.blue == 0U) continue;
        pixels.setLogical(x, y, c);
      }
    }
  }

  void startHourly(special_day::Theme theme, uint32_t now_us) {
    mode_started_us_ = now_us;
    last_frame_us_ = now_us;
    elapsed_us_ = 0U;
    scroll_step_ = 0;
    if (theme == special_day::Theme::independence_day) {
      mode_ = Mode::flag_unfurl;
    } else if (theme == special_day::Theme::halloween) {
      mode_ = Mode::pumpkin_in;
    } else if (theme == special_day::Theme::christmas) {
      mode_ = Mode::christmas_scroll;
    } else {
      mode_ = Mode::persistent;
    }
  }

  bool advanceHourly(uint32_t now_us) {
    const uint32_t elapsed = static_cast<uint32_t>(now_us - mode_started_us_);
    if (mode_ == Mode::flag_unfurl) {
      if (elapsed >= kFlagUnfurlUs) {
        mode_ = Mode::flag_wave;
        mode_started_us_ = now_us;
        last_frame_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
      if (static_cast<uint32_t>(now_us - last_frame_us_) < kFlagFrameIntervalUs) {
        return false;
      }
      elapsed_us_ = elapsed;
      last_frame_us_ = now_us;
      return true;
    }
    if (mode_ == Mode::flag_wave) {
      if (elapsed >= kFlagWaveUs) {
        mode_ = Mode::flag_dissolve;
        mode_started_us_ = now_us;
        last_frame_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
      if (static_cast<uint32_t>(now_us - last_frame_us_) < kFlagFrameIntervalUs) {
        return false;
      }
      elapsed_us_ = elapsed;
      last_frame_us_ = now_us;
      return true;
    }
    if (mode_ == Mode::flag_dissolve) {
      if (elapsed >= kDissolveUs) {
        mode_ = Mode::persistent;
        last_accent_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
      if (static_cast<uint32_t>(now_us - last_frame_us_) < kFlagFrameIntervalUs) {
        return false;
      }
      elapsed_us_ = elapsed;
      last_frame_us_ = now_us;
      return true;
    }
    if (mode_ == Mode::pumpkin_in) {
      if (elapsed >= kPumpkinFadeInUs) {
        mode_ = Mode::pumpkin_hold;
        mode_started_us_ = now_us;
        last_frame_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
      if (static_cast<uint32_t>(now_us - last_frame_us_) <
          kPumpkinFrameIntervalUs) {
        return false;
      }
      elapsed_us_ = elapsed;
      last_frame_us_ = now_us;
      return true;
    }
    if (mode_ == Mode::pumpkin_hold) {
      if (elapsed >= kPumpkinHoldUs) {
        mode_ = Mode::pumpkin_dissolve;
        mode_started_us_ = now_us;
        last_frame_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
      if (static_cast<uint32_t>(now_us - last_frame_us_) <
          kPumpkinFrameIntervalUs) {
        return false;
      }
      elapsed_us_ = elapsed;
      last_frame_us_ = now_us;
      return true;
    }
    if (mode_ == Mode::pumpkin_dissolve) {
      if (elapsed >= kDissolveUs) {
        mode_ = Mode::persistent;
        last_accent_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
      if (static_cast<uint32_t>(now_us - last_frame_us_) <
          kPumpkinFrameIntervalUs) {
        return false;
      }
      elapsed_us_ = elapsed;
      last_frame_us_ = now_us;
      return true;
    }
    if (mode_ == Mode::christmas_scroll) {
      const uint32_t step = elapsed / kChristmasScrollStepUs;
      if (step >= static_cast<uint32_t>(kChristmasScrollSteps)) {
        mode_ = Mode::persistent;
        last_snow_us_ = now_us;
        last_accent_us_ = now_us;
        elapsed_us_ = 0U;
        return true;
      }
      if (static_cast<int>(step) == scroll_step_) return false;
      scroll_step_ = static_cast<int>(step);
      elapsed_us_ = elapsed;
      last_frame_us_ = now_us;
      return true;
    }
    return false;
  }

  SnowFlake snow_[kSnowCount]{};
  uint32_t mode_started_us_ = 0U;
  uint32_t last_frame_us_ = 0U;
  uint32_t hourly_defer_started_us_ = 0U;
  uint32_t last_accent_us_ = 0U;
  uint32_t last_snow_us_ = 0U;
  uint32_t accent_tick_ = 0U;
  uint32_t elapsed_us_ = 0U;
  uint32_t last_hourly_key_ = 0U;
  uint32_t prng_state_ = 0x6c8e9cf5U;
  int scroll_step_ = 0;
  uint16_t accent_sig_ = 0U;
  special_day::Theme active_theme_ = special_day::Theme::none;
  Mode mode_ = Mode::inactive;
  uint8_t last_minute_ = 0U;
  bool hourly_pending_ = false;
  bool hourly_defer_waiting_ = false;
  bool hourly_defer_timer_armed_ = false;
  bool has_last_minute_ = false;
  bool has_last_hourly_key_ = false;
  bool snow_initialized_ = false;
};

}  // namespace clock_holiday_theme
