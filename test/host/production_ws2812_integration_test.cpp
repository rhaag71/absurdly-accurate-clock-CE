#include <cassert>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include "ce_config.hpp"
#include "clock_state.hpp"
#include "clock_text_renderer.hpp"
#include "display_transfer.hpp"
#include "gps_input_source.hpp"
#include "informational_overlay.hpp"
#include "nmea_gga.hpp"
#include "nmea_rmc.hpp"
#include "presentation_state.hpp"
#include "ws2812_temporal_dither.hpp"

#if !defined(AAC_BUILD_PROFILE_PRODUCTION) || !defined(AAC_DISPLAY_WS2812)
#error "This regression test must compile with production profile and WS2812"
#endif

static_assert(std::is_same<gps_input::Selected, gps_input::RealSource>::value,
              "Production WS2812 must use RealSource");
static_assert(ce_config::civil_timezone == presentation::DisplayZone::eastern,
              "Production WS2812 must default to U.S. Eastern");
static_assert(ce_config::dst_rule == ce_config::DstRule::contemporary_us,
              "Production WS2812 must use automatic contemporary U.S. DST");

namespace {
void appendChecksum(const char* body, char* out, size_t capacity) {
    uint8_t sum = 0;
    for (const char* p = body; *p; ++p) sum ^= static_cast<uint8_t>(*p);
    const int n = std::snprintf(out, capacity, "$%s*%02X\r\n", body, sum);
    assert(n > 0 && static_cast<size_t>(n) < capacity);
}

void feedSentence(const char* sentence, uint32_t start_us, uint32_t end_us,
                  const clock_model::Pulse& pulse, nmea::RmcParser& rmc,
                  nmea::GgaParser& gga, clock_model::Timebase& timebase) {
    clock_model::Reception reception;
    const size_t length = std::strlen(sentence);
    for (size_t i = 0; i < length; ++i) {
        const uint32_t at_us = (i + 1 == length || sentence[i] == '\r' ||
                                sentence[i] == '\n') ? end_us : start_us;
        if (sentence[i] == '$') {
            reception.sequence = pulse.sequence;
            reception.start_us = start_us;
            reception.usable = pulse.seen;
        }
        nmea::Utc utc;
        char status = '?';
        const auto rmc_res = rmc.receive(sentence[i], utc, status);
        timebase.receive(rmc_res, utc, status, reception, at_us);
        uint8_t sats = 0;
        const auto gga_res = gga.receive(sentence[i], sats);
        timebase.satelliteStatus().receive(gga_res, sats, at_us);
    }
}

nmea::Utc makeUtc(uint16_t year, uint8_t month, uint8_t day,
                  uint8_t hour, uint8_t minute, uint8_t second) {
    nmea::Utc utc;
    utc.year = year;
    utc.month = month;
    utc.day = day;
    utc.hour = hour;
    utc.minute = minute;
    utc.second = second;
    utc.fractional = false;
    return utc;
}

clock_model::Pulse makePulse(uint32_t sequence, uint32_t at_us, bool seen) {
    clock_model::Pulse pulse;
    pulse.sequence = sequence;
    pulse.at_us = at_us;
    pulse.seen = seen;
    return pulse;
}

void feedUtcCycle(const nmea::Utc& utc, const char* gga_talker,
                  uint8_t satellites_used, uint32_t pps_us, uint32_t seq,
                  nmea::RmcParser& rmc, nmea::GgaParser& gga,
                  clock_model::Timebase& timebase, clock_model::Pulse& pulse) {
    pulse = makePulse(seq, pps_us, true);
    timebase.poll(pulse, pps_us);
    timebase.satelliteStatus().poll(pps_us);

    char body[96];
    char sentence[112];
    std::snprintf(body, sizeof(body),
                  "GPRMC,%02u%02u%02u.00,A,,,,,,,%02u%02u%02u",
                  utc.hour, utc.minute, utc.second, utc.day, utc.month,
                  static_cast<unsigned>(utc.year % 100));
    appendChecksum(body, sentence, sizeof(sentence));
    feedSentence(sentence, pps_us + 80000U, pps_us + 140000U, pulse,
                 rmc, gga, timebase);

    std::snprintf(body, sizeof(body),
                  "%s,%02u%02u%02u.00,0000.0000,N,00000.0000,E,1,%02u,0.99,0.0,M,0.0,M,,",
                  gga_talker, utc.hour, utc.minute, utc.second,
                  static_cast<unsigned>(satellites_used));
    appendChecksum(body, sentence, sizeof(sentence));
    feedSentence(sentence, pps_us + 200000U, pps_us + 280000U, pulse,
                 rmc, gga, timebase);
}

presentation::State snapshot(const clock_model::Timebase& timebase,
                             const clock_model::Pulse& pulse,
                             uint32_t now_us) {
    presentation::State state;
    state.clock = timebase.state();
    state.pulse = pulse;
    state.now_us = now_us;
    state.zone = ce_config::civil_timezone;
    return state;
}
}  // namespace

