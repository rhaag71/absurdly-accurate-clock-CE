#pragma once

#include <cstdint>

#include "clock_dissolve.hpp"
#include "display_appearance.hpp"

namespace clock_midnight_effect {

// Initial Midnight choreography timings (experimental; subject to owner
// physical tuning on the assembled 8x32 panel).
constexpr uint32_t kCollapseUs = 750000U;
constexpr uint16_t kCollapseStaggerMaxMs = 150U;
constexpr uint32_t kCollapseFrameIntervalUs = 25000U;
// Intentional blackout window specified as 1,000-1,500 ms.
constexpr uint32_t kBlackoutUs = 1250000U;
// First sweep scans RIGHT->LEFT without leaving permanent paint.
constexpr uint32_t kScanLeftColumnIntervalUs = 45000U;
// Hold at the visual LEFT edge specified as 300-500 ms.
constexpr uint32_t kLeftHoldUs = 400000U;
// Second sweep moves LEFT->RIGHT painting permanent normal warm white.
constexpr uint32_t kRevealRightColumnIntervalUs = 70000U;

// Restrained background starfield runs from 00:00 through 00:04 and is fully
// removed at 00:05. Design target is roughly 3-7 faint active stars at a time.
constexpr uint8_t kStarfieldEndMinute = 5U;
constexpr uint8_t kStarSlotCount = 7U;
constexpr uint32_t kStarfieldFrameIntervalUs = 50000U;
constexpr uint32_t kStarfieldMaxStepUs = 250000U;
constexpr uint32_t kStarVisibleMinUs = 4500000U;
constexpr uint32_t kStarVisibleRangeUs = 3500000U;  // 4.5..8.0 s breathe.
constexpr uint32_t kStarDarkMinUs = 1500000U;
constexpr uint32_t kStarDarkRangeUs = 2000000U;     // 1.5..3.5 s dark rest.

constexpr uint8_t kMaximumCollapsePixels = 64U;

// Experimental scan-beam tint (cool moonlight) for the non-permanent R->L
// scanner and left hold; permanent reveal paints normal warm white.
constexpr ws2812_display::Rgb kScanColor{160U, 200U, 255U};

// Request effect-owned perceptual dithering during active starfield breathing
// so sub-code faint stars breathe smoothly at brightness 2; released at 00:05.
constexpr bool kStarfieldRequestsDither = true;

enum class Phase : uint8_t {
  idle,
  collapse,
  blackout,
  scan_left,
  left_hold,
  reveal_right,
};

struct AdvanceResult {
  AdvanceResult(bool changed_value = false, bool completed_value = false)
      : changed(changed_value), completed(completed_value) {}
  bool changed;
  bool completed;
};

struct CollapsePixel {
  uint8_t start_x;
  uint8_t start_y;
  uint8_t stagger_ms;
};

static_assert(sizeof(CollapsePixel) == 3U,
              "Midnight collapse pixel records must remain compact");

struct StarSlot {
  uint8_t x;
  uint8_t y;
  uint8_t peak_scale;
  uint8_t tint_index;
  uint8_t flags;  // bit 0: active (visible); bit 1: subtle mid-peak pulse
  uint32_t elapsed_us;
  uint32_t duration_us;
};

// Bounded Midnight choreography and restrained 00:00-00:04 background
// starfield. Owns only glyph-transition and starfield presentation state;
// authoritative time, formatting, and persistent overlays stay independent.
class State {
 public:
  bool start(const char* old_text, int old_x, const char* new_text,
             int final_x, uint32_t now_us) {
    reset();
    clock_dissolve::ClockMask old_mask;
    if (!clock_dissolve::buildMask(old_mask, old_text, old_x) ||
        !clock_dissolve::buildMask(final_mask_, new_text, final_x)) {
      reset();
      return false;
    }

    int old_left = ws2812_display::logical_width;
    int old_right = -1;
    int old_top = ws2812_display::logical_height;
    int old_bottom = -1;
    collapse_count_ = 0U;
    for (uint8_t y = 0U; y < ws2812_display::logical_height; ++y) {
      for (uint8_t x = 0U; x < ws2812_display::logical_width; ++x) {
        if (!old_mask.contains(x, y)) continue;
        if (collapse_count_ >= kMaximumCollapsePixels) {
          reset();
          return false;
        }
        if (x < old_left) old_left = x;
        if (x > old_right) old_right = x;
        if (y < old_top) old_top = y;
        if (y > old_bottom) old_bottom = y;
        CollapsePixel& pixel = collapse_pixels_[collapse_count_++];
        pixel.start_x = x;
        pixel.start_y = y;
        pixel.stagger_ms = 0U;
      }
    }

    left_x_ = ws2812_display::logical_width;
    right_x_ = -1;
    for (uint8_t y = 0U; y < ws2812_display::logical_height; ++y) {
      for (uint8_t x = 0U; x < ws2812_display::logical_width; ++x) {
        if (!final_mask_.contains(x, y)) continue;
        if (x < left_x_) left_x_ = x;
        if (x > right_x_) right_x_ = x;
      }
    }
    if (collapse_count_ == 0U || right_x_ < left_x_) {
      reset();
      return false;
    }

    collapse_center_x_ = static_cast<int8_t>((old_left + old_right) / 2);
    collapse_center_y_ = static_cast<int8_t>((old_top + old_bottom) / 2);
    for (uint8_t i = 0U; i < collapse_count_; ++i) {
      CollapsePixel& pixel = collapse_pixels_[i];
      // Deterministic slight stagger biased so outer pixels pull inward
      // calmly without looking like a rigid box shrink.
      const int dx = static_cast<int>(pixel.start_x) - collapse_center_x_;
      const int dy = static_cast<int>(pixel.start_y) - collapse_center_y_;
      const uint8_t dist = static_cast<uint8_t>(
          (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy));
      const uint8_t hash = coordinateHash(pixel.start_x, pixel.start_y);
      const uint16_t raw_stagger = static_cast<uint16_t>(
          (hash % 96U) + (dist < 14U ? (14U - dist) * 4U : 0U));
      pixel.stagger_ms = static_cast<uint8_t>(
          raw_stagger > kCollapseStaggerMaxMs ? kCollapseStaggerMaxMs
                                              : raw_stagger);
    }

    phase_ = Phase::collapse;
    phase_started_us_ = now_us;
    last_frame_us_ = now_us;
    collapse_elapsed_us_ = 0U;
    sweep_x_ = right_x_;
    return true;
  }

