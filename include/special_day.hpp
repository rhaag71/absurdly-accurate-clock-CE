#pragma once

#include <cstddef>
#include <cstdint>

#include "display_time.hpp"
#include "presentation_state.hpp"

// Lightweight, display-independent calendar resolver for annual recurring
// special days. Selection always uses the displayed local civil calendar date,
// never UTC, and never mutates authoritative timekeeping.
namespace special_day {

enum class Theme : uint8_t {
  none,
  birthday,
  independence_day,
  halloween,
  christmas,
};

enum class Occasion : uint8_t {
  none,
  birthday_mardell,     // February 28
  birthday_easter_egg,  // April 22 (secret birthday Easter egg)
  independence_day,     // July 4
  birthday_dad,         // September 8
  halloween,            // October 31
  christmas,            // December 24-26 inclusive
};

struct AnnualEntry {
  uint8_t month;
  uint8_t day;
  Occasion occasion;
  Theme theme;
};

// Annual special-day catalog (local civil calendar).
// Feb 28, Apr 22 (Easter egg), and Sep 8 share Theme::birthday.
// Dec 24-26 inclusive activate Theme::christmas continuously across midnights.
constexpr AnnualEntry kAnnualCalendar[] = {
    {2U, 28U, Occasion::birthday_mardell, Theme::birthday},
    {4U, 22U, Occasion::birthday_easter_egg, Theme::birthday},
    {7U, 4U, Occasion::independence_day, Theme::independence_day},
    {9U, 8U, Occasion::birthday_dad, Theme::birthday},
    {10U, 31U, Occasion::halloween, Theme::halloween},
    {12U, 24U, Occasion::christmas, Theme::christmas},
    {12U, 25U, Occasion::christmas, Theme::christmas},
    {12U, 26U, Occasion::christmas, Theme::christmas},
};
constexpr std::size_t kAnnualCalendarCount =
    sizeof(kAnnualCalendar) / sizeof(kAnnualCalendar[0]);

inline Occasion resolveOccasion(uint8_t local_month, uint8_t local_day) {
  for (std::size_t i = 0U; i < kAnnualCalendarCount; ++i) {
    if (kAnnualCalendar[i].month == local_month &&
        kAnnualCalendar[i].day == local_day) {
      return kAnnualCalendar[i].occasion;
    }
  }
  return Occasion::none;
}

inline Theme resolveTheme(uint8_t local_month, uint8_t local_day) {
  for (std::size_t i = 0U; i < kAnnualCalendarCount; ++i) {
    if (kAnnualCalendar[i].month == local_month &&
        kAnnualCalendar[i].day == local_day) {
      return kAnnualCalendar[i].theme;
    }
  }
  return Theme::none;
}

inline Theme resolveTheme(const presentation::State& state) {
  if (!state.clock.hasTime()) return Theme::none;
  const presentation::DisplayTime local =
      presentation::convertUtcForDisplay(state.clock.displayUtc(), state.zone);
  return resolveTheme(local.civil.month, local.civil.day);
}

inline bool isHolidayTheme(Theme theme) {
  return theme == Theme::independence_day || theme == Theme::halloween ||
         theme == Theme::christmas;
}

inline const char* themeName(Theme theme) {
  switch (theme) {
    case Theme::birthday:
      return "birthday";
    case Theme::independence_day:
      return "july4";
    case Theme::halloween:
      return "halloween";
    case Theme::christmas:
      return "christmas";
    case Theme::none:
      return "none";
  }
  return "none";
}

// Presentation-layer override controls for bench/demo exercising without
// altering authoritative UTC or simulated receiver time.
enum class DemoMode : uint8_t {
  live,
  off,
  birthday,
  independence_day,
  halloween,
  christmas,
};
enum class DemoTrigger : uint8_t {
  none,
  birthday_cake,
  birthday_balloons,
  july4_flag,
  halloween_pumpkin,
  christmas_scroll,
};

inline const char* demoModeName(DemoMode mode) {
  switch (mode) {
    case DemoMode::live:
      return "live";
    case DemoMode::off:
      return "off";
    case DemoMode::birthday:
      return "birthday";
    case DemoMode::independence_day:
      return "july4";
    case DemoMode::halloween:
      return "halloween";
    case DemoMode::christmas:
      return "christmas";
  }
  return "live";
}

inline Theme effectiveTheme(Theme live_theme, DemoMode mode) {
  switch (mode) {
    case DemoMode::birthday:
      return Theme::birthday;
    case DemoMode::independence_day:
      return Theme::independence_day;
    case DemoMode::halloween:
      return Theme::halloween;
    case DemoMode::christmas:
      return Theme::christmas;
    case DemoMode::off:
      return Theme::none;
    case DemoMode::live:
      return live_theme;
  }
  return live_theme;
}

#if defined(AAC_BUILD_PROFILE_DEVELOPMENT) && defined(AAC_DISPLAY_WS2812)
struct DemoControlState {
  DemoMode mode = DemoMode::live;
  DemoTrigger pending_trigger = DemoTrigger::none;
  uint32_t generation = 0U;
};

inline DemoControlState& demoStorage() {
  static DemoControlState state;
  return state;
}

inline DemoMode demoMode() { return demoStorage().mode; }
inline uint32_t demoGeneration() { return demoStorage().generation; }

inline void setDemoMode(DemoMode mode) {
  auto& s = demoStorage();
  if (s.mode == mode && s.pending_trigger == DemoTrigger::none) return;
  s.mode = mode;
  s.pending_trigger = DemoTrigger::none;
  ++s.generation;
}

inline void requestDemoTrigger(DemoTrigger trigger) {
  auto& s = demoStorage();
  if (trigger == DemoTrigger::birthday_cake ||
      trigger == DemoTrigger::birthday_balloons) {
    s.mode = DemoMode::birthday;
  } else if (trigger == DemoTrigger::july4_flag) {
    s.mode = DemoMode::independence_day;
  } else if (trigger == DemoTrigger::halloween_pumpkin) {
    s.mode = DemoMode::halloween;
  } else if (trigger == DemoTrigger::christmas_scroll) {
    s.mode = DemoMode::christmas;
  }
  s.pending_trigger = trigger;
  ++s.generation;
}

inline DemoTrigger consumeDemoTrigger() {
  auto& s = demoStorage();
  const DemoTrigger t = s.pending_trigger;
  s.pending_trigger = DemoTrigger::none;
  return t;
}
#else
inline DemoMode demoMode() { return DemoMode::live; }
inline uint32_t demoGeneration() { return 0U; }
inline void setDemoMode(DemoMode) {}
inline void requestDemoTrigger(DemoTrigger) {}
inline DemoTrigger consumeDemoTrigger() { return DemoTrigger::none; }
#endif

}  // namespace special_day
