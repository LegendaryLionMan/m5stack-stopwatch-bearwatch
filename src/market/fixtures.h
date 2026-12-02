#pragma once

#include "market.h"

namespace bear::fixtures {

Quote quote(AssetId id, Timestamp now);
CandleSeries history(AssetId id, HistoryRange range, Timestamp now);

}  // namespace bear::fixtures
