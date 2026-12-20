# AAC-CE Resource Ledger

## Purpose and measurement conventions

This is the living resource ledger for Absurdly Accurate Clock Consumer
Edition. It records separate production and development build footprints,
active and planned hardware use, and open measurement needs. Update it at
meaningful milestones and retain prior entries in the milestone history.

Labels used below:

- **Build-derived**: emitted by PlatformIO, the linker, or an ELF inspection.
- **Calculated**: arithmetic from a cited build report or source constant.
- **Measured**: observed on running hardware with a measurement method stated.
- **Estimated**: engineering estimate, not directly measured.
- **Planned**: approved or proposed future use, not an active allocation.
- **Unknown / unverified**: no reliable evidence is available yet.

PlatformIO's memory summary is the primary profile comparison. Its `RAM used`
value equals ELF `.data + .bss` here; the ELF also contains a 272-byte
`.ram_vector_table` section. Both are shown so that the vector table is not
silently omitted from static SRAM accounting. The linker script reports a
512 KiB `RAM` region and separate 4 KiB `SCRATCH_X` and 4 KiB `SCRATCH_Y`
regions. Do not treat the main-RAM remainder as measured heap or stack margin:
runtime high-water use, allocator state, and contiguous free space have not
been measured. The linker script reserves 2 KiB stack sections in each
scratch region; this is a configured reservation, not a stack high-water
measurement.

## v1.0.0 release build

Build-derived from clean builds with PlatformIO platform `1.20.0+sha.5d4561a`,
Arduino-Pico `1.60100.0+sha.fd65f6d4`, and GCC `16.1.0`. All five builds
succeeded without warnings. Values are bytes.

| Environment | PlatformIO flash | ELF flash span | `.data + .bss` | Static SRAM incl. vectors |
| --- | ---: | ---: | ---: | ---: |
| `pico2` | 45,992 | 58,304 | 11,364 | 11,636 |
| **`pico2-ws2812`** | **79,028** | **91,336** | **18,520** | **18,792** |
| `pico2-ws2812-stdout` | 80,716 | 93,024 | 18,688 | 18,960 |
| `pico2-dev` | 48,308 | 60,616 | 11,708 | 11,980 |
| `pico2-dev-ws2812` | 83,412 | 95,720 | 16,760 | 17,032 |

ELF flash span is the end of `.flash_end` (load address plus size, from
`arm-none-eabi-objdump -h`) minus flash origin `0x10000000`; it matches the
raw binary size. Production flash headroom is **4,098,872 B** against the
generated linker's 4,190,208 B flash region. Relative to the immediately
preceding production-console milestone, `pico2-ws2812` PlatformIO flash fell
8 B; all other reported flash and static SRAM figures are unchanged.

The production ELF has a 1,664 B console object and a 6,616 B display object;
the latter includes the 768 B framebuffer and 1,024 B DMA stream. GP8,
PIO0 SM0 (four instructions), one DREQ-paced DMA channel, UART0 on GP0/GP1,
and PPS on GP2 remain unchanged. The linker reserves a 2,048 B main stack;
runtime stack and heap high-water marks and worst-case loop latency remain
unmeasured. See the [release notes](release-notes-v1.0.0.md) for physical status.

## Historical Stage 2C.1 milestone and measurement environment

Baseline date: **2026-10-09**. Milestone: **Stage 2C.1 development-console
working-tree state**. Both firmware profiles built successfully, and the host
suite passed. The development console has not completed physical Pico 2
verification. This is the first recorded resource baseline; no previous
resource measurements or historical deltas are claimed.

| Item | Build evidence |
| --- | --- |
| Board / MCU | `rpipico2`; PlatformIO identifies Pico 2, RP2350, 150 MHz, 512 KiB RAM, 4 MiB flash |
| Platform | `raspberrypi` platform package 1.20.0+sha.5d4561a (configured from the pinned `platform-raspberrypi` revision `5d4561a05e3b212660ac6fdd3fbfb328d1988aa1`) |
| Framework | Arduino-Pico / `framework-arduinopico` 1.60100.0+sha.fd65f6d4 |
| Compiler package | `toolchain-rp2040-earlephilhower` 5.160100.260719; bundled GNU Arm toolchain reports 16.1.0 |
| Other reported tools | `tool-picotool-rp2040-earlephilhower` and `tool-pioasm-rp2040-earlephilhower` 5.160100.260719 |
| Build commands | `pio run -e pico2`; `pio run -e pico2-dev` |
| ELF section inspection | `arm-none-eabi-size -A .pio/build/<env>/firmware.elf`; `arm-none-eabi-nm -S -C .pio/build/<env>/firmware.elf` |

PlatformIO labels the platform `Raspberry Pi RP2040`; the same build output
identifies board Pico 2 and hardware RP2350. `platformio.ini` selects
`board = rpipico2`, so the RP2350 target is unambiguous. No linker map file was
generated. Build outputs and tool versions are build evidence, not physical
hardware measurements.

## Production and development memory comparison

Flash percentages use PlatformIO's reported maximum sketch size of 4,190,208
bytes (4 MiB flash with the configured reserved area) as the denominator.
Static SRAM percentages below use the 524,288-byte linker `RAM` region and ELF
`.data + .bss + .ram_vector_table`. Remaining values are arithmetic only.

| Resource | `pico2` production | `pico2-dev` development | Development minus production |
| --- | ---: | ---: | ---: |
| Flash used, PlatformIO sketch report (build-derived) | 46,624 B | 49,640 B | +3,016 B |
| Flash used / max sketch size (calculated) | 1.113% | 1.185% | +0.072 percentage points |
| PlatformIO maximum sketch capacity | 4,190,208 B | 4,190,208 B | — |
| Remaining sketch capacity (calculated from PlatformIO report) | 4,143,584 B | 4,140,568 B | −3,016 B |
| PlatformIO `RAM used` (`.data + .bss`) | 11,260 B (reported 2.1%) | 11,844 B (reported 2.3%) | +584 B |
| ELF static SRAM including `.ram_vector_table` (build-derived) | 11,532 B | 12,116 B | +584 B |
| ELF static SRAM / linker RAM region (calculated) | 2.200% | 2.311% | +0.111 percentage points |
| Linker `RAM` region | 524,288 B | 524,288 B | — |
| Main-RAM address space after those static sections (calculated) | 512,756 B | 512,172 B | −584 B |

### Stage 2C.2 measurements and change from Stage 2C.1

The table above remains the preserved Stage 2C.1 baseline. Measurements below
were taken from the Stage 2C.2 builds on **2026-10-10** using the same commands,
PlatformIO installation, linker region, and PlatformIO sketch-size report.

| Profile / resource | Stage 2C.1 baseline | Stage 2C.2 build | Absolute change |
| --- | ---: | ---: | ---: |
| `pico2` flash, PlatformIO sketch report | 46,624 B | 46,624 B | 0 B |
| `pico2` static SRAM including vector table | 11,532 B | 11,532 B | 0 B |
| `pico2-dev` flash, PlatformIO sketch report | 49,640 B | 51,648 B | +2,008 B |
| `pico2-dev` static SRAM including vector table | 12,116 B | 12,132 B | +16 B |

Stage 2C.2 percentages, calculated from the same capacities: production flash
1.113% and static SRAM 2.200%; development flash 1.233% and static SRAM
2.314%. The development increase is 0.048 percentage points of maximum sketch
capacity and 0.003 percentage points of the linker `RAM` region. Calculated
remaining sketch capacity is 4,143,584 B for production and 4,138,560 B for
development. Main-RAM address space after static sections is 512,756 B and
512,156 B respectively; these remain linker arithmetic, not runtime margins.

The development PlatformIO RAM report is 11,860 B (`.data + .bss`, 2.3% rounded)
and its ELF static SRAM total including the unchanged 272-byte vector table is
12,132 B. ELF section changes from the Stage 2C.1 measurements are `.text`
+928 B, `.rodata` +800 B, `.data` +280 B, and `.bss` −264 B. The net static SRAM
increase is 16 B. No linker map file is available to attribute the flash delta
to individual functions or data objects. Production measurements are unchanged,
consistent with the production source filter excluding simulator and console
code.

No new fixed-capacity buffer was introduced. The development simulator now
stores independent receiver and delivered pulse snapshots plus the GPS/PPS/RMC
control state; the total build-derived static SRAM delta is +16 B, but the
individual simulator object allocation is not isolated in the linker report.
The console's existing buffers are unchanged. No GPIO, UART, interrupt, PIO,
DMA, or other peripheral assignment was added. No application PIO or DMA
allocation was found. Control parsing and fault selection add bounded
development-only work; RMC checksum generation still traverses the bounded
sentence, and late mode omits GGA for that cycle. CPU time and timing margin
were not measured.

Both profiles built successfully without compiler or linker warnings in the
captured output. Host tests, including simulated faults, passed. **Hardware
testing is pending:** Stage 2C.2 fault behavior has not been verified on a
physical Pico 2.

### WS2812 bring-up profile (2026-10-11)

The initial dedicated `pico2-dev-ws2812` profile was built with the same
pinned PlatformIO platform and Arduino-Pico framework. That earlier renderer
used 47,532 B flash and 12,312 B `.data + .bss`; its driver object was 792 B.
The selected profile replaces the default STDOUT display, so whole-profile
deltas are not the framebuffer size alone.

Flash use is 1,012 B above default development. This includes the PIO driver,
bring-up sequencer, and SDK PIO calls; no per-function flash attribution is
claimed. Fresh default builds report `pico2` 44,888 B flash / 11,312 B
`.data + .bss`, and `pico2-dev` 46,520 B / 11,632 B. Static SRAM totals
including the 272-byte vector table are 11,584 B and 11,904 B. The WS2812
buffer and PIO instruction image are absent from both defaults.

The following logical mapping/effects profile is retained as a historical
measurement; that renderer was later removed after target-runtime problems.
The restored raw bring-up profile is retained as the preceding milestone; the
latest corner-proof build measurements are recorded in the milestone table.

### Restored raw bring-up build (2026-10-11)

Fresh `pico2-dev-ws2812` build after removing logical mapping, effects, and
startup bisect code: 47,396 B flash and 12,312 B `.data + .bss`; adding the
272-byte vector table gives 12,584 B static SRAM. This is 1,780 B less flash
and 8 B less `.data + .bss` than the removed full-demo build. It is 136 B less
flash than the historical first bring-up measurement (47,532 B); `.data +
.bss` is unchanged from that historical build. The linked display object is
792 B, including the 768-byte framebuffer and driver state; the PIO instruction
image adds 8 B of SRAM. At that milestone the restored image awaited physical
reverification; the user subsequently confirmed that raw-fill/chase image,
four-corner proof, perimeter trace, and row/column scans on hardware. The
temporary 5x7 font remains available as a known-good reference. The full-height
6x8 candidate was subsequently evaluated and judged too large. The first
compact variable-width font preserved useful spacing but was physically
judged visually unattractive, and the subsequent soft compact candidate was
not accepted. The approved variable-width 5x7 clock font is implemented and
its glyph appearance and rendering behavior are physically verified. It draws at y=0..6 and
leaves row 7 unused, while preserving that row for future overlays.

