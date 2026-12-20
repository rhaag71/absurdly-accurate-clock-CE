# AAC-CE v1.0.0 release notes

Initial production firmware for the Absurdly Accurate Clock Consumer Edition,
from Dimension Eight Labs (DIM8 Labs). The independent review concluded
**Ready for release with documented limitations**. That recommendation is not
acceptance of the final assembled clock.

## What is included

- GPS RMC labels and qualified PPS edges establish authoritative UTC. The panel
  shows unpadded 12-hour Eastern civil time with automatic contemporary U.S.
  DST. GPS/PPS and satellite health is shown separately from time quality.
- After loss of qualified GPS/PPS, the clock continues on a local estimate.
  At 24 hours it keeps showing the best available time as unqualified and
  flashes the red holdover pixel. Only complete GPS/PPS requalification clears
  holdover. Reset or power loss discards the estimate.
- Warm-white 5×7 digits, local day-of-month marker, hourly transitions,
  sunrise, noon, evening, and midnight effects, a midnight starfield, and
  annual birthday and holiday presentations. Informational pixels remain
  visible over featured artwork.
- USB Monitor and Console modes provide status and eight demonstrations
  without changing authoritative time. Production excludes simulated GPS/PPS
  and development-only controls.

## Production hardware and service

Build `pico2-ws2812` for Raspberry Pi Pico 2 (RP2350), a physical GPS receiver
(UART0 at 9600 baud plus PPS), and one 8×32 WS2812 panel. The panel data signal
uses GP8 through an SN74HCT541N and approximately 330 Ω series resistance. The
panel uses regulated 5 V and shares ground with the Pico. Brightness does not
limit electrical current. The [README](../README.md) gives the build, upload,
and USB service commands and explains all five environments.

## Verification and accepted limitations

- Independent RC review: 56 distinct host test executables passed; all five
  firmware environments built without warnings. ELF inspection verified
  profile isolation. No Critical or High findings were reported.
- Final firmware `AAC-CE 1.0.0`: all five clean builds succeeded without
  warnings; the consumer ELF and UF2 contain the final version string. See
  the [resource ledger](ce-resource-ledger.md) for the build-derived figures.
  A fresh complete host run was blocked by the execution approval gate;
  the 56-test result is from the independent RC review, not the final build.
- An unread streamed USB response can delay `d stop` and other commands.
  Immediate interactive cancellation requires a responsive USB session.
  A demo still finishes automatically; the clock and watchdog continue.
- A small backward correction during GPS requalification may replay an hourly
  presentation transition. The corrected authoritative UTC remains valid.
- The combined WS2812/STDOUT diagnostic image may format output while it is
  suppressed. The consumer image does not link the STDOUT display backend.
- Effect dithering nominally schedules at 110 Hz. A previous driver test with
  modeled transport observed approximately 111.7 Hz under sustained dirty
  frames, without overlap; that is not a measured physical refresh rate.

## Owner-controlled acceptance still open

The owner has accepted the display typography, ordinary appearance, daily and
special-day effects, and short-duration physical holdover and reacquisition.
Production USB console acceptance on the assembled clock, extended uninterrupted
operation and burn-in, final-enclosure thermal behavior, and full-duration
physical holdover expiry and beacon operation remain open. Host tests and
firmware builds do not establish any of these results.

The preferred protection is a 500 mA fuse on the positive 12 V input close to
the barrel jack. If unavailable before assembly, a verified 1.25 A or 1.5 A
ceramic internal fuse is the accepted fallback; a separate 500 mA inline barrel
adapter may follow. This is a plan, not confirmation of an installed fuse or
its rating. The barrel jack, lens, enclosure, ventilation, and thermal checks
remain under owner control.
