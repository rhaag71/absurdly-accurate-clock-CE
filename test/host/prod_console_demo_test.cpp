#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "ce_config.hpp"
#include "clock_birthday_theme.hpp"
#include "clock_holiday_theme.hpp"
#include "clock_presentation_transition.hpp"
#include "clock_state.hpp"
#include "informational_overlay.hpp"
#include "presentation_demo.hpp"
#include "prod_console.hpp"
#include "special_day.hpp"
#include "ws2812_pixels.hpp"

namespace {

ws2812_display::Rgb pixelAt(const ws2812_display::Pixels& pixels, int x,
                             int y) {
  uint16_t raw = 0U;
  assert(ws2812_display::logicalToRaw(x, y, raw));
  return pixels.at(raw);
}

bool isBlack(const ws2812_display::Rgb& c) {
  return c.red == 0U && c.green == 0U && c.blue == 0U;
}

struct CommandLog {
  unsigned count = 0U;
  prod_console::Command last = prod_console::Command::status;
};

bool sampleStatusProducer(void*, size_t step, prod_console::Console& c) {
  char line[96];
  std::snprintf(line, sizeof(line),
                "Status line %02u: firmware=%s quality=LOCKED dst=OFF",
                static_cast<unsigned>(step), ce_config::firmware_version);
  c.writeLine(line);
  return step + 1U < 12U;
}

void logHandler(void* opaque, prod_console::Command cmd,
                prod_console::Console& c) {
  auto& log = *static_cast<CommandLog*>(opaque);
  ++log.count;
  log.last = cmd;
  if (cmd == prod_console::Command::status) {
    c.startStream(sampleStatusProducer, nullptr);
  } else {
    c.writeLine("OK");
  }
}

void feed(prod_console::Console& c, const char* s, CommandLog& log) {
  while (*s) c.receive(*s++, logHandler, &log);
}

void drain(prod_console::Console& c, char* out, size_t cap) {
  size_t n = 0U;
  char ch;
  while (c.nextOutput(ch)) {
    if (n + 1U < cap) out[n++] = ch;
  }
  out[n] = '\0';
}

size_t drainChunk(prod_console::Console& c, char* out, size_t cap, size_t used,
                  size_t max_bytes) {
  for (size_t i = 0U; i < max_bytes; ++i) {
    char ch;
    if (!c.nextOutput(ch)) break;
    if (used + 1U < cap) out[used++] = ch;
  }
  out[used] = '\0';
  return used;
}

void testProdConsoleParsingHelpAndExclusion() {
  prod_console::Console console;
  CommandLog log;
  char out[4096];

  // Monitor mode -> Enter enters console, discarding queued boot diagnostics.
  assert(!console.inConsole());
  console.queueDiagnostic("GPS_SOURCE=REAL\r\n");
  feed(console, "\r\n", log);
  assert(console.inConsole());
  drain(console, out, sizeof(out));
  assert(std::strcmp(out, "\r\naac> ") == 0);

  // Full help streams cleanly (>512 B) with zero dropped bytes and no Easter egg.
  feed(console, "help\r\n", log);
  assert(console.isStreaming());
  drain(console, out, sizeof(out));
  assert(!console.isStreaming());
  assert(console.responseBytesDropped() == 0U);
  assert(std::strlen(out) > 512U);
  assert(std::strstr(out, "d 6am") != nullptr);
  assert(std::strstr(out, "d noon") != nullptr);
  assert(std::strstr(out, "d 6pm") != nullptr);
  assert(std::strstr(out, "d midnight") != nullptr);
  assert(std::strstr(out, "d birthday") != nullptr);
  assert(std::strstr(out, "d july4") != nullptr);
  assert(std::strstr(out, "d halloween") != nullptr);
  assert(std::strstr(out, "d christmas") != nullptr);
  assert(std::strstr(out, "d all") != nullptr);
  assert(std::strstr(out, "d stop") != nullptr);
  assert(std::strstr(out, "exit") != nullptr);
  // Must not expose birthday dates, Easter egg, or dev commands.
  assert(std::strstr(out, "April") == nullptr);
  assert(std::strstr(out, "4/22") == nullptr);
  assert(std::strstr(out, "fault") == nullptr);
  assert(std::strstr(out, "dither") == nullptr);
  assert(std::strstr(out, "brightness") == nullptr);
  assert(std::strstr(out, "time ") == nullptr);

  // Every production command parses cleanly.
  const struct {
    const char* input;
    prod_console::Command expected;
  } cmds[] = {
      {"status\r\n", prod_console::Command::status},
      {"d\r\n", prod_console::Command::demo_status},
      {"d 6am\r\n", prod_console::Command::demo_six_am},
      {"d noon\r\n", prod_console::Command::demo_noon},
      {"d 6pm\r\n", prod_console::Command::demo_six_pm},
      {"d midnight\r\n", prod_console::Command::demo_midnight},
      {"d birthday\r\n", prod_console::Command::demo_birthday},
      {"d july4\r\n", prod_console::Command::demo_july4},
      {"d halloween\r\n", prod_console::Command::demo_halloween},
      {"d christmas\r\n", prod_console::Command::demo_christmas},
      {"d all\r\n", prod_console::Command::demo_all},
      {"d stop\r\n", prod_console::Command::demo_stop},
  };
  for (const auto& tc : cmds) {
    const unsigned before = log.count;
    feed(console, tc.input, log);
    drain(console, out, sizeof(out));
    assert(log.count == before + 1U);
    assert(log.last == tc.expected);
    assert(console.responseBytesDropped() == 0U);
  }

  // Invalid args rejected cleanly.
  const unsigned saved_count = log.count;
  feed(console, "d unknown\r\n", log);
  drain(console, out, sizeof(out));
  assert(log.count == saved_count);
  assert(std::strstr(out, "Usage: d {6am|noon|6pm|midnight") != nullptr);

  feed(console, "d 6am extra\r\n", log);
  drain(console, out, sizeof(out));
  assert(log.count == saved_count);
  assert(std::strstr(out, "Usage: d ") != nullptr);

  feed(console, "status extra\r\n", log);
  drain(console, out, sizeof(out));
  assert(log.count == saved_count);
  assert(std::strstr(out, "Error: unexpected arguments") != nullptr);

  // Development-only commands MUST be excluded in production.
  const char* dev_only[] = {
      "time 2026-01-01 00:00:00\r\n",
      "reset\r\n",
      "fault status\r\n",
      "fault gps off\r\n",
      "brightness 10\r\n",
      "color 255 0 0\r\n",
      "g ws\r\n",
      "dither perceptual\r\n",
      "pat amber\r\n",
      "p invert\r\n",
      "s bad\r\n",
      "h on\r\n",
      "lvl 8\r\n",
      "day 15\r\n",
      "ramp r\r\n",
      "bday on\r\n",
      "july4 on\r\n",
      "halloween on\r\n",
      "christmas on\r\n",
  };
  for (const char* cmd : dev_only) {
    feed(console, cmd, log);
    drain(console, out, sizeof(out));
    assert(log.count == saved_count);
    assert(std::strstr(out, "Error: unknown command") != nullptr);
  }

  // Exit returns cleanly to monitor mode without replaying backlog.
  console.queueDiagnostic("suppressed while in console\r\n");
  feed(console, "exit\r\n", log);
  assert(!console.inConsole());
  drain(console, out, sizeof(out));
  assert(std::strstr(out, "Returning to monitor mode") != nullptr);
  assert(std::strstr(out, "suppressed while in console") == nullptr);
}

void testBackpressureAndDisconnectedHost() {
  prod_console::Console console;
  CommandLog log;
  char baseline[4096];
  char chunked[4096];

  // Disconnected host: flood diagnostics past 1024 B without reading.
  for (unsigned i = 0U; i < 40U; ++i) {
    console.queueDiagnostic("ACQ pps=0 cad=0 sat=0 outcome=none\r\n");
  }
  assert(console.diagnosticBytesDropped() > 0U);
  assert(console.hasPendingOutput());

  // Entering console clears backlog cleanly and streams full help under severe
  // intermittent USB backpressure without a single dropped response byte.
  feed(console, "\n", log);
  drain(console, baseline, sizeof(baseline));

  feed(console, "help\r\n", log);
  drain(console, baseline, sizeof(baseline));
  assert(console.responseBytesDropped() == 0U);

  feed(console, "help\r\n", log);
  assert(console.isStreaming());
  const size_t chunks[] = {1, 0, 5, 0, 11, 23, 0, 64, 3};
  size_t used = 0U;
  size_t step = 0U;
  while (console.hasPendingOutput()) {
    console.queueDiagnostic("async diag during backpressure\r\n");
    const size_t grant = chunks[step % (sizeof(chunks) / sizeof(chunks[0]))];
    ++step;
    if (grant == 0U) continue;
    used = drainChunk(console, chunked, sizeof(chunked), used, grant);
    assert(step < 4096U);
  }
  assert(console.responseBytesDropped() == 0U);
  assert(std::strcmp(chunked, baseline) == 0);

  // Dynamic status streaming (>512 B) under backpressure also stays drop-free.
  feed(console, "status\r\n", log);
  assert(console.isStreaming());
  used = 0U;
  while (console.hasPendingOutput()) {
    used = drainChunk(console, chunked, sizeof(chunked), used, 19U);
  }
  assert(console.responseBytesDropped() == 0U);
  assert(std::strstr(chunked, "Status line 00:") != nullptr);
  assert(std::strstr(chunked, "Status line 11:") != nullptr);
}

void testIndividualDemosAndFullSequence() {
  using presentation_demo::DemoId;
  const ws2812_display::Rgb bg{0U, 0U, 0U};
  const ws2812_display::Rgb warm_white{255U, 255U, 220U};

  // Every individual demo must run to automatic completion with bounded time,
  // including when live_valid == false (unsynced indoors gift demo).
  const DemoId singles[] = {
      DemoId::six_am,    DemoId::noon,     DemoId::six_pm,
      DemoId::midnight,  DemoId::birthday, DemoId::july4,
      DemoId::halloween, DemoId::christmas,
  };
  for (DemoId id : singles) {
    presentation_demo::Coordinator coord;
    uint32_t now = 100000U;
    coord.start(id, now);
    assert(coord.active());
    assert(coord.activeScene() == id);
    bool saw_rendered = false;
    bool saw_dither_on = false;
    unsigned steps = 0U;
    while (coord.active() && steps < 600U) {
      now += 50000U;  // 50 ms step -> max 30 s per single demo
      coord.update(false, "", 0, now);
      if (coord.ditherRequested()) saw_dither_on = true;
      ws2812_display::Pixels px;
      if (coord.render(px, bg, warm_white, false, "", 0)) {
        saw_rendered = true;
        // Informational overlays composited LAST always preserve day & health.
        clock_model::State ok_clock;
        ok_clock.quality = clock_model::TimeQuality::locked;
        ok_clock.utc_valid = true;
        ok_clock.gps_valid = true;
        ok_clock.pps_present = true;
        ok_clock.pps_locked = true;
        ok_clock.satellites.valid = true;
        ok_clock.satellites.used = 8U;
        ok_clock.utc.year = 2026;
        ok_clock.utc.month = 12;
        ok_clock.utc.day = 25;
        ok_clock.utc.hour = 17;
        ok_clock.utc_seconds = clock_model::toUnix(ok_clock.utc);
        presentation::State ok_pres;
        ok_pres.clock = ok_clock;
        ok_pres.zone = presentation::DisplayZone::eastern;
        informational_overlay::ProofOverrides proof;
        const auto ov =
            informational_overlay::makeFrame(ok_pres, false, 0U, proof);
        informational_overlay::apply(px, ov);
        assert(!isBlack(pixelAt(px, 24, 7)));
        assert(!isBlack(pixelAt(px, 31, 4)));
      }
      ++steps;
    }
    assert(!coord.active());
    assert(!coord.ditherRequested());
    assert(saw_rendered);
    assert(saw_dither_on);
  }

  // `d all` automatically steps through all 8 scenes in exact order with
  // inter-scene live breaths, then completes automatically.
  presentation_demo::Coordinator coord;
  uint32_t now = 500000U;
  coord.start(DemoId::all, now);
  DemoId observed_order[16];
  unsigned observed_count = 0U;
  bool saw_gap = false;
  DemoId prev_scene = DemoId::none;
  unsigned steps = 0U;
  while (coord.active() && steps < 3000U) {
    if (coord.inInterSceneGap()) {
      saw_gap = true;
    } else if (coord.activeScene() != prev_scene) {
      assert(observed_count < 16U);
      observed_order[observed_count++] = coord.activeScene();
      prev_scene = coord.activeScene();
    }
    now += 50000U;
    coord.update(true, "10:15", 6, now);
    ++steps;
  }
  assert(!coord.active());
  assert(saw_gap);
  assert(observed_count == 8U);
  for (unsigned i = 0U; i < 8U; ++i) assert(observed_order[i] == singles[i]);
}

void testLiveTimekeepingArbitrationHoldoverAndOverlays() {
  // Verify authoritative timebase, GPS loss/holdover/recovery, genuine hourly
  // transitions, and last-layer overlays all continue uninterrupted while a
  // production demo runs, and that cancelling restores CURRENT live time/theme.
  clock_model::Timebase tb;
  clock_presentation_transition::State live_trans;
  clock_holiday_theme::State live_hol;
  presentation_demo::Coordinator coord;

  // Qualify real timebase at 2026-12-25 16:59:55 UTC (11:59:55 EST, Christmas).
  nmea::Utc base;
  base.year = 2026;
  base.month = 12;
  base.day = 25;
  base.hour = 16;
  base.minute = 59;
  base.second = 55;
  const int64_t start_epoch = clock_model::toUnix(base);

  uint32_t now_us = 1000000U;
  clock_model::Pulse pulse;
  for (unsigned sec = 0U; sec < 5U; ++sec) {
    pulse.seen = true;
    pulse.sequence = sec + 1U;
    pulse.at_us = now_us;
    tb.poll(pulse, now_us);
    clock_model::Reception rec;
    rec.sequence = pulse.sequence;
    rec.start_us = now_us + 200000U;
    rec.usable = true;
    const nmea::Utc label = clock_model::fromUnix(start_epoch + sec);
    tb.receive(nmea::Result::valid_rmc, label, 'A', rec, now_us + 270000U);
    now_us += 1000000U;
  }
  // One more pulse establishes LOCKED at 17:00:00 UTC == 12:00:00 EST!
  // First settle live presentation at 11:59 EST right before 12:00:
  assert(tb.state().quality == clock_model::TimeQuality::locked);
  assert(tb.state().utc_seconds == start_epoch + 4);  // 16:59:59 UTC = 11:59:59 EST

  live_trans.update(true, 11, 59, "11:59", 5, now_us);
  live_hol.update(true, special_day::Theme::christmas, 12, 25, 11, 59, false,
                  false, false, now_us);
  assert(live_hol.persistentActive());

  // Start `d halloween` demonstration right before the genuine 12:00 EST hour!
  coord.start(presentation_demo::DemoId::halloween, now_us);
  assert(coord.active());

  // Advance authoritative clock across genuine 12:00 EST (Noon on Christmas).
  pulse.sequence = 6U;
  pulse.at_us = now_us;
  tb.poll(pulse, now_us);
  assert(tb.state().utc_seconds == start_epoch + 5);  // 17:00:00 UTC = 12:00:00 EST
  const auto local = presentation::convertUtcForDisplay(
      tb.state().displayUtc(), presentation::DisplayZone::eastern);
  assert(local.civil.month == 12U && local.civil.day == 25U &&
         local.civil.hour == 12U && local.civil.minute == 0U);

  // Live presentation tracks the genuine 12:00 boundary in background while
  // demo holds foreground.
  live_trans.update(true, 12, 0, "12:00", 4, now_us);
  live_hol.update(true, special_day::Theme::christmas, 12, 25, 12, 0,
                  live_trans.primaryBusy(), live_trans.recenterActive(), false,
                  now_us);
  assert(live_trans.noonActive());

  // Step 15 s without PPS so Timebase enters HOLDOVER mid-demo!
  for (unsigned i = 0U; i < 300U; ++i) {
    now_us += 50000U;
    tb.poll(pulse, now_us);
    live_trans.update(true, 12, 0, "12:00", 4, now_us);
    live_hol.update(true, special_day::Theme::christmas, 12, 25, 12, 0,
                    live_trans.primaryBusy(), live_trans.recenterActive(),
                    false, now_us);
    if (coord.active()) coord.update(true, "12:00", 4, now_us);
  }
  assert(tb.state().quality == clock_model::TimeQuality::holdover);

  // Even mid-demo (re-start `d halloween` into pumpkin hold), informational
  // overlays (calendar dot + health + holdover) composite LAST and stay intact.
  coord.start(presentation_demo::DemoId::halloween, now_us);
  now_us += presentation_demo::kHolidayIntroUs + 100000U;
  coord.update(true, "12:00", 4, now_us);
  now_us += clock_holiday_theme::kPumpkinFadeInUs + 100000U;
  coord.update(true, "12:00", 4, now_us);

  presentation::State pres;
  pres.clock = tb.state();
  pres.pulse = pulse;
  pres.now_us = now_us;
  pres.zone = presentation::DisplayZone::eastern;
  informational_overlay::ProofOverrides proof;
  const auto overlay = informational_overlay::makeFrame(pres, true, 6U, proof);
  assert(overlay.day == 25U);
  assert(overlay.holdover);

  ws2812_display::Pixels pixels;
  assert(coord.render(pixels, {0, 0, 0}, {255, 255, 220}, true, "12:00", 4));
  informational_overlay::apply(pixels, overlay);
  assert(!isBlack(pixelAt(pixels, 24, 7)));  // Dec 25 calendar dot
  assert(!isBlack(pixelAt(pixels, 31, 4)));  // GPS health pixel

  // Cancel mid-demo -> restores CURRENT live "12:00" Christmas presentation
  // (NOT stale "11:59", and no duplicate hourly scroll!).
  assert(coord.cancel());
  assert(!coord.active());
  assert(std::strcmp(live_trans.text(), "12:00") == 0);
  assert(live_hol.persistentActive());
  assert(live_hol.activeTheme() == special_day::Theme::christmas);

  // Requalify GPS/PPS back to LOCKED cleanly.
  const int64_t resume_epoch = tb.state().displayUtcSeconds();
  for (unsigned sec = 0U; sec < 6U; ++sec) {
    now_us += 1000000U;
    pulse.sequence += 1U;
    pulse.at_us = now_us;
    tb.poll(pulse, now_us);
    clock_model::Reception rec;
    rec.sequence = pulse.sequence;
    rec.start_us = now_us + 200000U;
    rec.usable = true;
    tb.receive(nmea::Result::valid_rmc,
               clock_model::fromUnix(resume_epoch + sec + 1), 'A', rec,
               now_us + 270000U);
  }
  assert(tb.state().quality == clock_model::TimeQuality::locked);
}

void testTimerRollover() {
  presentation_demo::Coordinator coord;
  uint32_t now = UINT32_MAX - 500000U;
  coord.start(presentation_demo::DemoId::midnight, now);
  unsigned steps = 0U;
  while (coord.active() && steps < 400U) {
    now += 50000U;  // Wraps across UINT32_MAX -> 0
    coord.update(true, "12:00", 4, now);
    ++steps;
  }
  assert(!coord.active());

  now = UINT32_MAX - 500000U;
  coord.start(presentation_demo::DemoId::birthday, now);
  steps = 0U;
  while (coord.active() && steps < 600U) {
    now += 50000U;
    coord.update(true, "12:34", 4, now);
    ++steps;
  }
  assert(!coord.active());

  // Control channel round-trip.
  presentation_demo::requestDemo(presentation_demo::DemoId::christmas);
  presentation_demo::DemoId req = presentation_demo::DemoId::none;
  bool stop = false;
  assert(presentation_demo::consumeControl(req, stop));
  assert(req == presentation_demo::DemoId::christmas && !stop);
  presentation_demo::requestStop();
  assert(presentation_demo::consumeControl(req, stop));
  assert(req == presentation_demo::DemoId::none && stop);
}

}  // namespace

int main() {
  testProdConsoleParsingHelpAndExclusion();
  testBackpressureAndDisconnectedHost();
  testIndividualDemosAndFullSequence();
  testLiveTimekeepingArbitrationHoldoverAndOverlays();
  testTimerRollover();
  return 0;
}
