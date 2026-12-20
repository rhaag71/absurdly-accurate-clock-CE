#pragma once
#include <cstddef>
#include <cstdint>
#include "nmea_rmc.hpp"
#include "nmea_gga.hpp"

namespace clock_model {
struct SatelliteStatus {
    static constexpr uint32_t stale_after_us = 3000000;
    bool valid = false;
    uint8_t used = 0;
    uint32_t updated_us = 0;
    void receive(nmea::GgaResult result, uint8_t count, uint32_t now_us);
    void poll(uint32_t now_us);
};
enum class TimeQuality : uint8_t {
    unsynced,
    locked,
    holdover,
    holdover_expired,
};

const char* timeQualityName(TimeQuality quality);

struct State {
    int64_t utc_seconds = 0; // Authoritative GPS/PPS-qualified Unix UTC, updated only on PPS.
    nmea::Utc utc;
    int64_t holdover_utc_seconds = 0; // Monotonic local-timebase estimate during holdover.
    nmea::Utc holdover_utc;
    uint32_t holdover_elapsed_s = 0; // Continuous seconds since qualification was lost.
    char rmc_status = '?';
    uint32_t rmc_phase_us = 0; // Last usable RMC completion offset from its PPS.
    TimeQuality quality = TimeQuality::unsynced;
    bool utc_valid = false; // True only when GPS/PPS-qualified (LOCKED).
    bool gps_valid = false;
    bool pps_present = false;
    bool pps_locked = false;
    SatelliteStatus satellites;

    // Separate time availability from GPS/PPS qualification quality.
    bool inHoldover() const {
        return quality == TimeQuality::holdover ||
               quality == TimeQuality::holdover_expired;
    }
    bool holdoverExpired() const {
        return quality == TimeQuality::holdover_expired;
    }
    bool hasTime() const { return utc_valid || inHoldover(); }
    int64_t displayUtcSeconds() const {
        return utc_valid ? utc_seconds : holdover_utc_seconds;
    }
    const nmea::Utc& displayUtc() const {
        return utc_valid ? utc : holdover_utc;
    }
};

struct Pulse {
    uint32_t sequence = 0;
    uint32_t at_us = 0;
    bool seen = false;
};
struct Reception {
    uint32_t sequence = 0;
    uint32_t start_us = 0;
    bool usable = false;
};

#if defined(AAC_GPS_ACQ_DIAG)
enum class AcqOutcome : uint8_t {
    none,
    invalid_rmc,
    no_pps,
    bad_cad,
    frac,
    seq,
    early,
    late,
    dup_conflict,
    dup,
    nonconsec,
    cand,
    conf,
};

struct AcquisitionDiag {
    uint32_t last_pps_period_us = 0;
    uint32_t rmc_start_phase_us = 0;
    uint32_t rmc_end_phase_us = 0;
    AcqOutcome last_outcome = AcqOutcome::none;
    bool cadence_ok = false;
    bool has_pps_period = false;
    bool has_rmc_phase = false;
    bool has_rmc_sample = false;
    bool rmc_fractional = false;
};

const char* acqOutcomeName(AcqOutcome outcome);
void formatAcquisitionDiag(char* output, size_t capacity, const State& state,
                           const Pulse& pulse, const AcquisitionDiag& diag,
                           uint32_t stall_count);
#endif

int64_t toUnix(const nmea::Utc& utc);
nmea::Utc fromUnix(int64_t seconds);

class Timebase {
public:
    static constexpr uint32_t gps_timeout_us = 3000000;
    static constexpr uint32_t pps_timeout_us = 1500000;
    // Continuous 24-hour qualified holdover window after loss of GPS/PPS lock.
    static constexpr uint32_t holdover_window_s = 24UL * 3600UL;
    // Receiver contract: 1 Hz navigation, whole-second RMC following its PPS.
    static constexpr uint32_t rmc_min_us = 20000;
    static constexpr uint32_t rmc_max_us = 900000;
    const State& state() const { return state_; }
    SatelliteStatus& satelliteStatus() { return state_.satellites; }
#if defined(AAC_GPS_ACQ_DIAG)
    const AcquisitionDiag& acquisitionDiag() const { return acq_diag_; }
#endif
    void poll(const Pulse& pulse, uint32_t now_us);
    void receive(nmea::Result result, const nmea::Utc& utc, char status,
                 const Reception& reception, uint32_t now_us);
    // A UART servicing gap makes buffered sentence timing untrustworthy.
    void discardAssociation();
private:
    void unlock(uint32_t now_us);
    void enterHoldover(uint32_t now_us);
    void advanceHoldover(uint32_t now_us);
    State state_;
    Pulse pulse_;
    uint32_t last_gps_us_ = 0;
    uint32_t last_association_us_ = 0;
    uint32_t last_poll_us_ = 0;
    uint32_t last_qualified_pps_us_ = 0;
    uint32_t holdover_last_tick_us_ = 0;
    uint32_t holdover_subsecond_us_ = 0;
    uint32_t holdover_elapsed_subsecond_us_ = 0;
    bool has_poll_us_ = false;
    bool cadence_ok_ = false;
    bool candidate_ = false;
    bool confirmed_ = false;
    uint32_t candidate_sequence_ = 0;
    int64_t candidate_utc_ = 0;
#if defined(AAC_GPS_ACQ_DIAG)
    AcquisitionDiag acq_diag_;
#endif
};
}
