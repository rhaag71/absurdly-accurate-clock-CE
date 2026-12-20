#include "clock_state.hpp"
#if defined(AAC_GPS_ACQ_DIAG)
#include <cstdio>
#endif

namespace clock_model {
void SatelliteStatus::receive(nmea::GgaResult result, uint8_t count, uint32_t now_us) {
    if (result == nmea::GgaResult::none) return;
    if (result == nmea::GgaResult::invalid_gga) { valid = false; return; }
    used = count;
    updated_us = now_us;
    valid = true;
}
void SatelliteStatus::poll(uint32_t now_us) {
    if (valid && static_cast<uint32_t>(now_us - updated_us) >= stale_after_us) valid = false;
}
namespace {
constexpr uint32_t us_per_second = 1000000UL;
constexpr uint32_t max_phase_seed_us = 10000000UL;

bool leap(unsigned year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}
unsigned daysInMonth(unsigned year, unsigned month) {
    const unsigned days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month - 1] + (month == 2 && leap(year) ? 1 : 0);
}
}
const char* timeQualityName(TimeQuality quality) {
    switch (quality) {
    case TimeQuality::unsynced: return "UNSYNCED";
    case TimeQuality::locked: return "LOCKED";
    case TimeQuality::holdover: return "HOLDOVER";
    case TimeQuality::holdover_expired: return "HOLDOVER_EXPIRED";
    }
    return "UNSYNCED";
}
int64_t toUnix(const nmea::Utc& utc) {
    int64_t days = 0;
    for (unsigned y = 1970; y < utc.year; ++y) days += leap(y) ? 366 : 365;
    for (unsigned m = 1; m < utc.month; ++m) days += daysInMonth(utc.year, m);
    days += utc.day - 1;
    return ((days * 24 + utc.hour) * 60 + utc.minute) * 60 + utc.second;
}
nmea::Utc fromUnix(int64_t seconds) {
    nmea::Utc utc;
    utc.second = seconds % 60;
    seconds /= 60;
    utc.minute = seconds % 60;
    seconds /= 60;
    utc.hour = seconds % 24;
    int64_t days = seconds / 24;
    utc.year = 1970;
    while (days >= (leap(utc.year) ? 366 : 365)) {
        days -= leap(utc.year) ? 366 : 365;
        ++utc.year;
    }
    utc.month = 1;
    while (days >= daysInMonth(utc.year, utc.month)) {
        days -= daysInMonth(utc.year, utc.month);
        ++utc.month;
    }
    utc.day = days + 1;
    return utc;
}
void Timebase::enterHoldover(uint32_t now_us) {
    // Only a previously LOCKED clock may enter HOLDOVER. An ongoing holdover
    // or expired episode is never restarted by subsequent losses.
    if (state_.quality != TimeQuality::locked) return;
    state_.quality = TimeQuality::holdover;
    state_.holdover_elapsed_s = 0;
    holdover_elapsed_subsecond_us_ = 0;
    holdover_last_tick_us_ = now_us;

    // Anchor estimated UTC to the last qualified PPS boundary so the local
    // second cadence stays in phase without freezing across the timeout delay.
    const uint32_t since_pps = static_cast<uint32_t>(now_us - last_qualified_pps_us_);
    if (static_cast<int32_t>(since_pps) >= 0 && since_pps < max_phase_seed_us) {
        state_.holdover_utc_seconds =
            state_.utc_seconds + static_cast<int64_t>(since_pps / us_per_second);
        holdover_subsecond_us_ = since_pps % us_per_second;
    } else {
        state_.holdover_utc_seconds = state_.utc_seconds;
        holdover_subsecond_us_ = 0;
    }
    state_.holdover_utc = fromUnix(state_.holdover_utc_seconds);
}

void Timebase::advanceHoldover(uint32_t now_us) {
    if (!state_.inHoldover()) return;
    const int32_t signed_delta =
        static_cast<int32_t>(now_us - holdover_last_tick_us_);
    if (signed_delta <= 0) return;
    const uint32_t delta_us = static_cast<uint32_t>(signed_delta);
    holdover_last_tick_us_ = now_us;

    const uint64_t total_utc_us =
        static_cast<uint64_t>(holdover_subsecond_us_) + delta_us;
    const uint64_t utc_steps = total_utc_us / us_per_second;
    holdover_subsecond_us_ = static_cast<uint32_t>(total_utc_us % us_per_second);
    if (utc_steps != 0) {
        state_.holdover_utc_seconds += static_cast<int64_t>(utc_steps);
        state_.holdover_utc = fromUnix(state_.holdover_utc_seconds);
    }

    const uint64_t total_elapsed_us =
        static_cast<uint64_t>(holdover_elapsed_subsecond_us_) + delta_us;
    const uint64_t elapsed_steps = total_elapsed_us / us_per_second;
    holdover_elapsed_subsecond_us_ =
        static_cast<uint32_t>(total_elapsed_us % us_per_second);
    if (elapsed_steps != 0) {
        if (elapsed_steps >= UINT32_MAX - state_.holdover_elapsed_s) {
            state_.holdover_elapsed_s = UINT32_MAX;
        } else {
            state_.holdover_elapsed_s += static_cast<uint32_t>(elapsed_steps);
        }
    }

    if (state_.quality == TimeQuality::holdover &&
        state_.holdover_elapsed_s >= holdover_window_s) {
        state_.quality = TimeQuality::holdover_expired;
    }
}

