# Bear Watch bug report

## Recording a debug session

Reuse an existing ID when you revisit a case. For a new issue, assign the next `BEAR-BUG-###` ID and add it to the index. Update the case and handoff together. Use **Fixed, retest pending** when a change is ready but the relevant acceptance check remains open.

<details>
<summary>Case fields</summary>

- **Revision and setup** — Date, commit, build target, and relevant host or device conditions.
- **Reproduction** — Steps, expected behavior, and observed result.
- **Evidence and diagnosis** — Separate reported behavior, source inspection, host tests, and on-device observations.
- **Fix and retest** — Changed revision, check and result, or the exact next check. Keep credentials and raw device output out of Git.

</details>

## Findings

| ID | Finding | Disposition |
| --- | --- | --- |
| BEAR-BUG-001 | Setup Wi-Fi retained stale diagnostics and write controls after the watch rejected an active session. | Fixed in companion, physical hotspot retest pending |
| BEAR-BUG-002 | Setup accepted trailing bytes and discarded carriage returns within USB requests. | Parser and C152 USB tests passed. Physical hotspot retest pending |
| BEAR-BUG-003 | Twelve Data assigned a future timestamp to a current minute bar and lost daily changes in 1D mode. | Fixed, live Twelve Data retest pending |
| BEAR-BUG-004 | Invalid saved settings could silently fall back to defaults and be overwritten. | Host storage and hardware normal-save tests passed. Physical fault injection pending |
| BEAR-BUG-005 | Screenshot QA could reuse old captures and compare PNG encoding. | Fixed in host test |
| BEAR-BUG-006 | A corrected price with the same timestamp skipped movement evaluation. | Fixed, offline market regression passed |
| BEAR-BUG-007 | Companion errors and daily-only controls disagreed with the device and setup guide. | Fixed in companion and guide |
| BEAR-BUG-008 | A USB receive burst could consume the next valid command after an oversized frame. | Fixed and retested on C152 |
| BEAR-BUG-009 | A watchlist with cached closed-market quotes could remain offline after setup Wi-Fi closed. | Fixed and retested on C152 with Alpaca |

## BEAR-BUG-001

The Chromium hotspot mock reproduced stale state at `8a14fab`. With the new regression applied to that companion, refresh after a 401 timed out waiting for recovery guidance. The fix drops the rejected session, clears connection diagnostics and credential indicators, and returns focus to the setup-code input. Draft fields remain visible while offline. Connecting loads the newly authorized watch's settings. The regression checks initial code rejection, post-connect 401 and 403 on refresh, save and test paths, and reconnection. Requirement BEAR-005.

## BEAR-BUG-002

With ArduinoJson 7.4.3, the prior parse call reported success for a valid settings object followed by other bytes. The regression checks the proposed parser with nested valid data, trailing JSON whitespace, extra objects, diagnostic text, a NUL, incomplete input, an array, and excess nesting. Both request transports use the same check before dispatch. Requirement BEAR-006.

The 9 December C152 retest rejected an unescaped carriage return in a string while accepting CRLF and fragmented valid USB commands. The native parser also rejects raw control characters in JSON strings and accepts their escaped forms.

## BEAR-BUG-003 through BEAR-BUG-007

Reviewed the local static analysis against `a13b7f2`. Twelve Data now uses the provider's bar opening timestamp and requests the previous daily close within its budget. The market fixture covers closed quotes and corrected prices. The settings reader logs a restore failure and preserves unreadable data before allowing replacement. Screenshot comparison uses fresh captures and decoded pixels. The companion displays specific errors and startup diagnostics and explains how browser time zone detection and the 1D controls work. Requirements BEAR-001, BEAR-002 and BEAR-004.

On 9 December, the shared settings-storage code passed host tests for missing or valid records, malformed and unsupported records, a failed backup, a failed replacement after a successful backup, and retry after restart. A chart-style change cannot replace a record awaiting recovery. The C152 QA build saved and restored ordinary settings and masked every credential in readback. The screenshot gate passed with both capture folders preseeded with stale images and left the references intact.

## BEAR-BUG-008

With the previous 2,048-byte USB receive ring, a 4.1 KB setup frame followed by a valid fragmented command dropped the first valid response on the C152. Paced input passed. With an 8,192-byte ring, the hardware bench rejected the oversized frame and answered both following commands without retries. Requirement BEAR-006.

## BEAR-BUG-009

Before the U.S. session opened, the live QA watch cached AAPL and IBM through Alpaca. Opening setup Wi-Fi suspended the station link. After closing setup, the watch returned to watch mode but remained offline throughout a 48-second observation. Both quotes and the selected chart were still cached, so the scheduler had no provider request to launch. The fix allows a scheduled Wi-Fi-only attempt when the watch needs to reconnect. After reflashing, the same case recovered in 1.77 seconds, preserved both quote timestamps, and recorded no quote or history requests. Requirements BEAR-001 and BEAR-002.

## Session handoff

Recheck setup recovery with a C152, a separate hotspot client and direct Chromium USB. Run live Twelve Data and stored-settings corruption checks when their prerequisites are available. Several findings in `docs/BUG-REPORT.md` remain open, including synchronous hotspot request handling and probe parity. References to the panel layout describe the supported C152 geometry.
