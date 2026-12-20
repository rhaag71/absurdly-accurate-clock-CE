# AAC-CE Engineering Baseline

**v1.0.0 release:** `pico2-ws2812` is the consumer production environment;
`pico2` remains the STDOUT-only PlatformIO default. See the
[release notes](release-notes-v1.0.0.md) for accepted limitations and physical
acceptance still outstanding, and the [resource ledger](ce-resource-ledger.md)
for current build-derived measurements.

**Purpose:** establish the engineering baseline for the Consumer Edition from the
repository as it exists, while recording the design context supplied for CE.
This is documentation only. It does not assert that the proposed CE hardware or
features have been implemented or physically verified.

## Status meanings

Every item below is explicitly classified as one of:

- **Implemented in inherited AAC firmware** — present in the current inherited
  firmware source; code presence does not establish physical operation.
- **Implemented specifically for CE** — CE-specific code exists in this tree.
- **Selected design / approved requirement** — stated as the intended CE design
  in the task context, but not necessarily implemented.
- **Proposed but not finalized** — a candidate or direction without a final
  decision.
- **Unverified / requires hardware testing** — evidence is insufficient to claim
  physical behavior; this may accompany a selected design or inherited code.

The CE source has compile-time production/development profiles, GPS-input
selection, and display selection. Both profiles use the same authoritative
timebase. Production selects physical GPS/PPS; development selects simulated
GPS/PPS. Both default to the bounded USB CDC STDOUT display. The optional
PD-2200 driver can be selected explicitly. The selected consumer WS2812 8x32
Panel has an optional PIO driver; its raw topology, logical geometry proofs,
temporary 5x7 font, full-height 6x8 font, and continuous `HH:MM` mode are
physically established. The 6x8 candidate was judged too large for the desired
product and future effect space. The first compact candidate was physically
judged visually unattractive despite its useful spacing. The normal
development runtime now uses the approved clock-specific variable-width 5x7
glyph set, physically evaluated on the panel. Its seven glyph rows are drawn
at y=0..6; the glyph layer leaves row 7 unpainted. Dad's build uses row 7
x=0..30 for the local calendar marker and leaves (31,7) available. Effects
should decorate around the
readable glyph mask rather than shape or replace the typography. A
development-only console command sets temporary logical RGB before global
brightness.

## Repository evidence: current implementation

| Item | Classification | Evidence / limits |
| --- | --- | --- |
| Pico 2 / RP2350 build target | **Implemented in inherited AAC firmware** | `platformio.ini` selects `rpipico2`; README documents the pinned PlatformIO integration. This establishes the configured target, not a specific assembled CE unit. |
| GPS UART0 and separate PPS input | **Implemented in inherited AAC firmware** | `pins.hpp`, `hardware.cpp`, and `main.cpp` configure UART0 (`Serial1`) on GP0/GP1 and rising-edge PPS on GP2. The timing code associates RMC UTC labels with PPS captures. |
| GPS/PPS qualification and UTC state | **Implemented in inherited AAC firmware** | `clock_state.*` tracks GPS validity, PPS presence/lock, and UTC validity. It requires two consecutive coherent RMC labels and a subsequent qualifying edge to commit. The detailed windows and failure behavior are in [pps-timebase.md](pps-timebase.md). |
| Inherited timebase loss behavior | **Implemented in inherited AAC firmware** | On loss of qualification UTC becomes invalid; source inspection shows no oscillator extrapolation or prolonged holdover. A briefly fresh PPS after the last RMC is not holdover. |
| Display framework and STDOUT | **Implemented specifically for CE** | `display_selection.hpp` defaults to STDOUT only when no driver is named; explicit selections compose only those drivers. STDOUT uses a bounded USB CDC line and is quiet during development console mode. |
| Optional PD-2200 driver | **Implemented in inherited AAC firmware; optional in CE** | Explicit VFD selection includes the presentation adapter and verified PD-2200 command driver. It uses UART1 TX on GP4 / physical pin 6 only; RX is disabled and GP5 remains available. MAX3232 labeling and DB9 wiring quirks are external hardware details. The physical display is not the selected consumer hardware. |
| Selected consumer display | **Implemented; approved 5x7 clock glyphs physically verified** | WS2812 8x32 Panel, one 8-row by 32-column RGB matrix with 256 pixels. Selected builds own GP8 and one PIO0 state machine. Raw RGB transport, vertical serpentine topology, geometry proofs, variable-width rendering, 12-hour clock formatting, and glyph appearance were physically verified. Global brightness and development logical-color control are implemented. |
| AAC-Bridge interface | **Implemented in inherited AAC firmware** | It was present before Stage 1 as SPI1 publisher/peripheral transport and TIME_SYNC. Stage 1 removes this CE support and its active source dependencies. |
| Physical timezone button | **Implemented in inherited AAC firmware** | It was present before Stage 1 on GP6 and selected UTC/four U.S. zones. Stage 1 removes the button subsystem for Dad's selected build; timezone/civil-time conversion remains available in presentation code. |
| Watchdog and USB diagnostics | **Implemented in inherited AAC firmware** | `main.cpp` enables the RP2350 watchdog, queues bounded USB diagnostics, and feeds the watchdog after recurring services. `watchdog_policy.hpp` sets a 4 s timeout and watchdog-boot heartbeat behavior. Software implementation is not proof of a completed physical watchdog test. |
| Compile-time production/development profiles and GPS source selection | **Implemented specifically for CE** | Production compiles real UART/PPS; development compiles simulated input, console, and fault injection. Both compile the same display-selection mechanism, defaulting to STDOUT. |
| Display framework | **Implemented specifically for CE** | Static compile-time composition passes one coherent snapshot to each selected driver. No runtime plugin registry is present. WS2812 is independently selectable and composes with STDOUT and/or VFD. |

## CE engineering decisions and requirements

These are design context for the baseline, not claims about current code. The
Consumer Edition requirements document was updated during Stage 1 to record the
approved direction and resolve decisions that superseded its earlier language.
The current source still determines what is implemented.

