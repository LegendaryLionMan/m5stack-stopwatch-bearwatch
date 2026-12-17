# Changelog

## [Unreleased]

- Generate the numbered README and offline card from one dial capture. Check visual drift, printed output and accessible tap targets in CI.
- Pair the trend PNG and WebP with the actual chart and six golden gallery views.

## [v1.1.1] - 2026-12-17

### Changed
- **Boilerplate Upgrade (`v1.7.2` → `v1.7.8`)**: Synced managed tooling, host tests, workflows (`auto-release.yml`, `deps-check.yml`, `pages.yml`, `security-scan.yml`), skills, `WRITING-GUIDE.md`, `VISUAL-GUIDE.md`, `GLOSSARY.md`, and `tools/check_documentation.py` (wired into `.github/workflows/verify.yml`), added tag-SHA binding to `.github/workflows/release.yml`, and synced `05. Go-Live/RELEASE.md`.

### Pull requests
- chore(boilerplate): upgrade to v1.7.8 (#10)

## [v1.1.0] - 2026-12-16

### Changed
- Synced StopWatch boilerplate `v1.7.2`: added blocking release security gate (`tools/security_gate.py`, credentials + `.gitignore` verification, CycloneDX SBOM, SLSA build provenance), opt-in dependency health & update checks (`tools/deps_check.py`, `tools/deps-policy.json`, Dependabot), ESP32-S3 Flash/DRAM budget scorecard (`tools/firmware_budget.py`), `security-and-deps` skill parity, hardened `.gitignore`, and unified `auto-release.yml` on-merge automation.
- Synced boilerplate `v1.7.1` (`04. Documentation/STACK-REFERENCE.md`, `lvgl.io/docs/open` & C152 full-stack docs/skills, `tools/bench_hw.py` `esptool v5` reset handling, `tools/check_owner_card.py` Playwright fallback, and `tools/build_pages_hub.py` + `pages.yml` ESP Web Tools hub).
- Upgrade managed boilerplate tools, host tests, skills, and `.githooks/pre-push` to [`v1.6.0`](https://github.com/LegendaryLionMan/legendarylionman-m5stack-stopwatch-boilerplate/releases/tag/v1.6.0), adopt portable `tools/lvgl_sdl_flags.py` + cross-platform SDL2 `verify.yml` / `tools/qa_native.ps1`, add `.github/workflows/release.yml`, remove duplicate `project-layout.yml`, add README `for-the-badge` shields, and enable GitHub CodeQL + missing `m5stack-stopwatch` topic.

### Pull requests
- ci: deploy Owner Hub to GitHub Pages (#1)
- chore: sync boilerplate v1.4.1 tooling, skills, multi-LLM lock & verify CI (#2)
- chore(boilerplate): upgrade to v1.5.0 (bidirectional online freshness) (#4)
- chore(boilerplate): upgrade to v1.6.0 (fleet hardening, pinned deps & SDL2 CI) (#5)
- chore: sync boilerplate v1.7.1 full-stack docs, esptool v5 bench & ESP Web Tools hub (#6)
- chore(security): sync StopWatch boilerplate v1.7.2 security gate & auto-release (#7)

## [v1.0.1] - 2026-12-09
- Add Always on and Upright only standby display modes, plus optional shake-to-wake.
- Fit the chart to the circular display with an edge-to-edge plot, Max and Min in the header, and the clock beside the quote time. Export circular PNG captures.
- Load the latest completed session as a single end-of-day bar for DAX and the supported Frankfurt listings.
- Preserve unreadable settings before an explicit recovery save, reject malformed USB frames, and reconnect after setup Wi-Fi even when all markets are closed.
- Use fresh screenshot captures and pixel comparisons, and test the embedded setup companion.

- Recover from rejected setup Wi-Fi sessions by clearing device diagnostics and offering reconnection with the current setup code.
- Validate the full JSON request on setup Wi-Fi and USB before dispatching it.

- Run the selected 1D chart and quote-only Ticker in the daily-only build. The longer ranges, range controls, and sparklines remain behind a build switch.

- A larger transparent startup mark stays visible while the watch loads its first chart, quotes, and visible Ticker sparklines.

- Doubling the plot height makes room for local time ticks, high and low prices, and an on-watch line/candlestick toggle. Range taps wake and select, and requested history takes priority.
- The companion saves a manual or browser-detected time zone. Alpaca Basic credentials enable personal U.S. stock display from IEX, and exact DAX and Frankfurt entries can use EODHD daily data.

- The companion opens on a one-page quick reference with the corrected banner, larger Split Signal mark, and maps for Chart, Ticker, and Alert Replay.

- Split Signal artwork and fluorescent blue gains / light red losses on the watch and companion.
- Casio-style setup companion tabs with live device status, recent events and display, vibration, and speaker checks.
- Opt-in keyless Coinbase spot quotes and candles for a private watch build.

- Standalone Bear Watch firmware and SDL simulator with Chart, Ticker, and Alert Replay.
- Wrist-raise standby, configurable price-movement rules, and distinct rise/drop vibration patterns.
- Local Web Serial and setup Wi-Fi with matching previews, Google Finance watchlist import, and saved appearance.
- Qualified per-instrument feed routes and an offline simulator and firmware QA workflow.
