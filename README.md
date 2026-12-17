<div align="center">

<img src="docs/header-banner-trend.png" alt="Bear Watch on the M5Stack StopWatch with the Chart screen">

# BEAR WATCH

**Market moves at a glance · M5Stack StopWatch**

<p>
  <a href="https://github.com/LegendaryLionMan/m5stack-stopwatch-bearwatch/releases/tag/v1.1.1"><img src="https://img.shields.io/badge/release-v1.1.1-f0c53c?style=for-the-badge" alt="Release v1.1.1"></a>
  <a href="https://github.com/LegendaryLionMan/m5stack-stopwatch-bearwatch/actions/workflows/verify.yml"><img src="https://img.shields.io/github/actions/workflow/status/LegendaryLionMan/m5stack-stopwatch-bearwatch/verify.yml?branch=main&label=CI%20verify&style=for-the-badge" alt="CI Verify Status"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-38bdf8?style=for-the-badge" alt="MIT License"></a>
  <img src="https://img.shields.io/badge/hardware-M5Stack%20StopWatch%20(ESP32--S3)-0f1b2e?style=for-the-badge" alt="M5Stack StopWatch ESP32-S3">
  <img src="https://img.shields.io/badge/UI-LVGL%209.6%20%2B%20M5GFX-137f8e?style=for-the-badge" alt="LVGL 9.6 and M5GFX">
  <img src="https://img.shields.io/badge/build-PlatformIO-4ade80?style=for-the-badge" alt="PlatformIO">
</p>