| Item | Classification | Baseline |
| --- | --- | --- |
| Pico 2 / RP2350 for Dad's clock | **Selected design / approved requirement** | Selected CE hardware target. The existing repository target agrees. |
| Retain original AAC GPS/PPS timing architecture | **Selected design / approved requirement** | Retain GPS UTC label + separate PPS qualification/association + authoritative UTC, with presentation downstream. Current inherited implementation is the starting point. |
| NEO-7 GPS on UART0 plus separate PPS | **Selected design; receiver bench signals verified, Pico integration pending** | GP0/GP1 UART0 and GP2 PPS match current inherited assignments. Before Pico integration, the module/antenna produced PPS measured on a Rigol oscilloscope and UART TX activity whose Rigol-decoded data appeared valid. This is receiver bench evidence only; sentence mix, fix reporting, RMC/PPS timing, timing-window compatibility, and installed antenna performance still require AAC-CE integration verification. |
| Standalone clock; no Wi-Fi or AAC-Bridge | **Selected design / approved requirement** | Dad's selected build has no Wi-Fi, AAC-Bridge, or physical UI button. Stage 1 removes active Bridge and button support from CE. |
| Compile-time display framework | **Implemented specifically for CE** | `display_selection.hpp` selects STDOUT by default, or exactly the explicitly named driver set. `display_framework::Framework` passes the same read-only snapshot to each selected driver. |
| WS2812B 8×32 RGB panel, 256 pixels per clock | **Selected design / implemented clock driver** | One panel is selected. The development runtime uses the existing presentation state and approved variable-width 5x7 glyphs for `HH:MM`, at y=0..6; glyph drawing does not paint row 7. Dad's build uses row 7 x=0..30 for the local day marker, keeps (31,7) available, reserves (31,4) for input health and (31,3) for holdover. The 6x8 candidate was judged too large. Glyph appearance and physical formatting/rendering behavior have been verified. |
| RP2350 PIO drives WS2812B data | **Implemented; DMA transport physically approved on current panel** | Selected builds use PIO0 SM0 and a four-instruction program fixed at instruction offset 0. Initialization fails closed if SM0 or an unused DMA channel is unavailable. A frozen 256-word stream is sent with PIO-DREQ-paced DMA; no DMA interrupt is used. Electrical timing margins and waveform metrology remain unmeasured. |
| HCT541 level shifting and WS2812 development power | **Wired contract; physical behavior unverified** | GP8 / physical pin 11 drives the already wired SN74HCT541N and approximately 330 Ω series path to panel DIN. The panel is powered by a separate regulated 5 V supply during development, with shared ground. Waveform integrity, current, and thermal behavior remain unmeasured. |
| GP8 for WS2812B data | **Implemented assignment; physical behavior unverified** | Selected WS2812 builds initialize GP8 through PIO. Default builds leave it untouched. It connects through the external HCT541 buffer to panel DIN. |
| Raw-index framebuffer independent of physical LED ordering | **Implemented driver storage** | A fixed 256-entry RGB buffer (768 bytes) serializes raw indices in increasing order. Logical coordinates use the physically established top-left-start vertical serpentine column mapping documented below. |
| Development input for display testing | **Implemented specifically for CE** | `pico2-dev` supplies deterministic synthetic NMEA/PPS through the same parsers and timebase before display composition. The WS2812 clock consumes the resulting shared presentation snapshot. |
| Time formatting and centered layout | **Actual-width centering and unpadded 12-hour formatting implemented** | Format civil time first, measure the active font's actual rendered width, then center every draw on 32 columns using `x = (32 - rendered_width) / 2` with deterministic integer placement. The physical face is fixed at unpadded 12-hour time; other representations can retain two hour digits for 24-hour time. See [Consumer Edition Requirements, Section 5](Consumer-Edition-Requirements#5-12--24-hour-display). |
| Everyday clock color | **Implemented; physically approved** | Ordinary clock white is logical RGB(255, 255, 220) at brightness 2 and uses the non-dithered renderer. Historical soft white RGB(255, 240, 220) is retained as a palette candidate, not the default. The current light-gray grid plus diffuser is a reported optical change; exact appearance through this stack needs rechecking. Amber RGB(255, 96, 0) at brightness 6 remains a named calibration/reference alternate. Development `color <r> <g> <b>` still supports temporary 0..255 logical values. |
| Compile-time personalization and development source | **Implemented** | Production personalization uses typed compile-time settings. Development uses deterministic simulated GPS/PPS through the shared timing engine, including Stage 2C console and fault controls for acquisition/recovery. Both WS2812 profiles support calendar/theme showcases using separate console implementations. |
| GPS lock, unsynced, and holdover states | **Implemented specifically for CE; physical extended holdover pending** | `clock_model::Timebase` implements `TimeQuality::{unsynced, locked, holdover, holdover_expired}`, separating time availability (`hasTime()`) from GPS/PPS qualification (`utc_valid`). After qualified GPS/PPS lock is lost, local estimated UTC advances monotonically across 32-bit `micros()` rollovers (anchored in phase to the last qualified PPS) for a continuous 24-hour (`86,400 s`) window. Partial GPS/PPS observations never restart or clear holdover. At 24 hours the engine enters `HOLDOVER_EXPIRED`, continues advancing best-effort unqualified time, and switches pixel (31,3) from the approved 1..8 breathing indicator to a 200 ms / 2.0 s code-8 red beacon until full normal requalification succeeds. Oscillator drift and multi-hour hardware holdover remain unmeasured pending owner burn-in. |
| Conservative brightness and current limiting | **Brightness implemented; limiter future** | WS2812 brightness is a software appearance control, range 0..255, default 2. The amber RGB(255, 96, 0) plus brightness 6 appearance remains a calibration anchor, not a current limit. No current budget or limiter is implemented or measured. The provisional system target is 5 V / 2 A and requires measured verification. |
| Optical calibration context | **Earlier stack physically evaluated; current stack reported changed** | The amber RGB(255,96,0) / brightness 6 appearance was previously observed on the BTF-LIGHTING 8x32 panel through a black grid and LCD-derived diffuser. The current stack is reported as a light-gray printed grid plus diffuser; matching appearance has not been reverified after this change. Do not assume optical appearance carries across assemblies. Enclosure, ventilation, thermal behavior, and electrical current remain unmeasured. |
| External WS2812 status chain | **General AAC-CE option; not selected for Dad's build** | Approximately 3–4 discrete LEDs may form a separate chain and logical device, never appended to the 256-pixel panel. This remains valid for other configurations/builds; its driver would own count, meanings/colors, data GPIO, and update cadence. |
| External status data path | **Planned option; GPIO unassigned** | Example path: Pico GPIO TBD → spare SN74HCT541N channel → separate approximately 330 Ω series resistor → external WS2812 LEDs. No Pico GPIO is assigned or reserved. |
| External status PIO | **Possible future option; unallocated** | The panel uses PIO0 SM0. An external status driver may use PIO0 SM1 if available and may share the loaded four-instruction WS2812 program. SM1 is not currently allocated or reserved. |
| Dad's local calendar strip | **Build-specific presentation requirement; implemented in WS2812 overlay** | One steady blue marker uses the local civil day: day 1→(0,7), day 15→(14,7), day 31→(30,7). x=31 is not used. Current blue is acceptable for now; exact tuning remains provisional. |
| Dad's on-panel timing-health pixel | **Build-specific semantic requirement; proof colors implemented, final timing-state mapping pending** | At (31,4), health represents the complete accepted timing path, never satellite count alone. Only fully qualified timing may show green for 5+ satellites used in the fix or amber for exactly 4 used; unhealthy, stale, acquiring, or reacquiring states are red. Satellites visible/in-view are diagnostic only. The status layer consumes authoritative health state and does not reproduce qualification logic. |
| Dad's on-panel holdover pixel | **Implemented specifically for CE; breathing physically approved, real holdover and expiration beacon host-verified / pending physical burn-in** | At (31,3), live `HOLDOVER` under 24 hours uses the physically approved pure-red, brightness-only ~5 s breathing presentation with stable active codes 1..8 and an intentional OFF dwell. At 24 hours (`HOLDOVER_EXPIRED`) it switches to a restrained mostly-OFF red beacon (`BeaconAnimator`: 200 ms ON at pure-red code 8 every 2.0 s, 90% OFF; first-pass cadence physically unverified and tunable). `LOCKED` and `UNSYNCED` keep (31,3) OFF. |
| Informational overlay priority | **Build-specific presentation requirement; implemented** | Calendar and status pixels are applied after proof background and clock glyph paint. Future scene/effect layers must also precede these persistent marks. Calendar occupies only row 7 x=0..30; (31,7) remains available. Other WS2812 builds may reuse this pattern; external chains remain a general AAC-CE option. |
| Time-event effects and recentering | **Resolver, ordinary dissolve, and all four daily transitions (SixAM, Noon, SixPM, Midnight) implemented and physically accepted by the owner** | One deterministic primary transition owns each civil-time event. Ordinary hourly dissolve is followed by recenter only when actual centered x changes. Major events suppress both ordinary behaviors and own final placement. SixPM uses the fixed 64-record array (384 B; 51 elements for 6:00), independent 50 ms/row falls, deterministic variable 35–85 ms release gaps, and a global hash-priority order that biases lower destinations earlier without row gating; the current mask's calculated rain duration is 3.129 s. Its scanner is visually right-to-left at 40 ms/column, holds at visual left for 350 ms, then paints visually left-to-right at 80 ms/column. The 550 ms settle and glyph-slice semantics remain unchanged. The earlier SixPM amber fade-back concern is superseded by owner acceptance of the current implementation, not by a separate correction. SixAM clears to a 200 ms dark beat, raises an analytic 25-pixel solid sun (`RGB(255,64,0)`) centered on the actual 6:00 glyph from below over 3.5 s, holds at its top position for 500 ms, then starts a deterministic irregular top-down wash restricted to the glyph mask using blue `RGB(64,160,255)` for 2.5 s. The glyph remains opaque black negative space in the sun until each mask pixel is reached by the wash. An eight-bucket, 75 ms-per-bucket deterministic dissolve removes the sun. Completion enables the event-derived blue-to-normal tint from 06:00–06:05. Noon uses up to 64 fixed 7-byte particle records (448 B), with vectors derived from the old glyph-mask center and deterministic radial variation toward all four edges. A deterministic hash assigns a vivid red/orange/purple/amber palette (`RGB(255,0,0)`, `(255,96,0)`, `(255,0,255)`, `(255,160,0)`). A 35 ms launch transition leads into saturated outbound travel; reassembly remains saturated until the final 100 ms before landing, then returns to normal warm white. Explosion/midpoint/reassembly/settle remain 750/120/750/300 ms. Perceptual effect dithering at 110 Hz is requested only during explosion/reassembly. Midnight (`clock_midnight_effect.hpp`, 368 B fixed state) triggers on genuine `23:59`→`00:00`, collapses up to 64 outgoing 3-byte pixel records inward over 750 ms, holds a 1,250 ms blackout, sweeps a non-permanent cool moonlight (`RGB(160,200,255)`) scanner right-to-left at 45 ms/col across the actual `12:00` mask, holds 400 ms at the visual left edge, then sweeps left-to-right at 70 ms/col painting permanent warm white `RGB(255,255,220)` at the final centered origin (owning the centering change with no ordinary dissolve/recenter follow-up). A 7-slot restrained background starfield runs from `00:00` through `00:04` (masked out of active glyphs, row 7, and status pixels) and is removed at `00:05`, returning to ordinary non-dithered warm white. Perceptual effect dithering is requested during active collapse, scan/reveal, and starfield breathing (off during blackout and after `00:05`). All four daily transitions are physically accepted by the owner with no further visual changes requested; the previously noted 110 Hz refresh timing discrepancy remains deferred by owner decision. Informational overlays remain independent. See [Consumer Edition Requirements, Section 8](Consumer-Edition-Requirements#time-event-effect-hierarchy). |
| USB serial diagnostics | **Selected design / approved requirement** | Preserve a bounded service/debug path for receiver state, satellites used and optionally in view, fix quality, GPS UTC/date, PPS presence/age/cadence, RMC age and PPS association timing, timing-engine/holdover state, and UART/NMEA activity. Optional position/altitude is verbose bring-up information. These details remain serial-only and need not stream continuously; inherited USB diagnostics exist, but the final CE command/field set is not implemented. |
| Watchdog | **Selected design / approved requirement** | CE requires recovery from firmware stalls. Inherited RP2350 watchdog exists; the CE service boundary and physical recovery test must be confirmed on the target build. |

