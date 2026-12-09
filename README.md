<div align="center">

<img src="docs/header-banner-trend.png" alt="Bear Watch on the M5Stack StopWatch with the Chart screen">

# BEAR WATCH

**Market moves at a glance · M5Stack StopWatch**

<img src="tests/golden/02-chart.png" alt="Chart" width="220"> <img src="tests/golden/04-ticker.png" alt="Ticker" width="220"> <img src="tests/golden/07-alert-replay.png" alt="Alert Replay" width="220">

[Quick Reference and Setup](companion/quick-reference.html) · [Data sources](docs/DATA.md) · [Hardware](docs/HARDWARE.md) · [Verification](docs/TESTING.md) · [Logo concepts](assets/logo-concepts/README.md)

</div>

Bear Watch is a standalone ESP32 watch app with Chart, Ticker, and a wrist-raise glance. Alert Replay highlights the two price samples behind a movement alert. The simulator uses synthetic market data. Live mode uses the device’s own Wi-Fi and explicitly qualified provider routes.

| Input | Action |
| --- | --- |
| Left | Toggle Chart and Ticker |
| Right on Chart | Next instrument, keeping the selected range |
| Hold Right for 1.5 seconds | Open or close setup Wi-Fi |
| Drag on Chart | Inspect a price and time |
| Swipe up or down / tap in Ticker | Scroll one row / open its Chart |
| Either button during an alarm | Silence and keep the replay visible |

The startup logo stays up while the watch fetches the opening chart and configured ticker quotes. Chart shows one day with a full-width plot, session maximum and minimum, and the local clock beside the last quote time. Tap the chart-style icon to switch between line and candlesticks. Ticker shows quote-only rows. Longer ranges and ticker sparklines are available with the daily-only build switch disabled. Startup waits up to 32 seconds, then shows whatever data is available with its connection status.

## Run the simulator

Install [PlatformIO](https://platformio.org/) and MSYS2 UCRT64 SDL2 at `C:\msys64\ucrt64`. Use Windows PowerShell from this checkout.

```powershell
$env:Path = "C:\msys64\ucrt64\bin;" + $env:Path
pio run -e native
.\.pio\build\native\program.exe
powershell -NoProfile -ExecutionPolicy Bypass -File tools\qa_native.ps1
```

Use Left/Right arrow keys, numbers 1–4 for ranges, the mouse for taps and drags, R to simulate waking, A to preview an alarm, and O to mark the cache offline. P writes an ignored local screenshot.

## Build for StopWatch

```powershell
pio run -e m5stack-stopwatch
pio run -e m5stack-stopwatch -t upload --upload-port COM3
```

The QA variant is `m5stack-stopwatch-qa`. Its synthetic feed and serial test commands are for device QA, and its settings are stored separately. Flash `m5stack-stopwatch` for regular use.

Open [Quick Reference and Setup](companion/quick-reference.html) in Chrome or Edge for Web Serial setup, or hold Right and follow the watch’s setup Wi-Fi instructions. Venue mapping, account qualification and quota budgeting are documented in [Data sources](docs/DATA.md).

## Project and release

The UI and market model are shared by the SDL and ESP32 entry points. `src/hw` holds the hardware adapters. The setup page is embedded from its canonical HTML during the device build. Casio StopWatch platform code was reused under its MIT license.

The project is in Testing. The lifecycle documents cover [requirements](00.%20Requirements/REQUIREMENTS.md), [planning](01.%20Planning/PLAN.md), [implementation](02.%20Implementation/MODULES.md), [verification](03.%20Testing/TESTING.md), [development](04.%20Documentation/DEVELOPMENT.md), and the [release gate](05.%20Go-Live/RELEASE.md). The [device evidence](docs/TESTING.md) and [1.0.0 publication runbook](docs/RELEASE.md) detail the delivery checks.