int main() {
    // Production disables development proof overrides, transfer curves, and
    // console dithering.
    assert(display_appearance::transferMode() == display_appearance::TransferMode::off);
    assert(ws2812_display::temporalDitherMode() ==
           ws2812_display::TemporalDitherMode::off);
    informational_overlay::setHealthProof(informational_overlay::HealthProof::good);
    informational_overlay::setHoldoverProof(informational_overlay::HoldoverProof::on);
    informational_overlay::setLevelProof(5);
    informational_overlay::setDayProof(15);
    const auto proof = informational_overlay::proofOverrides();
    assert(proof.health == informational_overlay::HealthProof::live);
    assert(proof.holdover == informational_overlay::HoldoverProof::live);
    assert(proof.level == -1);
    assert(proof.day == 0);
    assert(!informational_overlay::holdoverActive(false, proof));

    clock_model::Timebase timebase;
    nmea::RmcParser rmc;
    nmea::GgaParser gga;
    clock_model::Pulse pulse;
    char text[6] = {};

    // Cold boot: invalid UTC, blank time, red health, no day marker, holdover off.
    auto shown = snapshot(timebase, pulse, 500000U);
    assert(!clock_text_renderer::formatHHMM(shown, text));
    auto overlay = informational_overlay::makeFrame(shown, false, 0, proof);
    assert(!overlay.has_day);
    assert(overlay.health_state == informational_overlay::Health::red);
    assert(!overlay.holdover);

    // Qualify on 2026-12-20 03:30:00 UTC (EST = 2026-12-19 10:30 PM).
    // Two coherent RMC labels after cadence + 3rd PPS commit lock.
    uint32_t t_us = 1000000U;
    pulse = makePulse(1U, t_us, true);
    timebase.poll(pulse, t_us);  // First pulse establishes reference edge.

    t_us += 1000000U;
    feedUtcCycle(makeUtc(2026, 12, 20, 3, 29, 58), "GPGGA", 9U, t_us, 2U,
                 rmc, gga, timebase, pulse);
    assert(!timebase.state().utc_valid);

    t_us += 1000000U;
    feedUtcCycle(makeUtc(2026, 12, 20, 3, 29, 59), "GPGGA", 9U, t_us, 3U,
                 rmc, gga, timebase, pulse);
    assert(!timebase.state().utc_valid);

    t_us += 1000000U;
    pulse = makePulse(4U, t_us, true);
    timebase.poll(pulse, t_us);  // Commits 2026-12-20 03:30:00 UTC.
    timebase.satelliteStatus().poll(t_us);
    assert(timebase.state().utc_valid);
    assert(timebase.state().pps_locked);
    assert(timebase.state().utc.day == 20 && timebase.state().utc.hour == 3 &&
           timebase.state().utc.minute == 30 && timebase.state().utc.second == 0);

    shown = snapshot(timebase, pulse, t_us);
    assert(clock_text_renderer::formatHHMM(shown, text));
    assert(std::strcmp(text, "10:30") == 0);
    overlay = informational_overlay::makeFrame(shown, false, 0, proof);
    // Local Eastern day is Dec 19 even though authoritative UTC is Dec 20.
    assert(overlay.has_day && overlay.day == 19U);
    assert(overlay.health_state == informational_overlay::Health::green);
    assert(!overlay.holdover);

    // 4 satellites used -> amber; 3 satellites -> red; $GNGGA 6 sats -> green.
    feedUtcCycle(makeUtc(2026, 12, 20, 3, 30, 0), "GPGGA", 4U, t_us, 4U,
                 rmc, gga, timebase, pulse);
    overlay = informational_overlay::makeFrame(snapshot(timebase, pulse, t_us + 300000U),
                                               false, 0, proof);
    assert(overlay.health_state == informational_overlay::Health::amber);

    t_us += 1000000U;
    feedUtcCycle(makeUtc(2026, 12, 20, 3, 30, 1), "GPGGA", 3U, t_us, 5U,
                 rmc, gga, timebase, pulse);
    overlay = informational_overlay::makeFrame(snapshot(timebase, pulse, t_us + 300000U),
                                               false, 0, proof);
    assert(overlay.health_state == informational_overlay::Health::red);

    t_us += 1000000U;
    feedUtcCycle(makeUtc(2026, 12, 20, 3, 30, 2), "GNGGA", 6U, t_us, 6U,
                 rmc, gga, timebase, pulse);
    overlay = informational_overlay::makeFrame(snapshot(timebase, pulse, t_us + 300000U),
                                               false, 0, proof);
    assert(overlay.health_state == informational_overlay::Health::green);

    // Automatic EDT check: 2026-07-04 16:05:00 UTC -> 12:05 PM EDT, day 4.
    presentation::State summer = shown;
    summer.clock.utc = makeUtc(2026, 7, 4, 16, 5, 0);
    summer.clock.utc_seconds = clock_model::toUnix(summer.clock.utc);
    assert(clock_text_renderer::formatHHMM(summer, text));
    assert(std::strcmp(text, "12:05") == 0);
    const auto summer_local = presentation::convertUtcForDisplay(
        summer.clock.utc, summer.zone);
    assert(std::strcmp(summer_local.label, "EDT") == 0);
    assert(summer_local.daylight);
    overlay = informational_overlay::makeFrame(summer, false, 0, proof);
    assert(overlay.has_day && overlay.day == 4U);

    // PPS loss (>1.5 s) after lock clears GPS/PPS qualification (utc_valid=false)
    // and enters HOLDOVER: estimated local time and calendar keep advancing,
    // health turns red, and the holdover breathing indicator activates.
    const uint32_t lost_us = t_us + clock_model::Timebase::pps_timeout_us;
    timebase.poll(pulse, lost_us);
    timebase.satelliteStatus().poll(lost_us);
    shown = snapshot(timebase, pulse, lost_us);
    assert(!shown.clock.utc_valid);
    assert(shown.clock.quality == clock_model::TimeQuality::holdover);
    assert(shown.clock.hasTime() && shown.clock.inHoldover());
    assert(clock_text_renderer::formatHHMM(shown, text));
    assert(std::strcmp(text, "10:30") == 0);
    assert(informational_overlay::holdoverIndication(shown, proof) ==
           informational_overlay::HoldoverIndication::breathing);
    overlay = informational_overlay::makeFrame(shown, shown.clock.inHoldover(), 5, proof);
    assert(overlay.has_day && overlay.day == 19U);
    assert(overlay.health_state == informational_overlay::Health::red);
    assert(overlay.holdover);
}
