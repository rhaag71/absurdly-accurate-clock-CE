#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>

#include "clock_presentation_transition.hpp"
#include "clock_state.hpp"
#include "clock_text_renderer.hpp"
#include "display_time.hpp"
#include "informational_overlay.hpp"
#include "stdout_display.hpp"

namespace {
using clock_model::Pulse;
using clock_model::Reception;
using clock_model::TimeQuality;
using clock_model::Timebase;
using nmea::Result;
using nmea::Utc;

Utc makeUtc(uint16_t year, uint8_t month, uint8_t day,
            uint8_t hour, uint8_t minute, uint8_t second) {
    Utc u;
    u.year = year;
    u.month = month;
    u.day = day;
    u.hour = hour;
    u.minute = minute;
    u.second = second;
    u.fractional = false;
    return u;
}

struct Rig {
    Timebase clock;
    Pulse pulse;
    uint32_t now = 1000000U;

    void edge(uint32_t dt_us = 1000000U) {
        now += dt_us;
        ++pulse.sequence;
        pulse.at_us = now;
        pulse.seen = true;
        clock.poll(pulse, now);
    }

    void label(const Utc& u, uint32_t end_offset_us = 140000U,
               uint32_t start_offset_us = 60000U) {
        Reception rx;
        rx.sequence = pulse.sequence;
        rx.start_us = pulse.at_us + start_offset_us;
        rx.usable = pulse.seen;
        clock.receive(Result::valid_rmc, u, 'A', rx, pulse.at_us + end_offset_us);
    }

    void acquire(const Utc& first_label) {
        const int64_t base = clock_model::toUnix(first_label);
        edge();
        edge();
        label(clock_model::fromUnix(base));
        edge();
        label(clock_model::fromUnix(base + 1));
        edge();
        // Commits base + 2 at the 4th edge.
        assert(clock.state().quality == TimeQuality::locked);
        assert(clock.state().utc_valid && clock.state().pps_locked);
        assert(clock.state().utc_seconds == base + 2);
    }

    // Advance monotonic micros() without PPS/GPS in safe 10-minute chunks
    // (600,000,000 us < 2^31 us), crossing multiple 32-bit rollovers cleanly.
    void coastSeconds(uint32_t total_seconds) {
        uint32_t remaining = total_seconds;
        while (remaining > 0U) {
            const uint32_t chunk_s = remaining > 600U ? 600U : remaining;
            now += chunk_s * 1000000U;
            clock.poll(pulse, now);
            clock.satelliteStatus().poll(now);
            remaining -= chunk_s;
        }
    }

