#include <Arduino.h>
#include <cstring>
#include <cstdio>
#include <hardware/watchdog.h>
#include "watchdog_policy.hpp"
#include "clock_state.hpp"
#include "monotonic_time.hpp"
#include "ce_config.hpp"
#include "gps_input_source.hpp"
#include "display_selection.hpp"
#include "display_output.hpp"
#include "presentation_state.hpp"
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
#include "dev_console.hpp"
#if defined(AAC_DISPLAY_WS2812)
#include "display_transfer.hpp"
#include "informational_overlay.hpp"
#include "special_day.hpp"
#include "ws2812_clock_color.hpp"
#include "ws2812_temporal_dither.hpp"
#include "ws2812_test_pattern.hpp"
#endif
#elif defined(AAC_DISPLAY_WS2812)
#include "display_time.hpp"
#include "presentation_demo.hpp"
#include "prod_console.hpp"
#include "special_day.hpp"
#endif

namespace {
clock_model::Timebase timebase;
nmea::RmcParser parser;
nmea::GgaParser gga_parser;
gps_input::Selected input;
uint32_t last_heartbeat_ms = 0;
bool heartbeat_on = true;
bool watchdog_boot = false; // Latched once in setup; never cleared on acquisition.
uint32_t last_timebase_poll_us = 0;
bool timebase_poll_seen = false;
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
dev_console::Console development_console;
#elif defined(AAC_DISPLAY_WS2812)
prod_console::Console production_console;
#endif

void pollTimebase(const clock_model::Pulse& pulse, uint32_t candidate_us) {
    if (!timebase_poll_seen) {
        last_timebase_poll_us = candidate_us;
        timebase_poll_seen = true;
    } else {
        last_timebase_poll_us = clock_model::nondecreasingTimestamp(
            candidate_us, last_timebase_poll_us);
    }
    timebase.poll(pulse, last_timebase_poll_us);
}

// Production monitor keeps the inherited bounded asynchronous output queue
// when no WS2812 production service console is selected.
#if defined(AAC_BUILD_PROFILE_PRODUCTION) && !defined(AAC_DISPLAY_WS2812)
char usb_queue[1024];
uint32_t diagnostic_drops = 0;
size_t usb_head = 0, usb_tail = 0, usb_used = 0;
void queueDiagnostic(const char* message) {
    const size_t length = std::strlen(message);
    if (length > sizeof(usb_queue) - usb_used) { ++diagnostic_drops; return; }
    for (size_t i = 0; i < length; ++i) {
        usb_queue[usb_head] = message[i];
        usb_head = (usb_head + 1) % sizeof(usb_queue);
    }
    usb_used += length;
}
#endif
void diagnostic(const char* message) {
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
    development_console.queueDiagnostic(message);
#elif defined(AAC_DISPLAY_WS2812)
    production_console.queueDiagnostic(message);
#else
    queueDiagnostic(message);
#endif
    static appliance::WatchdogDiagnostic reset_report;
    if (reset_report.next(watchdog_boot)) {
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
        development_console.queueDiagnostic("RESET=WATCHDOG\r\n");
#elif defined(AAC_DISPLAY_WS2812)
        production_console.queueDiagnostic("RESET=WATCHDOG\r\n");
#else
        queueDiagnostic("RESET=WATCHDOG\r\n");
#endif
    }
}
void reportTransitions() {
    static bool gps = false, locked = false;
    static clock_model::TimeQuality last_quality = clock_model::TimeQuality::unsynced;
    static uint32_t last_holdover_elapsed_s = 0;
    const auto& state = timebase.state();
    if (state.gps_valid && !gps) diagnostic("RMC UTC data acquired\r\n");
    if (!state.gps_valid && gps) diagnostic("RMC UTC data lost\r\n");
    if (state.pps_locked && !locked) {
        char message[96];
        snprintf(message, sizeof(message),
                 "PPS synchronization acquired; RMC end +%lu ms (preceding PPS)\r\n",
                 static_cast<unsigned long>(state.rmc_phase_us / 1000));
        diagnostic(message);
    }
    if (!state.pps_locked && locked) diagnostic("PPS synchronization lost\r\n");
    if (state.quality != last_quality) {
        if (state.quality == clock_model::TimeQuality::holdover) {
            diagnostic("Timing: HOLDOVER entered (estimated UTC active)\r\n");
        } else if (state.quality == clock_model::TimeQuality::holdover_expired) {
            diagnostic("Timing: HOLDOVER_EXPIRED (24h reached; best-effort unqualified UTC)\r\n");
        } else if (state.quality == clock_model::TimeQuality::locked &&
                   (last_quality == clock_model::TimeQuality::holdover ||
                    last_quality == clock_model::TimeQuality::holdover_expired)) {
            char message[112];
            const unsigned long hours = last_holdover_elapsed_s / 3600UL;
            const unsigned minutes = static_cast<unsigned>((last_holdover_elapsed_s % 3600UL) / 60UL);
            const unsigned seconds = static_cast<unsigned>(last_holdover_elapsed_s % 60UL);
            snprintf(message, sizeof(message),
                     "Timing: REQUALIFIED from holdover (elapsed %02lu:%02u:%02u); GPS/PPS locked\r\n",
                     hours, minutes, seconds);
            diagnostic(message);
        }
        last_quality = state.quality;
    }
    if (state.inHoldover()) last_holdover_elapsed_s = state.holdover_elapsed_s;
    gps = state.gps_valid;
    locked = state.pps_locked;
}

#if defined(AAC_DISPLAY_STDOUT)
class UsbDisplaySink final : public display_output::Sink {
public:
    display_output::Availability availability(size_t required) const override {
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
        if (development_console.inConsole()) return display_output::Availability::quiet;
        if (development_console.hasPendingOutput()) return display_output::Availability::blocked;
#elif defined(AAC_DISPLAY_WS2812)
        if (production_console.inConsole()) return display_output::Availability::quiet;
        if (production_console.hasPendingOutput()) return display_output::Availability::blocked;
#else
        if (usb_used != 0) return display_output::Availability::blocked;
#endif
        return Serial && Serial.availableForWrite() >= static_cast<int>(required)
            ? display_output::Availability::ready : display_output::Availability::blocked;
    }
    bool write(const uint8_t* bytes, size_t length) override {
        return availability(length) == display_output::Availability::ready &&
               Serial.write(bytes, length) == length;
    }
};
UsbDisplaySink usb_display_sink;
#if defined(AAC_DISPLAY_VFD)
#if defined(AAC_DISPLAY_WS2812)
display_selection::Selected display{
    stdout_display::Driver{usb_display_sink}, clock_display::Pd2200Backend{},
    ws2812_display::Driver{}};
#else
display_selection::Selected display{
    stdout_display::Driver{usb_display_sink}, clock_display::Pd2200Backend{}};
#endif
#elif defined(AAC_DISPLAY_WS2812)
display_selection::Selected display{
    stdout_display::Driver{usb_display_sink}, ws2812_display::Driver{}};
#else
display_selection::Selected display{stdout_display::Driver{usb_display_sink}};
#endif
#elif defined(AAC_DISPLAY_VFD)
#if defined(AAC_DISPLAY_WS2812)
display_selection::Selected display{
    clock_display::Pd2200Backend{}, ws2812_display::Driver{}};
#else
display_selection::Selected display{clock_display::Pd2200Backend{}};
#endif
#elif defined(AAC_DISPLAY_WS2812)
display_selection::Selected display{ws2812_display::Driver{}};
#endif
uint32_t last_service_us = 0;
bool discard_rx = true; // Startup delays buffered bytes without arrival timestamps.
clock_model::Reception reception;
#if defined(AAC_GPS_ACQ_DIAG)
uint32_t loop_stall_count = 0;
uint32_t last_acq_diag_ms = 0;
#endif

#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
#if defined(AAC_DISPLAY_WS2812)
void writeTransferStatus(dev_console::Console& console) {
    char line[64];
    snprintf(line, sizeof(line), "WS2812 transfer: %s",
             display_appearance::transferModeName(
                 display_appearance::transferMode()));
    console.writeLine(line);
}

void writePatternStatus(dev_console::Console& console) {
    char line[80];
    const auto pattern = ws2812_display::testPattern();
    snprintf(line, sizeof(line), "WS2812 pattern: %s",
             ws2812_display::testPatternName(pattern));
    console.writeLine(line);
    if (ws2812_display::isRamp(pattern))
        console.writeLine("Ramp codes: 0..31, unity brightness for transfer comparison");
    else if (pattern == ws2812_display::TestPattern::amber)
        console.writeLine("Amber reference uses RGB(255,96,0) at brightness 6");
    else {
        snprintf(line, sizeof(line), "WS2812 brightness: %u/255",
                 ws2812_display::brightness());
        console.writeLine(line);
    }
}

void writePresentationStatus(dev_console::Console& console) {
    char line[64];
    snprintf(line, sizeof(line), "WS2812 proof: %s",
             ws2812_display::proofModeName(ws2812_display::proofMode()));
    console.writeLine(line);
}

void writeBirthdayStatus(dev_console::Console& console) {
    const presentation::State current{
        timebase.state(), {}, micros(), ce_config::civil_timezone};
    const auto live_theme = special_day::resolveTheme(current);
    const auto demo_mode = special_day::demoMode();
    const auto active_theme = special_day::effectiveTheme(live_theme, demo_mode);
    char line[96];
    snprintf(line, sizeof(line),
             "Special day: demo=%s live=%s active=%s",
             special_day::demoModeName(demo_mode),
             special_day::themeName(live_theme),
             special_day::themeName(active_theme));
    console.writeLine(line);
}
#endif

void restartSimulator(int64_t utc_seconds) {
    input.abortPending();
    timebase = clock_model::Timebase{};
    parser = nmea::RmcParser{};
    gga_parser = nmea::GgaParser{};
    reception = {};
    discard_rx = false;
    input.startAt(micros(), utc_seconds);
    last_timebase_poll_us = 0;
    timebase_poll_seen = false;
}

bool streamStatusResponse(void*, size_t step, dev_console::Console& console) {
    const auto& state = timebase.state();
    char line[96];
    switch (step) {
    case 0:
        console.writeLine("Input source: SIMULATED");
        return true;
    case 1:
        if (state.utc_valid) {
            snprintf(line, sizeof(line),
                     "Authoritative UTC: %04u-%02u-%02u %02u:%02u:%02u UTC",
                     state.utc.year, state.utc.month, state.utc.day,
                     state.utc.hour, state.utc.minute, state.utc.second);
            console.writeLine(line);
        } else if (state.inHoldover()) {
            const auto& est = state.holdover_utc;
            snprintf(line, sizeof(line),
                     "Estimated UTC: %04u-%02u-%02u %02u:%02u:%02u UTC (not GPS/PPS-qualified)",
                     est.year, est.month, est.day, est.hour, est.minute, est.second);
            console.writeLine(line);
        } else {
            console.writeLine("Authoritative UTC: INVALID / UNSYNCED");
        }
        return true;
    case 2:
        if (state.utc_valid) {
            console.writeLine("Timing: LOCKED (GPS/PPS-qualified)");
        } else if (state.inHoldover()) {
            const unsigned long hours = state.holdover_elapsed_s / 3600UL;
            const unsigned minutes = static_cast<unsigned>((state.holdover_elapsed_s % 3600UL) / 60UL);
            const unsigned seconds = static_cast<unsigned>(state.holdover_elapsed_s % 60UL);
            snprintf(line, sizeof(line),
                     "Timing: %s elapsed %02lu:%02u:%02u (24:00:00 window)",
                     clock_model::timeQualityName(state.quality),
                     hours, minutes, seconds);
            console.writeLine(line);
        } else {
            console.writeLine(state.pps_present || state.gps_valid
                ? "Timing: ACQUIRING (simulated input)"
                : "Timing: UNSYNCED");
        }
        return true;
    case 3:
        snprintf(line, sizeof(line),
                 "quality=%s gps_valid=%u pps_present=%u pps_locked=%u utc_valid=%u",
                 clock_model::timeQualityName(state.quality),
                 state.gps_valid, state.pps_present, state.pps_locked, state.utc_valid);
        console.writeLine(line);
        return true;
    case 4: {
        uint32_t sampled_us = micros();
        const auto pulse = input.snapshot(sampled_us);
        snprintf(line, sizeof(line), "PPS sequence: %lu",
                 static_cast<unsigned long>(pulse.sequence));
        console.writeLine(line);
        snprintf(line, sizeof(line), "RMC status=%c completion phase=%lu us",
                 state.rmc_status, static_cast<unsigned long>(state.rmc_phase_us));
        console.writeLine(line);
        return true;
    }
    case 5:
        if (state.satellites.valid) {
            snprintf(line, sizeof(line), "Satellites used: %u", state.satellites.used);
            console.writeLine(line);
        } else {
            console.writeLine("Satellite status: unavailable");
        }
        return true;
    case 6:
        if (input.receiverUtcValid()) {
            const auto receiver_utc = clock_model::fromUnix(input.receiverUtcSeconds());
            snprintf(line, sizeof(line),
                     "Synthetic receiver label: %04u-%02u-%02u %02u:%02u:%02u UTC",
                     receiver_utc.year, receiver_utc.month, receiver_utc.day,
                     receiver_utc.hour, receiver_utc.minute, receiver_utc.second);
            console.writeLine(line);
        } else {
            console.writeLine("Synthetic receiver label: waiting for first PPS");
        }
        return true;
    case 7:
        snprintf(line, sizeof(line), "Diagnostic bytes dropped: %lu",
                 static_cast<unsigned long>(development_console.diagnosticBytesDropped()));
        console.writeLine(line);
        snprintf(line, sizeof(line), "Console response bytes dropped: %lu",
                 static_cast<unsigned long>(development_console.responseBytesDropped()));
        console.writeLine(line);
#if defined(AAC_DISPLAY_WS2812)
        return true;
    case 8:
        writeTransferStatus(console);
        return true;
    case 9:
        writePatternStatus(console);
        return true;
    case 10:
        writePresentationStatus(console);
        {
            const auto color = ws2812_display::clockColor();
            snprintf(line, sizeof(line), "Logical clock RGB: %u %u %u",
                     static_cast<unsigned>(color.red),
                     static_cast<unsigned>(color.green),
                     static_cast<unsigned>(color.blue));
            console.writeLine(line);
        }
        return true;
    case 11:
        writeBirthdayStatus(console);
        return false;
#else
        return false;
#endif
    default:
        return false;
    }
}

void consoleCommand(void*, dev_console::Command command, int64_t utc_seconds,
                    dev_console::Console& console) {
#if defined(AAC_DISPLAY_WS2812)
    if (command == dev_console::Command::brightness_status) {
        char line[48];
        snprintf(line, sizeof(line), "WS2812 brightness: %u/255", ws2812_display::brightness());
        console.writeLine(line);
    } else if (command == dev_console::Command::brightness_set) {
        ws2812_display::setBrightness(static_cast<uint8_t>(utc_seconds));
        char line[48];
        snprintf(line, sizeof(line), "WS2812 brightness set to %u/255", ws2812_display::brightness());
        console.writeLine(line);
    } else if (command == dev_console::Command::transfer_status ||
               command == dev_console::Command::transfer_set) {
        if (command == dev_console::Command::transfer_set)
            display_appearance::setTransferMode(
                static_cast<display_appearance::TransferMode>(utc_seconds));
        writeTransferStatus(console);
    } else if (command == dev_console::Command::temporal_dither_status ||
               command == dev_console::Command::temporal_dither_set) {
        if (command == dev_console::Command::temporal_dither_set)
            ws2812_display::setTemporalDitherMode(
                static_cast<ws2812_display::TemporalDitherMode>(utc_seconds));
        char line[72];
        snprintf(line, sizeof(line), "WS2812 temporal dithering: %s (requested %u Hz)",
                 ws2812_display::temporalDitherModeName(
                     ws2812_display::temporalDitherMode()),
                 static_cast<unsigned>(ws2812_display::temporalDitherRefreshSchedule().rateHz()));
        console.writeLine(line);
    } else if (command == dev_console::Command::temporal_dither_rate_set) {
        auto& schedule = ws2812_display::temporalDitherRefreshSchedule();
        const uint16_t rate_hz = static_cast<uint16_t>(utc_seconds);
        if (schedule.setRateHz(rate_hz, micros())) {
            char line[72];
            snprintf(line, sizeof(line), "WS2812 dither target set to %u Hz; statistics reset",
                     static_cast<unsigned>(schedule.rateHz()));
            console.writeLine(line);
        } else {
            console.writeLine("Rejected: dither rate must be 50-110 Hz (120 Hz exceeds calculated lifecycle)");
        }
    } else if (command == dev_console::Command::temporal_dither_rate_status) {
        auto& schedule = ws2812_display::temporalDitherRefreshSchedule();
        const auto stats = schedule.takeStatistics();
        char line[128];
        const uint32_t measured_hz_x10 = stats.interval_average_us == 0U
            ? 0U : 10000000U / stats.interval_average_us;
        snprintf(line, sizeof(line),
                 "Dither target %u Hz (%lu us); measured %lu.%lu Hz from %u intervals",
                 static_cast<unsigned>(stats.rate_hz),
                 static_cast<unsigned long>(stats.interval_us),
                 static_cast<unsigned long>(measured_hz_x10 / 10U),
                 static_cast<unsigned long>(measured_hz_x10 % 10U),
                 static_cast<unsigned>(stats.interval_samples));
        console.writeLine(line);
        snprintf(line, sizeof(line),
                 "Frame interval us min/avg/max %lu/%lu/%lu; eligibility->launch avg/max %lu/%lu us",
                 static_cast<unsigned long>(stats.interval_min_us),
                 static_cast<unsigned long>(stats.interval_average_us),
                 static_cast<unsigned long>(stats.interval_max_us),
                 static_cast<unsigned long>(stats.latency_average_us),
                 static_cast<unsigned long>(stats.latency_max_us));
        console.writeLine(line);
        snprintf(line, sizeof(line),
                 "Frames %lu; skipped %lu; DMA-busy %lu; output-lease busy %lu",
                 static_cast<unsigned long>(stats.frames_started),
                 static_cast<unsigned long>(stats.missed_intervals),
                 static_cast<unsigned long>(stats.dma_busy_conflicts),
                 static_cast<unsigned long>(stats.output_busy_conflicts));
        console.writeLine(line);
    } else if (command == dev_console::Command::pattern_status ||
               command == dev_console::Command::pattern_set ||
               command == dev_console::Command::ramp_set) {
        if (command != dev_console::Command::pattern_status) {
            ws2812_display::setProofMode(ws2812_display::ProofMode::normal);
            ws2812_display::setTestPattern(
                static_cast<ws2812_display::TestPattern>(utc_seconds));
        }
        writePatternStatus(console);
    } else if (command == dev_console::Command::presentation_status ||
               command == dev_console::Command::presentation_set) {
        if (command == dev_console::Command::presentation_set) {
            ws2812_display::setTestPattern(ws2812_display::TestPattern::clock);
            ws2812_display::setProofMode(
                static_cast<ws2812_display::ProofMode>(utc_seconds));
        }
        writePresentationStatus(console);
    } else if (command == dev_console::Command::status_proof_set) {
        ws2812_display::setTestPattern(ws2812_display::TestPattern::clock);
        const auto proof = static_cast<informational_overlay::HealthProof>(
            static_cast<uint8_t>(utc_seconds));
        informational_overlay::setHealthProof(proof);
        console.writeLine("Overlay health proof updated (timebase unchanged)");
    } else if (command == dev_console::Command::holdover_proof_set) {
        ws2812_display::setTestPattern(ws2812_display::TestPattern::clock);
        informational_overlay::setHoldoverProof(
            utc_seconds ? informational_overlay::HoldoverProof::on
                        : informational_overlay::HoldoverProof::live);
        console.writeLine("Overlay holdover proof updated (timebase unchanged)");
    } else if (command == dev_console::Command::level_proof_set) {
        ws2812_display::setTestPattern(ws2812_display::TestPattern::clock);
        informational_overlay::setLevelProof(static_cast<int>(utc_seconds));
        console.writeLine("Stable red level proof updated (lvl off restores overlays)");
    } else if (command == dev_console::Command::day_proof_set) {
        ws2812_display::setTestPattern(ws2812_display::TestPattern::clock);
        informational_overlay::setDayProof(static_cast<uint8_t>(utc_seconds));
        console.writeLine("Calendar marker proof updated (timebase unchanged)");
    } else if (command == dev_console::Command::birthday_status) {
        writeBirthdayStatus(console);
    } else if (command == dev_console::Command::birthday_set) {
        if (utc_seconds == 0) {
            special_day::setDemoMode(special_day::DemoMode::live);
            console.writeLine("Birthday demo: LIVE calendar mode (timebase unchanged)");
        } else if (utc_seconds == 1) {
            ws2812_display::setTestPattern(ws2812_display::TestPattern::clock);
            ws2812_display::setProofMode(ws2812_display::ProofMode::normal);
            special_day::setDemoMode(special_day::DemoMode::birthday);
            console.writeLine("Birthday demo: ON (persistent candles; timebase unchanged)");
        } else if (utc_seconds == 2) {
            ws2812_display::setTestPattern(ws2812_display::TestPattern::clock);
            ws2812_display::setProofMode(ws2812_display::ProofMode::normal);
            special_day::requestDemoTrigger(special_day::DemoTrigger::birthday_cake);
            console.writeLine("Birthday demo: CAKE triggered (returns to candles; timebase unchanged)");
        } else if (utc_seconds == 3) {
            ws2812_display::setTestPattern(ws2812_display::TestPattern::clock);
            ws2812_display::setProofMode(ws2812_display::ProofMode::normal);
            special_day::requestDemoTrigger(special_day::DemoTrigger::birthday_balloons);
            console.writeLine("Birthday demo: BALLOONS triggered (returns to candles; timebase unchanged)");
        } else if (utc_seconds == 4) {
            special_day::setDemoMode(special_day::DemoMode::off);
            console.writeLine("Birthday demo: OFF (normal presentation; timebase unchanged)");
        }
        writeBirthdayStatus(console);
    } else if (command == dev_console::Command::july4_set ||
               command == dev_console::Command::halloween_set ||
               command == dev_console::Command::christmas_set) {
        const bool is_j4 = command == dev_console::Command::july4_set;
        const bool is_hw = command == dev_console::Command::halloween_set;
        if (utc_seconds == 0) {
            special_day::setDemoMode(special_day::DemoMode::live);
            console.writeLine("Holiday demo: LIVE calendar mode (timebase unchanged)");
        } else if (utc_seconds == 4) {
            special_day::setDemoMode(special_day::DemoMode::off);
            console.writeLine("Holiday demo: OFF (normal presentation; timebase unchanged)");
        } else {
            ws2812_display::setTestPattern(ws2812_display::TestPattern::clock);
            ws2812_display::setProofMode(ws2812_display::ProofMode::normal);
            if (utc_seconds == 1) {
                special_day::setDemoMode(
                    is_j4 ? special_day::DemoMode::independence_day
                          : (is_hw ? special_day::DemoMode::halloween
                                   : special_day::DemoMode::christmas));
                console.writeLine(
                    is_j4 ? "July 4 demo: ON (patriotic presentation; timebase unchanged)"
                          : (is_hw ? "Halloween demo: ON (orange/purple presentation; timebase unchanged)"
                                   : "Christmas demo: ON (tree, snowflake, snowfall; timebase unchanged)"));
            } else if (utc_seconds == 2) {
                special_day::requestDemoTrigger(
                    is_j4 ? special_day::DemoTrigger::july4_flag
                          : (is_hw ? special_day::DemoTrigger::halloween_pumpkin
                                   : special_day::DemoTrigger::christmas_scroll));
                console.writeLine(
                    is_j4 ? "July 4 demo: FLAG triggered (timebase unchanged)"
                          : (is_hw ? "Halloween demo: PUMPKIN triggered (timebase unchanged)"
                                   : "Christmas demo: SCROLL triggered (timebase unchanged)"));
            }
        }
        writeBirthdayStatus(console);
    } else if (command == dev_console::Command::color_status ||
               command == dev_console::Command::color_set) {
        if (command == dev_console::Command::color_set) {
            const uint32_t packed = static_cast<uint32_t>(utc_seconds);
            ws2812_display::setClockColor({
                static_cast<uint8_t>((packed >> 16) & 0xffu),
                static_cast<uint8_t>((packed >> 8) & 0xffu),
                static_cast<uint8_t>(packed & 0xffu)});
        }
        const auto color = ws2812_display::clockColor();
        char line[64];
        snprintf(line, sizeof(line), "Logical clock RGB: %u %u %u",
                 static_cast<unsigned>(color.red),
                 static_cast<unsigned>(color.green),
                 static_cast<unsigned>(color.blue));
        console.writeLine(line);
    } else
#endif
    if (command == dev_console::Command::set_time) {
        restartSimulator(utc_seconds);
        const auto utc = clock_model::fromUnix(utc_seconds);
        char line[80];
        snprintf(line, sizeof(line),
                 "Simulator restarting at %04u-%02u-%02u %02u:%02u:%02u UTC",
                 utc.year, utc.month, utc.day, utc.hour, utc.minute, utc.second);
        console.writeLine(line);
    } else if (command == dev_console::Command::reset) {
        restartSimulator(ce_config::simulated_gps_pps.initial_utc_seconds);
        console.writeLine("Simulator reset; reacquiring UTC");
    } else if (command == dev_console::Command::status) {
        console.startStream(streamStatusResponse, nullptr);
    } else if (command == dev_console::Command::fault_status) {
        dev_console::writeFaultStatus(input.faults(), console);
    } else if (command == dev_console::Command::fault_clear) {
        input.clearFaults();
        console.writeLine("Fault controls cleared; receiver continues");
    } else if (command == dev_console::Command::gps_off) {
        input.setGpsMessages(false);
        console.writeLine("Simulated GPS messages OFF");
    } else if (command == dev_console::Command::gps_on) {
        input.setGpsMessages(true);
        console.writeLine("Simulated GPS messages ON");
    } else if (command == dev_console::Command::pps_off) {
        input.setPpsOutput(false);
        console.writeLine("Simulated PPS output OFF");
    } else if (command == dev_console::Command::pps_on) {
        input.setPpsOutput(true);
        console.writeLine("Simulated PPS output ON");
    } else if (command == dev_console::Command::rmc_bad_checksum) {
        input.setRmcMode(gps_input::RmcMode::bad_checksum);
        console.writeLine("Simulated RMC mode: BAD-CHECKSUM");
    } else if (command == dev_console::Command::rmc_early) {
        input.setRmcMode(gps_input::RmcMode::early);
        console.writeLine("Simulated RMC mode: EARLY (5 ms after PPS)");
    } else if (command == dev_console::Command::rmc_late) {
        input.setRmcMode(gps_input::RmcMode::late);
        console.writeLine("Simulated RMC mode: LATE (880 ms after PPS)");
    } else if (command == dev_console::Command::rmc_normal) {
        input.setRmcMode(gps_input::RmcMode::normal);
        console.writeLine("Simulated RMC mode: NORMAL");
    }
}

void serviceConsoleInput() {
    for (unsigned i = 0; i < 32 && Serial.available() > 0; ++i) {
        if (development_console.isStreaming()) break;
        const int received = Serial.read();
        if (received < 0) break;
        development_console.receive(static_cast<char>(received), consoleCommand, nullptr);
    }
}
#elif defined(AAC_DISPLAY_WS2812)
bool streamProdStatusResponse(void*, size_t step, prod_console::Console& console) {
    const auto& state = timebase.state();
    char line[112];
    switch (step) {
    case 0:
#if defined(AAC_DISPLAY_STDOUT)
        snprintf(line, sizeof(line), "Firmware: %s (production, WS2812+STDOUT)",
                 ce_config::firmware_version);
#else
        snprintf(line, sizeof(line), "Firmware: %s (production, WS2812)",
                 ce_config::firmware_version);
#endif
        console.writeLine(line);
        return true;
    case 1:
        if (state.utc_valid) {
            snprintf(line, sizeof(line),
                     "UTC: %04u-%02u-%02u %02u:%02u:%02u UTC",
                     state.utc.year, state.utc.month, state.utc.day,
                     state.utc.hour, state.utc.minute, state.utc.second);
            console.writeLine(line);
        } else if (state.inHoldover()) {
            const auto& est = state.holdover_utc;
            snprintf(line, sizeof(line),
                     "UTC: %04u-%02u-%02u %02u:%02u:%02u UTC (estimated)",
                     est.year, est.month, est.day, est.hour, est.minute, est.second);
            console.writeLine(line);
        } else {
            console.writeLine("UTC: INVALID / UNSYNCED");
        }
        return true;
    case 2:
        if (state.hasTime()) {
            const auto local = presentation::convertUtcForDisplay(
                state.displayUtc(), ce_config::civil_timezone);
            snprintf(line, sizeof(line),
                     "Local: %04u-%02u-%02u %02u:%02u:%02u %s (%s, DST %s)",
                     local.civil.year, local.civil.month, local.civil.day,
                     local.civil.hour, local.civil.minute, local.civil.second,
                     local.label, presentation::zoneName(ce_config::civil_timezone),
                     local.daylight ? "ON" : "OFF");
            console.writeLine(line);
        } else {
            snprintf(line, sizeof(line), "Local: unavailable (%s)",
                     presentation::zoneName(ce_config::civil_timezone));
            console.writeLine(line);
        }
        return true;
    case 3:
        if (state.inHoldover()) {
            const unsigned long hours = state.holdover_elapsed_s / 3600UL;
            const unsigned minutes = static_cast<unsigned>((state.holdover_elapsed_s % 3600UL) / 60UL);
            const unsigned seconds = static_cast<unsigned>(state.holdover_elapsed_s % 60UL);
            snprintf(line, sizeof(line),
                     "Time quality: %s (elapsed %02lu:%02u:%02u / 24:00:00)",
                     clock_model::timeQualityName(state.quality),
                     hours, minutes, seconds);
            console.writeLine(line);
        } else {
            snprintf(line, sizeof(line), "Time quality: %s",
                     clock_model::timeQualityName(state.quality));
            console.writeLine(line);
        }
        return true;
    case 4:
        if (state.satellites.valid) {
            snprintf(line, sizeof(line), "GPS: %s | Satellites: %u",
                     state.gps_valid ? "valid" : "invalid",
                     static_cast<unsigned>(state.satellites.used));
        } else {
            snprintf(line, sizeof(line), "GPS: %s | Satellites: unavailable",
                     state.gps_valid ? "valid" : "invalid");
        }
        console.writeLine(line);
        return true;
    case 5:
        snprintf(line, sizeof(line), "PPS: %s | Locked: %s | RMC phase: %lu ms",
                 state.pps_present ? "present" : "absent",
                 state.pps_locked ? "yes" : "no",
                 static_cast<unsigned long>(state.rmc_phase_us / 1000UL));
        console.writeLine(line);
        return true;
    case 6:
        snprintf(line, sizeof(line), "Watchdog reset: %s",
                 watchdog_boot ? "YES" : "NO");
        console.writeLine(line);
        return true;
    case 7: {
        const presentation::State current{
            state, {}, micros(), ce_config::civil_timezone};
        const auto live_theme = special_day::resolveTheme(current);
        const char* live_name = live_theme == special_day::Theme::none
                                    ? "normal"
                                    : special_day::themeName(live_theme);
        if (presentation_demo::isDemoActive()) {
            const auto req = presentation_demo::currentRequestedDemo();
            const auto scene = presentation_demo::currentActiveScene();
            if (req == presentation_demo::DemoId::all) {
                snprintf(line, sizeof(line),
                         "Presentation: demo all [%s] (live: %s)",
                         presentation_demo::demoName(scene), live_name);
            } else {
                snprintf(line, sizeof(line),
                         "Presentation: demo %s (live: %s)",
                         presentation_demo::demoName(scene), live_name);
            }
        } else {
            snprintf(line, sizeof(line), "Presentation: live (%s)", live_name);
        }
        console.writeLine(line);
        return false;
    }
    default:
        return false;
    }
}

void prodConsoleCommand(void*, prod_console::Command command,
                        prod_console::Console& console) {
    using prod_console::Command;
    using presentation_demo::DemoId;
    switch (command) {
    case Command::status:
        console.startStream(streamProdStatusResponse, nullptr);
        break;
    case Command::demo_status:
        if (presentation_demo::isDemoActive()) {
            char line[80];
            snprintf(line, sizeof(line), "Demo active: %s (scene: %s)",
                     presentation_demo::demoName(
                         presentation_demo::currentRequestedDemo()),
                     presentation_demo::demoName(
                         presentation_demo::currentActiveScene()));
            console.writeLine(line);
        } else {
            console.writeLine("No demonstration active (live presentation)");
        }
        break;
    case Command::demo_six_am:
        presentation_demo::requestDemo(DemoId::six_am);
        console.writeLine("Demo started: 6am sunrise (timebase unchanged)");
        break;
    case Command::demo_noon:
        presentation_demo::requestDemo(DemoId::noon);
        console.writeLine("Demo started: noon transition (timebase unchanged)");
        break;
    case Command::demo_six_pm:
        presentation_demo::requestDemo(DemoId::six_pm);
        console.writeLine("Demo started: 6pm evening (timebase unchanged)");
        break;
    case Command::demo_midnight:
        presentation_demo::requestDemo(DemoId::midnight);
        console.writeLine("Demo started: midnight transition + starfield (timebase unchanged)");
        break;
    case Command::demo_birthday:
        presentation_demo::requestDemo(DemoId::birthday);
        console.writeLine("Demo started: birthday presentation (timebase unchanged)");
        break;
    case Command::demo_july4:
        presentation_demo::requestDemo(DemoId::july4);
        console.writeLine("Demo started: Independence Day presentation (timebase unchanged)");
        break;
    case Command::demo_halloween:
        presentation_demo::requestDemo(DemoId::halloween);
        console.writeLine("Demo started: Halloween presentation (timebase unchanged)");
        break;
    case Command::demo_christmas:
        presentation_demo::requestDemo(DemoId::christmas);
        console.writeLine("Demo started: Christmas presentation (timebase unchanged)");
        break;
    case Command::demo_all:
        presentation_demo::requestDemo(DemoId::all);
        console.writeLine("Demo started: full showcase sequence (timebase unchanged)");
        break;
    case Command::demo_stop:
        presentation_demo::requestStop();
        console.writeLine("Demo stopped; restoring live presentation");
        break;
    }
}

void serviceProdConsoleInput() {
    for (unsigned i = 0; i < 32 && Serial.available() > 0; ++i) {
        if (production_console.isStreaming()) break;
        const int received = Serial.read();
        if (received < 0) break;
        production_console.receive(static_cast<char>(received),
                                   prodConsoleCommand, nullptr);
    }
}
#endif

void discardInputAssociation() {
    parser = nmea::RmcParser{};
    gga_parser = nmea::GgaParser{};
    input.abortPending();
    timebase.discardAssociation();
    discard_rx = input.startupDrainRequired();
}

}