  void reset() {
    final_mask_.clear();
    collapse_count_ = 0U;
    collapse_center_x_ = 0;
    collapse_center_y_ = 0;
    left_x_ = 0;
    right_x_ = -1;
    sweep_x_ = 0;
    phase_ = Phase::idle;
    phase_started_us_ = 0U;
    last_frame_us_ = 0U;
    collapse_elapsed_us_ = 0U;
    clearStarfield();
  }

  AdvanceResult updatePrimary(uint32_t now_us) {
    switch (phase_) {
      case Phase::idle:
        return {};
      case Phase::collapse: {
        const uint32_t elapsed =
            static_cast<uint32_t>(now_us - phase_started_us_);
        if (elapsed >= kCollapseUs) {
          collapse_elapsed_us_ = kCollapseUs;
          return enter(Phase::blackout, now_us);
        }
        if (static_cast<uint32_t>(now_us - last_frame_us_) <
            kCollapseFrameIntervalUs) {
          return {};
        }
        collapse_elapsed_us_ = elapsed;
        last_frame_us_ = now_us;
        return {true, false};
      }
      case Phase::blackout:
        if (static_cast<uint32_t>(now_us - phase_started_us_) < kBlackoutUs) {
          return {};
        }
        sweep_x_ = right_x_;
        return enter(Phase::scan_left, now_us);
      case Phase::scan_left:
        if (static_cast<uint32_t>(now_us - last_frame_us_) <
            kScanLeftColumnIntervalUs) {
          return {};
        }
        last_frame_us_ = now_us;
        if (sweep_x_ > left_x_) {
          --sweep_x_;
          if (sweep_x_ == left_x_) {
            return enter(Phase::left_hold, now_us);
          }
          return {true, false};
        }
        return enter(Phase::left_hold, now_us);
      case Phase::left_hold:
        if (static_cast<uint32_t>(now_us - phase_started_us_) < kLeftHoldUs) {
          return {};
        }
        sweep_x_ = left_x_;
        return enter(Phase::reveal_right, now_us);
      case Phase::reveal_right:
        if (static_cast<uint32_t>(now_us - last_frame_us_) <
            kRevealRightColumnIntervalUs) {
          return {};
        }
        last_frame_us_ = now_us;
        if (sweep_x_ < right_x_) {
          ++sweep_x_;
          return {true, false};
        }
        // Final column painted in warm white: settle and start starfield.
        phase_ = Phase::idle;
        startStarfield(now_us, final_mask_);
        return {true, true};
    }
    return {};
  }