## Compile-time profiles and GPS/PPS input sources

**Implemented specifically for CE:** `platformio.ini` defines `pico2`
(production, default STDOUT), `pico2-ws2812` (production + WS2812),
`pico2-ws2812-stdout` (production + WS2812 + STDOUT bring-up diagnostics),
`pico2-dev` (development, default STDOUT), and `pico2-dev-ws2812`
(development + WS2812), all targeting the same Pico 2 / RP2350 board,
Arduino-Pico framework, and dependency set. Display selection is independent
of profile selection. With no `AAC_DISPLAY_*` definition, both profiles select
STDOUT. Explicit physical display selection does not add STDOUT;
`AAC_DISPLAY_STDOUT` may be combined explicitly with one or more physical
drivers.

`include/ce_config.hpp` centralizes strongly typed compile-time settings for
the selected profile and backend, GPS baud, civil timezone and DST rule,
12/24-hour preference, calendar date lists, appearance/theme defaults, and
future brightness/current-limit options. It provides
separate production and development settings, selected by the build profile.
Production now selects U.S. Eastern (`DisplayZone::eastern`) with automatic
contemporary U.S. DST (`DstRule::contemporary_us`), while authoritative
timekeeping remains UTC; development retains UTC as its civil default. The
WS2812 physical clock face always renders unpadded 12-hour civil time. Annual
birthday and holiday occasions are configured at compile time; see the internal
calendar section below. Production excludes simulated input and development
controls. The selected brightness is appearance-only, not a current limit.

The development profile compiles without a GPS module attached and uses a
deterministic simulated source. It starts after display initialization, with
its first nominal PPS one second later. The first RMC label is **2026-01-01
00:00:00 UTC** on that first pulse. PPS repeats nominally every 1,000,000 µs;
the RMC sentence starts 200,000 µs after its associated PPS and is delivered at
the configured 9600-baud, 8N1 byte cadence. A valid GGA sentence follows after
the RMC wire time plus a 50 ms gap. The seed, cadence, RMC phase, and maximum
event lateness are development compile-time settings. No host clock is read.
The first label does not bypass qualification: initial cadence and consecutive
labels must pass the normal engine before valid UTC is published.

**Implemented specifically for CE:** `gps_input_source.hpp` selects one source
at compile time. Production initializes GPS UART0 and registers the physical
PPS interrupt; it does not include the simulated source implementation or its
synthetic time settings. Development does not initialize GPS UART0 or register
the physical PPS interrupt. It emits `GPS_SOURCE=SIMULATED`; production emits
`GPS_SOURCE=REAL`. This source identity is separate from the existing timing
quality transitions and flags.

Both inputs reach the same RMC/GGA parsers and `Timebase::receive`/
`Timebase::poll` path. Real RMC reception timestamps are captured as UART bytes
are read; simulated `$` and completion timestamps follow the scheduled serial
byte times. The physical source preserves the startup UART drain safeguard.
The simulator begins after display startup, so its events have known timing
and do not pass through the physical startup discard. A simulated acquisition
is qualification against synthetic input, not a physically verified GPS fix.

Simulation uses `micros()`-derived monotonic scheduling. If a PPS or serial
event is over 20 ms late, the simulator drops pending data, marks an input
discontinuity, and does not replay an edge with a backdated timestamp. The
shared qualification engine remains responsible for accepting or rejecting
subsequent association and cadence. Stage 2C.1 adds a development-only USB
monitor/console described below. Stage 2C.2 fault controls originate in the
simulated receiver and are detailed in the [Consumer Edition requirements](Consumer-Edition-Requirements).
Development fault controls exercise acquisition and recovery; special-day demo
controls are documented below. The production showcase does not inject faults.

