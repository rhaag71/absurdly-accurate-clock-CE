# Absurdly Accurate Clock — Consumer Edition

AAC-CE is GPS/PPS-disciplined clock firmware from Dimension Eight Labs (DIM8 Labs).
Firmware `AAC-CE 1.0.0` targets Raspberry Pi Pico 2 (RP2350) with PlatformIO and
Earle Philhower's Arduino-Pico core. See the [v1.0.0 release notes](docs/release-notes-v1.0.0.md).

## Build and service

The consumer production image is **`pico2-ws2812`**. Select it explicitly;
PlatformIO's unchanged default, `pico2`, is the STDOUT-only production profile.

```sh
pio run -e pico2-ws2812
pio run -e pico2-ws2812 -t upload
pio device monitor -b 115200
```

Building does not program hardware. For the first USB upload, hold BOOTSEL when
connecting the Pico 2; alternatively, copy `.pio/build/pico2-ws2812/firmware.uf2`
to the BOOTSEL drive. The first build needs network access for the platform,
core, and tools. The platform revision is pinned in `platformio.ini`.

| Environment | GPS/PPS | Purpose |
| --- | --- | --- |
| `pico2` | Physical | Default PlatformIO environment: production timing with USB STDOUT, no panel or service console. |
| `pico2-ws2812` | Physical | Consumer production image: panel and USB service console, no STDOUT display. |
| `pico2-ws2812-stdout` | Physical | Panel bring-up: adds USB STDOUT and acquisition diagnostics; retains the service console. |
| `pico2-dev` | Simulated | Development console and STDOUT; no panel. |
| `pico2-dev-ws2812` | Simulated | Panel development and characterization with the development console. |

Production profiles omit the simulator and development controls; development
profiles omit the physical GPS source and production service console. Display
selection is compile-time. Without a display flag, STDOUT is selected. An
explicit physical driver does not implicitly include STDOUT.

## Production USB service console

In either production WS2812 environment, USB starts in **Monitor Mode** for
ordinary diagnostics. Press Enter to switch to **Console Mode** (`aac>`). The
combined diagnostic build suppresses STDOUT in Console Mode. These are the
production commands; development fault injection and display overrides are
not available here.

| Command | Action |
| --- | --- |
| `help` | Show the command reference. |
| `status` | Report firmware/build, UTC and local time, timezone/DST, timing quality and holdover elapsed time, GPS/satellites, PPS and RMC phase, watchdog reset, and live or demo presentation. |
| `d` | Report whether a demo is active and which scene is running. |
| `d 6am` | Play the sunrise transition. |
| `d noon` | Play the noon transition. |
| `d 6pm` | Play the evening transition. |
| `d midnight` | Play the midnight transition and a shortened starfield. |
| `d birthday` | Show the candles, cake, and balloons. |
| `d july4` | Show Independence Day decorations and waving flag. |
| `d halloween` | Show the Halloween theme and pumpkin. |
| `d christmas` | Show snowfall and the scrolling Christmas procession. |
| `d all` | Play the eight scenes above in order, with one-second live-presentation gaps. |
| `d stop` | Cancel the demo and restore current live presentation. |
| `exit` | Return to Monitor Mode; use `d stop` to cancel a demo. |

Demos finish automatically, restore the current live presentation, and do not
change UTC, GPS/PPS qualification, holdover, or live event history. Real date
and status overlays retain priority. Unsynced birthday and holiday demos may
use a fallback clock face without setting the time. Immediate interactive
cancellation requires a responsive USB session: an unread streamed response
can delay input, including `d stop`, until output resumes. The demo remains
bounded; timing and watchdog servicing continue.

## Timekeeping and display

GPS RMC labels UTC seconds; qualified PPS captures establish their boundaries.
Local civil time is presentation-only: production uses U.S. Eastern with
contemporary automatic DST; development defaults to UTC. No physical timezone
button is used. The [timebase contract](docs/pps-timebase.md) and
[timezone notes](docs/display-timezone.md) describe the details.