void Timebase::unlock(uint32_t now_us) {
    if (state_.quality == TimeQuality::locked) enterHoldover(now_us);
    state_.pps_locked = false;
    state_.utc_valid = false;
    candidate_ = confirmed_ = false;
}
void Timebase::discardAssociation() {
    unlock(has_poll_us_ ? last_poll_us_ : 0U);
}
void Timebase::poll(const Pulse& pulse, uint32_t now_us) {
    last_poll_us_ = now_us;
    has_poll_us_ = true;
    advanceHoldover(now_us);
    if (state_.gps_valid && uint32_t(now_us - last_gps_us_) >= gps_timeout_us) {
        state_.gps_valid = false;
        unlock(now_us);
    }
    if (state_.pps_locked && uint32_t(now_us - last_association_us_) >= gps_timeout_us)
        unlock(now_us);
    // Once timed out, a stale capture cannot become present again at micros wrap.
    if (pulse_.seen && pulse.sequence == pulse_.sequence && !state_.pps_present) return;
    const bool present = pulse.seen && uint32_t(now_us - pulse.at_us) < pps_timeout_us;
    if (!present) {
        state_.pps_present = false;
        cadence_ok_ = false;
#if defined(AAC_GPS_ACQ_DIAG)
        acq_diag_.cadence_ok = false;
        acq_diag_.has_pps_period = false;
#endif
        pulse_ = pulse;
        unlock(now_us);
        return;
    }
    state_.pps_present = true;
    if (!pulse_.seen || pulse.sequence != pulse_.sequence) {
        const uint32_t period = pulse.at_us - pulse_.at_us;
        cadence_ok_ = pulse_.seen && uint32_t(pulse.sequence - pulse_.sequence) == 1 &&
                      period >= 900000 && period <= 1100000;
#if defined(AAC_GPS_ACQ_DIAG)
        acq_diag_.cadence_ok = cadence_ok_;
        if (pulse_.seen) {
            acq_diag_.last_pps_period_us = period;
            acq_diag_.has_pps_period = true;
        }
#endif
        if (!cadence_ok_) unlock(now_us);
        if (cadence_ok_ && state_.gps_valid) {
            // Apply labels/corrections only when processing a NEW captured edge.
            if (confirmed_ && uint32_t(pulse.sequence - candidate_sequence_) == 1) {
                state_.utc_seconds = candidate_utc_ + 1;
                state_.pps_locked = state_.utc_valid = true;
                state_.quality = TimeQuality::locked;
                state_.holdover_elapsed_s = 0;
                holdover_subsecond_us_ = 0;
                holdover_elapsed_subsecond_us_ = 0;
                last_qualified_pps_us_ = pulse.at_us;
            } else if (state_.pps_locked) {
                ++state_.utc_seconds;
                last_qualified_pps_us_ = pulse.at_us;
            }
            if (state_.utc_valid) state_.utc = fromUnix(state_.utc_seconds);
        }
        pulse_ = pulse;
    }
}
void Timebase::receive(nmea::Result result, const nmea::Utc& utc, char status,
                       const Reception& reception, uint32_t now_us) {
    if (result == nmea::Result::none) return;
    last_poll_us_ = now_us;
    has_poll_us_ = true;
    state_.rmc_status = status;
    state_.gps_valid = result == nmea::Result::valid_rmc;
    if (!state_.gps_valid) {
#if defined(AAC_GPS_ACQ_DIAG)
        acq_diag_.last_outcome = AcqOutcome::invalid_rmc;
#endif
        unlock(now_us);
        return;
    }
    last_gps_us_ = now_us;
#if defined(AAC_GPS_ACQ_DIAG)
    acq_diag_.has_rmc_sample = true;
    acq_diag_.rmc_fractional = utc.fractional;
    if (reception.usable && state_.pps_present && reception.sequence == pulse_.sequence) {
        acq_diag_.has_rmc_phase = true;
        acq_diag_.rmc_start_phase_us = uint32_t(reception.start_us - pulse_.at_us);
        acq_diag_.rmc_end_phase_us = uint32_t(now_us - pulse_.at_us);
    } else {
        acq_diag_.has_rmc_phase = false;
    }
#endif
    // This is a label for the preceding PPS, NOT a timestamp of UART arrival.
    // Reject edge-straddling, late, fractional-epoch or unqualified receptions.
    if (!reception.usable || !state_.pps_present || !cadence_ok_ || utc.fractional ||
        reception.sequence != pulse_.sequence ||
        uint32_t(reception.start_us - pulse_.at_us) < rmc_min_us ||
        uint32_t(now_us - pulse_.at_us) > rmc_max_us) {
#if defined(AAC_GPS_ACQ_DIAG)
        if (!reception.usable || !state_.pps_present)
            acq_diag_.last_outcome = AcqOutcome::no_pps;
        else if (!cadence_ok_)
            acq_diag_.last_outcome = AcqOutcome::bad_cad;
        else if (utc.fractional)
            acq_diag_.last_outcome = AcqOutcome::frac;
        else if (reception.sequence != pulse_.sequence)
            acq_diag_.last_outcome = AcqOutcome::seq;
        else if (uint32_t(reception.start_us - pulse_.at_us) < rmc_min_us)
            acq_diag_.last_outcome = AcqOutcome::early;
        else
            acq_diag_.last_outcome = AcqOutcome::late;
#endif
        candidate_ = confirmed_ = false;
        return;
    }
    last_association_us_ = now_us;
    state_.rmc_phase_us = now_us - pulse_.at_us;
    const int64_t label = toUnix(utc);
    if (state_.pps_locked && label != state_.utc_seconds) {
        // Keep the local epoch unchanged; reacquire from two coherent labels.
        unlock(now_us);
    }
    if (candidate_ && reception.sequence == candidate_sequence_) {
        if (label != candidate_utc_) {
#if defined(AAC_GPS_ACQ_DIAG)
            acq_diag_.last_outcome = AcqOutcome::dup_conflict;
#endif
            unlock(now_us); // Conflicting duplicate.
        }
#if defined(AAC_GPS_ACQ_DIAG)
        else {
            acq_diag_.last_outcome = AcqOutcome::dup;
        }
#endif
        return;
    }
#if defined(AAC_GPS_ACQ_DIAG)
    const bool had_candidate = candidate_;
#endif
    confirmed_ = candidate_ && uint32_t(reception.sequence - candidate_sequence_) == 1 &&
                 label == candidate_utc_ + 1;
#if defined(AAC_GPS_ACQ_DIAG)
    if (confirmed_) acq_diag_.last_outcome = AcqOutcome::conf;
    else if (had_candidate) acq_diag_.last_outcome = AcqOutcome::nonconsec;
    else acq_diag_.last_outcome = AcqOutcome::cand;
#endif
    candidate_ = true;
    candidate_sequence_ = reception.sequence;
    candidate_utc_ = label;
}

