#pragma once

#include <cstdint>

#include "clock_birthday_theme.hpp"
#include "clock_holiday_theme.hpp"
#include "clock_midnight_effect.hpp"
#include "clock_noon_effect.hpp"
#include "clock_six_am_effect.hpp"
#include "clock_six_pm_effect.hpp"
#include "compact_clock_font.hpp"
#include "display_appearance.hpp"
#include "special_day.hpp"
#include "ws2812_pixels.hpp"

// Production presentation-only demonstration coordinator.
// Reuses the existing accepted daily-transition, birthday, and holiday engines
// inside an isolated coordinator so live event histories, hourly deduplication,
// authoritative UTC, GPS/PPS qualification, holdover, and informational
// overlays are never disturbed.
namespace presentation_demo {

enum class DemoId : uint8_t {
  none,
  six_am,
  noon,
  six_pm,
  midnight,
  birthday,
  july4,
  halloween,
  christmas,
  all,
};

inline const char* demoName(DemoId id) {
  switch (id) {
    case DemoId::six_am:
      return "6am";
    case DemoId::noon:
      return "noon";
    case DemoId::six_pm:
      return "6pm";
    case DemoId::midnight:
      return "midnight";
    case DemoId::birthday:
      return "birthday";
    case DemoId::july4:
      return "july4";
    case DemoId::halloween:
      return "halloween";
    case DemoId::christmas:
      return "christmas";
    case DemoId::all:
      return "all";
    case DemoId::none:
      return "none";
  }
  return "none";
}

// Bounded demonstration pacing constants (all wrap-safe uint32_t us).
constexpr uint32_t kTransitionIntroBeatUs = 600000U;
constexpr uint32_t kSixAmOutroHoldUs = 2500000U;
constexpr uint32_t kNoonOutroHoldUs = 1500000U;
constexpr uint32_t kSixPmOutroHoldUs = 2500000U;
constexpr uint32_t kMidnightStarfieldDemoUs = 8000000U;
constexpr uint32_t kHolidayIntroUs = 4000000U;
constexpr uint32_t kChristmasIntroUs = 5000000U;
constexpr uint32_t kBirthdayMidBreathUs = 1500000U;
constexpr uint32_t kHolidayOutroUs = 2000000U;
constexpr uint32_t kChristmasOutroUs = 2500000U;
constexpr uint32_t kAllSceneGapUs = 1000000U;

struct UpdateResult {
  UpdateResult(bool changed_value = false, bool finished_value = false)
      : changed(changed_value), finished(finished_value) {}
  bool changed;
  bool finished;
};

class Coordinator {
 public:
  void reset() {
    requested_ = DemoId::none;
    scene_ = DemoId::none;
    phase_ = Phase::idle;
    all_index_ = 0U;
    phase_started_us_ = 0U;
    six_am_.reset();
    noon_.reset();
    six_pm_.reset();
    midnight_.reset();
    birthday_.reset();
    holiday_.reset();
  }

  void start(DemoId id, uint32_t now_us) {
    reset();
    if (id == DemoId::none) return;
    requested_ = id;
    if (id == DemoId::all) {
      all_index_ = 0U;
      beginScene(allSequenceAt(0U), now_us);
    } else {
      beginScene(id, now_us);
    }
  }

  bool cancel() {
    if (!active()) return false;
    reset();
    return true;
  }

  bool active() const { return requested_ != DemoId::none; }
  bool inInterSceneGap() const { return phase_ == Phase::inter_scene_gap; }
  DemoId requestedDemo() const { return requested_; }
  DemoId activeScene() const { return scene_; }

  bool ditherRequested() const {
    if (!active() || phase_ == Phase::inter_scene_gap) return false;
    switch (scene_) {
      case DemoId::six_am:
        return phase_ == Phase::effect && six_am_.activeColorDitherRequested();
      case DemoId::noon:
        return phase_ == Phase::effect && noon_.ditherRequested();
      case DemoId::six_pm:
        return (phase_ == Phase::effect || phase_ == Phase::outro_hold) &&
               six_pm_.colorDitherRequested();
      case DemoId::midnight:
        return (phase_ == Phase::effect || phase_ == Phase::outro_hold) &&
               midnight_.ditherRequested();
      case DemoId::birthday:
        return birthday_.ditherRequested();
      case DemoId::july4:
      case DemoId::halloween:
      case DemoId::christmas:
        return holiday_.ditherRequested();
      default:
        return false;
    }
  }

