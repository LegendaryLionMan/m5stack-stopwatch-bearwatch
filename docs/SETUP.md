# Bear Watch setup

[Open the setup companion](../companion/quick-reference.html) on a computer. You can edit its watchlist and try the display controls before connecting a watch. The same companion opens over the watch’s setup Wi-Fi.

## Connect

- **USB.** Connect a USB data cable, open the companion in desktop Chrome or Edge, and choose **Connect over USB**. Select the watch’s serial port. Close any serial monitor using that port.
- **Setup Wi-Fi.** Wake the watch, release the button, and hold the right button for 1.5 seconds to display the hotspot name, Wi-Fi password, local address, and setup code. Join that network, stay connected if the phone or computer reports that the network has no Internet, and open the local address shown on the watch (usually [http://192.168.4.1](http://192.168.4.1)). Enter the setup code displayed on the watch.

The companion loads the saved configuration after either connection. Enter a network name and password to let the watch connect to your Wi-Fi during normal use. If you change the network name, enter the new network’s password unless it is an open network. Enter the Twelve Data and EODHD keys for the corresponding feeds. A blank secret keeps its saved value for the current network or provider. Use its clear checkbox to remove it. The companion shows only whether each secret is saved.

Select **Save to watch**, wait for confirmation, and hold the right button again if setup Wi-Fi is open.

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

Choose **1D**, **1W**, **3M**, or **1Y** as the default chart range. Adjust the gain and loss colors and the optional absolute-change, venue, and sparkline fields. The previews use illustrative prices and update with your settings. On the watch, price and signed daily percentage are always visible when available.

The movement alarm covers a rise or fall of the configured magnitude. The threshold supports 0.1% to 50% and the rolling lookback supports 10 to 60 minutes. Sound is optional. An alarm brings the triggering instrument’s chart forward. Either physical button silences the alarm.

## Watch controls

- Press **left** to switch between Chart and Ticker.
- Press **right** on Chart to cycle instruments.
- Tap a range to switch histories and drag the chart to inspect it.
- Swipe vertically to scroll Ticker and tap a row to open its chart.
- Press either button to wake a dimmed screen.
- Hold **right** for 1.5 seconds to enter or leave setup.

Select **Print reference** in the companion to print only the quick-reference card. The card contains no setup codes or secrets.
