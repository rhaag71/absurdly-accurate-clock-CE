#include <cassert>
#include <cstring>

#include "clock_state.hpp"

#if !defined(AAC_GPS_ACQ_DIAG)
#error "Compile gps_acq_diag_test with -DAAC_GPS_ACQ_DIAG"
#endif

namespace {
nmea::Utc makeUtc(uint8_t second, bool fractional = false) {
    nmea::Utc utc;
    utc.year = 2026;
    utc.month = 12;
    utc.day = 20;
    utc.hour = 3;
    utc.minute = 30;
    utc.second = second;
    utc.fractional = fractional;
    return utc;
}

clock_model::Pulse makePulse(uint32_t seq, uint32_t at_us, bool seen = true) {
    clock_model::Pulse p;
    p.sequence = seq;
    p.at_us = at_us;
    p.seen = seen;
    return p;
}

clock_model::Reception makeRx(uint32_t seq, uint32_t start_us, bool usable = true) {
    clock_model::Reception r;
    r.sequence = seq;
    r.start_us = start_us;
    r.usable = usable;
    return r;
}
}  // namespace

int main() {
    clock_model::Timebase tb;
    clock_model::Pulse pulse;
    char line[128] = {};

    // Unavailable measurements render as -- / -, distinct from numeric 0.
    clock_model::formatAcquisitionDiag(line, sizeof(line), tb.state(), pulse,
                                       tb.acquisitionDiag(), 0);
    assert(std::strcmp(
        line,
        "ACQ pps=0 pres=0 cad=0 per_us=-- rmc_s=-- rmc_e=-- rej=none frac=- sat=-- stall=0\r\n") == 0);

    // Valid RMC with no PPS -> rej=no_pps, frac=0, phases remain --.
    tb.receive(nmea::Result::valid_rmc, makeUtc(10), 'A', makeRx(0, 0, false), 500000U);
    clock_model::formatAcquisitionDiag(line, sizeof(line), tb.state(), pulse,
                                       tb.acquisitionDiag(), 0);
    assert(std::strcmp(
        line,
        "ACQ pps=0 pres=0 cad=0 per_us=-- rmc_s=-- rmc_e=-- rej=no_pps frac=0 sat=-- stall=0\r\n") == 0);

    // First PPS sets pres=1 but no period yet (cad=0, per_us=--).
    pulse = makePulse(1U, 1000000U);
    tb.poll(pulse, 1000000U);
    tb.receive(nmea::Result::valid_rmc, makeUtc(11), 'A',
               makeRx(1U, 1000200U), 1070000U);
    // Actual 0 ms start phase prints 0 (not --), while per_us remains --.
    clock_model::formatAcquisitionDiag(line, sizeof(line), tb.state(), pulse,
                                       tb.acquisitionDiag(), 0);
    assert(std::strcmp(
        line,
        "ACQ pps=1 pres=1 cad=0 per_us=-- rmc_s=0 rmc_e=70 rej=bad_cad frac=0 sat=-- stall=0\r\n") == 0);

    // Bounce / short interval -> measured per_us=500, cad=0.
    pulse = makePulse(2U, 1000500U);
    tb.poll(pulse, 1000500U);
    assert(tb.acquisitionDiag().has_pps_period);
    assert(tb.acquisitionDiag().last_pps_period_us == 500U);
    assert(!tb.acquisitionDiag().cadence_ok);

    // Valid 1 Hz interval -> cad=1, per_us=1000000.
    pulse = makePulse(3U, 2000500U);
    tb.poll(pulse, 2000500U);
    assert(tb.acquisitionDiag().cadence_ok);
    assert(tb.acquisitionDiag().last_pps_period_us == 1000000U);

    // Fractional UTC rejected with frac=1, rej=frac.
    tb.receive(nmea::Result::valid_rmc, makeUtc(12, true), 'A',
               makeRx(3U, 2080500U), 2140500U);
    clock_model::formatAcquisitionDiag(line, sizeof(line), tb.state(), pulse,
                                       tb.acquisitionDiag(), 2U);
    assert(std::strcmp(
        line,
        "ACQ pps=3 pres=1 cad=1 per_us=1000000 rmc_s=80 rmc_e=140 rej=frac frac=1 sat=-- stall=2\r\n") == 0);

    // Early RMC (< 20 ms) -> rej=early with measured rmc_s=5.
    tb.receive(nmea::Result::valid_rmc, makeUtc(12), 'A',
               makeRx(3U, 2005500U), 2075500U);
    assert(tb.acquisitionDiag().last_outcome == clock_model::AcqOutcome::early);
    assert(tb.acquisitionDiag().rmc_start_phase_us == 5000U);

    // Late RMC (> 900 ms) -> rej=late with measured rmc_e=920.
    tb.receive(nmea::Result::valid_rmc, makeUtc(12), 'A',
               makeRx(3U, 2850500U), 2920500U);
    assert(tb.acquisitionDiag().last_outcome == clock_model::AcqOutcome::late);
    assert(tb.acquisitionDiag().rmc_end_phase_us == 920000U);

    // Straddled PPS edge -> rej=seq and rmc_s/rmc_e unavailable (--).
    tb.receive(nmea::Result::valid_rmc, makeUtc(12), 'A',
               makeRx(2U, 1980500U), 2050500U);
    assert(tb.acquisitionDiag().last_outcome == clock_model::AcqOutcome::seq);
    assert(!tb.acquisitionDiag().has_rmc_phase);

    // Good candidate, then non-consecutive jump, then consecutive confirm + lock.
    tb.satelliteStatus().receive(nmea::GgaResult::valid_gga, 9U, 2100000U);
    tb.receive(nmea::Result::valid_rmc, makeUtc(20), 'A',
               makeRx(3U, 2060500U), 2140500U);
    assert(tb.acquisitionDiag().last_outcome == clock_model::AcqOutcome::cand);

    pulse = makePulse(4U, 3000500U);
    tb.poll(pulse, 3000500U);
    tb.receive(nmea::Result::valid_rmc, makeUtc(25), 'A',
               makeRx(4U, 3060500U), 3140500U);
    assert(tb.acquisitionDiag().last_outcome == clock_model::AcqOutcome::nonconsec);

    pulse = makePulse(5U, 4000500U);
    tb.poll(pulse, 4000500U);
    tb.receive(nmea::Result::valid_rmc, makeUtc(26), 'A',
               makeRx(5U, 4060500U), 4140500U);
    assert(tb.acquisitionDiag().last_outcome == clock_model::AcqOutcome::conf);
    clock_model::formatAcquisitionDiag(line, sizeof(line), tb.state(), pulse,
                                       tb.acquisitionDiag(), 0U);
    assert(std::strcmp(
        line,
        "ACQ pps=5 pres=1 cad=1 per_us=1000000 rmc_s=60 rmc_e=140 rej=conf frac=0 sat=9 stall=0\r\n") == 0);

    // Next PPS commits lock without altering qualification rules.
    pulse = makePulse(6U, 5000500U);
    tb.poll(pulse, 5000500U);
    assert(tb.state().pps_locked && tb.state().utc_valid);

    // PPS timeout clears pres=0, cad=0, and per_us=--.
    tb.poll(pulse, 5000500U + clock_model::Timebase::pps_timeout_us);
    assert(!tb.state().pps_present);
    assert(!tb.acquisitionDiag().has_pps_period);
    assert(!tb.acquisitionDiag().cadence_ok);
}
