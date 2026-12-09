# Market data

The watchlist supports confirmed U.S. listings, the DAX Performance Index, and crypto pairs. The initial reference roster is AAPL (XNGS), IBM (XNYS), BTC/USD and ETH/USD (aggregate), DAX (INDEXDB, DE0008469008), and the Frankfurt listings ABEC (US02079K1079) and AMZ (US0231351067), both XFRA and EUR. Use the companion’s one-time import to confirm and save the intended Google Finance roster. The simulator’s sample prices are synthetic.

## Source decisions

| Route | Evidence | Pilot status |
| --- | --- | --- |
| Coinbase Exchange spot BTC-USD and ETH-USD | Public HTTPS ticker returned trades less than three seconds old on 2 December 2026. Both products returned 288 five-minute, 168 hourly, 93 daily and 366 daily candles for the four chart ranges. | Keyless private display on an opted-in device. Movement alarms remain disabled for this feed. |
| Twelve Data US and crypto | Public demo returned AAPL and BTC/USD quotes, five-minute samples and 370 daily bars. AAPL was closed during sampling. | Needs display-entitled account and open-market validation |
| Twelve Data DAX | Listed by vendor. Public demo rejected the requested instrument. | Exact index and entitlement unverified |
| Twelve Data XFRA | Venue is listed as end-of-day. Demo rejected both names. | Exact entitled history unverified |
| EODHD `GDAXI.INDX`, `ABEC.F`, `AMZ.F` | F is documented as Frankfurt. `GDAXI.INDX` is a candidate mapping. | Verify exact identity and display rights before enabling |

