#pragma once

#include <cstddef>
#include <cstdint>

// Lightweight production USB service and demonstration console.
// Compiled only into production WS2812 builds; excludes all development-only
// capabilities (simulator, fault injection, raw patterns, transfer/dither/
// brightness/color overrides, and time manipulation).
namespace prod_console {

class Console;

enum class Command : uint8_t {
  status,
  demo_status,
  demo_six_am,
  demo_noon,
  demo_six_pm,
  demo_midnight,
  demo_birthday,
  demo_july4,
  demo_halloween,
  demo_christmas,
  demo_all,
  demo_stop,
};

using CommandHandler = void (*)(void*, Command, Console&);
// Pull-based multi-line response generator invoked incrementally as TX ring
// capacity opens. Return true while more steps remain.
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
  static constexpr size_t stream_producer_headroom = 128;
  static constexpr size_t line_capacity = 64;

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

}  // namespace prod_console
