# Testing

## Automated

- Run the Windows PowerShell native QA script described in the README. It checks shared market logic, navigation, settings, and a two-pass raster screenshot replay.
- Run `node tests/companion/browser.mjs` to exercise Google Finance import, venue validation, both previews, browser printing, mobile layout, and both simulated transports. See [browser test instructions](../tests/companion/README.md).
- Build production and QA ESP32 firmware. Run `python tools/bench_hw.py --port COM3` with the QA build flashed. It checks serial settings, persistence commands, fixture interactions, haptic scheduling, and draw/flush timing.

## Worn watch

| Test | Pass condition |
| --- | --- |
| Cold boot and round layout | Boot mark and Chart appear cleanly. No clipped labels or touch targets at the edge. |
| Buttons and touch | Physical Left/Right, short versus hold, range tap, chart drag, and ticker scroll/tap match the guide. |
| Acknowledgment | Rise feels like two short pulses, drop like one long pulse. Either button silences, including optional tone, and retains Replay. |
| Wrist raise | At least 19 of 20 intentional movements wake within 500 ms, starting from both screens. Record incidental wakes during desk handling and walking. |
| Connectivity | Confirm Wi-Fi loss, offline badge, no stale alarm, five-minute polling recovery, and no old alert on reconnect. |
| Battery | Unplug for up to 24 hours or until depletion with periodic glances. Record actual runtime, polling intervals, age, missed polls, and false wakes. |

## Results · 2 December 2026

The native simulator, standalone market tests, and nine deterministic screenshot scenarios passed. The companion browser test passed import, the two previews, the embedded mark, mobile layout, printing, and simulated USB and hotspot transports.

The connected StopWatch on COM3 reported a 468 × 468 panel and a detected BMI270. The QA firmware verified settings and resume through reboot, logical input and alert acknowledgment, hardware access-point start and stop, and dim standby. The logical input checks use serial stimuli. The hotspot test found an ESP32 diagnostic message splitting a USB reply. The repaired firmware buffers responses, checks short writes, and defers radio shutdown until after acknowledgment.

Three alternating cache-off and cache-on rounds exercised 30 chart scrub updates per mode. The median across the three rounds was:

| Measurement | Cache off | Cache on |
| --- | ---: | ---: |
| Mean draw time per round | 3.292 ms | 3.128 ms |
| Maximum draw time per round | 3.321 ms | 3.281 ms |
| Mean panel flush per round | 3.034 ms | 3.035 ms |

The chart cache reduced mean draw time by about 5% in this test. Candle history also uses PSRAM to reserve internal memory for Wi-Fi and TLS.

The production firmware was then built, flashed, and verified over USB on COM3. It booted, returned the watchlist settings, and rejected QA commands. PlatformIO reported 60,328 bytes of static RAM and 1,771,657 bytes of application flash.

The release check still requires hands-on button and touch use, the worn-watch vibration and wrist-raise trials, a hotspot client connected over Wi-Fi, and an unplugged battery run. Live quote freshness and Wi-Fi recovery require a configured watch and a display-entitled account with qualified feeds.

## Split Signal and QRC update

The simulator rebuilt with the selected red and blue boot mark and passed the offline market checks and nine screenshot replays. The browser suite exercised the new companion tabs, both simulated setup transports, the blue/red signed colors, and the device-test requests. The Coinbase public ticker and four chart ranges were verified separately on the desktop. The updated ESP32 production firmware compiled with the private-feed option enabled. Windows reported COM3 was in use, so device installation, the Casio Wi-Fi transfer, and physical checks of the updated firmware remain pending.

## Annotated quick reference

The browser suite passed with the desktop page and with the HTML generated for the watch hotspot. All four guide images loaded in the bundled page, and the card printed on one A4 page. The simulated hotspot and desktop Web Serial flows still passed. The simulator checks and all nine deterministic screenshot scenarios passed in an isolated build.

The WebP copy of the corrected banner reduced the bundled setup page from about 2.32 MB to 261 KB while preserving the PNG master. The production ESP32 build used 2,053,077 of 6,553,600 bytes of application flash, down from 4,111,653 bytes with the PNG title. Static RAM stayed at 61,480 bytes. These checks ran without accessing the watch.