At the prior milestone, the selected driver owned GP8, PIO0 SM0, and four instruction words at fixed
offset 0. It checks SM0 before claiming it; a conflict leaves GP8 low and
stops initialization. That CPU-chunked transport used no DMA. Its divider 15 at 150 MHz
actually gave 1 Mbit/s, despite the former 800 kHz comment. This historical
transport is superseded by the final holdover correction below.
T0H/T0L are 3/7 cycles; T1H/T1L are 6/4 cycles. The service loop queues at
most eight 24-bit pixel words per application pass and uses a nonblocking 1 ms
interval after the final FIFO write. These are source/build-derived values;
the exact waveform has not been instrumentally measured. User reports the
panel visibly responds to the raw-index chase. Its topology is physically
established as top-left-start vertical serpentine columns; the logical mapping
and four-corner proof were subsequently verified on hardware.

PlatformIO rounds its RAM percentages to one decimal place. Its RAM summary
does not include the 272-byte `.ram_vector_table`; the ELF section totals do.
The “remaining” figures describe link-time region arithmetic only. They are
not measured runtime heap, stack, or application margin. The ELF `.heap`
section spans the remainder of the main RAM region by linker-script design;
that section size must not be interpreted as heap already available to the
application at runtime.

PlatformIO reports `Sketch size` rather than the complete packaged binary
length. The generated `firmware.bin` files were 58,936 B (`pico2`) and 61,952 B
(`pico2-dev`), a 3,016 B difference. The binary includes image/partition and
end metadata outside the PlatformIO sketch-size figure; use the PlatformIO
summary consistently for this profile comparison. Report both figures if a
future milestone changes the build packaging or measurement method.

The profile difference is not a historical growth delta. Major source-level
differences are the production real GPS input versus development simulated
GPS/PPS input, plus the development-only USB console and its buffers. The
shared parsers, timebase, framework, and default STDOUT driver are present in
both. No per-module flash or SRAM attribution is inferred from total build
differences.

Build warnings/resource concerns: both PlatformIO builds succeeded without
compiler or linker warnings in the captured output. The PlatformIO platform
name discrepancy is recorded above. Runtime stack/heap margin and peripheral
usage hidden inside framework code remain unmeasured or unverified.

## GPIO allocation

GPIO numbers are Pico-relative. Current assignments were checked against
[`include/pins.hpp`](../include/pins.hpp), hardware initialization, and the
selected backend implementation.

| GPIO | Function / owner | Production `pico2` | Development `pico2-dev` | Status / notes |
| --- | --- | --- | --- | --- |
| GP0 | GPS UART0 TX (`Serial1`) | Active | Unallocated | Real GPS initializer is excluded from development. |
| GP1 | GPS UART0 RX (`Serial1`) | Active | Unallocated | Real GPS initializer is excluded from development. |
| GP2 | GPS PPS input, rising-edge interrupt | Active | Unallocated | No physical PPS interrupt is registered for simulated input. |
| GP4 | Optional PD-2200 UART1 TX (`Serial2`) through MAX3232 | Unallocated | Unallocated | Claimed only when `AAC_DISPLAY_VFD` is selected. |
| GP5 | Unassigned / available | Unallocated | Unallocated | VFD has no RX GPIO; `Serial2.setRX(-1)` disables UART1 RX when VFD is selected. |
| GP8 | WS2812 DATA | Active in `pico2-ws2812` and `pico2-ws2812-stdout`; unallocated in `pico2` | Active only in `pico2-dev-ws2812` | Set low as GPIO before PIO mux; external SN74HCT541N and approximately 330-ohm resistor connect to panel DIN. |
| Separate WS2812 status DATA | GPIO TBD | Unallocated | Unallocated | General AAC-CE option for other builds; not planned for Dad's build, which uses on-panel informational marks. No pin is assigned or reserved. |
| GP6, GP9–GP22 | No current CE assignment identified | Unassigned | Unassigned | GP8 is separately listed above. No peripheral use is inferred from RP2350 capability. |
| Board-defined `LED_BUILTIN` | Heartbeat output in `main.cpp` | Active | Active | Source uses the board macro; no numeric GPIO is assigned in project pin map, so the exact mapping is not asserted here. |

No physical GPS UART/PPS pins are initialized by the development profile. Default production and development builds select STDOUT and initialize no VFD pins or UART1.
No additional wiring, connector orientation, or WS2812 pixel order is
established by this ledger.

## Peripheral, PIO, and DMA accounting

| Resource | Current status | Ownership / evidence |
| --- | --- | --- |
| UART0 | Active in production only | GPS UART at configured 9,600 baud, 8N1, GP0/GP1. Development excludes `gps_input_real.cpp` and `hardware.cpp`; simulated events use no physical GPS UART. |
| UART1 | Unallocated in default profiles; conditional optional VFD resource | When `AAC_DISPLAY_VFD` is selected, PD-2200 uses transmit-only 9,600 baud, 8N1 on GP4 through MAX3232; RX disabled. Arduino-Pico exposes a global `Serial2` object in the default ELF, but application code does not call or initialize it. |
| USB CDC / `Serial` | Active in both profiles | USB diagnostics at 115,200 baud. Development also uses the console. I/O is serviced in bounded per-loop work. USB core internal buffering is not separately inventoried. |
| GPS PPS interrupt | Active in production only | Rising-edge `attachInterrupt` on GP2 captures `micros()` and increments the real-source sequence. No PPS ISR is attached in development. |
| Watchdog | Active in both profiles | RP2350 watchdog enabled for 4,000 ms. The main loop feeds it after input, diagnostics, heartbeat, timebase, and display service complete. |
| Hardware timers / alarm pool | Framework activity present; application allocation unknown | Application calls `micros()`/`millis()` and does not explicitly claim a timer. ELF contains framework `default_alarm_pool_entries`; exact hardware timer and alarm ownership/use is not established by source inspection. |
| SPI controllers | Unallocated by application | No active application SPI initialization or transaction was found. Historical Bridge/SPI documentation is not an active allocation. |
| I2C controllers | Unallocated by application | No active application I2C initialization was found. |
| PWM | Unallocated by application | No application PWM setup was found. |
| PIO blocks / state machines | No application allocation in defaults (`pico2`, `pico2-dev`) | WS2812-selected profiles (`pico2-ws2812`, `pico2-ws2812-stdout`, `pico2-dev-ws2812`) select PIO0 SM0 explicitly (`pio_sm_is_claimed` then `pio_sm_claim`). If SM0 is already claimed, initialization leaves GP8 low and returns without starting the panel. PIO0 SM1 is not allocated or reserved; it is only a preferred future option for the separate status driver if available. |
| PIO instruction memory | Unallocated by default; four words in selected profile | The WS2812 program is fixed at PIO0 instruction offset 0 and uses four of 32 PIO0 instruction words. No application PIO program competes in this profile. |
| DMA channels | None in default profiles; one in selected WS2812 profile | Driver claims one unused channel at initialization, uses 32-bit reads with PIO0 SM0 TX DREQ and fixed FIFO write address; no IRQ. Claim failure leaves the display inactive without affecting timing. Channel number is runtime-claimed, not hardcoded; framework ownership remains incompletely inventoried. |

The framework contains peripheral support code, and framework-owned USB,
timer, interrupt, or DMA activity may exist outside application source. This
ledger records only verified application ownership and identified framework
evidence; it does not claim the RP2350 resources are otherwise free.

## Static buffers, stack, and heap

The following source capacities are directly inspectable. They are already
included in the linker totals above and must not be added to those totals a
second time.

| Storage | Capacity / evidence | Profile presence |
| --- | --- | --- |
| Production diagnostic queue | 1,024 bytes, `usb_queue` in `src/main.cpp`; ELF symbol confirms 0x400 bytes | Production only |
| Development console diagnostics queue | 1,024 bytes | Development only |
| Development console response queue | 512 bytes | Development only |
| Development console command line | 80 bytes (79 input characters plus terminator) | Development only |
| Development console object | 1,656 bytes total in ELF symbol (`nm`); includes the three arrays above plus state/counters/padding | Development only |
| Simulated NMEA stream storage | 192 bytes | Development only |
| Simulated fault state and receiver/delivered pulse snapshots | Added in Stage 2C.2; no new buffer. Whole-profile static SRAM change is build-derived at +16 B; individual object size is not isolated. | Development only |
| RMC parser line storage | 128 bytes | Both profiles |
| GGA parser line storage | 128 bytes | Both profiles |
| STDOUT pending output | 112-byte fixed line buffer, replaceable by current state; each service submits at most one whole line when CDC has room | Both default profiles |
| WS2812 RGB framebuffer and driver state | 256 × 3-byte RGB values = 768 bytes; latest `display` symbol is reported in the newest milestone below and includes the 1,024-byte prepared GRB DMA stream, four 32-byte glyph-occupancy masks, a 64-element SixPM fall array (384 bytes), and bounded transition state (build-derived from ELF); PIO instruction image adds 8 bytes | `pico2-dev-ws2812` only; absent from default images |
| VFD frame and output command | Two 21-byte rows and 5-byte maximum command, from `clock_display::Frame`/`Output` | VFD-selected builds only; absent from defaults |
| GPS source, timebase, reception and display objects | Persistent globals in `src/main.cpp`; included in ELF totals. Aggregate per-object attribution was not established. | Profile-dependent source; shared timebase/display |

ELF inspection with `arm-none-eabi-nm -S -C` confirmed the production
1,024-byte queue and the development 1,656-byte console object. No linker map
file was produced, so individual object totals beyond directly named symbols
are not assigned from the whole-image delta.

Runtime heap use and stack high-water marks: **unknown / unmeasured** for both
profiles. The linker report does not establish runtime free heap, peak stack,
or the largest contiguous free block. Future measurement should use a
documented runtime method and representative worst-case console, parser,
display-backpressure, and interrupt workloads. Do not add memory
instrumentation without a separate implementation task.

Some functions use bounded automatic character arrays (including 80–128 byte
formatting buffers). Their maximum stack depth and interrupt interaction have
not been measured; no stack consumption is estimated here.

## Timing and watchdog constraints

These are configured limits and algorithmic safeguards from source, not
measured hardware timing or CPU-utilization results.