## Development USB monitor and console

**Implemented specifically for CE:** `pico2-dev` starts in Monitor Mode, where
asynchronous USB diagnostic records stream. Press Enter to switch to Console
Mode. The console prints a line boundary and `aac>` prompt, echoes input, and
supports backspace/delete, CR, LF, and CRLF. It has a fixed 79-character
command limit and rejects overlong lines. Commands are `help`, `status`,
`time YYYY-MM-DD HH:MM:SS`, `reset`, and `exit`. The `time` value is UTC and
supports years 2000–2099, matching the RMC parser's two-digit-year mapping.
`reset` uses the configured development seed (2026-01-01 00:00:00 UTC); both
reset and `time` restart simulated PPS/RMC/GGA input and require ordinary
timebase reacquisition.

In Console Mode, diagnostics continue to be generated and retained in a
bounded 1024-byte queue, but are not written asynchronously. Command responses
have a separate bounded 512-byte queue and take output priority. Entering or
leaving the console discards queued diagnostic bytes rather than mixing them
with command entry or replaying a backlog. Dropped diagnostic and response
bytes are reported by `status`. Input and output service are nonblocking and
bounded per main-loop iteration. The console source is excluded from the
production `pico2` build; production retains its existing bounded diagnostic
queue and has no development commands. Host tests cover console behavior and
simulator reseeding. Stage 2C.1 physical Pico 2 console verification is complete
per current project status; Stage 2C.2 fault verification remains pending.

Stage 2C.2 adds receiver-originated GPS-message, PPS-output, RMC-checksum, and
RMC-timing fault controls to `pico2-dev`; they do not directly modify the
timebase. Supported commands and exact scheduled offsets are recorded in the
[Consumer Edition requirements](Consumer-Edition-Requirements). Host fault
tests pass; physical Pico 2 verification remains pending.

## Display framework and driver boundaries

**Implemented specifically for CE:** `presentation::State` is a value snapshot
containing clock quality/time, pulse phase data, and selected civil zone. The
main loop derives it from clock state and passes the same const snapshot to a
static compile-time composition. The generic framework has no device protocol
or hardware behavior. STDOUT, the optional PD-2200 driver, and the optional
WS2812 PIO driver are implemented. The WS2812 development runtime converts the
snapshot through the existing civil-time function and renders the approved
5x7 variable-width clock glyphs. The original 5x7 bring-up font, 6x8
candidate, and earlier compact candidates remain available as references.
The approved glyph appearance and rendering behavior have been physically
verified. Glyphs occupy y=0..6; the glyph layer does not paint row 7. Dad's
build uses row 7 x=0..30 for the local calendar marker and leaves (31,7)
available; input health and holdover occupy (31,4) and (31,3). The physical formatter
always uses unpadded 12-hour time and centers actual rendered width on every
draw.

The selected WS2812 driver keeps a 256-entry static RGB buffer with raw access
and a logical 32x8 helper. Physical observation established raw index 0 at
top-left, left-to-right column progression, and alternating vertical column
traversal (first column top-to-bottom). The raw chase, RGB transport, corners,
perimeter, row/column proofs, both prior font candidates, and live clock mode
are physically verified. The full-height 6x8 candidate was judged too large.
The approved clock font uses seven glyph rows at y=0..6; the primary time
renderer does not paint row 7. Dad's build uses row 7 x=0..30 for the day
marker and leaves (31,7) available. The former
fills, geometry scans,
fixed text hold, and raw chase are retired from normal runtime. Development
renders local civil `HH:MM` from
`presentation::State`, using fixed 12-hour civil formatting and approved
ordinary clock warm white RGB(255, 255, 220) at brightness 2. An earlier physical evaluation
preferred soft white RGB(255, 240, 220) through the BTF-LIGHTING 8x32 panel's
then-installed black grid and LCD-derived diffuser; that preference is
superseded by the current physical decision approving warm white. Tested
warmer values RGB(255,
220, 180), RGB(255, 200, 140), and RGB(255, 180, 100) looked too green or
otherwise less desirable. These judgments are specific to the optical stack
used for those observations. The current light-gray printed grid plus diffuser
has not been re-evaluated against them. The alternate amber RGB(255, 96,
0) at brightness 6 remains the physical calibration anchor: it produces the
desired amber appearance, and future gamma/transfer correction must preserve
that appearance unless deliberately re-evaluated physically. The palette and
compositor are implemented in the presentation layer: background, glyph-mask clock paint, then optional
overlay paint. Opaque black forces a pixel dark; transparent paint preserves
the prior layer. Glyph geometry remains independent of palette, compositor,
and transfer. Global software brightness is an unsigned 0..255 output control,
default 2; integer nearest scaling `(channel * brightness + 127) / 255`.
The `(6, 2, 0)` result belongs to the amber reference at brightness 6, not
the ordinary warm-white default. Scaling occurs during GRB
serialization, leaves framebuffer colors intact, and does not change the
panel's 5 V supply. Development console commands `brightness` and
`brightness <0-255>` report/set it. `color` reports logical clock RGB;
`color <r> <g> <b>` sets temporary development values from 0..255 and a change
redraws/retransmits the current time. Color remains full-scale upstream of
global brightness and output transfer. Normal unsynced startup shows no time;
holdover retains estimated time. Scene or overlay changes and effect-dither
slots can request frames. The earlier eight-word cooperative feeder and its
1 ms latch are superseded by the PIO-DREQ DMA transport described above.
Brightness is an appearance control, not a current limiter. The normal clock
uses identity transfer; selected effects own perceptual dithering. A general
production transfer curve, electrical current limiting, and ambient-light
control remain open. The earlier observation of red coloration during
the blue fill remains recorded but was not investigated.

### Future WS2812 intensity and output-transfer architecture

Keep rendering policy independent from physical LED conversion. The intended
logical path is presentation/clock state → font and logical renderer →
transitions/effects/themes → day-of-month and other overlays → logical RGB
framebuffer → optional local per-pixel/effect intensity → global display
brightness → future perceptual/LED transfer correction → WS2812 GRB
serialization/PIO. The electrical current-budget limiter is a separate
protection function; its ordering relative to transfer correction is not
decided and must not be inferred from this conceptual path.

