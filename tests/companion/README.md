# Companion browser test

Run from the repository root with Node.js 22.4 or later and an installed Chromium browser.

```sh
node tests/companion/browser.mjs
```

The runner looks for Chrome, Chromium, or Edge in standard installation paths and on PATH. Set the BEAR_WATCH_CHROME environment variable to the browser’s executable if it lives elsewhere. No npm install is required.

The runner opens the actual companion in a temporary headless browser. It checks the default Quick Reference tab, banner and screen images, numbered callouts, mobile layout, both previews, and single-page A4 printing. It also checks import order, venue confirmation, redacted settings reads, configuration writes, status and log rendering, and device-test requests through a local setup Wi-Fi stub and a Web Serial mock. The setup Wi-Fi checks cover 401 and 403 rejection after connecting, clearing diagnostics and controls, and reconnecting with a new code.

After an ESP32 build, set `BEAR_WATCH_EMBEDDED_HEADER` to the generated `bear_companion_html.h` and run the same command. The hotspot test serves the embedded HTML and checks that the guide loads when the server offers no separate image files.