| Constraint | Configured / implemented value | Resource significance |
| --- | --- | --- |
| GPS PPS nominal cadence | 1 Hz receiver contract | Authoritative boundaries come from captured PPS, not RMC arrival. |
| PPS cadence qualification | Consecutive sequence and 900,000–1,100,000 µs period | Out-of-window or skipped edges prevent qualification. |
| PPS presence timeout | 1,500,000 µs | Timebase invalidates PPS presence after timeout. |
| RMC association window | Sentence start at least 20,000 µs after PPS; completion no later than 900,000 µs after PPS | Whole-second RMC label is associated with the preceding pulse. |
| GPS freshness / association timeout | 3,000,000 µs | Missing valid RMC or usable association unlocks the timebase. |
| Main-loop UART service gap | More than 20,000 µs triggers association discard and startup drain | Buffered serial bytes cannot safely be assigned fresh processing timestamps after a long stall. This is a configured safeguard, not a measured worst-case loop time. |
| GPS bytes processed per loop | At most 64 | Bounds input work so GPS traffic cannot starve later loop services. |
| Simulator schedule | 1,000,000 µs PPS period; RMC starts 200,000 µs after its pulse; events over 20,000 µs late are dropped | Development-only synthetic timing; not evidence of physical timing accuracy. |
| Simulated fault schedules | EARLY RMC starts at 5,000 µs after PPS (first byte timestamp 6,041 µs); LATE starts at 880,000 µs (CR completion 916,458 µs); LATE omits GGA | Deterministic development-only schedules, verified in native virtual-time tests. Not physical receiver measurements. |
| Development console input/output | Up to 32 input bytes and 64 output bytes per loop | Bounded USB service; no measured USB throughput or timing margin. |
| Display output | STDOUT submits at most one bounded line per service; VFD emits at most one payload byte per service after bounded startup command batches; WS2812 prepares one bounded 256-word frame, transfers it with DREQ-paced DMA, and polls a conservative 270 us FIFO/OSR tail plus 1 ms latch; effect-owned perceptual dithering targets 110 Hz only during selected color animations and collapses missed periods; development retains rate/telemetry controls; holdover phase is sampled at target 100 Hz; ordinary dissolve advances at most one 35 ms bucket (or its 40 ms midpoint) per service; recentering advances at most one column per elapsed 80 ms interval; unchanged codes do not retransmit when dithering is disabled | Software service work is bounded; USB/UART/PIO electrical behavior is hardware dependent. |
| Watchdog | 4,000 ms timeout; recurring feed at end of completed main-loop services | Hardware reset protection is implemented. Worst-case feed interval and physical reset behavior are not measured by these builds. |

No loop-frequency, interrupt-latency, UART-overrun, USB-throughput, CPU-load,
or timing-margin measurements were taken for this baseline. Optional VFD power-on settling and reset/configure phases are now advanced
using elapsed-time checks and bounded UART writes; no startup delay blocks the
main loop. The optional WS2812 driver uses the bounded PIO service described
above. Raw panel response and its top-left-start vertical serpentine column
topology were physically verified; waveform measurement and corrected corner
frame behavior remain unverified.

## Display backend resource considerations

### Default backend: STDOUT

- Selected automatically in both standard profiles; uses USB CDC output and no
  display GPIO or UART peripheral. It keeps one replaceable 112-byte line and
  submits at most one line (up to 112 bytes) per service when the USB sink
  reports sufficient room. It replaces stale pending content rather than
  queueing frames. Development
  Console Mode suppresses STDOUT output; pending console responses/diagnostics
  take priority.

### Optional backend: PD-2200 / Noritake-compatible VFD

- Not selected in default profiles. When explicitly selected, it uses UART1
  (`Serial2`) TX on GP4 (physical pin 6) at 9,600 baud, 8N1, through a MAX3232.
  RX is disabled and GP5 remains unassigned. MAX3232 labeling and DB9 wiring
  quirks are external hardware details and do not change the Pico GPIO contract.
- Presentation uses a 20-column, two-row frame. Output retains one submitted
  frame and one in-flight command buffer of at most five bytes; it does not
  queue animation frames. Frames and command storage are included in linker
  totals.
- Each backend service call submits at most one byte when UART reports writable.
  UART acceptance is not physical display readback. UART latency, display
  response, and backpressure behavior require hardware observation.
- The current PD-2200 command protocol and experimentally observed device
  behavior are documented in the [engineering baseline](ce-engineering-baseline.md)
  and [PPS/timebase notes](pps-timebase.md). Do not generalize model-specific
  observations to other displays.

### Optional backend: one 8x32 WS2812 RGB panel

- The selected driver owns GP8 (Pico 2 physical pin 11), PIO0 SM0, four PIO
  instruction words, a 768-byte fixed RGB buffer, and a 1,024-byte immutable
  GRB stream. Its program is fixed at
  offset 0; initialization checks that SM0 is available before claiming it.
- One unused DMA channel is claimed only in selected WS2812 builds; no
  interrupt is added. Pixels serialize as WS2812 GRB, most
  significant bit first. Raw physical index access remains available. The
  logical 32x8 mapping matches the physically established topology: raw index
  zero at top-left, columns progress left-to-right, and traversal alternates
  vertically, starting top-to-bottom in the first column.
- PIO clock is derived from the current system clock for 800 kbit/s: at
  150 MHz, divider 18.75 gives 8 MHz, ten cycles per bit. T0H/T0L are
  3/7 cycles (0.375/0.875 us), T1H/T1L 6/4 (0.75/0.5 us), calculated.
  The prior divider 15 produced 1 Mbit/s. New waveform/physical verification
  is pending. DREQ-paced DMA avoids CPU/USB gaps between pixels.
- DMA completion does not imply wire completion. Output words remain locked
  through an additional worst-case 9-word FIFO/OSR drain (270 us) and then
  1 ms reset-low interval. No blocking wait or second RGB framebuffer exists.
- Development starts dark, shows fixed component-8 red, green, and blue fills,
  returns dark, presents red/green/blue/yellow logical corners one at a time
  (1.8 s each), returns dark, traces all 76 logical perimeter pixels clockwise
  once, returns dark, scans rows 0..7 for 500 ms each and columns 0..31 for
  150 ms each, returns dark, displays fixed `12:34` for 4.5 seconds, returns
  dark, then chases one dim white pixel through raw indices 0..255. This was
  the earlier bring-up runtime; it is retired from normal clock-mode runtime.
  The raw chase, panel topology, corners, perimeter, rows, columns, and 5x7
  glyph rendering were physically verified. Waveform measurements remain
  unavailable.
- Current development behavior renders civil `HH:MM` from the shared
  `presentation::State`, using its UTC validity and zone. The physical face
  always uses unpadded 12-hour time, with midnight/noon as 12. The approved
  5x7 clock glyphs use declared widths 3..5 for digits and 1 for the colon,
  and center by measured string width. Glyphs draw at y=0..6; the primary time
  renderer leaves row 7 unpainted. Dad's build uses row 7 x=0..30 for its
  local calendar marker, leaves (31,7) free, and uses (31,4)/(31,3) for timing
  health/holdover. The original bring-up 5x7, 6x8, first compact,
  and soft compact candidates remain available. The 6x8 was judged too large;
  earlier compact fonts were not approved. Exact approved-glyph physical
  display rendering is physically verified. The preserved reference amber is
  logical `(255, 96, 0)` at brightness 6; its desired appearance was observed
  through the BTF panel's earlier black-grid/LCD-diffuser stack. The user now
  reports a light-gray printed grid plus diffuser; matching amber appearance
  through this current stack has not been reverified. Invalid UTC clears
  the last clock frame.
  A changed actual-width centered origin starts the presentation-only recenter
  slide: the newest time is adopted at the current visual x immediately, then
  advances at most one whole column per elapsed 80 ms interval. The state is
  monotonic-time driven, fixed-size, and absent from default non-WS2812 images.
  Calendar, health, and holdover pixels are composed afterward and do not move.
  Genuine civil `:59`→`:00` ordinary-hour boundaries use the presentation-owned
  pixel dissolve before any required recenter. Two fixed 32-byte occupancy
  masks retain old/new glyph geometry; no RGB framebuffer or heap allocation
  was added. Eight deterministic coordinate buckets disappear and reappear at
  35 ms per step around a 40 ms dark midpoint, with at most one advance per
  service. Major 6 AM/noon/6 PM/midnight events are classified with
  precedence. SixAM now retains one 32-byte glyph mask and analytic sun
  geometry, with bounded phase/tint state; its first-pass sunrise awaits
  physical verification. Noon is implemented and physically approved.
  First-pass Midnight adds 368 B fixed state (32 B final mask, 64 × 3 B
  collapse pixels, 7-slot starfield, and bounded scalar/PRNG state) with no
  heap or RGB framebuffer, and awaits physical evaluation. SixPM stores one 6-byte record for each of up to 64
  falling glyph pixels (384 B total capacity; 51 are used by 6:00). Each record
  has independent final x/y, current y, and release offset. The rain renderer
  composes landed and visible per-pixel positions; it does not translate the
  glyph mask. No RGB framebuffer or heap allocation was added. Glyph-slice
  scanning and minute-stepped tint remain in the same presentation state.
  Global software brightness is applied during output serialization, with
  default 2/255 and rounded integer scaling `(channel * brightness + 127) /
  255`. Development console `brightness` reports it and
  `brightness <0-255>`
  changes it. The development-only `color` and `color <r> <g> <b>` commands
  report/set temporary logical RGB (each channel 0..255); a color-generation
  change redraws and retransmits the same `HH:MM` even when the minute is
  unchanged. Logical color stays full scale and upstream of brightness and any
  future transfer correction. Brightness-generation tracking also retransmits
  the current frame after a change. Brightness and color remain independent.
  This is an
  appearance control, not current limiting; panel 5 V supply handling is
  untouched. The development build offers `off`, `g2`, and `ws` characterization
  modes after brightness scaling; production remains off/linear. The two
  comparison curves are not approved production behavior. A separate
  current-budget limiter and ambient-light control remain future work. Current limiting may later
  scale outgoing frames against a measured/configured budget; its ordering
  relative to transfer correction is undecided. The amber appearance anchor
  is physically evaluated; electrical current and thermal behavior remain
  unmeasured.
- The external panel path uses the wired SN74HCT541N and approximately 330-ohm series
  resistor to panel DIN. Development uses a separate regulated 5 V panel supply
  and shared ground. Current, signal quality, and thermal behavior are unknown.

### Build-specific on-panel informational overlay

