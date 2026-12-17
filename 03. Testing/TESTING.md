# Bear Watch verification

| Check | Command or procedure | Requirements |
| --- | --- | --- |
| Market, navigation, settings, setup JSON, and visual replay | `powershell -NoProfile -ExecutionPolicy Bypass -File tools/qa_native.ps1` | BEAR-001–004, BEAR-006 |
| Owner card, Chromium, simulated hotspot and USB | `node tests/companion/browser.mjs` | BEAR-004–005 |
| Firmware builds, including embedded companion | `pio run -e m5stack-stopwatch -e m5stack-stopwatch-qa -e m5stack-stopwatch-live-qa` | BEAR-001–006 |
| Physical QA profile | On the designated QA device, use `python tools/bench_hw.py --port COM3` with the QA firmware, then follow the hands-on checks in [device testing](../docs/TESTING.md) | BEAR-001–004 |
| Physical setup acceptance | Open the companion in Chromium over USB, then from a separate hotspot client. Verify settings and credential redaction, code rejection and reconnect, and normal command framing. | BEAR-004–006 |

[Device testing](../docs/TESTING.md) records simulator, USB, QA and live-device results. The 3 December 2026 daily-only evidence at `8a14fab` includes the production Chart startup with two live crypto quotes and all three ESP32 builds. The 9 December evidence adds Alpaca IEX. Hands-on button and touch acceptance, the separate hotspot client and direct Chromium USB, vibration, repeated worn wrist raises, battery runtime, and EODHD and Twelve Data on the watch still need evidence. See the [bug report](BUG_REPORT.md) for setup regression details.

## 4 December 2026 migration

Tested the working changes based on `8a14fab` on Windows. The `pio run -e native` simulator build passed. Running `powershell -NoProfile -ExecutionPolicy Bypass -File tools/qa_native.ps1 -SkipBuild` against that build passed the market, setup JSON and simulator checks and all ten deterministic screenshots. `node tests/companion/browser.mjs` passed mocked setup Wi-Fi and Web Serial, including rejected-session recovery and reconnection.

The three ESP32 environments passed `pio run -e m5stack-stopwatch -e m5stack-stopwatch-qa -e m5stack-stopwatch-live-qa`.

| Environment | Static RAM | Application flash |
| --- | ---: | ---: |
| `m5stack-stopwatch` | 61,976 bytes | 2,239,753 bytes |
| `m5stack-stopwatch-qa` | 60,684 bytes | 2,068,277 bytes |
| `m5stack-stopwatch-live-qa` | 62,104 bytes | 2,246,601 bytes |

## 4 December 2026 bug review

At working changes based on `a13b7f2`, the Windows native build, market and setup JSON fixtures, 27 simulator checks, and ten deterministic screenshot pixel comparisons passed. Reference images were unchanged. Chromium passed the simulated USB and setup Wi-Fi flows, including the distinct responses to rejected setup codes and requests outside setup Wi-Fi. The tests cover BEAR-BUG-005 through BEAR-BUG-007. Live Twelve Data and a physical stored-settings corruption test remain outstanding for BEAR-BUG-003 and BEAR-BUG-004.

## 9 December 2026 retest

On Windows, `python tools/project.py verify --native-only` passed after fixing PlatformIO selection when duplicate PATH entries were present. The host fixture also passed simulated backup and replacement failures in the shared settings-storage logic. A separate build with `BEAR_WATCH_DAILY_ONLY=0` passed all 30 simulator scenarios. Fresh daily captures passed all ten pixel comparisons after both capture folders were preseeded with stale images. Chromium passed the normal source-page test and the embedded firmware HTML test with no separate image files. See [device results](../docs/TESTING.md#9-december-2026-bug-fix-retest) for physical evidence.

The revised circular face passed all 27 daily-only and 30 multi-range simulator scenarios, including real pointer taps on the chart-style icon and restored range controls. All ten regenerated circular PNGs were inspected at 468 × 468 and checked for transparency. The visual comparison passed against those references. The C152 QA bench then passed the new layout with six chart timing rounds.

## VIS-001 · Visual regression checks

Run `python tools/check_visuals.py` and `python tools/check_owner_card.py --responsive`.
Inspect the README at normal display size. Verify all controls against firmware before claiming hardware acceptance.

2026-12-17 · VIS-001 on 40ec06f with the proposed guide changes. Windows and Chromium passed six viewport checks from 360 to 1440 px, keyboard printing and one A4 page. The visual audit and documentation check passed. Device behavior remains unverified.