  // Advance the active demonstration scene. live_text / live_x are used for
  // birthday/holiday scenes (falling back to "12:34" if the clock is currently
  // unsynced indoors during a demonstration).
  UpdateResult update(bool live_valid, const char* live_text, int live_x,
                      uint32_t now_us) {
    if (!active()) return {};

    const char* shown_text =
        (live_valid && live_text && live_text[0] != '\0') ? live_text : "12:34";
    const int shown_x =
        (live_valid && live_text && live_text[0] != '\0')
            ? live_x
            : centeredX("12:34");
    const bool live_text_changed =
        !sameText(last_live_text_, shown_text) || last_live_x_ != shown_x;
    if (live_text_changed) {
      copyText(last_live_text_, shown_text);
      last_live_x_ = shown_x;
    }

    const uint32_t elapsed = static_cast<uint32_t>(now_us - phase_started_us_);

    if (phase_ == Phase::inter_scene_gap) {
      if (elapsed >= kAllSceneGapUs) {
        ++all_index_;
        if (all_index_ >= kAllSequenceCount) {
          reset();
          return {true, true};
        }
        beginScene(allSequenceAt(all_index_), now_us);
        return {true, false};
      }
      return {live_text_changed, false};
    }

    switch (scene_) {
      case DemoId::six_am:
        return updateSixAm(now_us, elapsed);
      case DemoId::noon:
        return updateNoon(now_us, elapsed);
      case DemoId::six_pm:
        return updateSixPm(now_us, elapsed);
      case DemoId::midnight:
        return updateMidnight(now_us, elapsed);
      case DemoId::birthday:
        return updateBirthday(now_us, elapsed, live_text_changed);
      case DemoId::july4:
      case DemoId::halloween:
      case DemoId::christmas:
        return updateHoliday(now_us, elapsed, live_text_changed);
      default:
        reset();
        return {true, true};
    }
  }

  // Render the active demonstration frame. Caller applies informational
  // overlays LAST on every frame. Returns false if in inter-scene gap (caller
  // renders normal live presentation during the brief breath).
  template <typename Pixels>
  bool render(Pixels& pixels, const ws2812_display::Rgb& background,
              const ws2812_display::Rgb& normal_color, bool live_valid,
              const char* live_text, int live_x) const {
    if (!active() || phase_ == Phase::inter_scene_gap) return false;
    const char* shown_text =
        (live_valid && live_text && live_text[0] != '\0') ? live_text : "12:34";
    const int shown_x =
        (live_valid && live_text && live_text[0] != '\0')
            ? live_x
            : centeredX("12:34");

    switch (scene_) {
      case DemoId::six_am:
        if (phase_ == Phase::intro_beat) {
          pixels.fill(background);
          compact_clock_font::drawText(pixels, "5:59", centeredX("5:59"), 0,
                                       normal_color);
        } else if (phase_ == Phase::effect) {
          six_am_.render(pixels, background);
        } else {
          pixels.fill(background);
          compact_clock_font::drawText(pixels, "6:00", centeredX("6:00"), 0,
                                       six_am_.tintedColor(normal_color));
        }
        return true;

      case DemoId::noon:
        if (phase_ == Phase::intro_beat) {
          pixels.fill(background);
          compact_clock_font::drawText(pixels, "11:59", centeredX("11:59"), 0,
                                       normal_color);
        } else if (phase_ == Phase::effect) {
          noon_.render(pixels, background, normal_color);
        } else {
          pixels.fill(background);
          compact_clock_font::drawText(pixels, "12:00", centeredX("12:00"), 0,
                                       normal_color);
        }
        return true;

      case DemoId::six_pm:
        if (phase_ == Phase::intro_beat) {
          pixels.fill(background);
          compact_clock_font::drawText(pixels, "5:59", centeredX("5:59"), 0,
                                       normal_color);
        } else if (phase_ == Phase::effect) {
          six_pm_.render(pixels, background, normal_color);
        } else {
          pixels.fill(background);
          compact_clock_font::drawText(pixels, "6:00", centeredX("6:00"), 0,
                                       six_pm_.tintedColor(normal_color));
        }
        return true;

      case DemoId::midnight:
        if (phase_ == Phase::intro_beat) {
          pixels.fill(background);
          compact_clock_font::drawText(pixels, "11:59", centeredX("11:59"), 0,
                                       normal_color);
        } else if (phase_ == Phase::effect) {
          midnight_.renderPrimary(pixels, background, normal_color);
        } else {
          pixels.fill(background);
          midnight_.renderStarfield(pixels, "12:00", centeredX("12:00"));
          compact_clock_font::drawText(pixels, "12:00", centeredX("12:00"), 0,
                                       normal_color);
        }
        return true;

      case DemoId::birthday:
        if (birthday_.cakeActive()) {
          birthday_.renderCake(pixels, background, shown_text, shown_x,
                               normal_color);
        } else if (birthday_.balloonsActive()) {
          pixels.fill(background);
          birthday_.renderBalloons(pixels, shown_text, shown_x);
          compact_clock_font::drawText(pixels, shown_text, shown_x, 0,
                                       normal_color);
        } else {
          pixels.fill(background);
          compact_clock_font::drawText(pixels, shown_text, shown_x, 0,
                                       normal_color);
          birthday_.renderCandles(pixels, shown_text, shown_x);
        }
        return true;

      case DemoId::july4:
      case DemoId::halloween:
      case DemoId::christmas:
        if (holiday_.hourlyActive()) {
          holiday_.renderHourly(pixels, background, shown_text, shown_x);
        } else {
          holiday_.renderPersistent(pixels, background, shown_text, shown_x);
        }
        return true;

      default:
        return false;
    }
  }