  AdvanceResult updateStarfield(uint32_t now_us, uint8_t civil_hour,
                                uint8_t civil_minute, const char* current_text,
                                int current_x) {
    if (!starfield_active_) return {};
    if (civil_hour != 0U || civil_minute >= kStarfieldEndMinute) {
      clearStarfield();
      return {true, false};
    }
    if (civil_minute != starfield_minute_) {
      if (civil_minute != static_cast<uint8_t>(starfield_minute_ + 1U)) {
        // Time discontinuity cancels the after-effect immediately.
        clearStarfield();
        return {true, false};
      }
      starfield_minute_ = civil_minute;
    }

    const uint32_t raw_dt = static_cast<uint32_t>(now_us - last_starfield_us_);
    if (raw_dt < kStarfieldFrameIntervalUs) return {};
    last_starfield_us_ = now_us;
    const uint32_t dt =
        raw_dt > kStarfieldMaxStepUs ? kStarfieldMaxStepUs : raw_dt;

    clock_dissolve::ClockMask active_mask;
    if (!clock_dissolve::buildMask(active_mask, current_text, current_x)) {
      active_mask = final_mask_;
    }

    for (uint8_t i = 0U; i < kStarSlotCount; ++i) {
      StarSlot& star = stars_[i];
      star.elapsed_us += dt;
      if (star.elapsed_us >= star.duration_us) {
        if ((star.flags & kStarActiveFlag) != 0U) {
          // Completed gentle breathe: enter dark rest before replacing.
          star.flags = 0U;
          star.elapsed_us = 0U;
          star.duration_us =
              kStarDarkMinUs + (nextRandom() % (kStarDarkRangeUs + 1U));
        } else {
          spawnStar(i, active_mask);
        }
      }
    }
    return {true, false};
  }

  template <typename Pixels>
  void renderPrimary(Pixels& pixels, const ws2812_display::Rgb& background,
                     const ws2812_display::Rgb& normal_color) const {
    pixels.fill(background);
    switch (phase_) {
      case Phase::idle:
      case Phase::blackout:
        return;
      case Phase::collapse:
        renderCollapse(pixels, normal_color);
        return;
      case Phase::scan_left:
      case Phase::left_hold:
        paintColumn(pixels, sweep_x_, kScanColor);
        return;
      case Phase::reveal_right:
        for (uint8_t y = 0U; y < ws2812_display::logical_height; ++y) {
          for (uint8_t x = 0U; x < ws2812_display::logical_width; ++x) {
            if (!final_mask_.contains(x, y)) continue;
            if (static_cast<int>(x) <= sweep_x_) {
              pixels.setLogical(x, y, normal_color);
            }
          }
        }
        return;
    }
  }