    presentation::State makeSnapshot(presentation::DisplayZone zone) const {
        presentation::State s;
        s.clock = clock.state();
        s.pulse = pulse;
        s.now_us = now;
        s.zone = zone;
        return s;
    }
};

struct CaptureSink final : display_output::Sink {
    std::string out;
    display_output::Availability availability(size_t) const override {
        return display_output::Availability::ready;
    }
    bool write(const uint8_t* bytes, size_t len) override {
        out.append(reinterpret_cast<const char*>(bytes), len);
        return true;
    }
};

void testColdStartupNeverEntersHoldover() {
    Rig rig;
    char text[6] = {};
    assert(rig.clock.state().quality == TimeQuality::unsynced);
    assert(!rig.clock.state().hasTime() && !rig.clock.state().inHoldover());
    assert(!clock_text_renderer::formatHHMM(
        rig.makeSnapshot(presentation::DisplayZone::eastern), text));

    // Partial PPS + invalid RMC + PPS timeout before first lock must stay UNSYNCED.
    rig.edge();
    rig.edge();
    rig.clock.receive(Result::invalid_rmc, {}, 'V', {}, rig.now + 100000U);
    rig.now += Timebase::pps_timeout_us;
    rig.clock.poll(rig.pulse, rig.now);
    assert(rig.clock.state().quality == TimeQuality::unsynced);
    assert(!rig.clock.state().hasTime() && !rig.clock.state().inHoldover());
    assert(informational_overlay::holdoverIndication(
               rig.makeSnapshot(presentation::DisplayZone::eastern)) ==
           informational_overlay::HoldoverIndication::off);
    const auto ov = informational_overlay::makeFrame(
        rig.makeSnapshot(presentation::DisplayZone::eastern), false, 0);
    assert(!ov.has_day && ov.health_state == informational_overlay::Health::red);
}

void testLossTriggersAndPhaseContinuity() {
    // 1) PPS timeout enters HOLDOVER and preserves sub-second phase from last PPS.
    {
        Rig rig;
        rig.acquire(makeUtc(2026, 12, 20, 3, 0, 0));
        const int64_t locked_epoch = rig.clock.state().utc_seconds;  // 03:00:02
        const uint32_t last_pps = rig.pulse.at_us;

        rig.now = last_pps + Timebase::pps_timeout_us;  // +1.5 s since last PPS
        rig.clock.poll(rig.pulse, rig.now);
        assert(rig.clock.state().quality == TimeQuality::holdover);
        assert(!rig.clock.state().utc_valid && !rig.clock.state().pps_locked);
        assert(rig.clock.state().hasTime() && rig.clock.state().inHoldover());
        assert(rig.clock.state().utc_seconds == locked_epoch);  // Qualified unchanged.
        assert(rig.clock.state().holdover_utc_seconds == locked_epoch + 1);
        assert(rig.clock.state().holdover_elapsed_s == 0U);

        // 499,999 us later (1.999999 s after last PPS): still locked_epoch + 1.
        rig.now += 499999U;
        rig.clock.poll(rig.pulse, rig.now);
        assert(rig.clock.state().holdover_utc_seconds == locked_epoch + 1);
        // +1 us (exact 2.000000 s after last PPS): ticks to locked_epoch + 2!
        rig.now += 1U;
        rig.clock.poll(rig.pulse, rig.now);
        assert(rig.clock.state().holdover_utc_seconds == locked_epoch + 2);
    }

    // 2) GPS data timeout while PPS continues enters HOLDOVER.
    {
        Rig rig;
        rig.acquire(makeUtc(2026, 12, 20, 3, 0, 0));
        rig.edge();
        rig.edge();
        rig.edge();  // >3 s without RMC -> GPS timeout.
        assert(!rig.clock.state().gps_valid && !rig.clock.state().utc_valid);
        assert(rig.clock.state().quality == TimeQuality::holdover);
        assert(rig.clock.state().hasTime());
    }

    // 3) Invalid RMC ('V') enters HOLDOVER.
    {
        Rig rig;
        rig.acquire(makeUtc(2026, 12, 20, 3, 0, 0));
        rig.clock.receive(Result::invalid_rmc, {}, 'V', {}, rig.now + 100000U);
        assert(rig.clock.state().quality == TimeQuality::holdover);
        assert(!rig.clock.state().utc_valid && rig.clock.state().hasTime());
    }

    // 4) Cadence glitch and discardAssociation() enter HOLDOVER.
    {
        Rig rig;
        rig.acquire(makeUtc(2026, 12, 20, 3, 0, 0));
        rig.edge(500000U);  // 500 ms glitch breaks cadence.
        assert(rig.clock.state().quality == TimeQuality::holdover);
    }
    {
        Rig rig;
        rig.acquire(makeUtc(2026, 12, 20, 3, 0, 0));
        rig.clock.discardAssociation();
        assert(rig.clock.state().quality == TimeQuality::holdover);
    }
}

void testPartialRecoveryDoesNotRestartHoldoverAndEarlyRequalifyWorks() {
    Rig rig;
    rig.acquire(makeUtc(2026, 12, 20, 3, 0, 0));  // Locked at 03:00:02
    rig.clock.satelliteStatus().receive(nmea::GgaResult::valid_gga, 9U, rig.now);

    // Lose PPS -> enter holdover.
    rig.now += Timebase::pps_timeout_us;
    rig.clock.poll(rig.pulse, rig.now);
    assert(rig.clock.state().quality == TimeQuality::holdover);

    // Coast 3 hours (10,800 s).
    rig.coastSeconds(10800U);
    assert(rig.clock.state().quality == TimeQuality::holdover);
    assert(rig.clock.state().holdover_elapsed_s == 10800U);

    // Partial recovery 1: valid RMC alone (no PPS) must not clear or reset timer.
    Reception no_pps_rx;
    rig.clock.receive(Result::valid_rmc, makeUtc(2026, 12, 20, 6, 0, 3), 'A',
                      no_pps_rx, rig.now + 100000U);
    assert(rig.clock.state().quality == TimeQuality::holdover);
    assert(rig.clock.state().holdover_elapsed_s == 10800U);

    // Partial recovery 2: 2 PPS edges + 1 RMC label (candidate only) must not clear.
    rig.edge(1000000U);
    rig.edge(1000000U);
    rig.label(makeUtc(2026, 12, 20, 6, 0, 5));
    assert(rig.clock.state().quality == TimeQuality::holdover);
    assert(rig.clock.state().holdover_elapsed_s == 10802U);

    // Partial recovery 3: drop PPS again after partial recovery -> timer must
    // NOT reset to 0!
    rig.now += Timebase::pps_timeout_us;
    rig.clock.poll(rig.pulse, rig.now);
    assert(rig.clock.state().quality == TimeQuality::holdover);
    assert(rig.clock.state().holdover_elapsed_s >= 10803U);

    // Partial recovery 4: two coherent labels (confirmed) before committing edge
    // must STILL stay in HOLDOVER until the committing PPS edge arrives!
    rig.edge(1000000U);
    rig.edge(1000000U);
    rig.label(makeUtc(2026, 12, 20, 6, 0, 8));
    rig.edge(1000000U);
    rig.label(makeUtc(2026, 12, 20, 6, 0, 9));
    assert(rig.clock.state().quality == TimeQuality::holdover);
    assert(!rig.clock.state().utc_valid);
    assert(rig.clock.state().holdover_elapsed_s >= 10806U);

    // Committing PPS edge -> full requalification restores LOCKED and clears elapsed.
    rig.edge(1000000U);
    rig.clock.satelliteStatus().receive(nmea::GgaResult::valid_gga, 8U, rig.now);
    assert(rig.clock.state().quality == TimeQuality::locked);
    assert(rig.clock.state().utc_valid && rig.clock.state().pps_locked);
    assert(rig.clock.state().holdover_elapsed_s == 0U);
    assert(rig.clock.state().utc_seconds ==
           clock_model::toUnix(makeUtc(2026, 12, 20, 6, 0, 10)));
    assert(informational_overlay::holdoverIndication(
               rig.makeSnapshot(presentation::DisplayZone::eastern)) ==
           informational_overlay::HoldoverIndication::off);
    assert(informational_overlay::liveHealth(
               rig.makeSnapshot(presentation::DisplayZone::eastern)) ==
           informational_overlay::Health::green);
}

void testExact24HourExpirationRolloversPostExpiryAndSecondEpisode() {
    Rig rig;
    // Start near 32-bit micros() wrap so rollovers happen immediately and often.
    rig.now = UINT32_MAX - 5000000U;
    rig.acquire(makeUtc(2026, 12, 20, 0, 0, 0));  // Locked at 00:00:02
    const int64_t base_epoch = rig.clock.state().utc_seconds;

    // Lose PPS -> enter HOLDOVER at +1.5 s (UTC estimate = base + 1, rem 500 ms).
    rig.now += Timebase::pps_timeout_us;
    rig.clock.poll(rig.pulse, rig.now);
    assert(rig.clock.state().quality == TimeQuality::holdover);
    assert(rig.clock.state().holdover_elapsed_s == 0U);

    // Coast 23h 59m 59s = 86,399 s (crosses >20 32-bit micros() rollovers!).
    rig.coastSeconds(86399U);
    assert(rig.clock.state().quality == TimeQuality::holdover);
    assert(rig.clock.state().holdover_elapsed_s == 86399U);
    assert(rig.clock.state().holdover_utc_seconds == base_epoch + 1 + 86399);
    assert(informational_overlay::holdoverIndication(
               rig.makeSnapshot(presentation::DisplayZone::eastern)) ==
           informational_overlay::HoldoverIndication::breathing);

    // 1 microsecond before exact 24:00:00 -> STILL HOLDOVER (not expired).
    rig.now += 999999U;
    rig.clock.poll(rig.pulse, rig.now);
    assert(rig.clock.state().quality == TimeQuality::holdover);
    assert(rig.clock.state().holdover_elapsed_s == 86399U);

    // Exact 24:00:00 (86,400 s) -> enters HOLDOVER_EXPIRED!
    rig.now += 1U;
    rig.clock.poll(rig.pulse, rig.now);
    assert(rig.clock.state().quality == TimeQuality::holdover_expired);
    assert(rig.clock.state().holdover_elapsed_s == 86400U);
    assert(!rig.clock.state().utc_valid && rig.clock.state().hasTime());
    assert(rig.clock.state().holdover_utc_seconds == base_epoch + 1 + 86400);
    assert(informational_overlay::holdoverIndication(
               rig.makeSnapshot(presentation::DisplayZone::eastern)) ==
           informational_overlay::HoldoverIndication::expired_beacon);

    // Verify STDOUT reports HOLDOVER_EXPIRED and (EST) label, never LOCKED.
    CaptureSink sink;
    stdout_display::Driver stdout_drv(sink);
    stdout_drv.begin(rig.makeSnapshot(presentation::DisplayZone::eastern));
    stdout_drv.service(rig.makeSnapshot(presentation::DisplayZone::eastern));
    assert(sink.out.find("UTC (EST)") != std::string::npos);
    assert(sink.out.find("HOLDOVER_EXPIRED 24:00:00") != std::string::npos);
    assert(sink.out.find("LOCKED") == std::string::npos);

    // Continue coasting 12 more hours after expiry (36 hours total, ~30 wraps).
    rig.coastSeconds(12UL * 3600UL);
    assert(rig.clock.state().quality == TimeQuality::holdover_expired);
    assert(rig.clock.state().holdover_elapsed_s == 36UL * 3600UL);
    assert(rig.clock.state().holdover_utc_seconds ==
           base_epoch + 1 + static_cast<int64_t>(36UL * 3600UL));
    char text[6] = {};
    assert(clock_text_renderer::formatHHMM(
        rig.makeSnapshot(presentation::DisplayZone::eastern), text));

    // Partial recovery while EXPIRED must keep HOLDOVER_EXPIRED (never downgrade).
    rig.edge(1000000U);
    rig.edge(1000000U);
    rig.label(clock_model::fromUnix(base_epoch + 36L * 3600L + 5L));
    assert(rig.clock.state().quality == TimeQuality::holdover_expired);
    assert(rig.clock.state().holdover_elapsed_s >= 36UL * 3600UL);

    // Full requalification after expiration restores LOCKED and clears expired state.
    rig.edge(1000000U);
    rig.label(clock_model::fromUnix(base_epoch + 36L * 3600L + 6L));
    rig.edge(1000000U);
    assert(rig.clock.state().quality == TimeQuality::locked);
    assert(rig.clock.state().utc_valid && rig.clock.state().pps_locked);
    assert(rig.clock.state().holdover_elapsed_s == 0U);
    assert(informational_overlay::holdoverIndication(
               rig.makeSnapshot(presentation::DisplayZone::eastern)) ==
           informational_overlay::HoldoverIndication::off);

    // Second independent holdover episode starts fresh at 0 s (breathing, not expired).
    rig.now += Timebase::pps_timeout_us;
    rig.clock.poll(rig.pulse, rig.now);
    assert(rig.clock.state().quality == TimeQuality::holdover);
    assert(rig.clock.state().holdover_elapsed_s == 0U);
    assert(informational_overlay::holdoverIndication(
               rig.makeSnapshot(presentation::DisplayZone::eastern)) ==
           informational_overlay::HoldoverIndication::breathing);
}

void testMidnightCalendarAndDstTransitionsDuringHoldover() {
    // Spring-forward DST in Eastern: 2026-03-08 06:58:00 UTC (01:58 EST)
    // -> 2026-03-08 07:00:00 UTC (03:00 EDT).
    {
        Rig rig;
        rig.acquire(makeUtc(2026, 3, 8, 6, 57, 58));  // Locked at 06:58:00 UTC
        rig.now += Timebase::pps_timeout_us;          // Holdover at 06:58:01.5
        rig.clock.poll(rig.pulse, rig.now);
        assert(rig.clock.state().quality == TimeQuality::holdover);

        char text[6] = {};
        auto snap = rig.makeSnapshot(presentation::DisplayZone::eastern);
        assert(clock_text_renderer::formatHHMM(snap, text));
        assert(std::strcmp(text, "1:58") == 0);

        rig.coastSeconds(120U);  // 07:00:01.5 UTC -> 03:00 EDT!
        snap = rig.makeSnapshot(presentation::DisplayZone::eastern);
        assert(clock_text_renderer::formatHHMM(snap, text));
        assert(std::strcmp(text, "3:00") == 0);
        const auto local = presentation::convertUtcForDisplay(
            snap.clock.displayUtc(), snap.zone);
        assert(local.daylight && std::strcmp(local.label, "EDT") == 0);
    }

    // Local midnight + calendar rollover during holdover:
    // 2026-12-20 04:58:00 UTC (Dec 19 23:58 EST) -> 05:01:00 UTC (Dec 20 00:01 EST).
    {
        Rig rig;
        rig.acquire(makeUtc(2026, 12, 20, 4, 57, 58));  // Locked at 04:58:00 UTC
        rig.now += Timebase::pps_timeout_us;
        rig.clock.poll(rig.pulse, rig.now);

        auto snap = rig.makeSnapshot(presentation::DisplayZone::eastern);
        auto ov = informational_overlay::makeFrame(snap, true, 5);
        assert(ov.has_day && ov.day == 19U);
        assert(ov.health_state == informational_overlay::Health::red);
        assert(ov.holdover);

        rig.coastSeconds(180U);  // 05:01:01.5 UTC -> Dec 20 12:01 AM EST.
        snap = rig.makeSnapshot(presentation::DisplayZone::eastern);
        char text[6] = {};
        assert(clock_text_renderer::formatHHMM(snap, text));
        assert(std::strcmp(text, "12:01") == 0);
        ov = informational_overlay::makeFrame(snap, true, 5);
        assert(ov.has_day && ov.day == 20U);
        assert(ov.health_state == informational_overlay::Health::red);
        assert(ov.holdover);
    }
}

void testBeaconAnimatorAndRequalificationDiscontinuity() {
    // Restrained beacon: 200 ms ON at code 8, 1,800 ms OFF, 2,000 ms period,
    // wrap-safe across UINT32_MAX.
    informational_overlay::BeaconAnimator beacon;
    const uint32_t t0 = UINT32_MAX - 100000U;
    beacon.reset(t0);
    assert(beacon.update(t0) == informational_overlay::holdover_beacon_intensity);
    assert(beacon.update(t0 + 199999U) ==
           informational_overlay::holdover_beacon_intensity);
    assert(beacon.update(t0 + 200000U) == 0U);
    assert(beacon.update(t0 + 1999999U) == 0U);
    assert(beacon.update(t0 + 2000000U) ==
           informational_overlay::holdover_beacon_intensity);

    // Requalification jump across :59 -> :00 with resetEventHistory() does not
    // fire a spurious Midnight/Noon transition.
    clock_presentation_transition::State trans;
    trans.update(true, 23U, 59U, "11:59", 5, 1000U);
    trans.resetEventHistory();
    const auto res = trans.update(true, 0U, 0U, "12:00", 4, 2000U);
    assert(res.event == presentation_time_event::Event::none);
    assert(!trans.midnightActive() && !trans.dissolveActive());
}
}  // namespace

int main() {
    testColdStartupNeverEntersHoldover();
    testLossTriggersAndPhaseContinuity();
    testPartialRecoveryDoesNotRestartHoldoverAndEarlyRequalifyWorks();
    testExact24HourExpirationRolloversPostExpiryAndSecondEpisode();
    testMidnightCalendarAndDstTransitionsDuringHoldover();
    testBeaconAnimatorAndRequalificationDiscontinuity();
}