- Dad's WS2812 build composes a steady local day marker at `(day-1,7)` for
  day 1..31, timing health at `(31,4)`, and holdover at `(31,3)`. The health
  pixel follows GPS validity, PPS presence/lock, and fresh GGA satellite count
  thresholds (>4 green, 4 amber, otherwise muted red). Calendar and health
  composition are implemented after background/proof and glyph paint.
- Calendar blue `(0,0,255)` is acceptable for now; approved health colors
  `(0,255,32)`, `(255,128,0)`, and `(160,32,40)` are unchanged.
- Both prior holdover passes were physically rejected. The latest 2..24
  serializer-brightness pass had only 23 final RGB states/half-cycle, was
  too bright and pink, stepped, and exhibited intermittent unrelated flicker.
- Temporal error diffusion was physically rejected despite accepted pure-red
  hue and promising DMA transport. It is removed. Current provisional holdover
  uses fixed red `(255,0,0)`, a cosine 5 s cycle, and maps the envelope at/below
  0.5 to OFF. Above cutoff, `red = 1 + round(7 * active^2)` for active
  `(envelope - 0.5)/0.5`, yielding eight nonzero levels 1..8. Nominal half
  cycle has a 2.5 s OFF dwell/cycle, 242/250 repeated adjacent samples, and a
  maximum adjacent jump of 1 (OFF to 1). The code-1 plateau is ~0.20 s each
  side. `lvl <0-32|off>` remains available. Smoothness/natural OFF dwell pending. No real holdover state
  is implemented; production stays off and `h on` is proof-only.
- The driver object is 1,868 B. It reuses the 768-byte logical framebuffer
  and adds a 1,024-byte wire image required to feed DMA without CPU FIFO gaps.
  Remaining state changes net against removed per-pixel serializer metadata.
  Output preparation includes all transforms and final holdover RGB before
  the stream is frozen. No brightness/transfer metadata is read during DMA.
- At a hypothetical 100 frames/s, calculated data-stream duty is 76.8%
  (7.68 ms of each 10 ms interval). Stable unchanged codes do not retransmit;
  DMA output continues independently of USB/main-loop delays.
  CPU cost, real refresh jitter, runtime stack/heap and power remain unmeasured.

### Planned separate WS2812 status chain

- Approximately 3–4 discrete WS2812 LEDs remain a general AAC-CE
  logical/electrical option for other builds; they are not planned for Dad's
  current clock. They form a separate device and are never appended to the
  256-pixel panel chain, preserving independent ownership and serviceability.
- The future status driver owns its LED count, meanings/colors, data GPIO, and
  update cadence. The main panel driver owns its 32x8 geometry, framebuffer,
  clock presentation, and applicable themes/animations. The drivers should not
  depend on each other; they may share a low-level WS2812 PIO transport.
- Intended data path: unassigned Pico GPIO → spare channel on the existing
  SN74HCT541N → separate approximately 330-ohm series resistor → status LEDs.
  No GPIO has been selected or reserved.
- PIO0 SM1 is preferred for status only if available when implemented. It is
  not an allocation or reservation. Reusing the panel's loaded four-instruction
  WS2812 program is preferred where practical. No status framebuffer, PIO
  state machine, instruction memory, DMA, or interrupt is currently allocated.

## Power and physical measurement gaps

No resource figures in this section are firmware build measurements.

| Item | Status |
| --- | --- |
| WS2812 panel current and electrical response | Unknown; software brightness is an appearance control, not a current limit. The user reports development appearance observations through the installed grid/diffuser at brightness 1..16; measure actual current and validate output transfer on this panel before setting electrical limits or a gamma curve. |
| Panel thermal behavior | Unknown; requires representative enclosed operating measurements. |
| 5 V supply capacity and margin | The 5 V / 2 A figure is a provisional planning target, not a verified requirement. Confirm panel, Pico, level-shifter, and transient loads before selecting limits. |
| HCT541 logic levels and data integrity | Wired SN74HCT541N plus approximately 330-ohm series resistor; actual Pico-to-panel waveform and timing have not been measured. Panel uses separate regulated 5 V during development and shares ground. |
| Matrix pixel mapping and physical orientation | Established by raw chase, panel silkscreen, four-corner proof, perimeter trace, row/column scans, and live `HH:MM` clock: raw zero is top-left; columns progress left-to-right with alternating vertical direction, first column top-to-bottom. |
| Current optical stack | User reports a light-gray printed grid plus diffuser. The earlier black-grid observations and amber reference appearance are historical measurements on a previous optical stack; their exact perceived appearance through the current stack is not reverified. Re-evaluate overlay colors physically; enclosure, thermal impact, and light leakage remain open. |
| GPS PPS/RMC hardware timing | Physical GPS receiver setup and whole-second association timing require receiver-specific observation. Simulator qualification does not establish these properties. |
| Development USB console on Pico 2 | Stage 2C.1 physical console verification is complete per current project status. Stage 2C.2 fault behavior remains physically unverified. |

## Resource concerns and action items

1. Keep future production and development build measurements separate and
   compare them with this first baseline using the same PlatformIO/toolchain
   measurement method where possible.
2. Measure runtime stack high-water and heap behavior on representative hardware
   before making claims about remaining runtime memory. Preserve the distinction
   between the linker RAM region, scratch banks, and runtime allocator/stack use.
3. Inspect framework/runtime peripheral ownership before assigning DMA,
   hardware timers, PIO, or other resources to future backends.
4. Verify the live clock mode, confirm the PIO waveform and electrical
   levels, and establish power/thermal behavior before final WS2812 rendering.
   Current and signal-integrity limits remain unmeasured.
5. Verify physical GPS PPS/RMC timing and complete Stage 2C.2 fault-injection
   checks before recording those behaviors as physically qualified. Stage
   2C.1 console verification is complete per current project status.

## Milestone history

Rows below are point-in-time build and status records; older decisions and
pending-verification notes are historical snapshots. The latest applicable
milestone governs current behavior and supersedes prior palette and dither
policy descriptions.

