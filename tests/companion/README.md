# Companion browser test

Run from the repository root with Node.js 22.4 or later and an installed Chromium browser.

```sh
node tests/companion/browser.mjs
```

The runner looks for Chrome, Chromium, or Edge in standard installation paths and on PATH. Set the BEAR_WATCH_CHROME environment variable to the browser’s executable if it lives elsewhere. No npm install is required.

The test opens the actual companion in a temporary headless browser. It uses a local setup Wi-Fi API stub and a Web Serial mock, checks the mobile layout and both previews, and renders the quick reference as a PDF in memory. It covers venue confirmation, import order, exact listings, redacted configuration reads, configuration writes, status and log rendering, and device-test commands over each transport. Verify the real USB and setup Wi-Fi connections, display colors, vibration, and speaker tone on a physical watch.
