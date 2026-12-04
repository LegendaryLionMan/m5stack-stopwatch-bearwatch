# Bear Watch verification

| Check | Command or procedure | Requirements |
| --- | --- | --- |
| Market, navigation, settings, setup JSON, and visual replay | `powershell -NoProfile -ExecutionPolicy Bypass -File tools/qa_native.ps1` | BEAR-001–004, BEAR-006 |
| Owner card, Chromium, simulated hotspot and USB | `node tests/companion/browser.mjs` | BEAR-004–005 |
| Firmware builds, including embedded companion | `pio run -e m5stack-stopwatch -e m5stack-stopwatch-qa -e m5stack-stopwatch-live-qa` | BEAR-001–006 |
| Physical QA profile | On the designated QA device, use `python tools/bench_hw.py --port COM3` with the QA firmware, then follow the hands-on checks in [device testing](../docs/TESTING.md) | BEAR-001–004 |
| Physical setup acceptance | Open the companion in Chromium over USB, then from a separate hotspot client. Verify settings and credential redaction, code rejection and reconnect, and normal command framing. | BEAR-004–006 |

[Device testing](../docs/TESTING.md) records prior simulator, USB, QA and live-device results. The 3 December 2026 daily-only evidence at `8a14fab` includes the production Chart startup with two live crypto quotes and all three ESP32 builds. Hands-on button and touch acceptance, the separate hotspot client and direct Chromium USB, vibration, repeated worn wrist raises, and battery runtime still need evidence. Qualified stock and index feed checks remain open. See the [bug report](BUG_REPORT.md) for setup regression details.

## 4 December 2026 migration

Tested the working changes based on `8a14fab` on Windows. The `pio run -e native` simulator build passed. Running `powershell -NoProfile -ExecutionPolicy Bypass -File tools/qa_native.ps1 -SkipBuild` against that build passed the market, setup JSON and simulator checks and all ten deterministic screenshots. `node tests/companion/browser.mjs` passed mocked setup Wi-Fi and Web Serial, including rejected-session recovery and reconnection.

The three ESP32 environments passed `pio run -e m5stack-stopwatch -e m5stack-stopwatch-qa -e m5stack-stopwatch-live-qa`.

| Environment | Static RAM | Application flash |
| --- | ---: | ---: |
| `m5stack-stopwatch` | 61,976 bytes | 2,239,753 bytes |
| `m5stack-stopwatch-qa` | 60,684 bytes | 2,068,277 bytes |
| `m5stack-stopwatch-live-qa` | 62,104 bytes | 2,246,601 bytes |