| Date | Milestone | Production (`pico2`) | Development (`pico2-dev`) | Notes |
| --- | --- | --- | --- | --- |
| 2026-10-09 | First resource baseline; Stage 2C.1 development-console working-tree state | Flash 46,624 B; static SRAM including vector table 11,532 B | Flash 49,640 B; static SRAM including vector table 12,116 B | Both builds and host suite passed. Console remains unverified on physical Pico 2. No prior baseline or historical resource delta exists. |
| 2026-10-10 | Stage 2C.2 development-only simulated GPS/PPS fault injection | Flash 46,624 B (Δ 0); static SRAM 11,532 B (Δ 0) | Flash 51,648 B (Δ +2,008); static SRAM including vector table 12,132 B (Δ +16) | Both builds and host fault/regression suite passed. No GPIO/peripheral assignment changes. Physical Pico 2 fault-injection verification is **PENDING**. |
| 2026-10-10 | Compile-time display framework and default STDOUT | Flash 44,888 B (Δ −1,736); `.data + .bss` 11,312 B; static SRAM including vector table 11,584 B (Δ +52) | Flash 46,520 B (Δ −5,128); `.data + .bss` 11,632 B; static SRAM including vector table 11,904 B (Δ −228) | Build-derived from default STDOUT profiles. Removed default VFD-linked code and VFD buffers; exact per-driver deltas are not isolated. One-off `pico2` VFD-only build: 46,664 B flash / 11,268 B `.data + .bss` / 11,540 B including vector table. One-off STDOUT+VFD build: 46,672 B / 11,400 B / 11,672 B including vector table. Host regression suite and both default builds passed; no physical verification. |
| 2026-10-11 | WS2812 PIO bring-up driver and raw-index development renderer | `pico2`: 44,888 B flash / 11,312 B `.data + .bss`; `pico2-dev`: 46,520 B / 11,632 B; default values match display-framework milestone | `pico2-dev-ws2812`: 47,532 B flash; 12,312 B `.data + .bss`; 12,584 B including vector table | Selected build owns GP8; PIO0 SM0, instruction offset 0 and four instruction words; no DMA or interrupt; 768-byte RGB framebuffer and 8-byte PIO instruction image. Dev bring-up is bounded to eight FIFO words per service and a 1 ms post-write latch interval. Raw-index chase was subsequently physically verified; exact mapping and instrumented waveform/electrical measurements remain unavailable. |
| 2026-10-11 | Logical 32x8 mapping and full demo | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B / 11,632 B (unchanged) | `pico2-dev-ws2812`: 49,176 B flash (Δ +1,644); 12,320 B `.data + .bss` (Δ +8); 12,592 B including vector table (Δ +8) | WS2812 `display` object is 800 B (768-byte framebuffer + 32-byte state); PIO image remains 8 B. GP8, PIO0 SM0/four instruction words unchanged; no DMA, interrupts, or extra GPIO. Defaults have no WS2812 framebuffer or PIO allocation (confirmed by default ELF symbols). The user reports raw-chase response; logical mapping remains provisional pending corner/perimeter observation. |
| 2026-10-11 | Restored first physically working raw bring-up behavior | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B / 11,632 B (unchanged) | `pico2-dev-ws2812`: 47,396 B flash; 12,312 B `.data + .bss`; 12,584 B including vector table | Build-derived restored profile; 1,780 B less flash and 8 B less `.data + .bss` than the removed full-demo profile. 792-byte display object contains the fixed 768-byte RGB buffer and state; PIO instruction image is 8 B. Default ELF symbol inspection finds no WS2812 driver/PIO symbols. GP8, PIO0 SM0, four instruction words, no DMA/interrupt remain the selected resource contract. The user subsequently physically verified that simple image. |
| 2026-10-11 | Provisional logical map and four-corner proof | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B / 11,632 B (unchanged) | `pico2-dev-ws2812`: 47,532 B flash (Δ +136); 12,312 B `.data + .bss` (Δ 0); 12,584 B including vector table (Δ 0) | Build-derived. Added the bounds-checked logical 32x8 helper and four individually held corner frames; framebuffer and driver object size remain unchanged. Transport/resource ownership unchanged. Default ELFs contain no WS2812/PIO symbols. Corner mapping is not physically verified. |
| 2026-10-11 | Correct logical topology to observed vertical serpentine columns | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B / 11,632 B (unchanged) | `pico2-dev-ws2812`: 47,524 B flash (Δ -8); 12,312 B `.data + .bss` (Δ 0); 12,584 B including vector table (Δ 0) | Build-derived. Corrected only the logical-to-raw mapping helper and its focused tests/docs. The 768-byte framebuffer, GP8, PIO0 SM0/four instruction words, DMA/interrupt use, and raw chase are unchanged. Default ELFs remain free of linked WS2812/PIO resources. Physical topology is established from the observed raw chase; corrected corner frames await re-verification. |
| 2026-10-11 | Logical perimeter trace | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B / 11,632 B (unchanged) | `pico2-dev-ws2812`: 47,828 B flash (Δ +304); 12,312 B `.data + .bss` (Δ 0); 12,584 B including vector table (Δ 0) | Build-derived. Added a bounds-checked 76-step perimeter coordinate helper and one-lap demo state using the existing pixel-index storage. Verified mapping, transport, GP8/PIO0 SM0 ownership, framebuffer, and raw chase are unchanged. Default ELFs contain no linked WS2812/PIO resources. Perimeter awaited physical verification at this measurement milestone; user subsequently confirmed it. |
| 2026-10-11 | Logical row and column scans | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B / 11,632 B (unchanged) | `pico2-dev-ws2812`: 48,076 B flash (Δ +248); 12,312 B `.data + .bss` (Δ 0); 12,584 B including vector table (Δ 0) | Build-derived. Added bounded 32-pixel row frames held 500 ms and 8-pixel column frames held 150 ms, reusing the existing framebuffer and pixel index. Mapping, PIO/transport, ownership, and raw chase are unchanged. Default ELFs have no linked WS2812/PIO symbols. Scans await physical verification. |
| 2026-10-11 | Temporary 5x7 numeric glyph proof | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B / 11,632 B (unchanged) | `pico2-dev-ws2812`: 48,408 B flash (Δ +332); 12,312 B `.data + .bss` (Δ 0); 12,584 B including vector table (Δ 0) | Build-derived. Added a static digits/colon glyph table and fixed `12:34` rendered through logical coordinates after geometry proofs. Framebuffer size and static SRAM are unchanged. Mapping, transport, PIO ownership, and raw chase are unchanged; default ELFs remain without WS2812/PIO symbols. Font/text behavior awaits physical verification. |
| 2026-10-11 | Retire bring-up runtime; display presentation-state clock | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B / 11,632 B (unchanged) | `pico2-dev-ws2812`: 48,152 B flash (Δ −256); 12,308 B `.data + .bss` (Δ −4); 12,580 B including vector table (Δ −4) | Build-derived. Removed the demo scheduler and replaced fixed text with an `HH:MM` renderer consuming the shared snapshot and existing civil-time conversion. The panel object remains framebuffer-owning; no second framebuffer was added. GP8, PIO0 SM0/four instruction words, eight-word service bound, 1 ms latch, no DMA/interrupt remain unchanged. Default build sizes are unchanged; ELF symbol scans show no WS2812/font/PIO references in defaults. User-reported prior geometry/font physical verification is preserved; new clock-mode runtime awaits physical verification. |
| 2026-10-11 | Global WS2812 brightness and development console command | `pico2`: 44,888 B flash / 11,312 B RAM (unchanged); `pico2-dev`: 46,520 B flash / 11,632 B RAM (unchanged) | `pico2-dev-ws2812`: 48,560 B flash (Δ +408); 12,320 B RAM (Δ +12); 12,592 B including vector table (Δ +12) | Build-derived using PlatformIO summaries and ELF sections/symbols. The display composition is 796 B, logical framebuffer remains 768 B, PIO image remains 8 B. Brightness state adds a 1-byte setting and 4-byte generation counter, plus driver tracking state. GP8, PIO0 SM0/four instruction words, no DMA/interrupt, eight-word service bound and 1 ms latch remain unchanged. Default ELFs contain no linked WS2812/font/brightness/PIO symbols. No hardware measurement was performed. |
| 2026-10-11 | First full-height 6x8 clock-font candidate | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B flash / 11,632 B `.data + .bss` (unchanged) | `pico2-dev-ws2812`: 48,572 B flash (Δ +12); 12,320 B `.data + .bss` (Δ 0); 12,592 B including vector table (Δ 0) | Build-derived. Font table and logical glyph renderer add 12 B to selected-profile flash; no static SRAM delta and no second framebuffer. Default ELF symbol scans show no WS2812 driver/PIO or either numeric font linked. GP8, PIO0 SM0/four instruction words, no DMA/interrupt, transport and brightness pipeline remain unchanged. 5x7 remains physically verified reference; 6x8 awaits physical verification. |
| 2026-10-11 | Compact variable-width font and development logical clock color | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B flash / 11,632 B `.data + .bss` (unchanged) | `pico2-dev-ws2812`: 49,296 B flash (Δ +724); 12,336 B `.data + .bss` (Δ +16); 12,608 B including vector table (Δ +16) | Build-derived. Added compact font/table/layout code and development RGB parsing/control. The selected `display` object is 800 B, framebuffer stays 768 B, PIO image stays 8 B; static SRAM includes color state and refresh tracking. GP8/PIO0 SM0/no DMA/no interrupt, transport and brightness output stage are unchanged. Default ELFs contain no WS2812, PIO, font, or clock-color symbols. Prior fonts preserved; compact font awaits physical evaluation. |
| 2026-10-11 | Soft compact clock-font candidate and unpadded 12-hour rendering | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B flash / 11,632 B `.data + .bss` (unchanged) | `pico2-dev-ws2812`: 49,352 B flash (Δ +56); 12,336 B `.data + .bss` (Δ 0); 12,608 B including vector table (Δ 0) | Build-derived from PlatformIO summaries; static SRAM includes the unchanged 272-byte vector table in total. The new glyph table and renderer are selected only by WS2812 rendering. Default ELF symbol scans found no clock renderer, numeric clock font, WS2812 driver, or color-control symbols. Existing framebuffer, GP8/PIO0 SM0, four PIO instruction words, transport, color, and brightness path are unchanged. Earlier fonts remain available. New candidate awaits physical evaluation. |
| 2026-10-11 | Conventional 4x6 compact WS2812 clock font | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (unchanged); `pico2-dev`: 46,520 B flash / 11,632 B `.data + .bss` (unchanged) | `pico2-dev-ws2812`: 49,336 B flash (Δ −16); 12,336 B `.data + .bss` (Δ 0); 12,608 B including vector table (Δ 0) | Build-derived from PlatformIO summaries. Replaced the active soft 5x7 candidate with six-row glyphs (2–4 columns wide) drawn at y=1..6; row 7 remains unused. No second framebuffer or SRAM increase. Prior font headers/tests remain available. Default profile totals are unchanged; font is awaiting user physical evaluation. |
| 2026-10-12 | Approved variable-width 5x7 glyphs and fixed 12-hour physical face | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (Δ 0); static SRAM including vector table 11,584 B (Δ 0) | `pico2-dev`: 46,520 B flash / 11,632 B `.data + .bss` (Δ 0); static SRAM including vector table 11,904 B (Δ 0) | Build-derived from requested profiles. `pico2-dev-ws2812`: 49,336 B flash / 12,336 B `.data + .bss` / 12,608 B including vector table (Δ 0 from previous WS2812 build). No buffer, GPIO, PIO, DMA, interrupt, or SRAM allocation changed; the glyph table replacement and 12-hour formatter are within the same linked profile footprint. All requested host tests passed. Exact glyph appearance on the panel remains unverified. |
| 2026-10-12 | Development WS2812 transfer characterization harness | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (Δ 0); `pico2-dev`: 46,520 B / 11,632 B (Δ 0) | `pico2-dev-ws2812`: 51,372 B flash (Δ +2,036); 12,352 B `.data + .bss` (Δ +16); static SRAM including vector table 12,624 B (Δ +16) | Build-derived. Added development-only curve selection and fixed-size color/ramp patterns; no framebuffer or peripheral allocation changed. The 16 B static SRAM increase is mode/pattern generation and refresh state. Production/default profiles remain unchanged. Physical curve comparison remains pending; neither candidate is approved for production. |
| 2026-10-12 | Historical soft-white candidate, named palette, and in-place logical compositor (white choice superseded) | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` (Δ 0); `pico2-dev`: 46,520 B / 11,632 B (Δ 0) | `pico2-dev-ws2812`: 51,972 B flash (Δ +600); 12,360 B `.data + .bss` (Δ +8); static SRAM including vector table 12,632 B (Δ +8) | Build-derived. The compositor reuses the existing 768-byte framebuffer; no extra framebuffer, PIO, DMA, GPIO, or interrupt allocation. Added static proof-mode state and compositing/palette code. At this historical milestone RGB(255, 240, 220) was documented as default; a later temporary documentation decision selected RGB(255, 255, 255), itself superseded by the current approved normal white RGB(255, 255, 220). Resource measurements remain historical and unchanged. |
| 2026-10-12 | Persistent calendar, timing-health, and holdover presentation overlay | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 53,824 B flash (Δ +1,852); 12,396 B `.data + .bss` (Δ +36); 12,668 B including vector table (Δ +36) | Build-derived. ELF `display` symbol is 844 B; the 768-byte framebuffer is reused, with no second frame buffer, GPIO, PIO, DMA, or interrupt added. Added small overlay state/animation and development proof controls. Local day marker and health rendering are implemented. Holdover stays off in production because the timing engine has no holdover state; `h on` is proof-only. Host suite passed. No physical overlay evaluation was performed; provisional colors need checking through the current light-gray printed grid and diffuser. |
| 2026-10-12 | Corrected informational-overlay bench issues (physical recheck pending) | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 53,972 B flash (Δ +148); 12,404 B `.data + .bss` (Δ +8); 12,676 B including vector table (Δ +8) | Build-derived from requested profiles. WS2812 `display` symbol is 852 B (Δ +8); the 768-byte framebuffer remains, with no extra frame buffer, GPIO, PIO, DMA, or interrupt allocation. Added explicit per-frame output snapshot and per-pixel holdover output-brightness settings; production/dev non-WS profiles remain unchanged. Calendar blue and proof semantics are code changes. Holdover correction is unverified on the panel. |
| 2026-10-12 | Final holdover correction candidate: fractional red and immutable DMA output | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 57,768 B flash (Δ +3,796); 13,424 B `.data + .bss` (Δ +1,020); 13,696 B including vector table (Δ +1,020) | Build-derived. Driver symbol 1,868 B (Δ +1,016); added 1,024-byte prepared GRB image, one DMA channel, fractional scalar state and cosine/output code. Per-pixel serializer metadata removed. GP8/PIO0 SM0/four instructions unchanged; no IRQ. Host stress passed 100,000 immutable frames / 200 cycles. Corrected rate is 800 kbit/s; dimness/smoothness, DMA waveform and sustained physical corruption recheck remain pending. |
| 2026-10-12 | Stable direct low-level intensity characterization | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 58,244 B flash (Δ +476); 13,420 B `.data + .bss` (Δ −4); 13,692 B including vector table (Δ −4) | Build-derived against preceding DMA milestone. Driver symbol remains 1,868 B; removed temporal accumulator, added level proof and stateless local square mapping. No new buffers, DMA channels, PIO instructions, GPIO or IRQ. DMA/800 kbit/s/270 us drain/1 ms reset unchanged. Host suite including 100,000 immutable frames passed. Direct 1..16 red-code smoothness and acceptable physical peak remain pending. |
| 2026-10-12 | Holdover direct breath range 0..10 for physical review | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 58,276 B flash (Δ +32) / 13,420 B `.data + .bss` / 13,692 B including vector table (RAM Δ 0) | Build-derived against preceding direct-intensity milestone. Added an envelope cutoff at 0.5 and active mapping 3 + round(7 × active²): eight nonzero levels, 242/250 repeated adjacent nominal 10 ms samples, max jump 3 at the OFF/3 boundary. Calculated OFF dwell ~2.5 s/cycle. No transport, buffer, GPIO, DMA, PIO, IRQ or clock appearance changes. Physical breathing smoothness remains pending. |
| 2026-10-12 | Shift holdover active red range down to 1..8 | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 58,260 B flash (Δ −16); 13,420 B `.data + .bss` / 13,692 B including vector table (RAM Δ 0) | Build-derived versus preceding cutoff build. Only active range constants changed; no transport, buffer, GPIO, DMA, PIO, IRQ or timing changes. Cutoff 0.5 and ~2.5 s OFF dwell retained; active range 1..8 has eight nonzero levels, 242/250 repeated samples and maximum adjacent jump 1. Physical review pending. |
| 2026-10-13 | Nonblocking presentation-only recenter slide | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 58,428 B flash (Δ +168); 13,428 B `.data + .bss` (Δ +8); 13,700 B including vector table (Δ +8) | Build-derived against the preceding WS2812 milestone. The `display` symbol is 1,876 B (Δ +8) for fixed recenter position/timestamp state; no heap or second framebuffer. Actual-width origin changes alone trigger the 80 ms whole-column slide. GP8, PIO0 SM0/four instructions, one DMA channel, immutable wire image, transport timing, GPIO and IRQ ownership are unchanged. ELF symbol inspection confirms both default profiles contain no WS2812/PIO/recenter symbols. Host tests passed; no firmware was uploaded and physical behavior is unverified. |
| 2026-10-13 | Civil-time event resolver and ordinary hourly pixel dissolve | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 59,288 B flash (Δ +860); 13,504 B `.data + .bss` (Δ +76); 13,776 B including vector table (Δ +76) | Build-derived against the recenter milestone. The `display` symbol is 1,952 B (Δ +76); transition storage includes two 32-byte logical occupancy masks and small fixed resolver/dissolve state, with no heap or second RGB framebuffer. Ordinary dissolve is 8 × 35 ms out + 40 ms midpoint + 8 × 35 ms in and hands off to the existing 80 ms recenter only after completion. Special-event precedence is active but its choreography remains planned. GP8, PIO0 SM0/four instructions, one DMA channel, immutable wire image, transport timing, GPIO and IRQ ownership are unchanged. ELF inspection confirms default profiles contain no WS2812/PIO/dissolve/event-transition symbols. No firmware was uploaded for that milestone; the user subsequently reports that the ordinary dissolve/event-precedence work has been physically verified. |
| 2026-10-13 | SixPM falling-glyph and amber-sweep presentation effect | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 60,852 B flash (Δ +1,564); 13,560 B `.data + .bss` (Δ +56); 13,832 B including vector table (Δ +56) | Build-derived against the resolver/dissolve milestone. The `display` symbol is 2,008 B (Δ +56); the SixPM state adds one 32-byte logical glyph mask plus bounded scalar phase/tint state, with no heap or RGB framebuffer. Rain uses a deterministic coordinate hash, bottom-to-top destination-row release, overlapping vertical falls at final x, and 36 ms fall/row cadence with up to 64 ms intra-row release stagger; actual 6:00 mask nominally completes in 352 ms. Clear beat 60 ms, settle 550 ms, glyph-slice sweep 40 ms outbound / 350 ms hold / 80 ms return; amber tint decays in 20-point civil-minute steps through 18:05. GP8, PIO0 SM0/four instructions, one DMA channel, immutable wire image, transport timing, GPIO and IRQ ownership are unchanged. `pico2` and `pico2-dev` totals are unchanged, and ELF inspection confirms no SixPM/dissolve/WS2812 presentation state is linked in either default profile. Host tests pass; no firmware was uploaded and SixPM physical verification is pending. |
| 2026-10-13 | Retuned SixPM rain timing after physical observation | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 60,868 B flash (Δ +16); 13,560 B `.data + .bss` (Δ 0); 13,832 B including vector table (Δ 0) | Build-derived against the first SixPM milestone. No state or buffer growth; longer motion timing uses 300 ms per vertical row, 360 ms between row-group releases, and 20 ms within-row staggering. The resulting actual-mask assembly duration is calculated as 2.98 s. Existing 550 ms settle and 40/350/80 ms scanner cadence remain unchanged. Physical observation found the first rain too fast; revised behavior requires retest. |
| 2026-10-13 | Independent SixPM falling-pixel correction | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 61,036 B flash (Δ +168); 13,940 B `.data + .bss` (Δ +380); 14,212 B including vector table (Δ +380) | Build-derived against the preceding rain-timing milestone. ELF `display` symbol is 2,388 B (Δ +380). SixPM has a fixed 64 × 6 B = 384 B independent-element array; the net whole-profile increase is 380 B because a 4-byte shared render timestamp was removed. The current glyph mask contains 51 destinations. Each element stores its own x, final y, current y, and release offset; no heap or RGB framebuffer was added. Independent row motion is 100 ms, bottom-up landing groups are 360 ms apart, and per-row pixel releases stagger by 20 ms; the current mask completes in 3.02 s. The 550 ms settle and scanner/tint behavior are unchanged. Panel testing identified the former inchworm-like whole-glyph motion; corrected rain remains unverified pending physical retest. |
| 2026-10-14 | First-pass SixAM sunrise presentation effect | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 62,352 B flash (Δ +1,196); 13,992 B `.data + .bss` (Δ +52); 14,264 B including vector table (Δ +52) | Build-derived against the preceding SixPM rain-tuning build. The `display` symbol is 2,440 B (Δ +52): one 32-byte SixAM glyph mask plus bounded phase/tint state; no RGB framebuffer or heap was added. The circular sun is analytic and adds no mask storage. No frame-sized local storage was added. GP8, PIO0 SM0/four instructions, DMA, immutable wire image, transport timing, GPIO, and IRQ ownership are unchanged. Default production/development profile totals remain unchanged. Host tests pass; SixAM physical verification is pending. |
| 2026-10-14 | Development-only WS2812 temporal-dither A/B experiment | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 63,232 B flash (Δ +1,012); 15,548 B `.data + .bss` (Δ +1,556); 15,820 B including vector table (Δ +1,556) | Build-derived versus the clean pre-experiment selected profile (62,220 B flash / 13,992 B `.data + .bss` / 14,264 B including vector table). The ELF `display` symbol is 3,992 B (Δ +1,552). A fixed 1,538-byte development-only dither object stores one previous source code and one remainder byte per output channel; no heap or second 768-byte RGB framebuffer. Dither is after global brightness scaling and before the independently selected transfer curve. Its default is off; `dither on|off` is development-console controlled. Static refresh targets 10 ms (100 Hz); a 256-pixel 800 kbit/s stream plus 270 us FIFO/OSR tail and 1 ms latch calculates to 8.95 ms, leaving about 1.05 ms before the next target period. This is lifecycle arithmetic, not a measured sustained hardware refresh rate. Missed ticks are skipped and DMA-owned words remain immutable. The (31,3) holdover output still uses its existing direct device-code override after frame preparation and does not use dither. No GPIO, PIO, DMA, wire-image, or timing-engine ownership changed; default profiles have no linked dither state. Host tests pass; physical A/B evaluation is pending. |
| 2026-10-14 | Perceptual WS2812 temporal-dither comparison mode | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 63,484 B flash (Δ +252); 15,548 B `.data + .bss` (Δ 0); 15,820 B including vector table (Δ 0) | Build-derived versus the basic-dither milestone. The 3,992 B `display` object and 1,538 B dither state are unchanged; no heap or framebuffer added. `dither off|basic|perceptual` selects modes; `dither` reports current mode and legacy `dither on` aliases `basic`. Perceptual mode suppresses residuals ≤8/255 and starts each pixel/channel accumulator at a deterministic coordinate-hash phase; the basic remainder-carry output is unchanged. The existing 10 ms/100 Hz target, static refresh, immutable DMA ownership, gamma ordering, and direct holdover-code override are unchanged. Default profiles still link no dither resources. Host tests and all three builds pass; physical comparison remains pending. |
| 2026-10-14 | SixAM-owned temporary perceptual-dither request | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 63,436 B flash (Δ −48); 15,548 B `.data + .bss` (Δ 0); 15,820 B including vector table (Δ 0) | Build-derived versus the perceptual-dither milestone. The 3,992 B `display` object and 1,538 B dither state are unchanged. Presentation requests perceptual mode while the genuine SixAM primary effect or event-derived tint is active; the driver temporarily overrides, but does not mutate, the console-selected mode. Entry/exit reset residuals, and default OFF resumes after 06:05. DMA/PIO, 100 Hz target, static refresh, gamma order, and holdover direct output are unchanged. Default profiles contain no dither symbols. Host tests/builds pass; physical SixAM dither test remains pending. |
| 2026-10-14 | Limit SixAM-owned perceptual dither to warm sun phase | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 63,452 B flash (Δ +16); 15,548 B `.data + .bss` (Δ 0); 15,820 B including vector table (Δ 0) | Build-derived versus the previous SixAM dither lifecycle. The 3,992 B `display` object is unchanged. Dither request is true only in sunrise phase while elapsed time is below `kBlueWashStartUs`; at the blue-wash boundary the driver resets residuals and reconciles to the console-selected mode. The event-derived blue tint and all SixAM timing/geometry/colors are unchanged. Physical retest pending. |
| 2026-10-14 | SixPM-owned perceptual dither for amber effect | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 63,476 B flash (Δ +24); 15,548 B `.data + .bss` (Δ 0); 15,820 B including vector table (Δ 0) | Build-derived versus the SixAM-only request build. The 3,992 B `display` object is unchanged; no heap or framebuffer added. SixPM requests perceptual mode during the amber scanner phases and 18:00 full-amber hold; white clear/rain/settle remain on the normal path. Request releases at the 18:01 tint step. Driver residual reset/reconciliation is shared with SixAM; console mode is retained and resumes outside the temporary request. Physical test pending. |
| 2026-10-14 | Development WS2812 dither refresh telemetry and rate control | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B flash / 11,632 B `.data + .bss` / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 64,736 B flash (Δ +1,260); 15,600 B `.data + .bss` (Δ +52); 15,872 B including vector table (Δ +52) | Build-derived against the preceding SixPM effect-dither build (63,476 B / 15,548 B). Driver object is 3,980 B (−12 B); the development-only schedule/statistics singleton is 60 B. Whole-profile static SRAM delta is build-derived at +52 B. No heap allocation, framebuffer, DMA/PIO/GPIO, interrupt, or transport ownership was added; runtime heap use is not instrumented. `dither rate` reports DMA-launch start interval min/average/max, derived sustained rate, eligibility-to-launch latency, skipped slots, actual DMA-busy conflicts, and output-lease busy conflicts in a bounded 100-interval window. 50–110 Hz is accepted; default remains 100 Hz and 120 Hz is rejected. Protocol lifecycle is calculated at 7.68 ms wire + 270 us FIFO/OSR tail + 1 ms reset-low = 8.95 ms; this leaves 1.05 ms at 100 Hz and only 140 us at 110 Hz. These are calculations, not runtime measurements; runtime refresh statistics and physical color comparison remain pending. No padding was reduced. Default profiles' ELF symbol scans contain no WS2812 driver/PIO/dither scheduler symbols. |
| 2026-10-13 | Production effect-owned perceptual-dither policy | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 64,816 B flash (Δ +80); 15,600 B `.data + .bss` (Δ 0) / 15,872 B including vector table (Δ 0) | Build-derived against the pre-change selected profile (64,736 B / 15,600 B / 15,872 B). The ELF `display` symbol remains 3,980 B; its fixed dither accumulator remains 1,538 B, with no heap or second framebuffer. The development-only telemetry/rate singleton remains 60 B and unchanged. Production-selected WS2812 driver state is designed to retain the same 1,538-byte accumulator plus a 12-byte bounded scheduler while omitting telemetry; no production WS2812 PlatformIO environment currently exists, so this specific profile footprint is not build-derived. Requested profile results confirm the normal production/dev builds are unchanged. Current policy: ordinary/static clock white is RGB(255, 255, 220) at brightness 2 and is non-dithered. Active SixAM/SixPM color-animation phases request perceptual dithering at 110 Hz and release it at their documented settled/non-color boundaries. Basic and rate/telemetry controls remain development-only. The effect target is 110 Hz (9,090 us integer period); physical testing previously measured approximately 109 Hz, with the existing calculated 8.95 ms output lifecycle and no transport change. No GPIO/PIO/DMA/IRQ or heap change. Default profile symbol scans contain no WS2812, PIO, dither, or effect-presentation symbols. |
| 2026-10-14 | Set ordinary clock default to approved warm white | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 64,816 B flash / 15,600 B `.data + .bss` / 15,872 B including vector table (Δ 0) | Build-derived against the pre-change selected profile measured immediately before this update (64,816 B / 15,600 B). The default RGB constant changed to (255,255,220); flash and static RAM are unchanged. SixAM/SixPM blend endpoints and host expectations use the shared normal-clock value. No heap, object-size, transport, effect, or dither-state change. |
| 2026-10-14 | First-pass Noon particle transition | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 66,304 B flash (Δ +1,488); 16,092 B `.data + .bss` (Δ +492); 16,364 B including vector table (Δ +492) | Build-derived versus the clean pre-change WS2812 baseline (64,816 B / 15,600 B / 15,872 B). ELF `display` symbol is 4,472 B (Δ +492); Noon `State` is 492 B, including a fixed 64 × 7 B = 448 B particle array and one 32-byte final occupancy mask. No heap, RGB framebuffer, PIO, DMA, GPIO, IRQ, or transport change. Nominal explosion/midpoint/reassembly/settle is 750/120/750/300 ms. Default production/development profiles remain unchanged. The first implementation was physically tested and appeared mostly as a left/right split; see the radial/color correction entry below for retest status. |
| 2026-10-14 | Noon radial trajectory, hot palette, effect dither | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 67,012 B flash (Δ +708); 16,092 B `.data + .bss` (Δ 0); 16,364 B including vector table (Δ 0) | Build-derived against the first-pass Noon selected build immediately before this correction (66,304 B / 16,092 B / 16,364 B). ELF `display` remains 4,472 B; Noon `State` remains 492 B with the same 448 B fixed particle array and 32 B final mask. Added radial vector and blend/render code without new state or framebuffer. No heap allocation, PIO/DMA/GPIO/IRQ/transport change. Production perceptual dither request reuses the existing WS2812 driver/effect scheduler state; no dither storage increase. Default production/development profiles are unchanged. Nominal 750/120/750/300 ms timing is unchanged. First-pass Noon was physically tested; this revised motion/color pass awaits hardware retest. |
| 2026-10-14 | Noon vivid saturated particle color pass | `pico2`: 44,888 B flash / 11,312 B `.data + .bss` / 11,584 B including vector table (Δ 0); `pico2-dev`: 46,520 B / 11,632 B / 11,904 B including vector table (Δ 0) | `pico2-dev-ws2812`: 67,136 B flash (Δ +124); 16,092 B `.data + .bss` (Δ 0); 16,364 B including vector table (Δ 0) | Build-derived against the preceding Noon radial/color build (67,012 B / 16,092 B / 16,364 B). `display` remains 4,472 B and Noon `State` remains 492 B; palette assignment and short color-transition code add no persistent state. No heap, additional framebuffer, peripheral, or transport change. Existing effect-owned dither state is reused. Motion timing and particle storage are unchanged. Vivid palette is awaiting physical evaluation. |
| 2026-12-19 | Production physical GPS + WS2812 integration (`pico2-ws2812`, `pico2-ws2812-stdout`), Eastern timezone, and production dither pacing fix | `pico2`: 44,896 B flash (Δ +8) / 11,312 B `.data + .bss` / 11,584 B incl. vector table (Δ 0); `pico2-ws2812`: 55,308 B flash (1.320%) / 15,688 B `.data + .bss` / 15,960 B incl. vector table (3.044%); `pico2-ws2812-stdout`: 55,956 B flash (1.335%) / 15,824 B `.data + .bss` / 16,096 B incl. vector table (3.070%) | `pico2-dev`: 46,520 B flash (Δ 0) / 11,632 B `.data + .bss` / 11,904 B incl. vector table (Δ 0); `pico2-dev-ws2812`: 67,136 B flash (Δ 0) / 16,092 B `.data + .bss` / 16,364 B incl. vector table (Δ 0) | Build-derived across all five PlatformIO environments (zero warnings) with ELF section and `nm` symbol verification. `firmware.bin` sizes: `pico2` 57,208 B, `pico2-ws2812` 67,616 B, `pico2-ws2812-stdout` 68,264 B, `pico2-dev` 58,828 B, `pico2-dev-ws2812` 79,444 B. `pico2-ws2812` `display` ELF symbol is 4,472 B (`0x1178`), matching `pico2-dev-ws2812`, while excluding `SimulatedSource`, `dev_console`, test patterns, proof overrides, transfer curves, and dither telemetry (−11,828 B flash / −404 B RAM vs `pico2-dev-ws2812`). `pico2-ws2812-stdout` adds 648 B flash / 136 B RAM (4,600 B `display` tuple + `usb_display_sink`). `pico2` +8 B flash reflects Eastern civil-zone selection in `ce_config.hpp`; non-WS2812 ELFs (`pico2`, `pico2-dev`) contain zero WS2812/PIO/DMA symbols. Fixed production `TemporalDitherRefreshSchedule` to clear `pending_` on DMA launch (`sizeof <= 12 B`). Full host suite passed; physical GPS/PPS + WS2812 and standalone PSU verification are **PENDING** owner hardware testing. |
| 2026-12-19 | First-pass Midnight transition and restrained starfield (also reflects prior `AAC_GPS_ACQ_DIAG` in `pico2-ws2812-stdout` and incremental CLI streaming in `pico2-dev*`) | `pico2`: 44,896 B flash (Δ 0) / 11,312 B `.data + .bss` / 11,584 B incl. vector table (Δ 0); `pico2-ws2812`: 58,012 B flash (Δ +2,704, 1.384%) / 16,056 B `.data + .bss` / 16,328 B incl. vector table (Δ +368, 3.114%); `pico2-ws2812-stdout`: 59,468 B flash (Δ +2,712 vs diag build, 1.419%) / 16,224 B `.data + .bss` / 16,496 B incl. vector table (Δ +368, 3.146%) | `pico2-dev`: 46,924 B flash (Δ 0 vs CLI streaming) / 11,656 B `.data + .bss` / 11,928 B incl. vector table (Δ 0); `pico2-dev-ws2812`: 70,068 B flash (Δ +2,712 vs CLI streaming, 1.672%) / 16,484 B `.data + .bss` / 16,756 B incl. vector table (Δ +368, 3.196%) | Build-derived across all five PlatformIO environments (zero warnings). WS2812 `display` ELF symbol grew by exactly 368 B (4,472 B → 4,840 B in `pico2-ws2812` and `pico2-dev-ws2812`; 4,600 B → 4,968 B in `pico2-ws2812-stdout`) for `clock_midnight_effect::State` (32 B final mask, 64 × 3 B collapse pixels, 7-slot starfield, and bounded scalar/PRNG state). No heap, second RGB framebuffer, GPIO, PIO, DMA, or IRQ change. Non-WS2812 ELFs (`pico2`, `pico2-dev`) have zero Midnight symbols and 0 B delta. Full 40-test host suite passed; Midnight (along with SixAM, Noon, and SixPM) was subsequently physically accepted by the owner. |
| 2026-12-19 | Actual 24-hour holdover, `HOLDOVER_EXPIRED` beacon, and holdover diagnostics | `pico2`: 45,992 B flash (Δ +1,096, 1.098%) / 11,364 B `.data + .bss` / 11,636 B incl. vector table (Δ +52, 2.219%); `pico2-ws2812`: 61,972 B flash (Δ +3,960, 1.479%) / 16,132 B `.data + .bss` / 16,404 B incl. vector table (Δ +76, 3.129%); `pico2-ws2812-stdout`: 63,732 B flash (Δ +4,264, 1.521%) / 16,300 B `.data + .bss` / 16,572 B incl. vector table (Δ +76, 3.161%) | `pico2-dev`: 48,308 B flash (Δ +1,384, 1.153%) / 11,708 B `.data + .bss` / 11,980 B incl. vector table (Δ +52, 2.285%); `pico2-dev-ws2812`: 71,492 B flash (Δ +1,424, 1.706%) / 16,560 B `.data + .bss` / 16,832 B incl. vector table (Δ +76, 3.210%) | Build-derived across all five PlatformIO environments (zero warnings). `timebase` ELF symbol is 128 B (`0x80`; 152 B in `pico2-ws2812-stdout` with `AAC_GPS_ACQ_DIAG`), adding `TimeQuality`, monotonic holdover UTC/elapsed tracking, and 32-bit wrap-safe 24 h expiration. WS2812 `display` symbol grew +24 B (4,840 B → 4,864 B; 4,968 B → 4,992 B with STDOUT) for `BeaconAnimator` and requalification discontinuity tracking. Larger production WS2812 flash delta (+3,960 B vs +1,424 B in `pico2-dev-ws2812`) reflects `BreathingAnimator` / libm `cos` now being live in production rather than dead-code eliminated. No heap, GPIO, PIO, DMA, or IRQ changes; non-WS2812 ELFs remain free of WS2812/PIO symbols and production ELFs remain free of `dev_console`/`SimulatedSource`. Full 41-test host suite (including 24 h/36 h accelerated holdover tests) passed; owner subsequently physically validated short-duration real-world holdover, status indicators, and automatic requalification, while extended 24 h burn-in and oscillator drift measurement remain **PENDING**. |
| 2026-12-19 | Special-day calendar architecture and shared Birthday Theme (Feb 28 & Sep 8) | `pico2`: 45,992 B flash (Δ 0, 1.098%) / 11,364 B `.data + .bss` / 11,636 B incl. vector table (Δ 0, 2.219%); `pico2-ws2812`: 65,220 B flash (Δ +3,248, 1.556%) / 16,212 B `.data + .bss` / 16,484 B incl. vector table (Δ +80, 3.144%); `pico2-ws2812-stdout`: 66,996 B flash (Δ +3,264, 1.599%) / 16,380 B `.data + .bss` / 16,652 B incl. vector table (Δ +80, 3.176%) | `pico2-dev`: 48,308 B flash (Δ 0, 1.153%) / 11,708 B `.data + .bss` / 11,980 B incl. vector table (Δ 0, 2.285%); `pico2-dev-ws2812`: 76,556 B flash (Δ +5,064, 1.827%) / 16,656 B `.data + .bss` / 16,928 B incl. vector table (Δ +96, 3.229%) | Build-derived across all five PlatformIO environments (zero warnings). WS2812 `display` ELF symbol grew +80 B in production (`pico2-ws2812`: 4,864 B → 4,944 B; `pico2-ws2812-stdout`: 4,992 B → 5,072 B) for `clock_birthday_theme::State` (4-slot balloon array, timing/dedup state, PRNG; zero heap, no extra framebuffer). `pico2-dev-ws2812` grew +96 B RAM total (`display` +88 B to 4,952 B incl. `observed_demo_generation_`, plus 8 B `special_day::demoStorage()::state`) and +5,064 B flash (adding `bday` console parser/handlers and status reporting). ELF `nm` checks confirm `pico2` and `pico2-dev` link zero `special_day`/`clock_birthday_theme`/`ws2812` symbols (Δ 0 B) and `pico2-ws2812*` link zero `dev_console`/`demoStorage` symbols. No GPIO, PIO, DMA, or IRQ changes. Full 43-test host suite (including production + development special-day/birthday tests) passed; physical visual evaluation of candles, cake, and balloons remains **PENDING** owner bench testing. |
| 2026-12-19 | Birthday artwork refinement (2-px candles, compact tiered cake, Apr 22 Easter egg) | `pico2`: 45,992 B flash (Δ 0, 1.098%) / 11,364 B `.data + .bss` / 11,636 B incl. vector table (Δ 0, 2.219%); `pico2-ws2812`: 65,500 B flash (Δ +280, 1.563%) / 16,212 B `.data + .bss` / 16,484 B incl. vector table (Δ 0, 3.144%); `pico2-ws2812-stdout`: 67,268 B flash (Δ +272, 1.605%) / 16,380 B `.data + .bss` / 16,652 B incl. vector table (Δ 0, 3.176%) | `pico2-dev`: 48,308 B flash (Δ 0, 1.153%) / 11,708 B `.data + .bss` / 11,980 B incl. vector table (Δ 0, 2.285%); `pico2-dev-ws2812`: 76,844 B flash (Δ +288, 1.834%) / 16,656 B `.data + .bss` / 16,928 B incl. vector table (Δ 0, 3.229%) | Build-derived across all five PlatformIO environments (zero warnings). Zero static SRAM delta across all five profiles (`display` object unchanged at 4,944 B / 5,072 B / 4,952 B). Modest flash delta (+272..+288 B in WS2812 profiles only) reflects 2-pixel striped candle rendering with shifting 1-pixel flames, compact 15-col two-tier cake silhouette with selective per-pixel glyph contrast, and mapping April 22 to `Theme::birthday`. No GPIO, PIO, DMA, IRQ, heap, or non-WS2812 footprint changes. Full 43-test host suite passed; revised birthday candles, cake, and balloons were subsequently **physically accepted** by the owner. |
| 2026-12-20 | Remaining holiday themes (July 4, Halloween, Christmas Dec 24–26) and dev demo commands | `pico2`: 45,992 B flash (Δ 0, 1.098%) / 11,364 B `.data + .bss` / 11,636 B incl. vector table (Δ 0, 2.219%); `pico2-ws2812`: 71,180 B flash (Δ +5,680, 1.699%) / 16,324 B `.data + .bss` / 16,596 B incl. vector table (Δ +112, 3.165%); `pico2-ws2812-stdout`: 72,940 B flash (Δ +5,672, 1.741%) / 16,492 B `.data + .bss` / 16,764 B incl. vector table (Δ +112, 3.197%) | `pico2-dev`: 48,308 B flash (Δ 0, 1.153%) / 11,708 B `.data + .bss` / 11,980 B incl. vector table (Δ 0, 2.285%); `pico2-dev-ws2812`: 84,304 B flash (Δ +7,460, 2.012%) / 16,760 B `.data + .bss` / 17,032 B incl. vector table (Δ +104, 3.249%) | Build-derived across all five PlatformIO environments (zero warnings). WS2812 `display` ELF symbol grew +112 B in production (`pico2-ws2812`: 4,944 B → 5,056 B; `pico2-ws2812-stdout`: 5,072 B → 5,184 B) and +104 B in `pico2-dev-ws2812` (4,952 B → 5,056 B) for `clock_holiday_theme::State` (7-particle snowfall state, hourly timing/dedup state, PRNG; zero heap, no extra framebuffer). ELF `nm` checks confirm `pico2` and `pico2-dev` link zero holiday/WS2812 symbols (Δ 0 B) and `pico2-ws2812` links zero `dev_console`/`demoStorage` symbols. No GPIO, PIO, DMA, or IRQ changes. Full 45-test host suite passed; physical visual acceptance of July 4, Halloween, and Christmas remains **PENDING** owner bench testing. |
| 2026-12-20 | Holiday & birthday cake artwork refinement (fuller tree, solid 8-row pumpkin, foreground priority for cake/flag/pumpkin/Christmas scroll) | `pico2`: 45,992 B flash (Δ 0, 1.098%) / 11,364 B `.data + .bss` / 11,636 B incl. vector table (Δ 0, 2.219%); `pico2-ws2812`: 70,260 B flash (Δ −920 vs initial holiday build, 1.677%) / 16,324 B `.data + .bss` / 16,596 B incl. vector table (Δ 0, 3.165%); `pico2-ws2812-stdout`: 72,020 B flash (Δ −920, 1.719%) / 16,492 B `.data + .bss` / 16,764 B incl. vector table (Δ 0, 3.197%) | `pico2-dev`: 48,308 B flash (Δ 0, 1.153%) / 11,708 B `.data + .bss` / 11,980 B incl. vector table (Δ 0, 2.285%); `pico2-dev-ws2812`: 83,412 B flash (Δ −892, 1.991%) / 16,760 B `.data + .bss` / 17,032 B incl. vector table (Δ 0, 3.249%) | Build-derived across all five PlatformIO environments (zero warnings). Zero static SRAM delta across all five profiles; WS2812 flash shrank by 892–920 B after removing negative-space glyph masking from all four hourly animations (birthday cake, July 4 flag, Halloween pumpkin, and Christmas scrolling procession) and simplifying pumpkin to a solid orange 8-row silhouette with green stalk. Fuller Christmas tree extends wider boughs upward by 1 row for both 5-col and 3-col adaptive sizes. No GPIO, PIO, DMA, IRQ, or non-WS2812 changes. Full 45-test host suite passed; all holiday and birthday refinements were subsequently **physically accepted** by the owner. |
| 2026-12-20 | Production USB service and demonstration console (`pico2-ws2812*`) | `pico2`: 45,992 B flash (Δ 0, 1.098%) / 11,364 B `.data + .bss` / 11,636 B incl. vector table (Δ 0, 2.219%); `pico2-ws2812`: 79,036 B flash (Δ +8,776, 1.886%) / 18,520 B `.data + .bss` / 18,792 B incl. vector table (Δ +2,196, 3.584%); `pico2-ws2812-stdout`: 80,716 B flash (Δ +8,696, 1.926%) / 18,688 B `.data + .bss` / 18,960 B incl. vector table (Δ +2,196, 3.616%) | `pico2-dev`: 48,308 B flash (Δ 0, 1.153%) / 11,708 B `.data + .bss` / 11,980 B incl. vector table (Δ 0, 2.285%); `pico2-dev-ws2812`: 83,412 B flash (Δ 0, 1.991%) / 16,760 B `.data + .bss` / 17,032 B incl. vector table (Δ 0, 3.249%) | Build-derived across all five PlatformIO environments (zero warnings). Added `prod_console::Console` (1,664 B ELF object, replacing the 1,024 B raw `usb_queue` in production WS2812 builds) and isolated `presentation_demo::Coordinator` (`display` grew +1,560 B: 5,056 B → 6,616 B in `pico2-ws2812`, 5,184 B → 6,744 B in `pico2-ws2812-stdout`; plus 12 B `controlChannel`). Total production WS2812 static SRAM remains 3.6% of 512 KiB; flash remains 1.9% of 4 MiB. ELF `nm` checks confirm `pico2`, `pico2-dev`, and `pico2-dev-ws2812` have 0 B delta and zero `prod_console`/`presentation_demo` symbols, while `pico2-ws2812*` contain zero `dev_console`/`SimulatedSource`/`demoStorage` symbols. No GPIO, PIO, DMA, IRQ, or heap changes. Full 46-test host suite passed; physical acceptance of production console and showcase demos remains **PENDING** owner bench testing. |