[Latest release](https://github.com/LegendaryLionMan/m5stack-stopwatch-bearwatch/releases/latest) · [Quick Reference and Setup](companion/quick-reference.html) · [Data sources](docs/DATA.md) · [Hardware](docs/HARDWARE.md)

</div>

Bear Watch turns the M5Stack StopWatch into a Wi-Fi dashboard for stocks, the DAX index, and crypto. Its circular display uses fluorescent blue for gains and light red for losses, with a signed change in every palette.

<!-- screen-map:start -->
## Screen Elements Map

<p align="center">
  <img src="04.%20Documentation/screen-elements-map.png" width="100%" alt="Bear Watch · Chart · sample prices with numbered features listed below">
</p>

<details>
<summary>Read the numbered screen guide</summary>

1. **Instrument** — The symbol identifies the selected listing. This example shows Apple.
2. **Daily range** — Max and Min mark the session high and low.
3. **Price history** — Drag across the line to inspect a price at a specific time.
4. **Time axis** — Use the local time labels to place each point in the session.
5. **Chart style** — Tap the chart icon to switch between line and candlestick views.
6. **Latest price** — The most recent quote appears here. A dash means unavailable.
7. **Daily change** — The sign shows the direction of the move since the previous close.
8. **Quote time** — Compare the clock with the As of time to see how fresh the quote is.

Press Left to change views. In Chart, press Right to advance to the next asset. The values shown here are simulator examples.

</details>
<!-- screen-map:end -->

### Watch previews

| Chart | Cursor | Ticker |
| :---: | :---: | :---: |
| <img src="qa_screenshots/01_chart.png" alt="Chart" width="210"> | <img src="qa_screenshots/02_cursor.png" alt="Cursor" width="210"> | <img src="qa_screenshots/03_ticker.png" alt="Ticker" width="210"> |
| **Alert replay** | **Offline** | **Dim display** |
| <img src="qa_screenshots/04_alert_replay.png" alt="Alert replay" width="210"> | <img src="qa_screenshots/05_offline.png" alt="Offline" width="210"> | <img src="qa_screenshots/06_dim.png" alt="Dim display" width="210"> |

The Chart header shows the symbol, price, signed change, and session high and low. The plot spans the width of the circle. Time ticks sit below it, with the local clock and last quote time at the bottom. Ticker shows three instruments with prices and signed changes. Alert Replay marks the two samples that triggered a movement alarm. The [setup guide](companion/quick-reference.html) maps the screen elements in detail.

## Watch Modes at a Glance

| Mode | What you see |
| --- | --- |
| Chart | A line or candlestick chart for one session. EODHD instruments show the latest completed session as one dated OHLC bar. |
| Ticker | A scrollable quote list in your configured order. |
| Alert Replay | The triggering chart with two price markers. Alerts require a fresh quote from an eligible live feed. |
| Standby | Wake with a wrist raise or an optional shake. Choose Always on or Upright only for a dim display in standby. |

## Everyday Controls

| Input | Action |
| --- | --- |
| Left | Toggle Chart and Ticker |
| Right on Chart | Next instrument |
| Hold Right for 1.5 seconds | Open or close setup Wi-Fi |
| Tap the chart-style icon | Switch between line and candlesticks |
| Drag on Chart | Inspect a price and time |
| Swipe up or down / tap in Ticker | Scroll one row / open its Chart |
| Either button during an alarm | Silence and keep the replay visible |

The startup logo stays visible while the watch fetches the opening chart and ticker quotes. Startup waits up to 32 seconds, then shows available data and the connection status.

## Quick Setup (No Coding Required)

1. With Bear Watch installed, open the [Quick Reference and Setup](companion/quick-reference.html) HTML file locally in Chrome or Edge and connect by USB. For phone setup, hold Right and follow the instructions on the watch.
2. Configure station Wi-Fi, watchlist order, colors, local time zone, and wake settings. You can paste a watchlist from Google Finance and confirm each exchange before saving.
3. Enter your own authorized provider credentials. Alpaca IEX covers supported U.S. stocks, and EODHD supplies end-of-day coverage for DAX and supported Frankfurt listings. Crypto routes require a qualified data provider or a personal build with the opt-in Coinbase route. See [Data sources](docs/DATA.md).

## Quick Start for Developers

### Prerequisites

Install [PlatformIO](https://platformio.org/) and MSYS2 UCRT64 SDL2 at `C:\msys64\ucrt64`. Use Windows PowerShell from this checkout.

### Build, Test & Flash

```powershell
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
pio run -e native
.\.pio\build\native\program.exe
python tools/project.py verify --native-only
```

The simulator uses synthetic market data. Use Left/Right arrows and the mouse for watch controls, R to simulate waking, A to preview an alarm, and O to mark the cache offline. P writes a local screenshot.

```powershell
pio run -e m5stack-stopwatch
pio run -e m5stack-stopwatch -t upload --upload-port COM3
```

The QA variant is `m5stack-stopwatch-qa`. Its synthetic feed and serial test commands are for device QA, and its settings are stored separately. Flash `m5stack-stopwatch` for regular use.

## Project workflow

Run `python tools/project.py status` for the current Testing stage. Follow the [requirements](00.%20Requirements/REQUIREMENTS.md), [plan](01.%20Planning/PLAN.md), [module map](02.%20Implementation/MODULES.md), [test matrix](03.%20Testing/TESTING.md), [developer guide](04.%20Documentation/DEVELOPMENT.md), and [release gate](05.%20Go-Live/RELEASE.md).

## Technical Deep Dive (Expandable)

<details>
<summary>Firmware, feeds, and setup transports</summary>

The SDL simulator and ESP32 firmware share the UI and market model. Hardware adapters live in `src/hw`. The build embeds the same HTML used by the desktop setup companion. Longer ranges and ticker sparklines remain available behind the daily-only build switch.

</details>

[Data sources](docs/DATA.md) · [Hardware notes](docs/HARDWARE.md) · [Logo concepts](assets/logo-concepts/README.md)

## Verification & Unfinished On-Device Checks

The [test results](docs/TESTING.md) record simulator, browser, ESP32 build, and C152 checks, including a DAX startup test and closed-session AAPL and IBM checks. The worn-watch tests cover repeatability of wrist raise and shake, standby behavior, and battery endurance. Follow their current status in the [test matrix](03.%20Testing/TESTING.md).

## Versioning & Releases

The current release is **v1.1.1**. Releases use `vMAJOR.MINOR.PATCH` tags. See [GitHub Releases](https://github.com/LegendaryLionMan/m5stack-stopwatch-bearwatch/releases), the [changelog](CHANGELOG.md), and the [publication runbook](docs/RELEASE.md).

## License

MIT. The [license](LICENSE) includes the notice for reused Casio StopWatch platform code.
