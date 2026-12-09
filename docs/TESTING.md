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
| Standby display | Let the watch idle on a table and then hold it upright. Always on stays dim in either position. Upright only darkens when flat and returns to dim after a steady upright pose. Near the angle boundary, small motion should leave the brightness steady. |
| Shake to wake | With shake enabled and the watch in standby, two quick deliberate impulses wake the display without changing the view. One bump and repeated motion during cooldown do not count as separate wakes. Repeat with shake disabled and check that buttons and wrist raise still work. |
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

## Device retest · 2 December 2026

The production and QA builds were flashed and verified on the 468 × 468 M5Stack StopWatch. USB telemetry confirmed that the physical Left button opened Ticker, a row tap returned to Chart, 1W selected the range, and the physical Right button advanced the symbol while preserving the range. While the display was dim, the BMI270 reported a real wrist raise and the watch resumed the same view, symbol, and range. Physical button presses acknowledged both fixture alarms.

On-device QA passed palette and chart-session persistence across an ESP32 restart. The production companion commands started the display, vibration, and speaker diagnostics and logged each start. A second command during the display diagnostic was rejected. The chart scrub readout, perceived vibration patterns, repeated wrist-raise trials, and unplugged battery endurance still need separate verification.

The initial benchmark included interrupted rounds with missing draws. A rerun isolated Chart on AAPL at 1Y, stayed awake, and validated at least 30 draws per round. The median of three rounds per mode was:

| Measurement | Cache off | Cache on |
| --- | ---: | ---: |
| Mean draw time per round | 3.194 ms | 3.037 ms |
| Maximum draw time per round | 3.208 ms | 3.176 ms |
| Mean panel flush per round | 3.029 ms | 3.027 ms |

The cache reduced mean draw time by 4.9% in this workload. The benchmark script now rejects rounds with missing draws or an interrupted chart instead of reporting those samples as valid timings.

The ESP32 started and stopped setup mode, and a Windows active Wi-Fi scan saw its advertised hotspot. The browser tests cover the QRC over a simulated hotspot. An HTTP session from an external client remains unverified.

The production build saved the Casio Wi-Fi settings and fetched BTC/USD and ETH/USD directly from Coinbase. The newest quotes were 11 and 3 seconds old in two consecutive snapshots, with provider timestamps 315 seconds apart. The same Wi-Fi and watchlist persisted across the QA and production flashes. The live run covered crypto.

Removing the saved Wi-Fi settings made production report offline. After restoring them, the same boot received two quotes with a newer provider timestamp in 18.3 seconds. One earlier USB settings acknowledgment timed out. The repeat verified the saved Wi-Fi state after both writes and completed successfully. The watch was left running the production build.

## Expanded chart and local-time checks

The native simulator sent real LVGL pointer events to each range chip, including the first tap from dim standby, and to the line/candlestick selector. Native checks also passed Zurich standard and daylight time, market fixtures, and two pixel-identical runs of ten screenshots. The companion browser suite passed both simulated transports and verified manual Zurich and candlestick settings in the save payload. The firmware trust roots validated the Alpaca HTTPS hostname. A credentialed stock response remains unverified.

## Startup splash and initial data · 3 December 2026

The native simulator verified the 2.2-second minimum, opening-chart and visible Ticker readiness, missing and failed feed fallbacks, the 32-second maximum wait, and the dim timer starting at reveal. Two runs produced ten matching screenshots. Only the startup reference changed, and the transparent mark and wordmark were inspected at 468 × 468. The standalone market checks and companion tests passed, including the one-page A4 print.

Both ESP32 targets built with the final companion page. The production build used 2,244,317 bytes of application flash and 61,896 bytes of static RAM. A physical cold boot remains to be checked with working Wi-Fi, unavailable Wi-Fi, and a restored Ticker view. The StopWatch’s USB serial interface was unavailable during this run.

### Hardware startup retest

Both instrumented ESP32 builds passed. The USB startup snapshot records the view, elapsed time, and available chart, quotes and visible sparklines at the splash-to-face transition. The QA image opened after 2.201 seconds with fixture data. Production opened after 6.403 seconds with two live crypto quotes. The selected stock had no configured feed.

A production restart with an unavailable Wi-Fi network opened after 10.638 seconds with no quotes or chart. The original Casio Wi-Fi was restored, and the next boot opened after 9.212 seconds with both quotes. The settings matched their pretest values. The first upload verified, but the app did not answer until a watchdog reset. The flashed production image subsequently reported over USB.

The simulator checks and both companion browser flows remained green.

## Daily-only mode and USB display capture · 3 December 2026

