"""Read-only Twelve Data quote/history qualification with sanitized output."""

import argparse
from datetime import datetime, timezone
import json
import os
import time
from urllib.error import HTTPError, URLError
from urllib.parse import urlencode
from urllib.request import urlopen

TARGETS = (
    ("AAPL", {"symbol": "AAPL", "mic_code": "XNGS"}),
    ("IBM", {"symbol": "IBM", "mic_code": "XNYS"}),
    ("BTC/USD", {"symbol": "BTC/USD"}),
    ("ETH/USD", {"symbol": "ETH/USD"}),
    ("DAX Performance Index", {"isin": "DE0008469008"}),
    ("ABEC XFRA", {"symbol": "ABEC", "mic_code": "XFRA"}),
    ("AMZ XFRA", {"symbol": "AMZ", "mic_code": "XFRA"}),
)
RANGES = (("1D", "5min", 289), ("1W", "30min", 337), ("3M", "1day", 95), ("1Y", "1day", 370))


def fetch(endpoint, parameters, key):
    start = time.monotonic()
    try:
        url = "https://api.twelvedata.com/" + endpoint + "?" + urlencode(parameters | {"apikey": key})
        with urlopen(url, timeout=10) as response:
            body = json.load(response)
            status = body.get("code", response.status)
    except HTTPError as error:
        status, body = error.code, {}
    except (URLError, OSError, ValueError):
        status, body = "network_or_json_error", {}
    return status, body, round((time.monotonic() - start) * 1000)


def execute(key, include_history, labels):
    for label, identity in TARGETS:
        if labels and label not in labels:
            continue
        status, response, ms = fetch("quote", identity | {"interval": "1min", "timezone": "UTC"}, key)
        now = datetime.now(timezone.utc)
        timestamp = response.get("timestamp")
        age = round(now.timestamp() - (timestamp + 60)) if isinstance(timestamp, (int, float)) else None
        print(json.dumps({"asset": label, "receivedUtc": now.isoformat(), "status": status,
                          "httpMs": ms, "priceAgeSeconds": age, "symbol": response.get("symbol"),
                          "venue": response.get("mic_code"), "currency": response.get("currency"),
                          "open": response.get("is_market_open")}), flush=True)
        if status != 200 or not include_history:
            continue
        for name, interval, size in RANGES:
            status, response, ms = fetch("time_series", identity | {
                "interval": interval, "outputsize": size, "timezone": "UTC"
            }, key)
            candles = response.get("values", [])
            print(json.dumps({"asset": label, "range": name, "status": status, "httpMs": ms,
                              "count": len(candles), "latest": candles[0].get("datetime") if candles else None,
                              "oldest": candles[-1].get("datetime") if candles else None}), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--demo", action="store_true")
    parser.add_argument("--history", action="store_true")
    parser.add_argument("--asset", action="append", choices=[name for name, _ in TARGETS])
    options = parser.parse_args()
    key = "demo" if options.demo else (os.getenv("TWELVE_DATA_API_KEY") or os.getenv("TWELVEDATA_API_KEY"))
    if not key:
        raise SystemExit("Set TWELVE_DATA_API_KEY locally or use --demo")
    execute(key, options.history, options.asset)


if __name__ == "__main__":
    main()