[Twelve Data market API](https://twelvedata.com/docs/market-data/quote) · [Twelve Data individual plans](https://twelvedata.com/pricing) · [German exchange coverage](https://twelvedata.com/exchanges?country=Germany) · [EODHD exchange list](https://eodhd.com/list-of-stock-markets) · [STOXX DAX](https://stoxx.com/index/DAX/factsheet/).

Set `#define BEAR_COINBASE_PERSONAL 1` in the ignored `include/watch_config.h` to enable BTC/USD and ETH/USD on a personal build. The route is disabled by default. Coinbase limits how its data and derived charts may be used and distributed. Keep this feed in the device owner's private build. The watch labels prices and chart data as **Coinbase spot** when it uses this route. A qualified, configured Twelve Data route takes precedence. [Coinbase market data terms](https://www.coinbase.com/legal/market_data).

Coinbase quotes use the exchange's last-trade UTC timestamp and the watch's five-minute polling cadence. Charts use completed five-minute bars for 1D, hourly bars for 1W and daily bars for 3M/1Y. The selected 1D chart can refresh every five minutes. 1W is cached for two hours and the daily ranges for the UTC day. The 1Y chart uses two requests within the exchange's 300-candle maximum. Coinbase's public REST limit is 10 requests per second per IP with bursts up to 15. [Coinbase ticker](https://docs.cdp.coinbase.com/api-reference/exchange-api/rest-api/products/get-product-ticker) · [Coinbase candles](https://docs.cdp.coinbase.com/api-reference/exchange-api/rest-api/products/get-product-candles) · [Coinbase REST limits](https://docs.cdp.coinbase.com/exchange/rest-api/rate-limits).

The U.S., DAX and Frankfurt rows require their own qualified data sources. The IEX public API was retired and free Alpaca data requires credentials and covers the IEX venue. Deutsche Börse's real-time Cloud Stream requires an API key. [IEX exchange data](https://www.iex.io/products/equities/market-data-connectivity) · [Alpaca market data](https://docs.alpaca.markets/us/docs/about-market-data-api) · [Deutsche Börse Cloud Stream](https://www.mds.deutsche-boerse.com/resource/blob/3404652/814ff1f6bba9566b098a4754a7ccebd9/data/Cloud%20Stream%20User%20Manual_V4_3.pdf).

## Free-only shortlist

| Market | Free option | Trade-off |
| --- | --- | --- |
| BTC/USD and ETH/USD | Coinbase Exchange public REST | Keyless personal display with the watch label **Coinbase spot**. |
| U.S. stocks | Alpaca Basic with a free account | Live trades come from IEX. Consolidated U.S. history is available after a delay, so the latest price can differ from Google Finance. Bear Watch uses the IEX snapshot and bars routes when both keys are configured. The feed is display-only. |
| DAX and Frankfurt listings | EODHD Free | 20 API calls per day and up to one year of daily closes. Test exact DAX `GDAXI.INDX`, Alphabet `ABEC.F`, and Amazon `AMZ.F` with a free key. The existing EOD adapter keeps these feeds display-only. |

Google Finance’s Sheets function can lag by up to 20 minutes and historical results cannot be read through the Sheets API. It serves as a watchlist import reference. Deutsche Börse publishes official 15-minute-delayed Frankfurt trade files, which are broad venue files with short retention. STOXX publishes DAX closing history, with separate terms for automated access.

[Google Finance function](https://support.google.com/docs/answer/3093281?hl=en) · [Alpaca Basic market data](https://docs.alpaca.markets/us/docs/market-data-faq) · [EODHD free plan](https://eodhd.com/help/plans) · [EODHD personal display](https://eodhd.com/help/personal-use) · [Deutsche Börse delayed files](https://www.mds.deutsche-boerse.com/mds-en/real-time-data/Delayed-data) · [STOXX terms](https://stoxx.com/legal/stoxx-conditions-of-use/)

A personal EODHD key uses up to 16 requests per UTC day per boot, leaving headroom under the free plan’s 20-call allowance. End-of-day history refreshes at the UTC date boundary. Alpaca IEX is a single-exchange feed. Prices and daily changes can differ from consolidated quotes, and coverage for less active instruments can be sparse.

On 4 December 2026 the free EODHD account returned daily market data for `GDAXI.INDX`, `ABEC.F`, and `AMZ.F` from the PC. On 9 December the C152 opened DAX with the latest EODHD session bar ready at startup. On the same date it loaded Alpaca IEX quotes and 1D charts for `AAPL` and `IBM` during the U.S. market closure and showed the prior regular session. [Device test results](TESTING.md#9-december-2026-bug-fix-retest)

## Qualify an account

1. Verify display rights and requested venue, symbol, currency and history for each row. Check all four chart ranges. Confirm DAX index identity and XFRA listings independently of symbol text.
2. Run the probe every five minutes during two overlapping U.S./German sessions and one overnight crypto period. Verify at least 95% of the scheduled open-market samples arrive within five minutes of provider price time. Record each symbol’s sample count, completion rate, quote age, and history depth.
3. Budget the qualified roster plus history and retries with 20% credit headroom. Quote endpoints charge by symbol. At five-minute cadence, one continuous symbol needs about 288 quotes per day and a full regular U.S. session about 78. Basic lists non-display usage and has 800 credits per day.
4. Copy `include/watch_config.h.example` to the ignored `include/watch_config.h`. List qualified symbols in the display and/or real-time allowlists and set the actual account caps. Blank Twelve Data allowlists leave that route disabled. The EODHD default allowlist is limited to DAX, ABEC and AMZ and can be overridden. Enter API keys through the companion. There is no credential build input.
5. Document test dates, applicable exchange sessions, entitlement, account caps and approval status here before pilot sign-off. Keep EOD/delayed routes display-only.

The watch requests one-minute quote bars with intraday Twelve Data routes. It uses the provider's opening timestamp for age and market-session checks, and rejects timestamps in the future. Display freshness and eligibility for alarms are separate. Open-market data on screen becomes stale after ten minutes. Alarm evaluation requires age of five minutes or less on receipt. Market closure, offline state, provider errors and time corrections break alarm continuity.

Twelve Data charts use five-minute bars for 1D, 30-minute bars for 1W, and daily bars for 3M/1Y. Provider timestamps, freshness checks and alarms use UTC. The watch formats the clock and chart labels in the configured time zone. Closed equities use their latest verified regular session for 1D. End-of-day feeds show labeled daily history and have no intraday chart or movement alarm.

The daily-only build requests intraday history for one session on supported feeds. Coinbase and intraday Twelve Data can fetch a previous close for signed daily changes. With EODHD, DAX and the supported Frankfurt listings use the latest completed session's open, high, low and close. The watch shows a single dated End of day bar. The same request supplies the previous close for the signed change.