 private:
  enum class Phase : uint8_t {
    idle,
    intro_beat,
    persistent_intro,
    effect,
    mid_breath,
    secondary_effect,
    outro_hold,
    inter_scene_gap,
  };

  static constexpr uint8_t kAllSequenceCount = 8U;

  static DemoId allSequenceAt(uint8_t index) {
    static const DemoId kSeq[kAllSequenceCount] = {
        DemoId::six_am,    DemoId::noon,     DemoId::six_pm,
        DemoId::midnight,  DemoId::birthday, DemoId::july4,
        DemoId::halloween, DemoId::christmas,
    };
    return index < kAllSequenceCount ? kSeq[index] : DemoId::none;
  }

  static int centeredX(const char* text) {
    const int width = compact_clock_font::textWidth(text);
    if (width < 0 || width > ws2812_display::logical_width) return 0;
    return (ws2812_display::logical_width - width) / 2;
  }

  static special_day::Theme holidayThemeFor(DemoId scene) {
    if (scene == DemoId::july4) return special_day::Theme::independence_day;
    if (scene == DemoId::halloween) return special_day::Theme::halloween;
    if (scene == DemoId::christmas) return special_day::Theme::christmas;
    return special_day::Theme::none;
  }

  static bool sameText(const char* a, const char* b) {
    for (uint8_t i = 0U; i < 6U; ++i) {
      if (a[i] != b[i]) return false;
      if (a[i] == '\0') return true;
    }
    return true;
  }

  static void copyText(char* dst, const char* src) {
    uint8_t i = 0U;
    for (; i < 5U && src[i] != '\0'; ++i) dst[i] = src[i];
    dst[i] = '\0';
  }

  void beginScene(DemoId scene, uint32_t now_us) {
    six_am_.reset();
    noon_.reset();
    six_pm_.reset();
    midnight_.reset();
    birthday_.reset();
    holiday_.reset();
    scene_ = scene;
    phase_started_us_ = now_us;

    if (scene == DemoId::six_am || scene == DemoId::noon ||
        scene == DemoId::six_pm || scene == DemoId::midnight) {
      phase_ = Phase::intro_beat;
    } else if (scene == DemoId::birthday) {
      phase_ = Phase::persistent_intro;
      birthday_.update(true, true, 2U, 28U, 12U, 34U, false, false, false,
                       now_us);
    } else {
      phase_ = Phase::persistent_intro;
      const special_day::Theme t = holidayThemeFor(scene);
      holiday_.update(true, t, 12U, 25U, 12U, 34U, false, false, false, now_us);
    }
  }

