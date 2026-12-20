#include <cassert>

#include "ws2812_temporal_dither.hpp"

using namespace ws2812_display;

static_assert(sizeof(TemporalDither) == pixel_count * 6U + 2U,
              "production dither state remains fixed and bounded");
static_assert(sizeof(TemporalDitherRefreshSchedule) <= 12U,
              "production scheduling excludes development telemetry");
static_assert(resolveProductionEffectDitherMode(false) ==
                  TemporalDitherMode::off,
              "normal production presentation does not dither");
static_assert(resolveProductionEffectDitherMode(true) ==
                  TemporalDitherMode::perceptual,
              "production effects cannot select basic dithering");

int main() {
  assert(temporalDitherMode() == TemporalDitherMode::off);
  TemporalDitherRefreshSchedule schedule;
  assert(schedule.rateHz() == effect_temporal_dither_rate_hz);
  const uint32_t period = schedule.periodUs();
  assert(period == 9090U);

  // First interval becomes due at reset + 9090 us, stays pending until the
  // DMA launch clears it, then paces subsequent frames on the 110 Hz grid.
  schedule.reset(100U);
  assert(!schedule.due(100U + period - 1U));
  assert(schedule.due(100U + period));
  assert(schedule.due(100U + period + 50U));  // Still pending until launched.
  schedule.recordFrameStart();

  // After launch, completion of the 8.95 ms wire/latch lifecycle must not
  // trigger an early frame before the next 9,090 us grid point.
  assert(!schedule.due(100U + period + 1U));
  assert(!schedule.due(100U + period + 8950U));
  assert(!schedule.due(100U + 2U * period - 1U));
  assert(schedule.due(100U + 2U * period));
  schedule.recordFrameStart();

  // Multiple skipped intervals collapse into one current frame without burst
  // catch-up, preserving alignment to the original grid.
  assert(schedule.due(100U + 6U * period + 4000U));
  schedule.recordFrameStart();
  assert(!schedule.due(100U + 6U * period + 4001U));
  assert(!schedule.due(100U + 7U * period - 1U));
  assert(schedule.due(100U + 7U * period));

  // Additional intervals elapsing while a frame is still pending also collapse
  // without burst catch-up once the frame finally launches.
  assert(schedule.due(100U + 10U * period + 100U));
  schedule.recordFrameStart();
  assert(!schedule.due(100U + 10U * period + 101U));
  assert(!schedule.due(100U + 11U * period - 1U));
  assert(schedule.due(100U + 11U * period));
  schedule.recordFrameStart();

  // Unsigned 32-bit micros() rollover preserves exact 110 Hz pacing.
  const uint32_t near_wrap = UINT32_MAX - 1000U;
  schedule.reset(near_wrap);
  assert(!schedule.due(near_wrap + period - 1U));
  assert(schedule.due(near_wrap + period));
  schedule.recordFrameStart();
  assert(!schedule.due(near_wrap + 2U * period - 1U));
  assert(schedule.due(near_wrap + 2U * period));

  schedule.stop();
  assert(!schedule.due(1000000U));
}