#if defined(AAC_GPS_ACQ_DIAG)
const char* acqOutcomeName(AcqOutcome outcome) {
    switch (outcome) {
    case AcqOutcome::none: return "none";
    case AcqOutcome::invalid_rmc: return "invalid_rmc";
    case AcqOutcome::no_pps: return "no_pps";
    case AcqOutcome::bad_cad: return "bad_cad";
    case AcqOutcome::frac: return "frac";
    case AcqOutcome::seq: return "seq";
    case AcqOutcome::early: return "early";
    case AcqOutcome::late: return "late";
    case AcqOutcome::dup_conflict: return "dup_conflict";
    case AcqOutcome::dup: return "dup";
    case AcqOutcome::nonconsec: return "nonconsec";
    case AcqOutcome::cand: return "cand";
    case AcqOutcome::conf: return "conf";
    }
    return "none";
}

void formatAcquisitionDiag(char* output, size_t capacity, const State& state,
                           const Pulse& pulse, const AcquisitionDiag& diag,
                           uint32_t stall_count) {
    char per_buf[16];
    char start_buf[16];
    char end_buf[16];
    char sat_buf[8];
    if (diag.has_pps_period) {
        std::snprintf(per_buf, sizeof(per_buf), "%lu",
                      static_cast<unsigned long>(diag.last_pps_period_us));
    } else {
        std::snprintf(per_buf, sizeof(per_buf), "--");
    }
    if (diag.has_rmc_phase) {
        std::snprintf(start_buf, sizeof(start_buf), "%lu",
                      static_cast<unsigned long>(diag.rmc_start_phase_us / 1000U));
        std::snprintf(end_buf, sizeof(end_buf), "%lu",
                      static_cast<unsigned long>(diag.rmc_end_phase_us / 1000U));
    } else {
        std::snprintf(start_buf, sizeof(start_buf), "--");
        std::snprintf(end_buf, sizeof(end_buf), "--");
    }
    if (state.satellites.valid) {
        std::snprintf(sat_buf, sizeof(sat_buf), "%u",
                      static_cast<unsigned>(state.satellites.used));
    } else {
        std::snprintf(sat_buf, sizeof(sat_buf), "--");
    }
    const char frac_char = !diag.has_rmc_sample ? '-'
        : (diag.rmc_fractional ? '1' : '0');
    std::snprintf(output, capacity,
                  "ACQ pps=%lu pres=%u cad=%u per_us=%s rmc_s=%s rmc_e=%s "
                  "rej=%s frac=%c sat=%s stall=%lu\r\n",
                  static_cast<unsigned long>(pulse.sequence),
                  static_cast<unsigned>(state.pps_present),
                  static_cast<unsigned>(diag.cadence_ok),
                  per_buf, start_buf, end_buf,
                  acqOutcomeName(diag.last_outcome),
                  frac_char, sat_buf,
                  static_cast<unsigned long>(stall_count));
}
#endif
}