  template <typename Pixels>
  void renderStarfield(Pixels& pixels, const char* current_text,
                       int current_x) const {
    if (!starfield_active_) return;
    clock_dissolve::ClockMask active_mask;
    const bool has_mask =
        clock_dissolve::buildMask(active_mask, current_text, current_x);
    for (uint8_t i = 0U; i < kStarSlotCount; ++i) {
      const StarSlot& star = stars_[i];
      if ((star.flags & kStarActiveFlag) == 0U) continue;
      if (isReservedOverlayPixel(star.x, star.y)) continue;
      if (has_mask && active_mask.contains(star.x, star.y)) continue;
      const ws2812_display::Rgb color = starColor(star);
      if (color.red == 0U && color.green == 0U && color.blue == 0U) continue;
      pixels.setLogical(star.x, star.y, color);
    }
  }

  bool primaryActive() const { return phase_ != Phase::idle; }
  bool starfieldActive() const { return starfield_active_; }
  uint8_t starfieldMinute() const {
    return starfield_active_ ? starfield_minute_ : 0U;
  }
  Phase phase() const { return phase_; }
  int leftX() const { return left_x_; }
  int rightX() const { return right_x_; }
  int sweepX() const { return sweep_x_; }
  uint8_t collapseCount() const { return collapse_count_; }
  int collapseCenterX() const { return collapse_center_x_; }
  int collapseCenterY() const { return collapse_center_y_; }
  const clock_dissolve::ClockMask& finalMask() const { return final_mask_; }

  uint8_t visibleStarCount() const {
    if (!starfield_active_) return 0U;
    uint8_t count = 0U;
    for (uint8_t i = 0U; i < kStarSlotCount; ++i) {
      if ((stars_[i].flags & kStarActiveFlag) != 0U) ++count;
    }
    return count;
  }

  bool ditherRequested() const {
    if (phase_ == Phase::collapse || phase_ == Phase::scan_left ||
        phase_ == Phase::left_hold || phase_ == Phase::reveal_right) {
      return true;
    }
    return phase_ == Phase::idle && starfield_active_ &&
           kStarfieldRequestsDither;
  }

 private:
  static constexpr uint8_t kStarActiveFlag = 0x01U;
  static constexpr uint8_t kStarPulseFlag = 0x02U;

  static bool isReservedOverlayPixel(uint8_t x, uint8_t y) {
    // Row 7 is reserved for the calendar strip; (31,3) and (31,4) for status.
    return y >= 7U || (x == 31U && (y == 3U || y == 4U));
  }

  static uint8_t coordinateHash(uint8_t x, uint8_t y) {
    uint16_t value =
        static_cast<uint16_t>(x * 41U + y * 23U + x * y * 13U + 17U);
    value ^= static_cast<uint16_t>(value >> 5U);
    return static_cast<uint8_t>(value & 0xffU);
  }

  static uint8_t scaleByte(uint8_t value, uint8_t scale) {
    return static_cast<uint8_t>(
        (static_cast<uint16_t>(value) * scale + 127U) / 255U);
  }

  static ws2812_display::Rgb starTint(uint8_t index) {
    switch (index % 3U) {
      case 0U:
        return {180U, 200U, 255U};  // Cool faint starlight
      case 1U:
        return {210U, 215U, 225U};  // Neutral faint silver
      default:
        return {220U, 205U, 175U};  // Subtle faint warm star
    }
  }

  // Smooth triangular-squared breathe envelope (0..255) over star duration,
  // with an optional subtle mid-peak dip/pulse on selected stars.
  static uint8_t starEnvelope(const StarSlot& star) {
    if ((star.flags & kStarActiveFlag) == 0U || star.duration_us == 0U) {
      return 0U;
    }
    const uint32_t clamped =
        star.elapsed_us >= star.duration_us ? star.duration_us : star.elapsed_us;
    const uint32_t half = star.duration_us / 2U;
    if (half == 0U) return 0U;
    const uint32_t dist =
        clamped <= half ? clamped : (star.duration_us - clamped);
    uint16_t linear = static_cast<uint16_t>((dist * 255U) / half);
    if (linear > 255U) linear = 255U;
    // Ease-in/out shaping (quadratic) keeps fade entry/exit gentle.
    uint16_t shaped = static_cast<uint16_t>((linear * linear + 127U) / 255U);
    if ((star.flags & kStarPulseFlag) != 0U && linear > 215U && linear < 245U) {
      shaped = static_cast<uint16_t>((shaped * 215U) / 255U);
    }
    return static_cast<uint8_t>(shaped);
  }

