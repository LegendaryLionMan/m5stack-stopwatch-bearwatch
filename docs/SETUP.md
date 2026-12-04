# Bear Watch setup

From a local checkout, [open the companion](../companion/quick-reference.html) in Chrome or Edge. In **Configure Watch**, you can edit the watchlist and try the display controls before connecting a watch. The same companion opens over the watch’s setup Wi-Fi.

## Connect

- **USB.** Connect a USB data cable, open the companion in desktop Chrome or Edge, and choose **Connect over USB**. Select the watch’s serial port. Close any serial monitor using that port.
- **Setup Wi-Fi.** Wake the watch, release the button, and hold the right button for 1.5 seconds to display the hotspot name, Wi-Fi password, local address, and setup code. Join that network, stay connected if the phone or computer reports that the network has no Internet, and open the local address shown on the watch (usually [http://192.168.4.1](http://192.168.4.1)). Enter the setup code displayed on the watch.

The companion loads the saved configuration after either connection. If setup Wi-Fi rejects the current session, the companion returns to offline preview and disables saving. Enter the code currently shown on the watch to reconnect and load its settings again.

Enter a network name and password to let the watch connect to your Wi-Fi during normal use. If you change the network name, enter the new network's password unless it is an open network. Enter the Twelve Data and EODHD keys for the corresponding feeds. A blank secret keeps its saved value for the current network or provider. Use its clear checkbox to remove it. The companion shows only whether each secret is saved.

Select **Save to watch**, wait for confirmation, and hold the right button again if setup Wi-Fi is open.

## Live status and device tests

Connect by USB or setup Wi-Fi and open **Live Status & Logs**. **Refresh status and logs** updates the watch mode, market connection, quote feed and timestamps when available, battery, motion sensor, uptime, and free heap. When connected over setup Wi-Fi, the watch pauses its ordinary market connection. Use USB in watch mode to observe the live feed.

**Test display** shows red, green, blue, and white bars for three seconds. **Test vibration** runs a brief pulse, and **Test speaker** plays a short tone. Watch, feel, or listen for the result. Acknowledgement in the companion confirms that the watch started the test. The **Recent device events** list keeps up to 16 events from this boot, timed from startup. It uses fixed event names and omits network names, setup codes, passwords, provider keys, and prices.

## Import and arrange the watchlist

Paste Google Finance quote links or entries in the form **SYMBOL:EXCHANGE**, separated by line breaks, spaces, or commas. Select **Review entries**, confirm the exact exchange for any bare symbols, and select **Apply reviewed entries**. Confirmed entries keep their paste order. The first appearance of each symbol and venue wins, and the watch accepts up to 12 entries. Unsupported or unconfirmed entries are listed in the review and skipped. Use the arrows to reorder entries or the × button to remove one. To start from the paste instead of appending, select **Replace watchlist on import**.

| Instrument | Accepted example | Stored listing |
| --- | --- | --- |
| Apple | AAPL:NASDAQ | AAPL:XNGS |
| IBM | IBM:NYSE | IBM:XNYS |
| Bitcoin / USD | BTC/USD:AGG | BTC/USD:AGG |
| Ether / USD | ETH/USD:AGG | ETH/USD:AGG |
| DAX index | DAX:INDEXDB | DAX:INDEXDB |
| Alphabet Class C in Frankfurt | ABEC:FRA | ABEC:XFRA |
| Amazon in Frankfurt | AMZ:FRA | AMZ:XFRA |

The importer recognizes the US venue codes XNAS, XNGS, XNYS, XASE, BATS and ARCX in addition to the listings above. Ticker keys retain their venue. Quote coverage depends on the data provider and account plan.

## Display and alarm

Choose **1D**, **1W**, **3M**, or **1Y** as the default chart range. The default **Split Signal** palette uses fluorescent blue for gains and light red for losses. Choose **Alternate** or **Custom** to change the palette. Use the display controls to show absolute change, venue, and sparklines. The previews use illustrative prices and update with your settings. On the watch, price and signed daily percentage are always visible when available.

The movement alarm covers a rise or fall of the configured magnitude. The threshold supports 0.1% to 50% and the rolling lookback supports 10 to 60 minutes. Sound is optional. An alarm brings the triggering instrument’s chart forward. Either physical button silences the alarm.

## Watch controls

- Press **left** to switch between Chart and Ticker.
- Press **right** on Chart to cycle instruments.
- Tap a range to switch histories and drag the chart to inspect it.
- Swipe vertically to scroll Ticker and tap a row to open its chart.
- Press either button to wake a dimmed screen.
- Hold **right** for 1.5 seconds to enter or leave setup.

The companion opens on **Quick Reference Card**. The numbered Chart, Ticker, and Alert Replay images explain each screen element. Select **Print reference** for the one-page A4 guide, or choose **Configure Watch** to connect.

### Startup and initial data

The startup logo stays visible for at least 2.2 seconds while the watch fetches its opening chart and configured quotes. In the current daily-only build, Ticker shows quotes and skips the extra sparkline requests. With no feed configured, the face opens after the minimum. Failed or slow feeds leave a status on the face, and the splash ends after at most 32 seconds. The 20-second dim timer starts when the face opens.

### Chart and local time

Tap **Line** or **Candles** above the chart to switch styles, or set the style in the companion. The current build shows a single 1D chart with local time ticks and high and low prices. It preserves earlier saved range and sparkline preferences for when those controls return. Candles show the open, high, low, and close for each visible interval, with nearby bars combined when the screen is dense.

Select a time zone under **Configure Watch** or use the browser’s time zone when saving over USB or setup Wi-Fi. The watch stores the selected zone and applies its daylight-saving rules offline. Automatic setup reads the phone or computer’s system zone and leaves unsupported zones for manual selection. The watch uses UTC internally for quote age and alarms.

For U.S. stock quotes, save both market-data credentials from an [Alpaca Basic paper account](https://docs.alpaca.markets/us/docs/paper-trading). The watch uses IEX prices. For DAX and the supported Frankfurt entries, an EODHD key supplies daily closes and charts. See [Data](DATA.md) for feed coverage and limits.