The simulator passed 27 checks in daily-only mode and 30 with the range switch re-enabled. Two daily-mode renders produced ten matching screenshots. The companion verifies that hidden range and sparkline controls leave the stored preferences out of the save patch.

On production hardware, the daily-only image reopened Chart in 16.530 seconds with the selected 1D history and both live crypto quotes ready. It reported zero visible sparklines and preserved Wi-Fi and the saved preferences. Production continued to reject the QA commands. The live QA profile captured the actual 468 × 468 startup frame sent to the AMOLED driver over USB.

The live QA device reopened its saved Ticker in 12.043 seconds with the selected ETH 1D chart and both quotes ready. The market worker reported only 1D chart history. USB navigation opened Chart, and the captures showed the startup mark, quote-only Ticker, and the live ETH 1D plot with signed changes. After restoring production, the watch opened in 12.035 seconds with the chart and both quotes ready. The original Wi-Fi, settings and starting view were verified. All three ESP32 variants built successfully.

## 9 December 2026 bug-fix retest

On the C152 over COM3, `tools/bench_hw.py --port COM3 --rounds 3` passed USB framing and credential masking, configuration and resume persistence through restart, logical navigation and alarm acknowledgment, setup hotspot start and stop, display dimming, and simulated wake. The original USB receive ring dropped the first good command after an oversized write. With the larger ring, the watch rejected the oversized frame and answered both following commands without retries.

The 1D chart timing medians from three rounds per mode were 2.148 ms mean draw time without the cache and 2.090 ms with it. Both modes reported a 4.259 ms mean panel flush and at least 30 draws per round. This benchmark used the fixture signals and physical display.

The live QA firmware booted into the saved ETH/USD Chart with a loaded 1D series, two Coinbase quotes, and no sparklines. A 468 × 468 capture from the display driver showed the loaded chart, signed change, local time axis, and plotted high and low labels.

With an Alpaca stock-only watchlist, the live QA build loaded the AAPL 1D chart and both stock quotes in 12.019 seconds across a reboot. Raw display captures showed the AAPL and IBM 1D charts and the two Ticker rows. All used the prior U.S. regular session, with the quotes labeled **Closed**. The first setup-exit trial stayed offline with cached quotes. The revised live QA build recovered the Wi-Fi link in 1.77 seconds and kept both cached quote timestamps. The worker reported zero quote requests and no history request. The temporary stock-only QA setup was then restored.

Production was flashed and verified to reject QA commands. The saved Alpaca credentials survived a hardware reset and remained redacted. The saved Chart opened with history and four quotes from Coinbase and Alpaca in 16.506 seconds. During USB-powered monitoring, the next production poll was observed after 316.30 seconds. Its newest provider timestamp advanced by 313 seconds and was 11.57 seconds old on receipt.

### Circular face and final production image

With the revised layout, the C152 QA suite passed again. Three rounds per cache mode produced a median mean chart draw time of 3.513 ms without caching and 3.463 ms with caching. Each round recorded at least 30 draws. The final live layout opened the saved ETH/USD chart in 17.049 seconds with two Coinbase quotes. Both the line and candlestick frames were captured from the display driver, inspected at 468 × 468, and checked for transparent corners. The embedded companion passed Chromium without any separate image requests.

The final production firmware opened its saved Chart in 17.177 seconds with 1D history, four Coinbase and Alpaca quotes, and zero visible sparklines. Alpaca settings persisted and remained masked. The final firmware rejected QA commands. Direct Chromium USB, setup on a separate real Wi-Fi client, EODHD and Twelve Data on the watch, actual vibration feel, repeated worn wrist raises, and unplugged endurance remain open.

### Standby display and shake-to-wake

`python tools/project.py verify` passed the native and Chromium checks and all three ESP32 builds. The native motion fixture covered both brightness policies, steady orientation and hysteresis, missing or noisy samples, the two-impulse shake requirement, cooldown, and settings validation and persistence. The generated production companion passed its embedded Chromium test.

Flashed production on the C152 over COM3 and set `displayMode` to `upright` and `shakeToWake` to `true`. Both values survived a hardware restart. The watch reported a flat orientation, brightness 0 in standby, and seven quotes loaded after reboot. Upright dimming, an intentional physical shake wake, and battery endurance still need a hands-on run.

### Single-session end-of-day charts

The market-model regression verified that the Day cache retains exactly the latest valid open, high, low and close for DAX, ABEC and AMZ. Native checks, ten screenshot comparisons, Chromium, and all three ESP32 builds passed. On the C152, a production reboot using a temporary DAX-only watchlist opened its 9 December 2026 EODHD session bar and quote in 8.573 seconds. The original watchlist was restored and all seven quotes loaded again.