Local/effect intensity belongs to compositing and expresses relative
pixel-to-pixel intensity inside a frame. For example, a main digit, bright
trail, dim trail, and afterglow may use local values 255, 128, 64, and 16.
Global display brightness applies once to the finished composition and sets
overall apparent clock brightness. Neither value belongs in font glyphs or
transport behavior. Future fades, dissolves, glow, trails, sparkles, swirls,
scrolling, and special-day effects should produce logical colors and local
intensity, then share the same global output stages. Clock glyphs are masks
painted with logical RGB; black/off explicitly writes zero RGB and differs
from transparent/no-op. The fixed-size logical compositor implements
background, glyph-mask paint, then optional overlay paint; static development
proofs are `p norm`, `p amber`, `p invert`, and `p bg`. The approved
ordinary/static color policy is warm white RGB(255, 255, 220) at brightness 2
without temporal dithering. Amber remains the named reference alternate. See [Consumer Edition Requirements, Section 8](Consumer-Edition-Requirements#8-matrix-status-pixels-and-visual-effects)
for the palette and composition contract.

When reducing a pixel's intended/perceived intensity, apply local intensity
and global brightness before gamma or LED-transfer correction. Do not gamma
correct a channel and then multiply the corrected code to create a fade. Keep
effect/color decisions in a consistent perceived-color space as far as
practical; treat transfer correction as a late physical-output conversion.
This correction maps desired/perceived channel intensity to the output code;
it is distinct from global brightness and from electrical current protection.

Mountain Lizard's [“Gamma correction with WS2812
LEDs”](https://mountainlizard.com/posts/gamma-ws2812/) is a useful reference.
It describes ordinary
perceptual gamma, applying brightness/intensity before correction, and a
WS2812-aware transfer curve based on reported nonlinear low-code behavior in
actual WS2812-family parts, roughly within the first few tens of output codes.
Such a curve can assign larger output codes at low perceived levels and
preserve more dark-color steps than a conventional 8-bit gamma curve. The
article also cautions that compatible clones may be more linear and may favor
conventional gamma. The exact LED silicon/version in this BTF panel is
unknown; do not assume either transfer behavior. Any curve must be understood
or generated from documented parameters/methodology, attributed, and
physically compared on this panel. Do not import a third-party LUT as
unexplained data. Keep conventional gamma available as a development
comparison if useful. No LUT is used. A development-only transfer
characterization selector is implemented in `display_transfer.hpp` and the
WS2812 serializer; its selection occurs after global brightness scaling.
`off` is the current identity behavior and remains the development default.
`g2` applies the conventional inverse-gamma-2 comparison
`round(sqrt(code * 255))`. `ws` applies a deliberately illustrative
continuous ease-out curve, `code + round(code * (255 - code) / 255)`, which
expands low codes and tapers to identity at full scale. It is motivated by
reported WS2812-family low-code behavior, is not derived from this BTF panel,
and is not claimed to correct it. Neither candidate is approved for
production. There is no LUT. Palette values remain logical RGB and are
independent of transfer selection; the physical BTF panel plus its installed
black grid and LCD-derived diffuser
decide the result. The logical RGB(255, 96, 0) / global brightness 6 reference
amber remains the physical appearance anchor through these comparisons.

The development console commands are `g {off|g2|ws}`, `pat {amber|r|g|b|w|c|m|off}`,
and `ramp {r|g|b|gray}`. `pat amber` displays the reference RGB at brightness
6; `pat off` restores the current clock. Each ramp fills all 32×8 pixels:
column x contains exactly `RGB(x,0,0)`, `RGB(0,x,0)`, `RGB(0,0,x)`, or
`RGB(x,x,x)` for x=0..31. Ramp serialization uses brightness 255, so these
values reach the selected transfer unchanged and are transferred once. Solid
color tests use the current brightness. Pattern rendering clears the full
framebuffer first; control changes dirty the frame immediately, while the main
clock, timing engine, and watchdog continue their normal cooperative service.
These are development patterns only, not a graphics demo or scene system.

Physical bench observations on the BTF-LIGHTING 8x32 through the installed
black grid and diffuser (user reported): `off` amber is correct and remains the
reference; off ramps appeared red/green/bright white for red/green/gray, dark
blue for blue, and showed no visible stepping. The red off ramp's final column
appeared amber. `g2` ramps were far too bright with no visible stepping; blue
hue looked more desirable, and a ramp's final column appeared bright white.
`ws` amber hue looked acceptable but too bright; red looked deep and good,
general colors looked better than off, gray was too bright, and no stepping was
visible. These are observations, not measurements or a transfer selection.

Source tracing found no channel leak or last-column special case: ramp writes
each logical x=0..31 at all eight rows, logical-to-raw mapping rejects x=32,
brightness 255 is applied once, then each channel is transferred once and
packed GRB. A red ramp therefore serializes green=blue=0 for every pixel; the
reported amber/white channel appearance cannot be explained by the source math.
The transfer mode was sampled separately for each pixel in a chunked frame,
however, so a mode command during transmission could mix transfer modes across
one frame. The driver now snapshots transfer mode at frame start, matching its
existing brightness snapshot. The previous host test sampled selected
framebuffer rows and did not verify every pixel together with serialized
words. Rendering now clears the full frame first; regression tests verify all
256 pixels, channel isolation, pattern replacement, bounds, and transfer-stage
inputs. The frame-mixing bug is fixed, but it does not explain cross-channel
amber/white observations; their physical cause remains undetermined and needs
another controlled panel comparison.

`g2` is `round(sqrt(code * 255))`, an inverse-gamma-2 mapping. For codes below
255 it raises output codes (for example, 31 maps to 89), so it brightens low
codes; it is not the `code^2` direction used to linearize encoded display
values. This is consistent with the reported excessive brightness. `ws` adds
`round(code * (255 - code) / 255)` to the input, a positive lift at every
interior code that peaks near mid-scale and tapers to zero at 255. It likewise
brightens low and mid codes, consistent with the reported brighter appearance.
It remains an illustrative curve, not a validated WS2812 correction for this
panel. No transfer mode is approved for production.

RGB channel balance/white balance is another independent physical calibration
option: maximum red, green, and blue codes need not have equal perceived
brightness. If needed, document and validate channel calibration separately
from global brightness and transfer correction. No channel calibration is
implemented.

The user has physically evaluated this exact optical stack: the BTF-LIGHTING
8x32 panel, installed black pixel grid, and LCD-derived diffuser. Logical
RGB(255, 96, 0) at global brightness 6 produces the desired amber appearance
and is the current calibration anchor. Brightness remains an appearance
control, not electrical current protection. Other observations (including
the dim/red-shifting low brightness behavior) do not supersede this selected
reference. The anchor is specific to this panel and stack.

For further characterization, use the implemented development-only output
transfer modes (`off`, `g2`, and `ws`). Compare identical clock colors through
the installed black grid and diffuser at brightness 1, 2, 4, 6, 8, 12, and
16. Include the
reference amber at brightness 6 in every comparison and preserve its perceived
appearance unless physical re-evaluation deliberately changes the anchor. Judge perceived
brightness spacing, amber hue, dark-color fidelity, banding, smoothness of
fades/gradients, local trails/afterglow, and early loss of low green/blue
channels. Include smooth fades or trails because static digits alone do not
show transition quality. Select production behavior only from physical
evidence. These comparisons do not approve a production transfer function.

The formatting and measured-width centering contract is recorded in
[Consumer Edition Requirements, Section 5](Consumer-Edition-Requirements#5-12--24-hour-display);
recenter behavior is in [Section 8](Consumer-Edition-Requirements#8-matrix-status-pixels-and-visual-effects).
The approved event hierarchy and primary/after-effect sequencing are also in
Section 8. Transitions remain entirely in presentation and cannot delay or
change authoritative time. The approved font and recenter layout behavior are
implemented and physically verified. The resolver, special-event precedence,
ordinary hourly dissolve, and all four daily transitions (SixAM, Noon, SixPM,
and Midnight with its 00:00–00:04 starfield) are implemented and physically
accepted by the owner; the earlier SixPM fade-back concern is superseded by
owner acceptance of the current implementation. No generalized effects
framework exists.

Dad's current build has a steady provisional blue local day-of-month marker at row 7,
x=day−1 (day 1→x=0 through day 31→x=30); x=31 remains available. Its logical
color is a provisional presentation constant and needs physical tuning. Pink
was rejected through the current light-gray grid and diffuser; blue is the
current candidate. The live timing/GPS/PPS/satellite-health pixel is at (31,4), at very low output
intensity: green for valid GPS and present/locked PPS with >4 satellites,
amber at exactly 4, and muted red for invalid GPS, invalid/unlocked PPS, or
fewer than 4 satellites. Missing/stale satellite data resolves red. Four is
the minimum acceptable count. This is a calm status mark, not an alarm.

The holdover pixel is at (31,3). Both prior implementations were physically
rejected. The latest RGB(255,128,160) / serializer-brightness 2..24 candidate
was insufficiently red, too bright, visibly stepped, and occasionally caused
unrelated display flicker after sustained operation. Host enumeration of its
50 ms half-cycle finds only 23 final RGB states. A changed waveform alone
cannot fix the small number of dim integer channel codes.

The subsequent fractional-intensity pass used pure red RGB(255,0,0), Q8
average targets 0.5..1.5, and temporal error diffusion between codes 0/1/2.
Physical evaluation approved the red hue and found the DMA transport promising
(no unrelated glitches observed yet), but rejected breathing: obvious stepping,
uneven apparent changes and visible temporal structure. Repeated calls could
emit different codes for the same target; only three real LED levels existed.
The elapsed-time cosine phase had no coarse buckets or call-count increments;
integer rounding and accumulator history explain the software discontinuities.
The exact panel perceptual response remains unmeasured.

The current holdover presentation is physically approved for Dad's present
WS2812 panel: pure red RGB(255,0,0), active device codes 1..8, a cosine cycle
of about 5 seconds (about 2.5 seconds up and down), and an intentional OFF
dwell around the trough. The brightness and breathing shape are acceptable;
DMA transport is also approved. The stable active mapping preserves the former
shape, `red = 1 + round(7 * active^2)`, where
`active = (envelope - 0.5)/0.5` above the 0.5 cutoff; at/below the cutoff the
pixel is OFF. This is the physical presentation baseline for this build.


Phase uses monotonic microsecond differences with unsigned timer rollover and
modulo 5,000,000, then floating division; no integer phase buckets are used.
The sampling grid advances by elapsed 10 ms slots, skipping missed samples.
Loop jitter can delay a visible frame or skip codes, but does not change the
5-second animation speed or catch up by replaying outdated steps.

Development `lvl <0-32>` clears the panel except (31,3), which uses the exact
stable red device code, bypassing clock brightness and comparison transfers.
`lvl off` restores prior clock/overlay presentation; `h on`/`h off` also leave
level proof mode. This isolates brightness comparisons without modifying live
health, calendar or timing inputs. Host characterization of ranges 1..8, 1..12,
1..16, 1..24 and 1..32 were compared during the earlier direct-range pass.
These stable checks supported selection of the approved 1..8 active range. The
`lvl` controls remain development characterization tools; they do not affect
live timing or health inputs.

The transport investigation found a concrete failure mechanism: CPU-refilled
eight-word chunks can starve the PIO FIFO during main-loop/USB delays,
creating an unintended low gap inside a frame and potentially latching partial
data. Prior framebuffer snapshots did not prevent that. No bounds or
mid-frame framebuffer mutation defect was found; the physical cause of each
observed glitch is not instrumentally proven. The driver now prepares a
fixed 1,024-byte GRB stream and feeds it using one PIO-DREQ-paced DMA channel.
The RGB framebuffer remains 768 bytes; no second logical framebuffer is added.
All brightness/transfer and final local RGB preparation happens before DMA;
there is no per-pixel serializer brightness state. Holdover's final RGB is
already in device-code units and is painted after ordinary brightness/transfer
preparation so global brightness 2 and comparison curves cannot crush or lift
it. All other pixels retain the existing appearance path. The stream refuses
writes/restarts until DMA completion plus a conservative 270 us FIFO/OSR drain
and then 1 ms reset-low interval. Compositor work is deferred until this lease
ends. There is no DMA interrupt, blocking wait, delay, or timing-engine change.
The former divider 15 at 150 MHz actually yielded 1 Mbit/s; it now derives an
8 MHz PIO clock (divider 18.75 at 150 MHz) for the intended 800 kbit/s,
retaining the 3/7 and 6/4 high/low cycle ratios. Waveform verification is pending.

The physically established WS2812 rendering policy is effect-owned:
ordinary/static clock presentation uses the normal non-dithered path, while
active color animation requests perceptual temporal dithering at 110 Hz. This
rate was visibly better than 100/105 Hz on the panel; measured sustained output
was approximately 109 Hz. The calculated wire/tail/latch lifecycle is 8.95 ms,
leaving about 140 us at the requested 9.09 ms period. Busy/lease observations
rise at this rate, so use remains intentionally limited to short-lived effects;
the scheduler prevents overlapping output ownership and collapses missed
slots instead of catching up. No transport optimization or padding reduction
was made.

Ordinary/static rendering is non-dithered. Active color animation may request
perceptual dithering at the production effect target of 110 Hz; Basic dithering
is development/A-B diagnostic only. SixAM requests perceptual dithering from
the beginning of sunrise through the blue wash and sun dissolve; it releases
the request when the primary animation settles. Its settled blue glyph and
minute-stepped 06:01–06:04 tint tail are non-dithered, and 06:05 returns to
ordinary RGB(255, 255, 220) warm white through the non-dithered renderer. Noon
requests effect-owned perceptual dithering only during its active colored
explosion/reassembly motion; its dark midpoint and final settled warm-white
display use the normal non-dithered renderer.
SixPM requests
it only during the glyph-column scanner/amber paint and the completed 18:00
amber hold. White clear/rain/settle and the amber-to-white tail from 18:01 are
non-dithered. Both policies reset residual state at request edges. Effects
request only Normal or PerceptualDither; Basic is never used by production
effect code.

Development builds retain `dither off|basic|perceptual`, `dither rate`, and
bounded refresh telemetry for A/B diagnostics. The console mode remains
independent: an effect temporarily overrides it with perceptual mode, then the
selected diagnostic mode resumes after the effect request ends. An unmodified
effect uses 110 Hz; a manually selected development rate is honored temporarily
for A/B testing. Ordinary development dithering retains its prior 100 Hz
default and the rate control accepts 50–110 Hz; 120 Hz is rejected because its
8.33 ms period is shorter than the calculated lifecycle. Telemetry reports
start-to-start and eligibility-to-launch statistics, skipped slots, and observed output/DMA busy
conflicts over a bounded sample window. The scheduler remains completion-gated;
the immutable DMA stream is not altered while leased. Production builds retain
only the bounded effect scheduler and dither accumulator in the selected
WS2812 driver; statistics and console controls are development-only.

`platformio.ini` now defines two production WS2812 environments:
`pico2-ws2812` (physical GPS/PPS + WS2812) and `pico2-ws2812-stdout` (adding
bounded USB CDC STDOUT output for physical GPS integration verification). Both
exclude `gps_input_simulated.cpp`, `dev_console.cpp`, test patterns, proof
overrides, transfer comparison curves, and dither telemetry, while retaining
the fixed 110 Hz production effect-dither scheduler (clearing `pending_` on
each DMA launch so effects stay paced to the 9,090 us interval grid). both production WS2812 profiles build cleanly and pass host regression tests;
physical GPS/PPS lock and Eastern local time display have been exercised on
the assembled hardware, while extended holdover and standalone PSU burn-in
remain pending owner testing.

Real 24-hour holdover and `HOLDOVER_EXPIRED` state transitions now drive pixel
(31,3) in both production and development WS2812 builds: OFF in `UNSYNCED` and
`LOCKED`, approved 1..8 red breathing in `HOLDOVER`, and 200 ms / 2.0 s code-8
red warning beacon in `HOLDOVER_EXPIRED`. The owner has physically validated
short-duration real-world holdover, status indicators, and automatic
requalification on the assembled hardware; the full 24-hour expiration
boundary is verified by accelerated automated host tests, while extended
physical burn-in and oscillator drift characterization remain pending. `h on` remains available as a
development breathing proof; `h off` returns to live holdover state. Health
colors and thresholds are physically approved and unchanged (`(31,4)` remains
solid red throughout holdover and expiration until full requalification).
`s {good|min|bad}` force their existing proof colors, `s off` forces black,
and `s live` returns to actual health input. `day {1-31|live}` follows the
accepted provisional blue calendar marker (which continues advancing on local
estimated date during holdover). Proofs never change authoritative timing.
These informational pixels remain last in composition after backgrounds,
glyphs, and decorative layers. Separate external status chains remain valid
generally; Dad's build uses panel pixels.

### Special-day calendar architecture, Birthday Theme, and Holiday Themes

`include/special_day.hpp` implements a display-independent annual special-day
resolver driven strictly by displayed local civil date (using
`presentation::convertUtcForDisplay`, so it tracks EST/EDT UTC boundaries,
DST, holdover, and requalification without reading or modifying authoritative
UTC). The internal annual catalog maps `Feb 28` (Mardell's birthday), `Apr 22`
(secret birthday Easter egg — same birthday theme, no separate Earth Day
theme), and `Sep 8` (Dad's birthday) to `Theme::birthday`; `Jul 4` to
`Theme::independence_day`; `Oct 31` to `Theme::halloween`; and `Dec 24–26`
inclusive to `Theme::christmas`. `include/ce_config.hpp` mirrors these dates
in `ce_config::birthdays` and `ce_config::holidays`. Consumer-facing docs
intentionally omit the April 22 Easter-egg date.

The Birthday Theme (`include/clock_birthday_theme.hpp`) and all three annual
holiday themes (`include/clock_holiday_theme.hpp`) — including the fuller
Christmas tree, solid 8-row Halloween pumpkin, and foreground artwork priority
for the birthday cake, waving flag, pumpkin, and Christmas scrolling procession
— have been **physically accepted by the owner**. All 8 matrix rows are
available for holiday artwork, temporary time obscuration by featured hourly
artwork is approved while authoritative timekeeping continues uninterrupted,
and informational overlays always composite last at their actual pixel
coordinates.

### Production USB service and demonstration console

Implemented in `include/prod_console.hpp`, `src/prod_console.cpp`, and
`include/presentation_demo.hpp` for production WS2812 builds (`pico2-ws2812`
and `pico2-ws2812-stdout`), excluded from `pico2` and development builds:

- **Transport & coexistence:** Bounded 1,024 B diagnostic ring (replacing the
  raw `usb_queue` in production WS2812 builds), 512 B response ring, 64 B input
  line, incremental drop-free static (`help`) and dynamic (`status`) streaming,
  Monitor Mode by default, Enter to enter Console Mode (`aac>`), `exit` to
  return to Monitor Mode (discarding console-era diagnostics). In
  `pico2-ws2812-stdout`, STDOUT display output automatically goes quiet in
  Console Mode and yields to pending console responses. Operates normally
  headless or with an unresponsive host.
- **Commands:** `help`, `status` (version `AAC-CE 1.0.0`, build identity,
  UTC & local civil time, timezone & DST state, time quality + holdover
  elapsed, GPS validity/satellites, PPS presence/lock/RMC phase, watchdog reset
  flag, and live/demo presentation state — without exposing birthday dates or
  the Easter egg), `d {6am|noon|6pm|midnight|birthday|july4|halloween|christmas|all|stop}`,
  bare `d` (demo status), and `exit`. All development-only commands are
  excluded and rejected cleanly.
- **Isolated demonstration coordinator:** `presentation_demo::Coordinator`
  reuses the exact existing transition, birthday, and holiday engines inside
  isolated demo state while live `clock_transition_`, `birthday_theme_`, and
  `holiday_theme_` continue tracking real time and genuine scheduled events in
  the background. Demos hold visual foreground priority without mutating live
  event histories, automatically restore current live time and calendar theme
  on completion or `d stop`, keep informational overlays composited last, and
  fall back to `"12:34"` only for holiday/birthday demo scenes when unsynced
  indoors. Physical acceptance on the assembled clock remains pending owner
  bench verification.
- **Accepted limitation:** Immediate `d stop` requires a responsive USB session.
  When an unread streamed reply cannot drain, further input waits. The demo is
  bounded and timing and watchdog servicing continue. See the
  [production console reference](../README.md#production-usb-service-console).

A separate chain of approximately 3–4 status LEDs remains a valid general
AAC-CE option for other builds. It is not planned for Dad's current build. An
external status driver may own its LED count, meanings/colors, data GPIO, and
update cadence independently of the main 256-pixel chain. A spare HCT541
channel and separate series resistor remain the intended example electrical
path; GPIO selection and PIO0 SM1 remain unallocated. SM1 is only preferred if
available. Separate drivers may share low-level WS2812 transport code without
coupling their presentation ownership.

The architecture is intended to accommodate the selected WS2812 RGB matrix,
MAX7219 monochrome matrices, MAX7219 seven-segment modules, SPI TFT LCDs,
character VFDs (including the current PD-2200), and later technologies. These
are backend targets, not drivers supplied by Stage 1.

**Implemented framework capability / future routing work — multi-display
composition:** configurations
may assign different parts of one presentation to multiple heterogeneous
physical displays. For example, a robotic arm could indicate hours, an LCD
minutes, an LED matrix seconds, a VFD the date or other information, and
independent indicators clock quality. These are examples only; they are not
hardware selected for Dad's build. The authoritative GPS/PPS timebase remains
independent of all displays. Multiple backends may consume the same coherent,
read-only presentation state and receive responsibilities such as hours,
minutes, seconds, date, or status. Their update rates, refresh policies,
response times, and capabilities may differ. Slow or electromechanical
mechanisms must not block timekeeping or unrelated display work; a future
backend may operate asynchronously when needed. The presentation model must
not require every backend to support a framebuffer, pixels, RGB, characters,
or instantaneous updates. Each backend owns its physical behavior and
transport, and composition must not create another time authority.

Static selection of multiple drivers is implemented. The current framework
services each selected driver in order once per loop and does not route
different fields to different backends. Drivers must keep each service bounded;
independent asynchronous cadence and output state belong to each driver. The
selected consumer hardware remains one WS2812 8x32 Panel; its low-level driver
and mapping for the observed topology are implemented while final clock
rendering and the selected ordinary-clock appearance have been physically
accepted; final assembly and electrical/thermal qualification remain separate.

To add a backend later, implement a concrete type with `begin(const
presentation::State&)` and `service(const presentation::State&)`;
keep its mapping/rendering/effect/transport details in that implementation, add
one compile-time selector branch and build definition, and preserve the
presentation snapshot as read-only input. Do not add requirements to the shared
contract unless all supported backend classes can use them meaningfully.

For the inherited PD-2200 path, keep these layers distinct:

1. **Noritake serial command protocol:** command bytes such as `ESC H` direct
   writes and `0x0E` clears characters. In the verified PD-2200 behavior,
   `0x0E` preserves the current cursor/write position; `0x0C` homes separately.
2. **PD-2200 display implementation:** 20-column/two-row layout, printable
   character policy, startup sequence, and the inherited hour-pair workaround
   are device-specific. The physical `00→08`/`10→18` symptom's root cause and
   workaround effectiveness remain unproven. Do not infer identical behavior
   from other Noritake-capable displays or later manuals.
3. **Physical UART/RS-232 transport:** the PD-2200 backend initializes UART1
   on GP4 at 9600 8N1; common `hardware.cpp` initializes GPS UART0 and PPS
   only. External MAX3232 wiring and display power/configuration are separate
   from command encoding. README records the verified test wiring.

Suitable protocol encoding could be extracted for another verified-compatible
VFD later, but Stage 1 does not attempt a speculative universal Noritake driver.
First define the shared command subset, device capability differences, and
transport boundary from verified target documentation/tests.

## Remaining selected-build facts and limits

- Dad's build uses one WS2812B 8×32 RGB matrix, with a local date strip at
  row 7 x=0..30, input-health pixel (31,4), and holdover pixel (31,3). Date,
  health, 24-hour holdover breathing, and `HOLDOVER_EXPIRED` beacon rendering
  are implemented and driven by `clock_model::Timebase`. Short-duration
  real-world holdover, status indicators, and automatic requalification have
  been physically validated by the owner; the 24-hour expiration boundary is
  verified by accelerated automated host tests, while extended 24-hour
  physical burn-in and expiration-beacon visual review remain pending. A
  separate external WS2812 chain remains a valid general AAC-CE option for
  other builds, but is not planned for Dad's build; its GPIO is unassigned and
  no external status driver is implemented.
- The main panel uses GP8 through its SN74HCT541 channel and approximately
  330 Ω data resistor. Any external status path used by another build has
  unassigned/TBD GPIO.
  GP8 is assigned by the selected driver and remains untouched in default
  builds. The panel uses a separate regulated 5 V development supply and a
  shared ground. Signal integrity is unmeasured; physical pixel topology is
  established as top-left-start vertical serpentine columns.
- The provisional system power target is 5 V / 2 A. Actual panel current,
  brightness limiting, temperature, level shifting, and power margin need
  measured verification. Do not treat the target as measured consumption.
- Compile-time personalization is the production direction. `pico2-dev`
  provides simulated GPS/PPS input through the shared timing qualification
  engine and the development-only USB monitor/console. Stage 2C.2 fault
  injection is implemented in the simulated receiver. WS2812 development and
  production showcases have separate controls and neither bypasses qualification.
- No physical UI button is in the selected Dad build. Production builds select
  U.S. Eastern (`DisplayZone::eastern`) with automatic contemporary U.S. DST in
  `include/ce_config.hpp` while keeping authoritative timekeeping in UTC;
  development builds retain UTC. The civil-time conversion library continues to
  support all inherited U.S. zones.
- Holdover is implemented for 24 hours from detected loss of qualified timing,
  using an RP2350 local estimate phase-anchored to the last qualified PPS.
  Any GPS/PPS return must complete all normal qualification
  rules before it clears HOLDOVER or HOLDOVER_EXPIRED and resets that interval.
  At 24 hours enter HOLDOVER_EXPIRED: continue the best available time estimate
  as unqualified, never blank/stop the clock, and flash the red pixel until full
  requalification; full-duration physical beacon acceptance remains open. Partial GPS/PPS/satellite
  observations do not reset the interval. A reset/power interruption does not
  preserve holdover. Holdover drift on the final hardware is unmeasured.

## Conflicts with the older CE requirements

The [Consumer-Edition-Requirements](Consumer-Edition-Requirements) document was
updated during Stage 1. The table records earlier requirements superseded by
approved decisions and technical questions that remain open:

| Topic | Older document | Current baseline | Resolution / open point |
| --- | --- | --- | --- |
| MCU | — | RP2350/Pico 2 is the sole current target. | **Resolved:** no alternate target is supported or planned. |
| Settings | Timezone and 12/24-hour mode must persist; brightness/dimming/status may later persist. | Production personalization is compile-time; dev builds will be dedicated. | **Superseded for production personalization:** no profile infrastructure is introduced in Stage 1. User-adjustable settings are not selected. |
| Displays | Main display is simple room-readable time; secondary 2.25-inch ST7789 TFT is a candidate. | One WS2812B 8×32 RGB panel selected for Dad; VFD remains optional. | **Superseded:** TFT is not selected for Dad's build. Exact composition/status layout remains open. |
| Holdover | Earlier text required local timing after GPS/PPS loss and visible distinction. | RP2350 crystal-derived estimate for 24 continuous hours after qualified timing is lost; full requalification alone clears it. Expiry keeps best-effort time visible as unqualified and flashes the holdover pixel until requalification. | **Implemented:** accuracy under temperature and supply conditions remains unmeasured; resets do not preserve the estimate. |
| Network and controls | Network is optional; requirements do not prohibit a physical button. | No Wi-Fi, AAC-Bridge, or physical UI button for Dad's build. | **Resolved:** Stage 1 removes active Bridge and button support from CE. |
| Display capabilities | Older doc prioritizes simple time and secondary status. | The panel implements daily effects, local-calendar themes, final informational overlays, and isolated USB demos. | **Superseded:** the release requirements define precedence and keep presentation separate from timing. |

## Engineering boundaries and verification

- **Implemented in inherited AAC firmware:** UTC remains canonical; GPS RMC is a
  label associated with a separate PPS edge; display-zone conversion is
  presentation-only. These software contracts are documented in the existing
  timebase and architecture documents.
- **Selected design / approved requirement:** CE presentation and hardware must
  not become a second time authority. A logical framebuffer should be insulated
  from physical LED ordering.
- **Selected design / approved requirement:** only time initially qualified
  against GPS/PPS can enter HOLDOVER. Estimated local time is never represented
  as GPS/PPS-verified; the status pixel must keep those states distinguishable.
- **Unverified / requires hardware testing:** no CE panel, PIO waveform,
  level-shifter path, resistor placement, current/thermal behavior, optical
  readability, diffuser, light-well, or enclosure has been tested or verified by
  this repository inspection.
- **Unverified / requires hardware testing:** inherited timing documentation
  records bench acquisition behavior for its receiver setup, but the exact
  NEO-7 configuration, PPS polarity/phase, and whole-second RMC association must
  be confirmed for the CE receiver before claiming timing correctness.
- **Unverified / requires hardware testing:** watchdog source and documented
  procedure establish implementation and a proposed bench check, not proof that
  a CE assembly recovers correctly.

Stage 1 retained the inherited GPS/PPS windows and implemented the development
holdover visual proof before real holdover was added. The release drives the
production pixel from the implemented timebase state; see the verification
status above. Inherited network protocol documentation remains historical and
does not describe an active CE interface.
