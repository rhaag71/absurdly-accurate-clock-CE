#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "dev_console.hpp"
#include "gps_input_simulated.hpp"

namespace {
struct Calls {
    unsigned status = 0;
    unsigned reset = 0;
    unsigned set_time = 0;
    int64_t epoch = 0;
    gps_input::FaultControls faults;
};

void handler(void* opaque, dev_console::Command command, int64_t epoch,
             dev_console::Console& console) {
    auto& calls = *static_cast<Calls*>(opaque);
    if (command == dev_console::Command::status) {
        ++calls.status;
        console.writeLine("STATUS RESPONSE");
    } else if (command == dev_console::Command::reset) {
        ++calls.reset;
        console.writeLine("RESET RESPONSE");
    } else if (command == dev_console::Command::set_time) {
        ++calls.set_time;
        calls.epoch = epoch;
        console.writeLine("TIME RESPONSE");
    } else if (command == dev_console::Command::fault_status) {
        dev_console::writeFaultStatus(calls.faults, console);
    } else if (command == dev_console::Command::fault_clear) {
        calls.faults = {};
        console.writeLine("Fault controls cleared");
    } else if (command == dev_console::Command::gps_off) {
        calls.faults.gps_messages = false;
    } else if (command == dev_console::Command::gps_on) {
        calls.faults.gps_messages = true;
    } else if (command == dev_console::Command::pps_off) {
        calls.faults.pps_output = false;
    } else if (command == dev_console::Command::pps_on) {
        calls.faults.pps_output = true;
    } else if (command == dev_console::Command::rmc_bad_checksum) {
        calls.faults.rmc_mode = gps_input::RmcMode::bad_checksum;
    } else if (command == dev_console::Command::rmc_early) {
        calls.faults.rmc_mode = gps_input::RmcMode::early;
    } else if (command == dev_console::Command::rmc_late) {
        calls.faults.rmc_mode = gps_input::RmcMode::late;
    } else if (command == dev_console::Command::rmc_normal) {
        calls.faults.rmc_mode = gps_input::RmcMode::normal;
    }
}

void feed(dev_console::Console& console, const char* text, Calls& calls) {
    while (*text) console.receive(*text++, handler, &calls);
}

void drain(dev_console::Console& console, char* output, size_t capacity) {
    size_t used = 0;
    char byte;
    while (console.nextOutput(byte)) {
        if (used + 1 < capacity) output[used++] = byte;
    }
    output[used] = '\0';
}

size_t drainLimited(dev_console::Console& console, char* output, size_t capacity,
                    size_t used, size_t max_bytes) {
    for (size_t i = 0; i < max_bytes; ++i) {
        char byte;
        if (!console.nextOutput(byte)) break;
        if (used + 1 < capacity) output[used++] = byte;
    }
    output[used] = '\0';
    return used;
}

bool countOccurrences(const char* haystack, const char* needle, size_t expected) {
    size_t found = 0;
    const size_t needle_len = std::strlen(needle);
    const char* cursor = haystack;
    while ((cursor = std::strstr(cursor, needle)) != nullptr) {
        ++found;
        cursor += needle_len;
    }
    return found == expected;
}

struct LongProducerContext {
    size_t total_lines = 24;
    size_t produced = 0;
};

bool longProducer(void* opaque, size_t step, dev_console::Console& console) {
    auto& ctx = *static_cast<LongProducerContext*>(opaque);
    assert(step == ctx.produced);
    char line[80];
    std::snprintf(line, sizeof(line),
                  "LINE %02u: payload-abcdefghijklmnopqrstuvwxyz-0123456789",
                  static_cast<unsigned>(step));
    console.writeLine(line);
    ++ctx.produced;
    return ctx.produced < ctx.total_lines;
}

void longHelpAndBackpressureRecovery() {
    dev_console::Console console;
    Calls calls;
    char baseline[4096];
    char chunked[4096];

    feed(console, "\n", calls);
    drain(console, baseline, sizeof(baseline));

    // Repeated full help commands must deliver complete, ordered, non-duplicated
    // responses with zero dropped bytes and a clean trailing prompt.
    for (unsigned run = 0; run < 3; ++run) {
        feed(console, "help\r\n", calls);
        assert(console.hasPendingOutput());
        drain(console, baseline, sizeof(baseline));
        assert(!console.hasPendingOutput());
        assert(!console.isStreaming());
        assert(console.responseBytesDropped() == 0);

        const size_t len = std::strlen(baseline);
        assert(std::strncmp(baseline, "help\r\nhelp       Show commands\r\n", 32) == 0);
        assert(countOccurrences(baseline, "help       Show commands\r\n", 1));
        assert(countOccurrences(baseline, "exit       Return to diagnostic monitor\r\n", 1));
        assert(len >= 5 && std::strcmp(baseline + len - 5, "aac> ") == 0);
#if defined(AAC_DISPLAY_WS2812)
        // Full WS2812+dev help exceeds the 512-byte ring buffer (>1,200 bytes)
        // and previously truncated right after "pat".
        assert(len > 1024);
        assert(std::strstr(baseline, "pat        Show/select full-panel test color; pat off restores clock\r\n") != nullptr);
        assert(std::strstr(baseline, "ramp       Show low-code ramp: ramp {r|g|b|gray} (0-31)\r\n") != nullptr);
        assert(std::strstr(baseline, "reset      Reset simulator to configured UTC seed\r\n") != nullptr);
        assert(std::strstr(baseline, "fault      Inspect or change simulated GPS/PPS faults\r\n") != nullptr);
#if defined(AAC_BUILD_PROFILE_DEVELOPMENT)
        assert(std::strstr(baseline, "dither     Show/set temporal output dithering (default off)\r\n") != nullptr);
#endif
#endif
    }

    // Simulate severe USB backpressure and terminal stalls: drain in irregular
    // small chunks with pauses and queued diagnostics while streaming.
    feed(console, "help\r\n", calls);
#if defined(AAC_DISPLAY_WS2812)
    // Ring buffer is full (512 B) while remaining lines stay queued in stream.
    assert(console.isStreaming());
    assert(console.responseFree() == 0);
#endif
    size_t used = 0;
    const size_t chunks[] = {1, 0, 3, 0, 7, 13, 0, 64, 2, 19, 64};
    size_t step = 0;
    while (console.hasPendingOutput()) {
        console.queueDiagnostic("async diag during backpressure\r\n");
        const size_t grant = chunks[step % (sizeof(chunks) / sizeof(chunks[0]))];
        ++step;
        if (grant == 0) {
            // Terminal temporarily unavailable: must preserve pending state.
            assert(console.hasPendingOutput());
            continue;
        }
        used = drainLimited(console, chunked, sizeof(chunked), used, grant);
        assert(step < 4096);
    }
    assert(!console.isStreaming());
    assert(console.responseBytesDropped() == 0);
    assert(std::strcmp(chunked, baseline) == 0);

    // Subsequent commands and editing work normally after recovery.
    feed(console, "status\n", calls);
    drain(console, chunked, sizeof(chunked));
    assert(calls.status == 1);
    assert(std::strstr(chunked, "STATUS RESPONSE\r\n") != nullptr);
    assert(std::strcmp(chunked + std::strlen(chunked) - 5, "aac> ") == 0);
}

void dynamicMultiLineStreamExceedingBuffer() {
    dev_console::Console console;
    Calls calls;
    char output[4096];
    feed(console, "\n", calls);
    drain(console, output, sizeof(output));

    LongProducerContext ctx;
    // Trigger a 24-line (~1,400-byte) dynamic response through a custom handler.
    auto stream_handler = [](void* opaque, dev_console::Command command, int64_t,
                             dev_console::Console& c) {
        if (command == dev_console::Command::status) {
            c.startStream(longProducer, opaque);
        }
    };
    const char* cmd = "status\r\n";
    while (*cmd) console.receive(*cmd++, stream_handler, &ctx);

    assert(console.isStreaming());
    assert(ctx.produced < ctx.total_lines);  // Incremental: paused at headroom.

    size_t used = 0;
    while (console.hasPendingOutput()) {
        used = drainLimited(console, output, sizeof(output), used, 17);
    }
    assert(!console.isStreaming());
    assert(ctx.produced == ctx.total_lines);
    assert(console.responseBytesDropped() == 0);
    assert(used > 1200);
    assert(countOccurrences(output, "LINE 00: ", 1));
    assert(countOccurrences(output, "LINE 12: ", 1));
    assert(countOccurrences(output, "LINE 23: ", 1));
    assert(std::strcmp(output + used - 5, "aac> ") == 0);

    // Exiting while a stream is active cleanly cancels the stream without prompt.
    ctx.produced = 0;
    cmd = "status\r\n";
    while (*cmd) console.receive(*cmd++, stream_handler, &ctx);
    assert(console.isStreaming());
    feed(console, "exit\r\n", calls);
    assert(!console.inConsole());
    assert(!console.isStreaming());
    drain(console, output, sizeof(output));
    assert(std::strstr(output, "Returning to monitor mode\r\n") != nullptr);
}

void monitorConsoleTransitionsAndPriority() {
    dev_console::Console console;
    Calls calls;
    char output[2048];
    assert(!console.inConsole());

    console.queueDiagnostic("boot diagnostic\r\n");
    feed(console, "\n", calls);
    assert(console.inConsole());
    drain(console, output, sizeof(output));
    assert(std::strcmp(output, "\r\naac> ") == 0);
    assert(std::strstr(output, "boot diagnostic") == nullptr);

    console.queueDiagnostic("suppressed one\r\n");
    feed(console, "help\r\n", calls);
    drain(console, output, sizeof(output));
    assert(std::strstr(output, "help       Show commands") != nullptr);
    assert(std::strstr(output, "time YYYY-MM-DD HH:MM:SS") != nullptr);
    assert(std::strstr(output, "fault status | gps") != nullptr);
    assert(std::strstr(output, "suppressed one") == nullptr);
    assert(std::strstr(output, "aac> ") != nullptr);

    feed(console, "status\n", calls);
    drain(console, output, sizeof(output));
    assert(calls.status == 1);
    assert(std::strstr(output, "STATUS RESPONSE") != nullptr);

    feed(console, "exit\r\n", calls);
    assert(!console.inConsole());
    drain(console, output, sizeof(output));
    assert(std::strstr(output, "Returning to monitor mode\r\n") != nullptr);
    assert(std::strstr(output, "suppressed one") == nullptr);
    console.queueDiagnostic("monitor resumed\r\n");
    drain(console, output, sizeof(output));
    assert(std::strcmp(output, "monitor resumed\r\n") == 0);
}

void editingWhitespaceUnknownAndOverflow() {
    dev_console::Console console;
    Calls calls;
    char output[2048];
    feed(console, "\r", calls);
    drain(console, output, sizeof(output));

    // CRLF is one submission. Backspace and Delete both edit the line.
    feed(console, "  statusX\b\r\n", calls);
    drain(console, output, sizeof(output));
    assert(calls.status == 1);
    assert(std::strstr(output, "\b \b") != nullptr);
    feed(console, "statusX\x7f\n", calls);
    drain(console, output, sizeof(output));
    assert(calls.status == 2);

    feed(console, "wat\n", calls);
    drain(console, output, sizeof(output));
    assert(std::strstr(output, "Error: unknown command 'wat'") != nullptr);

    char long_line[128];
    std::memset(long_line, 'x', sizeof(long_line) - 2);
    long_line[sizeof(long_line) - 2] = '\n';
    long_line[sizeof(long_line) - 1] = '\0';
    feed(console, long_line, calls);
    drain(console, output, sizeof(output));
    assert(std::strstr(output, "Error: command too long") != nullptr);
    feed(console, "reset\n", calls);
    drain(console, output, sizeof(output));
    assert(calls.reset == 1); // Overflow recovery accepts the next command.
}

void timeValidationAndBoundedDiagnostics() {
    dev_console::Console console;
    Calls calls;
    char output[2048];
    feed(console, "\n", calls);
    drain(console, output, sizeof(output));

    feed(console, "time 2024-02-29 23:59:59\n", calls);
    drain(console, output, sizeof(output));
    assert(calls.set_time == 1);
    assert(calls.epoch == 1709251199LL);

    const char* invalid[] = {
        "time 2023-02-29 12:00:00\n",
        "time 1900-01-01 00:00:00\n",
        "time 2100-01-01 00:00:00\n",
        "time 2024-13-01 00:00:00\n",
        "time 2024-01-01 24:00:00\n",
        "time 2024-01-01 00:60:00\n",
        "time 2024-01-01 00:00:60\n",
        "time 2024/01/01 00:00:00\n",
        "time 2024-01-01 00:00:00 extra\n",
    };
    for (const char* command : invalid) {
        feed(console, command, calls);
        drain(console, output, sizeof(output));
        assert(std::strstr(output, "Usage: time") != nullptr);
    }
    assert(calls.set_time == 1);

    char huge[1100];
    std::memset(huge, 'd', sizeof(huge) - 1);
    huge[sizeof(huge) - 1] = '\0';
    console.queueDiagnostic("retained\r\n");
    console.queueDiagnostic(huge); // Whole record rejected at bounded capacity.
    assert(console.diagnosticBytesDropped() >= std::strlen(huge));
    drain(console, output, sizeof(output));
    assert(std::strstr(output, "retained") == nullptr); // Quiet in console.

    feed(console, "exit\n", calls);
    drain(console, output, sizeof(output));
    assert(std::strstr(output, "retained") == nullptr); // No backlog replay.
}

void faultCommandsStatusAndValidation() {
    dev_console::Console console;
    Calls calls;
    char output[2048];
    feed(console, "\n", calls);
    drain(console, output, sizeof(output));

    feed(console, "fault status\n", calls);
    drain(console, output, sizeof(output));
    assert(std::strstr(output, "GPS messages : ON") != nullptr);
    assert(std::strstr(output, "PPS output   : ON") != nullptr);
    assert(std::strstr(output, "RMC mode     : NORMAL") != nullptr);

    const char* commands[] = {
        "fault gps off\n", "fault pps off\n", "fault rmc bad-checksum\n",
        "fault rmc early\n", "fault rmc late\n", "fault rmc normal\n",
        "fault pps on\n", "fault gps on\n",
    };
    for (const char* command : commands) {
        feed(console, command, calls);
        drain(console, output, sizeof(output));
    }
    assert(calls.faults.gps_messages && calls.faults.pps_output);
    assert(calls.faults.rmc_mode == gps_input::RmcMode::normal);

    feed(console, "fault gps off\nfault pps off\nfault rmc early\nfault status\n", calls);
    drain(console, output, sizeof(output));
    assert(!calls.faults.gps_messages && !calls.faults.pps_output);
    assert(calls.faults.rmc_mode == gps_input::RmcMode::early);
    assert(std::strstr(output, "GPS messages : OFF") != nullptr);
    assert(std::strstr(output, "PPS output   : OFF") != nullptr);
    assert(std::strstr(output, "RMC mode     : EARLY") != nullptr);

    const gps_input::FaultControls before = calls.faults;
    const char* invalid[] = {
        "fault\n", "fault gps\n", "fault gps maybe\n", "fault pps on extra\n",
        "fault rmc\n", "fault rmc fast\n", "fault status extra\n",
        "fault clear extra\n", "fault unknown off\n",
    };
    for (const char* command : invalid) {
        feed(console, command, calls);
        drain(console, output, sizeof(output));
        assert(std::strstr(output, "Usage: fault") != nullptr);
        assert(calls.faults.gps_messages == before.gps_messages);
        assert(calls.faults.pps_output == before.pps_output);
        assert(calls.faults.rmc_mode == before.rmc_mode);
    }

    feed(console, "fault clear\n", calls);
    drain(console, output, sizeof(output));
    assert(calls.faults.gps_messages && calls.faults.pps_output);
    assert(calls.faults.rmc_mode == gps_input::RmcMode::normal);
}
}

int main() {
    monitorConsoleTransitionsAndPriority();
    editingWhitespaceUnknownAndOverflow();
    timeValidationAndBoundedDiagnostics();
    faultCommandsStatusAndValidation();
    longHelpAndBackpressureRecovery();
    dynamicMultiLineStreamExceedingBuffer();
}
