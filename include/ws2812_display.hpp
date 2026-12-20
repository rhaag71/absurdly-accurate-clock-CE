#pragma once

#include <cstdint>
#include "clock_birthday_theme.hpp"
#include "clock_holiday_theme.hpp"
#include "clock_presentation_transition.hpp"
#include "presentation_state.hpp"
#include "special_day.hpp"
#include "ws2812_pixels.hpp"
#include "ws2812_wire_frame.hpp"
#include "ws2812_temporal_dither.hpp"
#include "ws2812_clock_color.hpp"
#include "display_transfer.hpp"
#include "informational_overlay.hpp"
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
#include "ws2812_test_pattern.hpp"
#else
#include "presentation_demo.hpp"
#endif

namespace ws2812_display {
// Selected driver owns GP8, PIO0 SM0, one DMA channel, and both its logical
// pixel buffer and immutable prepared wire stream. No DMA interrupt is used.
class Driver {
public:
    Driver() = default;
    void begin(const presentation::State& state);
    void service(const presentation::State& state);

private:
    Pixels pixels_;
    WireFrame wire_frame_;
    int dma_channel_ = -1;
    uint8_t pio_sm_ = 0;
    uint8_t program_offset_ = 0;
    BrightnessRefreshTracker brightness_refresh_;
    ClockColorRefreshTracker color_refresh_;
    display_appearance::TransferRefreshTracker transfer_refresh_;
    // Dither state exists only in the selected WS2812 driver, including
    // production builds. The production scheduler carries no telemetry.
    TemporalDither temporal_dither_;
    TemporalDitherMode active_dither_mode_ = TemporalDitherMode::off;
    bool effect_dither_requested_ = false;
#if !defined(AAC_BUILD_PROFILE_DEVELOPMENT)
    TemporalDitherRefreshSchedule effect_dither_schedule_;
    presentation_demo::Coordinator prod_demo_;
    uint32_t observed_prod_demo_generation_ = 0U;
#endif
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
    ProofModeRefreshTracker proof_mode_refresh_;
    TestPatternRefreshTracker test_pattern_refresh_;
    uint32_t observed_demo_generation_ = 0U;
    bool last_frame_was_pattern_ = false;
#endif
    informational_overlay::BreathingAnimator holdover_breather_;
    informational_overlay::BeaconAnimator holdover_beacon_;
    clock_presentation_transition::State clock_transition_;
    clock_birthday_theme::State birthday_theme_;
    clock_holiday_theme::State holiday_theme_;
    informational_overlay::Frame last_overlay_frame_;
    uint32_t last_holdover_redraw_us_ = 0;
    int64_t last_display_epoch_ = 0;
    informational_overlay::HoldoverIndication last_holdover_mode_ =
        informational_overlay::HoldoverIndication::off;
    bool overlay_frame_initialized_ = false;
    bool last_in_holdover_ = false;
    bool has_last_display_epoch_ = false;
    bool initialized_ = false;
    bool frame_dirty_ = true;

    void updateFrame(const presentation::State& state, bool force_refresh,
                     const informational_overlay::Frame& overlay);

};
}