void setup() {
    // Read the RP2350 reset cause before arming this boot's watchdog.
    watchdog_boot = watchdog_caused_reboot();
    // Also cover startup stalls.
    // Keep running under debugger halt so a halted main loop can be bench-tested.
    watchdog_enable(appliance::watchdog_timeout_ms, false);
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, HIGH); // Early indication that setup() was reached.
    last_heartbeat_ms = millis();
    Serial.begin(115200); // USB diagnostics; never wait for a connected host.
    if (watchdog_boot) diagnostic("RESET: watchdog\r\n");
    input.begin();
    const presentation::State initial{
        timebase.state(), {}, micros(), ce_config::civil_timezone};
    display.begin(initial);
    input.start(micros());
    discard_rx = input.startupDrainRequired();
    diagnostic(input.diagnosticLine());
    diagnostic("UTC timebase; RMC labels preceding PPS\r\n");
#if defined(AAC_GPS_ACQ_DIAG)
    last_acq_diag_ms = millis();
#endif
    last_service_us = micros();

}

void loop() {
    uint32_t now_us = micros();
    input.poll(now_us);
    auto pulse = input.snapshot(now_us);
    // A stalled main loop cannot safely timestamp already-buffered UART bytes.
    if (uint32_t(now_us - last_service_us) > 20000) {
#if defined(AAC_GPS_ACQ_DIAG)
        ++loop_stall_count;
#endif
        discardInputAssociation();
        reportTransitions();
    }
    if (input.takeDiscontinuity()) {
        discardInputAssociation();
        reportTransitions();
    }
    last_service_us = now_us;
    pollTimebase(pulse, now_us);
    timebase.satelliteStatus().poll(now_us);
    reportTransitions();

    // Bound work so incoming UART traffic cannot starve pulse/display handling.
    for (unsigned i = 0; i < 64; ++i) {
        gps_input::ByteEvent event;
        if (!input.readByte(micros(), event)) break;
        if (discard_rx) continue;
        now_us = event.timestamp_us;
        pulse = event.pulse;
        pollTimebase(pulse, now_us);
        reportTransitions();
        if (event.byte == '$') {
            reception.sequence = pulse.sequence;
            reception.start_us = now_us;
            reception.usable = pulse.seen;
        }
        nmea::Utc utc;
        char status = '?';
        const auto result = parser.receive(event.byte, utc, status);
        timebase.receive(result, utc, status, reception, now_us);
        uint8_t satellites = 0;
        const auto gga_result = gga_parser.receive(event.byte, satellites);
        timebase.satelliteStatus().receive(gga_result, satellites, now_us);
        reportTransitions();
    }
    if (discard_rx && !input.pending(micros())) discard_rx = false;

#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
    serviceConsoleInput();
    for (unsigned i = 0; i < 64; ++i) {
        if (!Serial || Serial.availableForWrite() <= 0) break;
        char byte;
        if (!development_console.nextOutput(byte) ||
            Serial.write(static_cast<uint8_t>(byte)) != 1) break;
    }
#elif defined(AAC_DISPLAY_WS2812)
    serviceProdConsoleInput();
    for (unsigned i = 0; i < 64; ++i) {
        if (!Serial || Serial.availableForWrite() <= 0) break;
        char byte;
        if (!production_console.nextOutput(byte) ||
            Serial.write(static_cast<uint8_t>(byte)) != 1) break;
    }
#else
    for (unsigned i = 0; i < 64 && usb_used > 0; ++i) {
        if (!Serial || Serial.availableForWrite() <= 0 ||
            Serial.write(static_cast<uint8_t>(usb_queue[usb_tail])) != 1) break;
        usb_tail = (usb_tail + 1) % sizeof(usb_queue);
        --usb_used;
    }
#endif
    const uint32_t now = millis();
    if (appliance::heartbeat_due(now, last_heartbeat_ms, watchdog_boot)) {
        last_heartbeat_ms = now;
        heartbeat_on = !heartbeat_on;
        digitalWrite(LED_BUILTIN, heartbeat_on ? HIGH : LOW);
    }
    // Refresh/poll the same pulse snapshot used for visual phase. Neither RMC
    // arrival nor an animation timer can advance the authoritative UTC timebase.
    now_us = micros();
    pulse = input.snapshot(now_us);
    pollTimebase(pulse, now_us);
    timebase.satelliteStatus().poll(now_us);
    reportTransitions();
#if defined(AAC_GPS_ACQ_DIAG)
    if (!timebase.state().pps_locked && uint32_t(now - last_acq_diag_ms) >= 1000U) {
        last_acq_diag_ms = now;
        char acq_line[128];
        clock_model::formatAcquisitionDiag(
            acq_line, sizeof(acq_line), timebase.state(), pulse,
            timebase.acquisitionDiag(), loop_stall_count);
        diagnostic(acq_line);
    }
#endif
    const presentation::State shown{
        timebase.state(), pulse, now_us, ce_config::civil_timezone};
    display.service(shown);
    // Sole recurring feed: all main-loop services completed. Degraded inputs,
    // absent peers and display backpressure are valid states, not reset reasons.
    watchdog_update();
}
