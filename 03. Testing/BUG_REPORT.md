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
| BEAR-BUG-002 | Setup accepted a complete JSON object followed by unrelated bytes. | Fixed in request parser, physical transport retest pending |

## BEAR-BUG-001

The Chromium hotspot mock reproduced stale state at `8a14fab`. With the new regression applied to that companion, refresh after a 401 timed out waiting for recovery guidance. The fix drops the rejected session, clears connection diagnostics and credential indicators, and returns focus to the setup-code input. Draft fields remain visible while offline. Connecting loads the newly authorized watch's settings. The regression checks initial code rejection, post-connect 401 and 403 on refresh, save and test paths, and reconnection. Requirement BEAR-005.

## BEAR-BUG-002

With ArduinoJson 7.4.3, the prior parse call reported success for a valid settings object followed by other bytes. The regression checks the proposed parser with nested valid data, trailing JSON whitespace, extra objects, diagnostic text, a NUL, incomplete input, an array, and excess nesting. Both request transports use the same check before dispatch. Requirement BEAR-006.

## Session handoff

Recheck both findings with a C152 and an independent hotspot client, and run a direct Chromium USB session. The local static-analysis report, when present at `docs/BUG-REPORT.md`, contains separate hypotheses for later reproduction.
