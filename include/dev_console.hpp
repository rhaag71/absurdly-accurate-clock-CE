#pragma once

#include <cstddef>
#include <cstdint>

namespace gps_input { struct FaultControls; }

namespace dev_console {
class Console;
enum class Command : uint8_t {
    status, set_time, reset,
    fault_status, gps_off, gps_on, pps_off, pps_on,
    rmc_bad_checksum, rmc_early, rmc_late, rmc_normal, fault_clear,
    brightness_status, brightness_set, color_status, color_set,
    transfer_status, transfer_set, temporal_dither_status, temporal_dither_set,
    temporal_dither_rate_status, temporal_dither_rate_set,
    pattern_status, pattern_set, ramp_set,
    presentation_status, presentation_set,
    status_proof_set, holdover_proof_set, day_proof_set, level_proof_set,
    birthday_status, birthday_set,
    july4_set, halloween_set, christmas_set,
};
using CommandHandler = void (*)(void*, Command, int64_t, Console&);
// Pull-based multi-line response generator called incrementally as transmit
// buffer capacity becomes available. Return true while more steps remain.
using ResponseProducer = bool (*)(void*, size_t, Console&);

class Console {
public:
    bool inConsole() const { return console_mode_; }
    bool isStreaming() const { return hasActiveStream() || prompt_pending_; }
    bool hasPendingOutput() const {
        return response_used_ != 0 || hasActiveStream() || prompt_pending_ ||
               (!console_mode_ && diag_used_ != 0);
    }
    size_t responseFree() const { return response_capacity - response_used_; }
    uint32_t diagnosticBytesDropped() const { return diagnostic_drops_; }
    uint32_t responseBytesDropped() const { return response_drops_; }

    void queueDiagnostic(const char* message);
    bool nextOutput(char& byte);
    void receive(char byte, CommandHandler handler, void* context);
    void write(const char* text);
    void writeLine(const char* text);
    void startStaticStream(const char* const* lines, size_t line_count);
    void startStream(ResponseProducer producer, void* context);

private:
    static constexpr size_t diagnostic_capacity = 1024;
    static constexpr size_t response_capacity = 512;
    // Minimum free response bytes required before pulling the next generated
    // line from a dynamic producer; keeps every bounded line drop-free.
    static constexpr size_t stream_producer_headroom = 128;
    static constexpr size_t line_capacity = 80;

    bool hasActiveStream() const {
        return stream_index_ < stream_line_count_ || stream_producer_ != nullptr;
    }
    void clearStream();
    void pumpStream();
    void enterConsole();
    void returnToMonitor();
    void execute(CommandHandler handler, void* context);
    void prompt();
    void clearDiagnostics();
    bool pushResponse(char byte);
    bool pushDiagnostic(char byte);
    bool parseTime(const char* date, const char* time, int64_t& epoch) const;

    char line_[line_capacity] = {};
    size_t line_length_ = 0;
    char diagnostics_[diagnostic_capacity] = {};
    size_t diag_head_ = 0, diag_tail_ = 0, diag_used_ = 0;
    char responses_[response_capacity] = {};
    size_t response_head_ = 0, response_tail_ = 0, response_used_ = 0;
    const char* const* stream_lines_ = nullptr;
    size_t stream_line_count_ = 0;
    size_t stream_index_ = 0;
    size_t stream_line_offset_ = 0;
    ResponseProducer stream_producer_ = nullptr;
    void* stream_context_ = nullptr;
    uint32_t diagnostic_drops_ = 0;
    uint32_t response_drops_ = 0;
    bool console_mode_ = false;
    bool ignore_lf_ = false;
    bool line_overflow_ = false;
    bool prompt_pending_ = false;
};

// Keep the receiver-control report consistent between firmware and host tests.
void writeFaultStatus(const gps_input::FaultControls& faults, Console& console);
}
