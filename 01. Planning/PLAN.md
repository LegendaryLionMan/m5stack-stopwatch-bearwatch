# Bear Watch plan

| Requirements | Decision | Evidence to revisit the decision |
| --- | --- | --- |
| BEAR-001 | Default to a 1D chart and quote-only Ticker. Keep longer history, range controls, and sparklines available through the existing build switch. The default reduces device startup and network work. | A measured startup and quota budget for the longer-range build, with a request to restore those features |
| BEAR-001 | Use the inner 95% of the C152 face for chart labels and controls. Let the plot background reach the bezel. Use an icon to toggle chart styles and hide the range badge in the 1D-only build. Export circular screenshots with transparent corners. | Inspect the simulator and device captures at 468 × 468 |
| BEAR-002 | Keep providers opt-in by qualified listing and preserve freshness and session gates on alerts. Use the existing live crypto route for the first device check. | Verified display rights, timestamps, and coverage for any proposed stock or index feed |
| BEAR-003 | Use the C152 display and input adapters and keep the BMI270 available in dim standby. | Device results for physical controls, worn motion, vibration, or unplugged runtime |
| BEAR-003 | Provide Always on and Upright only standby profiles. Keep the legacy dim display as the default and enable Upright only on the owner's watch. In Upright only, use sustained gravity readings with separate entry and exit thresholds. Shake-to-wake is independent and enabled on the owner's watch. | Check both profiles, the blank-to-bright wake path, accidental wakes, and unplugged runtime |
| BEAR-004–006 | Build the setup hotspot page from the owner-card HTML and keep Web Serial and HTTP on the same settings path. Recover explicitly from HTTP 401 and 403. Check complete JSON on setup requests using the existing protocol and nesting limit. | Direct Chromium and hotspot checks documented in [Testing](../03.%20Testing/TESTING.md) |

The next milestone is direct acceptance on the C152. Run the [physical checks](../03.%20Testing/TESTING.md), qualify pending provider routes, then review the [release gate](../05.%20Go-Live/RELEASE.md) with the owner.

## PUB-001 · One release at a time

Use explicit manual preparation to keep public submissions independent from routine releases.
Revisit persistent activation only if the owner requests it. Preserve the separate hardware and publication decisions.
