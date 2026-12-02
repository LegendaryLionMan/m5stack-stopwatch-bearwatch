# Market data

The watchlist supports confirmed U.S. listings, the DAX Performance Index, and crypto pairs. The initial reference roster is AAPL (XNGS), IBM (XNYS), BTC/USD and ETH/USD (aggregate), DAX (INDEXDB, DE0008469008), and the Frankfurt listings ABEC (US02079K1079) and AMZ (US0231351067), both XFRA and EUR. Use the companion’s one-time import to confirm and save the intended Google Finance roster. The simulator’s sample prices are synthetic.

## Source decisions

| Route | Evidence | Pilot status |
| --- | --- | --- |
| Twelve Data US and crypto | Public demo returned AAPL and BTC/USD quotes, five-minute samples and 370 daily bars. AAPL was closed during sampling. | Needs display-entitled account and open-market validation |
| Twelve Data DAX | Listed by vendor. Public demo rejected the requested instrument. | Exact index and entitlement unverified |
| Twelve Data XFRA | Venue is listed as end-of-day. Demo rejected both names. | Exact entitled history unverified |
| EODHD `GDAXI.INDX`, `ABEC.F`, `AMZ.F` | F is documented as Frankfurt. `GDAXI.INDX` is a candidate mapping. | Verify exact identity and display rights before enabling |

Sources: [Twelve Data market API](https://twelvedata.com/docs/market-data/quote) · [Twelve Data individual plans](https://twelvedata.com/pricing) · [German exchange coverage](https://twelvedata.com/exchanges?country=Germany) · [EODHD exchange list](https://eodhd.com/list-of-stock-markets) · [STOXX DAX](https://stoxx.com/index/DAX/factsheet/).

## Qualify an account

1. Verify display rights and requested venue, symbol, currency and history for each row. Check all four chart ranges. Confirm DAX index identity and XFRA listings independently of symbol text.
2. Run the probe every five minutes during two overlapping U.S./German sessions and one overnight crypto period. Verify at least 95% of the scheduled open-market samples arrive within five minutes of provider price time. Record each symbol’s sample count, completion rate, quote age, and history depth.
3. Budget the qualified roster plus history and retries with 20% credit headroom. Quote endpoints charge by symbol. At five-minute cadence, one continuous symbol needs about 288 quotes per day and a full regular U.S. session about 78. Basic lists non-display usage and has 800 credits per day.
4. Copy `include/watch_config.h.example` to the ignored `include/watch_config.h`. List qualified symbols in the display and/or real-time allowlists and set the actual account caps. Blank allowlists keep live routes unavailable. Enter API keys through the companion. There is no credential build input.
5. Document test dates, applicable exchange sessions, entitlement, account caps and approval status here before pilot sign-off. Keep EOD/delayed routes display-only.

The watch requests one-minute quote bars with intraday Twelve Data routes and uses the completed candle boundary as price time. Display freshness and eligibility for alarms are separate. Open-market data on screen becomes stale after ten minutes. Alarm evaluation requires age of five minutes or less on receipt. Market closure, offline state, provider errors and time corrections break alarm continuity.

Charts use five-minute bars for 1D, 30-minute bars for 1W, and daily bars for 3M/1Y. Watch timestamps use UTC. Closed equities use their latest verified regular session for 1D. End-of-day feeds show labeled daily history and have no intraday chart or movement alarm.
