#pragma once

#include <cstddef>
#include <cstdint>
#include "display_time.hpp"

// Compile-time product and presentation choices. Profile selection is
// independent from compile-time output selection (see display_selection.hpp).
#if defined(AAC_BUILD_PROFILE_PRODUCTION) && defined(AAC_BUILD_PROFILE_DEVELOPMENT)
#error "Select exactly one AAC-CE build profile"
#elif defined(AAC_BUILD_PROFILE_PRODUCTION)
#define AAC_CE_SELECTED_PROFILE_PRODUCTION 1
#elif defined(AAC_BUILD_PROFILE_DEVELOPMENT)
#define AAC_CE_SELECTED_PROFILE_DEVELOPMENT 1
#else
#error "Select AAC_BUILD_PROFILE_PRODUCTION or AAC_BUILD_PROFILE_DEVELOPMENT"
#endif

namespace ce_config {
constexpr const char* firmware_version = "AAC-CE 1.0.0";
enum class BuildProfile : uint8_t { production, development };
enum class HourFormat : uint8_t { twelve_hour, twenty_four_hour };
enum class DstRule : uint8_t { none, contemporary_us };
enum class Theme : uint8_t { default_theme };

#if defined(AAC_CE_SELECTED_PROFILE_PRODUCTION)
constexpr BuildProfile build_profile = BuildProfile::production;
#else
constexpr BuildProfile build_profile = BuildProfile::development;
#endif

constexpr unsigned long gps_baud = 9600;

struct CalendarDate {
    uint8_t month;
    uint8_t day;
};
struct CalendarDates {
    const CalendarDate* values;
    size_t count;
};

// Annual recurring birthday dates (local civil calendar): Feb 28, Apr 22
// (Easter egg), and Sep 8.
constexpr CalendarDate birthday_list[] = {
    {2, 28},
    {4, 22},
    {9, 8},
};
constexpr CalendarDates birthdays = {
    birthday_list, sizeof(birthday_list) / sizeof(birthday_list[0])};

// Annual recurring holiday dates (local civil calendar): Jul 4, Oct 31, and
// Dec 24-26 inclusive.
constexpr CalendarDate holiday_list[] = {
    {7, 4},
    {10, 31},
    {12, 24},
    {12, 25},
    {12, 26},
};
constexpr CalendarDates holidays = {
    holiday_list, sizeof(holiday_list) / sizeof(holiday_list[0])};

struct AppearanceDefaults {
    Theme theme;
    bool brightness_limit_configured;
    uint8_t brightness_limit_percent;
    bool current_limit_configured;
    uint16_t current_limit_ma;
};

// Limits remain unset until the display hardware and power budget are measured.
constexpr AppearanceDefaults appearance = {Theme::default_theme, false, 0, false, 0};

struct ProfileSettings {
    presentation::DisplayZone civil_timezone;
    DstRule dst_rule;
    HourFormat hour_format;
    CalendarDates birthdays;
    CalendarDates holidays;
    AppearanceDefaults appearance;
};

#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
struct SimulatedGpsPpsDefaults {
    bool enabled;
    int64_t initial_utc_seconds;
    uint32_t pps_period_us;
    uint32_t rmc_start_after_pps_us;
    uint32_t maximum_event_lateness_us;
};
constexpr SimulatedGpsPpsDefaults simulated_gps_pps = {
    true, 1767225600LL, 1000000, 200000, 20000,
};
constexpr ProfileSettings production_settings = {
    presentation::DisplayZone::eastern, DstRule::contemporary_us,
    HourFormat::twenty_four_hour, birthdays, holidays, appearance,
};
constexpr ProfileSettings development_settings = {
    presentation::DisplayZone::utc, DstRule::contemporary_us,
    HourFormat::twenty_four_hour, birthdays, holidays, appearance,
};
constexpr ProfileSettings active_settings = development_settings;
constexpr bool development_profile_allows_simulated_input = true;
constexpr bool simulated_input_implemented = true;
#else
constexpr ProfileSettings production_settings = {
    presentation::DisplayZone::eastern, DstRule::contemporary_us,
    HourFormat::twenty_four_hour, birthdays, holidays, appearance,
};
constexpr ProfileSettings active_settings = production_settings;
constexpr bool development_profile_allows_simulated_input = false;
constexpr bool simulated_input_implemented = false;
#endif
constexpr presentation::DisplayZone civil_timezone = active_settings.civil_timezone;
constexpr DstRule dst_rule = active_settings.dst_rule;
constexpr HourFormat hour_format = active_settings.hour_format;
}

#undef AAC_CE_SELECTED_PROFILE_PRODUCTION
#undef AAC_CE_SELECTED_PROFILE_DEVELOPMENT