  static ws2812_display::Rgb starColor(const StarSlot& star) {
    const uint8_t env = starEnvelope(star);
    if (env == 0U) return {0U, 0U, 0U};
    const uint8_t level = scaleByte(star.peak_scale, env);
    if (level == 0U) return {0U, 0U, 0U};
    const ws2812_display::Rgb base = starTint(star.tint_index);
    return {scaleByte(base.red, level), scaleByte(base.green, level),
            scaleByte(base.blue, level)};
  }

  uint32_t nextRandom() {
    uint32_t x = prng_state_;
    x ^= x << 13U;
    x ^= x >> 17U;
    x ^= x << 5U;
    prng_state_ = x == 0U ? 0x6d2b79f5U : x;
    return prng_state_;
  }

  void clearStarfield() {
    starfield_active_ = false;
    starfield_minute_ = 0U;
    last_starfield_us_ = 0U;
    for (uint8_t i = 0U; i < kStarSlotCount; ++i) {
      stars_[i] = {};
    }
  }

  void startStarfield(uint32_t now_us, const clock_dissolve::ClockMask& mask) {
    clearStarfield();
    starfield_active_ = true;
    starfield_minute_ = 0U;
    last_starfield_us_ = now_us;
    prng_state_ = 0x243f6a88U;
    // Start 4 stars staggered across their fade-in and 3 stars resting briefly
    // so 3-7 stars emerge naturally without synchronized appearance.
    for (uint8_t i = 0U; i < kStarSlotCount; ++i) {
      if (i < 4U) {
        spawnStar(i, mask);
        // Gentle staggered rise so stars don't pop on simultaneously.
        stars_[i].elapsed_us = static_cast<uint32_t>(i) * 350000U;
      } else {
        stars_[i].flags = 0U;
        stars_[i].elapsed_us = 0U;
        stars_[i].duration_us =
            600000U + static_cast<uint32_t>(i - 4U) * 1100000U +
            (nextRandom() % 600000U);
      }
    }
  }

  bool tooCloseToOtherStar(uint8_t self_index, uint8_t x, uint8_t y) const {
    for (uint8_t i = 0U; i < kStarSlotCount; ++i) {
      if (i == self_index || (stars_[i].flags & kStarActiveFlag) == 0U) continue;
      const int dx = static_cast<int>(x) - static_cast<int>(stars_[i].x);
      const int dy = static_cast<int>(y) - static_cast<int>(stars_[i].y);
      const int dist = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
      if (dist <= 2) return true;
    }
    return false;
  }

  void spawnStar(uint8_t slot_index, const clock_dissolve::ClockMask& mask) {
    StarSlot& star = stars_[slot_index];
    bool placed = false;
    uint8_t chosen_x = 0U;
    uint8_t chosen_y = 0U;
    for (uint8_t attempt = 0U; attempt < 24U; ++attempt) {
      const uint32_t r = nextRandom();
      const uint8_t cx = static_cast<uint8_t>(r % ws2812_display::logical_width);
      const uint8_t cy = static_cast<uint8_t>((r >> 8U) % 7U);
      if (isReservedOverlayPixel(cx, cy)) continue;
      if (mask.contains(cx, cy)) continue;
      if (attempt < 16U && tooCloseToOtherStar(slot_index, cx, cy)) continue;
      chosen_x = cx;
      chosen_y = cy;
      placed = true;
      break;
    }
    if (!placed) {
      // Bounded fallback: rest briefly and try again next cycle.
      star.flags = 0U;
      star.elapsed_us = 0U;
      star.duration_us = kStarDarkMinUs;
      return;
    }
    const uint32_t r = nextRandom();
    star.x = chosen_x;
    star.y = chosen_y;
    // Faint peak scale (60..118 / 255) keeps stars clearly subordinate to
    // the warm-white clock glyphs (255, 255, 220).
    star.peak_scale = static_cast<uint8_t>(60U + (r % 59U));
    star.tint_index = static_cast<uint8_t>((r >> 8U) % 3U);
    star.flags = kStarActiveFlag | (((r >> 12U) & 0x03U) == 0U ? kStarPulseFlag : 0U);
    star.elapsed_us = 0U;
    star.duration_us =
        kStarVisibleMinUs + (nextRandom() % (kStarVisibleRangeUs + 1U));
  }

