# Bear Watch modules

| Module | Responsibility | Requirements |
| --- | --- | --- |
| [`src/market`](../src/market) | Portable instruments, session classification, quote freshness, history, market fixtures, and movement rules | BEAR-001–002 |
| [`src/app`](../src/app) | Watch state and controls, display time, chart mode, appearance, and settings encoding and validation shared across device and simulator | BEAR-001–004 |
| [`src/ui`](../src/ui) | Shared LVGL display for startup, Chart, Ticker, dim standby, and Alert Replay | BEAR-001–003 |
| [`src/hw`](../src/hw) | C152 display and feedback, live provider requests, setup transports, preferences, and device QA hooks | BEAR-001–006 |
| [`companion/quick-reference.html`](../companion/quick-reference.html) | Printable owner card and configuration companion, including previews, watchlist import, and device diagnostics. The ESP32 build embeds this same source. | BEAR-004–005 |
| [`tests`](../tests) and [`tools`](../tools) | Native fixtures and screenshot replay, Chromium setup mocks, firmware embedding, and physical benchmarks | BEAR-001–006 |

The ESP32 and SDL entry points share `src/market`, `src/app`, and `src/ui`. Run station Wi-Fi and TLS outside LVGL. Keep provider credentials and local configuration out of fixtures and logs.
