#include "prod_console.hpp"

#include <cstring>

namespace prod_console {
namespace {

constexpr const char* kDemoUsage =
    "Usage: d {6am|noon|6pm|midnight|birthday|july4|halloween|christmas|all|stop}";

// Flash-resident production command reference streamed incrementally so long
// help output never overflows the bounded 512-byte TX ring buffer.
constexpr const char* const kHelpLines[] = {
    "help         Show available production commands\r\n",
    "status       Report firmware and clock operating status\r\n",
    "d 6am        Demonstrate sunrise transition\r\n",
    "d noon       Demonstrate noon transition\r\n",
    "d 6pm        Demonstrate evening transition\r\n",
    "d midnight   Demonstrate midnight transition and starfield\r\n",
    "d birthday   Demonstrate birthday candles, cake, and balloons\r\n",
    "d july4      Demonstrate Independence Day display and waving flag\r\n",
    "d halloween  Demonstrate Halloween display and pumpkin\r\n",
    "d christmas  Demonstrate Christmas snowfall and scrolling parade\r\n",
    "d all        Run full coordinated demonstration sequence\r\n",
    "d stop       Cancel demonstration and restore live presentation\r\n",
    "exit         Return to diagnostic monitor\r\n",
};
constexpr size_t kHelpLineCount = sizeof(kHelpLines) / sizeof(kHelpLines[0]);
constexpr char kPromptText[] = "aac> ";
constexpr size_t kPromptLength = sizeof(kPromptText) - 1;

bool whitespace(char c) { return c == ' ' || c == '\t'; }

}  // namespace

bool Console::pushResponse(char byte) {
  if (response_used_ == response_capacity) {
    ++response_drops_;
    return false;
  }
  responses_[response_head_] = byte;
  response_head_ = (response_head_ + 1) % response_capacity;
  ++response_used_;
  return true;
}

bool Console::pushDiagnostic(char byte) {
  if (diag_used_ == diagnostic_capacity) return false;
  diagnostics_[diag_head_] = byte;
  diag_head_ = (diag_head_ + 1) % diagnostic_capacity;
  ++diag_used_;
  return true;
}

void Console::queueDiagnostic(const char* message) {
  const size_t length = std::strlen(message);
  if (length > diagnostic_capacity - diag_used_) {
    diagnostic_drops_ += static_cast<uint32_t>(length);
    return;  // Drop a whole diagnostic record, never a partial record.
  }
  for (size_t i = 0; i < length; ++i) pushDiagnostic(message[i]);
}

void Console::clearDiagnostics() {
  diagnostic_drops_ += static_cast<uint32_t>(diag_used_);
  diag_head_ = diag_tail_ = diag_used_ = 0;
}

void Console::clearStream() {
  stream_lines_ = nullptr;
  stream_line_count_ = 0;
  stream_index_ = 0;
  stream_line_offset_ = 0;
  stream_producer_ = nullptr;
  stream_context_ = nullptr;
}

void Console::startStaticStream(const char* const* lines, size_t line_count) {
  clearStream();
  if (!lines || line_count == 0) return;
  stream_lines_ = lines;
  stream_line_count_ = line_count;
  pumpStream();
}

void Console::startStream(ResponseProducer producer, void* context) {
  clearStream();
  if (!producer) return;
  stream_producer_ = producer;
  stream_context_ = context;
  pumpStream();
}

void Console::pumpStream() {
  while (stream_index_ < stream_line_count_ &&
         response_used_ < response_capacity) {
    const char* line = stream_lines_[stream_index_];
    if (!line || line[stream_line_offset_] == '\0') {
      ++stream_index_;
      stream_line_offset_ = 0;
      continue;
    }
    pushResponse(line[stream_line_offset_++]);
  }
  if (stream_index_ == stream_line_count_) {
    stream_lines_ = nullptr;
    stream_line_count_ = 0;
    stream_index_ = 0;
    stream_line_offset_ = 0;
  }

  while (stream_producer_ != nullptr &&
         responseFree() >= stream_producer_headroom) {
    ResponseProducer producer = stream_producer_;
    void* context = stream_context_;
    const size_t step = stream_index_++;
    if (!producer(context, step, *this)) {
      if (stream_producer_ == producer) {
        stream_producer_ = nullptr;
        stream_context_ = nullptr;
        stream_index_ = 0;
      }
      break;
    }
  }

  if (!hasActiveStream() && prompt_pending_ &&
      responseFree() >= kPromptLength) {
    prompt_pending_ = false;
    prompt();
  }
}

bool Console::nextOutput(char& byte) {
  pumpStream();
  if (response_used_) {
    byte = responses_[response_tail_];
    response_tail_ = (response_tail_ + 1) % response_capacity;
    --response_used_;
    pumpStream();
    return true;
  }
  if (console_mode_ || diag_used_ == 0) return false;
  byte = diagnostics_[diag_tail_];
  diag_tail_ = (diag_tail_ + 1) % diagnostic_capacity;
  --diag_used_;
  return true;
}

void Console::write(const char* text) {
  while (*text) pushResponse(*text++);
}

void Console::writeLine(const char* text) {
  write(text);
  write("\r\n");
}

void Console::prompt() { write(kPromptText); }

void Console::enterConsole() {
  clearStream();
  prompt_pending_ = false;
  clearDiagnostics();
  console_mode_ = true;
  line_length_ = 0;
  line_overflow_ = false;
  write("\r\n");
  prompt_pending_ = true;
  pumpStream();
}

void Console::returnToMonitor() {
  clearStream();
  prompt_pending_ = false;
  clearDiagnostics();  // Never replay console-time diagnostic backlog.
  console_mode_ = false;
  line_length_ = 0;
  line_overflow_ = false;
  writeLine("Returning to monitor mode");
}

void Console::execute(CommandHandler handler, void* context) {
  clearStream();
  prompt_pending_ = false;
  line_[line_length_] = '\0';
  char* begin = line_;
  while (whitespace(*begin)) ++begin;
  char* end = begin + std::strlen(begin);
  while (end > begin && whitespace(end[-1])) *--end = '\0';

  if (line_overflow_) {
    writeLine("Error: command too long");
  } else if (*begin) {
    char* arg = begin;
    while (*arg && !whitespace(*arg)) ++arg;
    if (*arg) *arg++ = '\0';
    while (whitespace(*arg)) ++arg;
    char* extra = arg;
    while (*extra && !whitespace(*extra)) ++extra;
    if (*extra) *extra++ = '\0';
    while (whitespace(*extra)) ++extra;

    if (std::strcmp(begin, "help") == 0 && !*arg) {
      startStaticStream(kHelpLines, kHelpLineCount);
    } else if (std::strcmp(begin, "status") == 0 && !*arg) {
      if (handler) handler(context, Command::status, *this);
    } else if (std::strcmp(begin, "exit") == 0 && !*arg) {
      returnToMonitor();
    } else if (std::strcmp(begin, "d") == 0) {
      if (!*arg) {
        if (handler) handler(context, Command::demo_status, *this);
      } else if (*extra) {
        writeLine(kDemoUsage);
      } else if (std::strcmp(arg, "6am") == 0) {
        if (handler) handler(context, Command::demo_six_am, *this);
      } else if (std::strcmp(arg, "noon") == 0) {
        if (handler) handler(context, Command::demo_noon, *this);
      } else if (std::strcmp(arg, "6pm") == 0) {
        if (handler) handler(context, Command::demo_six_pm, *this);
      } else if (std::strcmp(arg, "midnight") == 0) {
        if (handler) handler(context, Command::demo_midnight, *this);
      } else if (std::strcmp(arg, "birthday") == 0) {
        if (handler) handler(context, Command::demo_birthday, *this);
      } else if (std::strcmp(arg, "july4") == 0) {
        if (handler) handler(context, Command::demo_july4, *this);
      } else if (std::strcmp(arg, "halloween") == 0) {
        if (handler) handler(context, Command::demo_halloween, *this);
      } else if (std::strcmp(arg, "christmas") == 0) {
        if (handler) handler(context, Command::demo_christmas, *this);
      } else if (std::strcmp(arg, "all") == 0) {
        if (handler) handler(context, Command::demo_all, *this);
      } else if (std::strcmp(arg, "stop") == 0) {
        if (handler) handler(context, Command::demo_stop, *this);
      } else {
        writeLine(kDemoUsage);
      }
    } else if (std::strcmp(begin, "help") == 0 ||
               std::strcmp(begin, "status") == 0 ||
               std::strcmp(begin, "exit") == 0) {
      writeLine("Error: unexpected arguments");
    } else {
      write("Error: unknown command '");
      write(begin);
      writeLine("'");
    }
  }

  line_length_ = 0;
  line_overflow_ = false;
  line_[0] = '\0';
  if (console_mode_) {
    prompt_pending_ = true;
    pumpStream();
  }
}

void Console::receive(char byte, CommandHandler handler, void* context) {
  if (ignore_lf_) {
    ignore_lf_ = false;
    if (byte == '\n') return;
  }
  if (!console_mode_) {
    if (byte == '\r' || byte == '\n') {
      ignore_lf_ = byte == '\r';
      enterConsole();
    }
    return;
  }

  if (byte == '\r' || byte == '\n') {
    ignore_lf_ = byte == '\r';
    write("\r\n");
    execute(handler, context);
    return;
  }
  if (byte == '\b' || byte == 0x7f) {
    if (line_length_ && !line_overflow_) {
      --line_length_;
      line_[line_length_] = '\0';
      write("\b \b");
    }
    return;
  }
  if (byte == '\t' || (byte >= 0x20 && byte <= 0x7e)) {
    if (!line_overflow_ && line_length_ < line_capacity - 1) {
      line_[line_length_++] = byte;
      line_[line_length_] = '\0';
      pushResponse(byte);
    } else {
      line_overflow_ = true;
    }
  }
}

}  // namespace prod_console
