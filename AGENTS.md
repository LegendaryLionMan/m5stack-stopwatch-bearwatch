# Bear Watch development guide

Use [stopwatch-project-publisher](.agents/skills/stopwatch-project-publisher/SKILL.md) only for explicit post-release sharing requests.
Follow the [publication guide](04.%20Documentation/PUBLICATION.md). Never activate sharing from a merge, tag or release event.
Keep drafts local unless the owner requests a public artifact. Obtain separate approval for external submissions.

- Keep the ESP32 and SDL entry points on the same market, application, and UI code. Put platform-specific code under `src/hw/`.
- Preserve Casio’s StopWatch panel power sequence and display dimensions from M5Unified. Keep QIO/OPI configuration, RGB565 partial buffers, and the 80 MHz active polling floor. Keep the BMI270 running in dim standby.
- Run station Wi-Fi and TLS outside the LVGL loop. Preserve verified timestamps, quote-age thresholds, and the rule that delayed, stale, closed, or offline quotes cannot trigger movement alerts.
- Treat the companion HTML as the source for both the desktop page and the embedded hotspot page. Keep both setup transports on the shared settings parser. Mask credentials on reads and keep keys out of Git and diagnostics.
- Run offline tests and inspect regenerated screenshots at 1:1 before changing references. Run the QA and production ESP32 builds. Record device measurements and any outstanding acceptance checks in `docs/TESTING.md`.
- Update the README, companion card, and affected documentation with behavior and control changes. Keep publication and the 1.0.0 tag on hold until the owner approves them.

## Project workflow

Start with `python tools/project.py status` and `python tools/project.py doctor` — both automatically check online `origin/main` freshness, upstream boilerplate releases, and GitHub `in-work` locks (`git config --local core.hooksPath .githooks` also blocks pushes behind online `origin/main`). Pull/rebase first if behind `origin/main`, use the [stopwatch-project skill](.agents/skills/stopwatch-project/SKILL.md), and rely on the [requirements](00.%20Requirements/REQUIREMENTS.md) and [test matrix](03.%20Testing/TESTING.md) for decisions and evidence. Keep [BUG_REPORT.md](03.%20Testing/BUG_REPORT.md) current during debug sessions.

## Boilerplate Documentation & Release Gates

- Follow [`04. Documentation/WRITING-GUIDE.md`](04.%20Documentation/WRITING-GUIDE.md), [`VISUAL-GUIDE.md`](04.%20Documentation/VISUAL-GUIDE.md), and [`GLOSSARY.md`](04.%20Documentation/GLOSSARY.md); run `python tools/check_documentation.py` (blocking) and `--advisory` before commits.
- Describe PR changes under `## [Unreleased]` in `CHANGELOG.md`; never manually bump versions or push tags in PRs (`auto-release.yml` publishes on merge and `verify.yml` enforces `auto_release.py guard`).