  UpdateResult completeScene(uint32_t now_us) {
    if (requested_ == DemoId::all && all_index_ + 1U < kAllSequenceCount) {
      six_am_.reset();
      noon_.reset();
      six_pm_.reset();
      midnight_.reset();
      birthday_.reset();
      holiday_.reset();
      phase_ = Phase::inter_scene_gap;
      phase_started_us_ = now_us;
      return {true, false};
    }
    reset();
    return {true, true};
  }

  UpdateResult updateSixAm(uint32_t now_us, uint32_t elapsed) {
    if (phase_ == Phase::intro_beat) {
      if (elapsed < kTransitionIntroBeatUs) return {};
      if (!six_am_.start("6:00", centeredX("6:00"), now_us)) {
        return completeScene(now_us);
      }
      phase_ = Phase::effect;
      phase_started_us_ = now_us;
      return {true, false};
    }
    if (phase_ == Phase::effect) {
      const auto adv = six_am_.update(now_us, 6U, 0U);
      if (adv.completed || !six_am_.primaryActive()) {
        phase_ = Phase::outro_hold;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {adv.changed, false};
    }
    if (elapsed >= kSixAmOutroHoldUs) return completeScene(now_us);
    return {};
  }

  UpdateResult updateNoon(uint32_t now_us, uint32_t elapsed) {
    if (phase_ == Phase::intro_beat) {
      if (elapsed < kTransitionIntroBeatUs) return {};
      if (!noon_.start("11:59", centeredX("11:59"), "12:00",
                       centeredX("12:00"), now_us)) {
        return completeScene(now_us);
      }
      phase_ = Phase::effect;
      phase_started_us_ = now_us;
      return {true, false};
    }
    if (phase_ == Phase::effect) {
      const auto adv = noon_.update(now_us);
      if (adv.completed || !noon_.active()) {
        phase_ = Phase::outro_hold;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {adv.changed, false};
    }
    if (elapsed >= kNoonOutroHoldUs) return completeScene(now_us);
    return {};
  }

  UpdateResult updateSixPm(uint32_t now_us, uint32_t elapsed) {
    if (phase_ == Phase::intro_beat) {
      if (elapsed < kTransitionIntroBeatUs) return {};
      if (!six_pm_.start("6:00", centeredX("6:00"), now_us)) {
        return completeScene(now_us);
      }
      phase_ = Phase::effect;
      phase_started_us_ = now_us;
      return {true, false};
    }
    if (phase_ == Phase::effect) {
      const auto adv = six_pm_.update(now_us, 18U, 0U);
      if (adv.completed || !six_pm_.primaryActive()) {
        phase_ = Phase::outro_hold;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {adv.changed, false};
    }
    if (elapsed >= kSixPmOutroHoldUs) return completeScene(now_us);
    return {};
  }

  UpdateResult updateMidnight(uint32_t now_us, uint32_t elapsed) {
    if (phase_ == Phase::intro_beat) {
      if (elapsed < kTransitionIntroBeatUs) return {};
      if (!midnight_.start("11:59", centeredX("11:59"), "12:00",
                           centeredX("12:00"), now_us)) {
        return completeScene(now_us);
      }
      phase_ = Phase::effect;
      phase_started_us_ = now_us;
      return {true, false};
    }
    if (phase_ == Phase::effect) {
      const auto adv = midnight_.updatePrimary(now_us);
      if (adv.completed || !midnight_.primaryActive()) {
        phase_ = Phase::outro_hold;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {adv.changed, false};
    }
    if (elapsed >= kMidnightStarfieldDemoUs) return completeScene(now_us);
    const auto star = midnight_.updateStarfield(now_us, 0U, 0U, "12:00",
                                                centeredX("12:00"));
    return {star.changed, false};
  }

  UpdateResult updateBirthday(uint32_t now_us, uint32_t elapsed,
                              bool live_text_changed) {
    const auto u = birthday_.update(true, true, 2U, 28U, 12U, 34U, false, false,
                                    false, now_us);
    bool changed = u.changed || live_text_changed;
    if (phase_ == Phase::persistent_intro) {
      if (elapsed >= kHolidayIntroUs) {
        birthday_.triggerCake(now_us);
        phase_ = Phase::effect;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {changed, false};
    }
    if (phase_ == Phase::effect) {
      if (!birthday_.cakeActive()) {
        phase_ = Phase::mid_breath;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {changed, false};
    }
    if (phase_ == Phase::mid_breath) {
      if (elapsed >= kBirthdayMidBreathUs) {
        birthday_.triggerBalloons(now_us, 12U, 12U);
        phase_ = Phase::secondary_effect;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {changed, false};
    }
    if (phase_ == Phase::secondary_effect) {
      if (!birthday_.balloonsActive()) {
        phase_ = Phase::outro_hold;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {changed, false};
    }
    if (elapsed >= kHolidayOutroUs) return completeScene(now_us);
    return {changed, false};
  }

  UpdateResult updateHoliday(uint32_t now_us, uint32_t elapsed,
                             bool live_text_changed) {
    const special_day::Theme t = holidayThemeFor(scene_);
    const auto u = holiday_.update(true, t, 12U, 25U, 12U, 34U, false, false,
                                   false, now_us);
    bool changed = u.changed || live_text_changed;
    const uint32_t intro_us =
        scene_ == DemoId::christmas ? kChristmasIntroUs : kHolidayIntroUs;
    const uint32_t outro_us =
        scene_ == DemoId::christmas ? kChristmasOutroUs : kHolidayOutroUs;

    if (phase_ == Phase::persistent_intro) {
      if (elapsed >= intro_us) {
        holiday_.triggerHourly(t, now_us);
        phase_ = Phase::effect;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {changed, false};
    }
    if (phase_ == Phase::effect) {
      if (!holiday_.hourlyActive()) {
        phase_ = Phase::outro_hold;
        phase_started_us_ = now_us;
        return {true, false};
      }
      return {changed, false};
    }
    if (elapsed >= outro_us) return completeScene(now_us);
    return {changed, false};
  }

  clock_six_am_effect::State six_am_{};
  clock_noon_effect::State noon_{};
  clock_six_pm_effect::State six_pm_{};
  clock_midnight_effect::State midnight_{};
  clock_birthday_theme::State birthday_{};
  clock_holiday_theme::State holiday_{};
  uint32_t phase_started_us_ = 0U;
  int last_live_x_ = 0;
  char last_live_text_[6]{};
  DemoId requested_ = DemoId::none;
  DemoId scene_ = DemoId::none;
  Phase phase_ = Phase::idle;
  uint8_t all_index_ = 0U;
};

#if defined(AAC_BUILD_PROFILE_PRODUCTION) && defined(AAC_DISPLAY_WS2812)
// Production WS2812 console-to-driver presentation demo request channel.
struct ControlChannel {
  DemoId pending_request = DemoId::none;
  DemoId observed_requested = DemoId::none;
  DemoId observed_scene = DemoId::none;
  uint32_t generation = 0U;
  bool pending_cancel = false;
  bool observed_active = false;
};

inline ControlChannel& controlChannel() {
  static ControlChannel ch;
  return ch;
}

inline void requestDemo(DemoId id) {
  auto& ch = controlChannel();
  ch.pending_request = id;
  ch.pending_cancel = false;
  ++ch.generation;
}

inline void requestStop() {
  auto& ch = controlChannel();
  ch.pending_request = DemoId::none;
  ch.pending_cancel = true;
  ++ch.generation;
}

inline uint32_t controlGeneration() { return controlChannel().generation; }

inline bool consumeControl(DemoId& start_id, bool& stop_requested) {
  auto& ch = controlChannel();
  start_id = ch.pending_request;
  stop_requested = ch.pending_cancel;
  ch.pending_request = DemoId::none;
  ch.pending_cancel = false;
  return start_id != DemoId::none || stop_requested;
}

inline void publishStatus(bool active, DemoId requested, DemoId scene) {
  auto& ch = controlChannel();
  ch.observed_active = active;
  ch.observed_requested = requested;
  ch.observed_scene = scene;
}

inline bool isDemoActive() { return controlChannel().observed_active; }
inline DemoId currentRequestedDemo() {
  return controlChannel().observed_requested;
}
inline DemoId currentActiveScene() { return controlChannel().observed_scene; }
#endif

}  // namespace presentation_demo
