# Bear Watch requirements

## PUB-001 · Optional sharing

After the first public stable release, the owner may prepare one release for five destinations.
Reject unpublished tags, private repositories, mismatched revisions and invalid firmware. Never cross-post automatically.

Bear Watch runs on the 468 × 468 M5Stack StopWatch C152. Its core flow is to open a chart, glance at quotes in Ticker, and inspect the samples behind a movement alert. Use the [owner card](../companion/quick-reference.html) for controls and [data sources](../docs/DATA.md) for qualified venues and feeds.

| ID | Accepted behavior | Verification |
| --- | --- | --- |
| BEAR-001 | Show the selected 1D chart and quote-only Ticker in the default build. Keep text and controls in the C152's inner 95% area, extend the plot to the bezel, and omit the single-range badge. Show the symbol, quote, maximum and minimum, and clock beside quote time. Support instrument selection, sample inspection, and the configured line or candle style. Open the saved view with available data by the startup deadline. | Native fixtures, circular simulator and hardware captures, QA and production startup |
| BEAR-002 | Label unavailable, delayed, stale, and closed market data. Allow movement alerts only for eligible fresh live quotes, and let either physical button silence the alert while keeping the replay available. | Native market fixtures, then qualified live feed and worn-watch checks |
| BEAR-003 | Offer Always on and Upright only standby display modes, wrist raise, and optional shake-to-wake. Keep the motion sensor and price polling available in standby. Maintain usable display, touch, buttons, and distinct rise and drop vibration on the C152. | Motion fixtures, device QA, and hands-on acceptance |
| BEAR-004 | Configure the watch over Web Serial or setup Wi-Fi. Validate watchlist entries and retain venue identity. Show only the saved state of credentials in readbacks. | Browser transports, firmware QA, and direct connection checks |
| BEAR-005 | If an active setup Wi-Fi session rejects the code or is no longer authorized, switch to offline preview, clear diagnostics, disable saving and device controls, and let the owner enter the code again. | Chromium setup Wi-Fi mock and physical hotspot acceptance |
| BEAR-006 | Accept setup requests as one complete JSON object per USB frame or HTTP write. Permit leading and trailing JSON whitespace. Reject incomplete requests, extra JSON values, and other trailing bytes before dispatch. | Native parser regression, firmware builds, and direct USB and hotspot acceptance |
