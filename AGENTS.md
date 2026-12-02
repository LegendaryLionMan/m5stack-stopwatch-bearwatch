# Bear Watch development guide

- Keep the ESP32 and SDL entry points on the same market, application, and UI code. Put platform-specific code under `src/hw/`.
- Preserve Casio’s StopWatch panel power sequence and display dimensions from M5Unified. Keep QIO/OPI configuration, RGB565 partial buffers, and the 80 MHz active polling floor. Keep the BMI270 running in dim standby.
- Run station Wi-Fi and TLS outside the LVGL loop. Preserve verified timestamps, quote-age thresholds, and the rule that delayed, stale, closed, or offline quotes cannot trigger movement alerts.
- Treat the companion HTML as the source for both the desktop page and the embedded hotspot page. Keep both setup transports on the shared settings parser. Mask credentials on reads and keep keys out of Git and diagnostics.
- Run offline tests and inspect regenerated screenshots at 1:1 before changing references. Run the QA and production ESP32 builds. Record device measurements and any outstanding acceptance checks in `docs/TESTING.md`.
- Update the README, companion card, and affected documentation with behavior and control changes. Keep publication and the 1.0.0 tag on hold until the owner approves them.
