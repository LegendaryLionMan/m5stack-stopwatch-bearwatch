#pragma once

#include "market/market.h"

#include <cmath>

namespace bear::device {

inline std::optional<Quote> twelveQuote(const Instrument& asset, double price, Timestamp barOpen,
                                      std::optional<bool> marketOpen, Timestamp receivedAt) {
    if (!std::isfinite(price) || price <= 0 || barOpen <= 0 || barOpen > receivedAt) return {};

    Quote quote;
    quote.price = price;
    // Twelve Data reports the start of the interval. Keep that timestamp
    // stable if the close of an in-progress bar is revised.
    quote.timestamp = barOpen;
    quote.sessionId = marketSessionId(asset, barOpen);
    if (asset.type == AssetType::Crypto) {
        quote.session = SessionState::AlwaysOpen;
    } else if (marketOpen.has_value()) {
        quote.session = *marketOpen ? marketSession(asset, receivedAt) : SessionState::Closed;
    }
    return quote;
}

}  // namespace bear::device
