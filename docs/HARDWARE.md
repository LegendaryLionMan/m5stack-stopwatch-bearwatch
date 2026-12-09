# M5Stack StopWatch

The ESP32-S3 target uses the ESP32-S3 Box board definition with a 16 MB flash partition layout and QIO/OPI memory configuration. The same Casio bring-up powers the CO5300 panel and touch controller through M5IOE1 before M5Unified initialization. The hardware-reported dimensions drive LVGL. RGB565 flushes use two 48-line buffers allocated in PSRAM with an internal RAM fallback.

The two programmable controls map to M5Unified BtnA (Left) and BtnB (Right). The third button is power. The device dims after 20 seconds and continues sampling the BMI270. The display and CPU return to active levels on wake. The app keeps USB serial available and uses 80 MHz idle and 240 MHz active. Network attempts run on Core 0, separate from the UI loop.

## Flash and diagnostics

```powershell
pio device list
pio run -e m5stack-stopwatch-qa -t upload --upload-port COM3
python tools/bench_hw.py --port COM3
pio run -e m5stack-stopwatch -t upload --upload-port COM3
```

Use the port reported by PlatformIO. The QA build exposes a serial exercise for fixtures, buttons at the app boundary, alarm output scheduling, and rendering timing. Validate the physical controls and IMU on the watch using the checklist in [Testing](TESTING.md). Vibration output uses the hardware driver, so perceived patterns need a worn-watch check.

The separate `m5stack-stopwatch-live-qa` build uses real market feeds and an isolated settings and resume namespace. It accepts test navigation over USB and can save the pixels sent to the panel.

```powershell
python tools/bench_hw.py --port COM3 --screenshot .qa/watch-frame.png
```

The capture shows the rendered frame that the display driver received. Physical brightness and panel appearance still require looking at the watch. Restore the production image after live QA.

The current firmware uses daily-only chart mode. Set the build define BEAR_WATCH_DAILY_ONLY to 0 to restore the other ranges and ticker sparklines. The saved range and sparkline preferences stay available.