  AdvanceResult enter(Phase next, uint32_t now_us) {
    phase_ = next;
    phase_started_us_ = now_us;
    last_frame_us_ = now_us;
    return {true, false};
  }

  template <typename Pixels>
  void paintColumn(Pixels& pixels, int x,
                   const ws2812_display::Rgb& color) const {
    if (x < 0 || x >= ws2812_display::logical_width) return;
    for (uint8_t y = 0U; y < ws2812_display::logical_height; ++y) {
      if (final_mask_.contains(static_cast<uint8_t>(x), y)) {
        pixels.setLogical(x, y, color);
      }
    }
  }

  template <typename Pixels>
  void renderCollapse(Pixels& pixels,
                      const ws2812_display::Rgb& normal_color) const {
    for (uint8_t i = 0U; i < collapse_count_; ++i) {
      const CollapsePixel& pixel = collapse_pixels_[i];
      const uint32_t delay_us = static_cast<uint32_t>(pixel.stagger_ms) * 1000U;
      const uint32_t leg_us =
          kCollapseUs > delay_us ? kCollapseUs - delay_us : 1U;
      const uint32_t local =
          collapse_elapsed_us_ <= delay_us ? 0U : collapse_elapsed_us_ - delay_us;
      const uint8_t progress = static_cast<uint8_t>(
          local >= leg_us ? 255U : (local * 255U) / leg_us);
      if (progress >= 255U) continue;  // Quietly disappeared into center.

      const int dx = static_cast<int>(collapse_center_x_) -
                     static_cast<int>(pixel.start_x);
      const int dy = static_cast<int>(collapse_center_y_) -
                     static_cast<int>(pixel.start_y);
      const int x = static_cast<int>(pixel.start_x) +
                    (dx * static_cast<int>(progress) + (dx >= 0 ? 127 : -127)) /
                        255;
      const int y = static_cast<int>(pixel.start_y) +
                    (dy * static_cast<int>(progress) + (dy >= 0 ? 127 : -127)) /
                        255;

      // Hold readable brightness early, then dim quietly to dark at arrival.
      const uint8_t fade = progress < 110U
                               ? 255U
                               : static_cast<uint8_t>(
                                     ((255U - progress) * 255U) / 145U);
      if (fade == 0U) continue;
      pixels.setLogical(x, y, {scaleByte(normal_color.red, fade),
                               scaleByte(normal_color.green, fade),
                               scaleByte(normal_color.blue, fade)});
    }
  }

  clock_dissolve::ClockMask final_mask_{};
  CollapsePixel collapse_pixels_[kMaximumCollapsePixels]{};
  StarSlot stars_[kStarSlotCount]{};
  uint32_t phase_started_us_ = 0U;
  uint32_t last_frame_us_ = 0U;
  uint32_t collapse_elapsed_us_ = 0U;
  uint32_t last_starfield_us_ = 0U;
  uint32_t prng_state_ = 0x243f6a88U;
  Phase phase_ = Phase::idle;
  int8_t collapse_center_x_ = 0;
  int8_t collapse_center_y_ = 0;
  int8_t left_x_ = 0;
  int8_t right_x_ = -1;
  int8_t sweep_x_ = 0;
  uint8_t collapse_count_ = 0U;
  uint8_t starfield_minute_ = 0U;
  bool starfield_active_ = false;
};

}  // namespace clock_midnight_effect