After qualified GPS/PPS is lost, the clock continues from an RP2350-based
estimate. At 24 hours of continuous holdover, the estimate remains visible
but unqualified, and the holdover pixel flashes red. Full requalification alone
clears holdover; it cannot survive a power cycle. The clock face is blank before
first qualification in normal use. The bottom row marks the local day of month
at x=0..30; `(31,4)` reports GPS/PPS/satellite health and `(31,3)` reports
holdover (breathing red before expiry). No external status chain is allocated.

The consumer display is one 8×32 WS2812 RGB panel, mapped top-left first in
vertical serpentine columns. The fixed, unpadded 12-hour face uses accepted
variable-width 5×7 glyphs at y=0..6 and centers by rendered width. The ordinary
clock uses logical warm white RGB(255, 255, 220) at software brightness 2,
without dithering. Selected effects own their dithering; brightness is not a
current limiter. Earlier 5×7 bring-up, full-height 6×8, compact 4×6, and amber
bring-up configurations are historical; the calibration and bench evidence are
retained in the [engineering baseline](docs/ce-engineering-baseline.md).

Ordinary hour changes dissolve and then recenter if needed. Sunrise, noon,
evening, and midnight have their own transitions; midnight adds a starfield.
Birthday, Independence Day, Halloween, and Christmas presentations follow the
local calendar. Featured artwork may temporarily cover the digits; date and
status pixels are composed last. See the [requirements](docs/Consumer-Edition-Requirements)
and [resource ledger](docs/ce-resource-ledger.md).

## Hardware interfaces and recovery

| Interface | Pico 2 assignment |
| --- | --- |
| Physical GPS UART0 (`Serial1`) | GP0 TX / GP1 RX, 9600 baud 8N1 |
| GPS PPS | GP2 rising edge |
| WS2812 panel | GP8 (physical pin 11), SN74HCT541N and approximately 330 Ω series resistor, regulated 5 V panel supply and shared ground |
| USB diagnostics/service | USB CDC, independent of both hardware UARTs |
| Optional PD-2200 UART1 | GP4 TX only, 9600 baud 8N1 via MAX3232; GP5 remains available |

The panel driver uses PIO0 SM0, four PIO instructions, and one DREQ-paced DMA
channel. It holds the 256-word GRB stream immutable through DMA transfer, FIFO
drain, and reset-low settling. Non-panel builds do not allocate these resources.
No Wi-Fi, AAC-Bridge, or physical UI button is used in the consumer build.

The four-second RP2350 watchdog covers setup and the main loop. Only a completed
loop feeds it; GPS loss or display backpressure is not itself a reset reason.
After watchdog reboot, the firmware reacquires time normally, reports
`RESET: watchdog` and periodically `RESET=WATCHDOG` with diagnostics, and
uses a 250 ms heartbeat toggle instead of the normal 500 ms until reboot.
For a physical reset check, use SWD to halt the application core in `loop()`
for more than four seconds without reset catch or automatic re-halt. Reconnect
USB, confirm the reset marker and heartbeat, and confirm reacquisition with
GPS/PPS restored. Host verification does not establish physical reset timing.

### Historical optional PD-2200 bring-up

The verified MAX3232 module has misleading labels: Pico GP4 TX connects to the
TTL header marked **TXD**, not RXD, with common ground. At the DB9, module pin 2
(TX) connects to Posiflex pin 3 (RX), and pin 5 connects to pin 5. This crossover
is specific to the tested hardware. The independently powered PD-2200 uses
Noritake mode: `0x0E` clears without moving the cursor; `0x0C` homes. The
continuous `0x55` probe validated wiring and is not part of normal firmware.

`Paper-Documents/` holds preserved project documentation, not generated output
or firmware data.

## License

This project is licensed under the [MIT License](LICENSE).
