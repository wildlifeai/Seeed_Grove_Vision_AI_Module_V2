# Error recovery: AI processor hung awake, console dead

#### File: `README.md`
#### Path: `_Documentation/development reports/2026-12-02_errorRecovery/README.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 2 December 2026

## Status

**Open.** A camera hung: the AI processor stayed awake for ever with a dead console, and the BLE
processor reported it as not responding. Diagnosed from the code. AI processor fixes and diagnostics are
benched on the HM0360 image (all pass) and committed, PR #308; the RP3 image is still to bench. Review again
after some field time.

## In short

- **The fault ([#307](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/307)).** The AI processor's CLI task blocked for ever waiting for the I2C TX semaphore. The
  IF task then waited for ever for its reply to a BLE processor command, so the device never slept
  and the console took no input. The BLE processor treated the AI processor as asleep and only
  pulsed WAKE, which an awake AI processor ignores. Details:
  [CLAUDE_cli_task_hang.md](CLAUDE_cli_task_hang.md).
- **Cause not proven.** Tera Term was attached after the hang began, and nothing survives a reset,
  so the start of the fault was not logged. Two code paths can lose the semaphore. Both now log.
  The hang began within about 18 s of the last photo (17:28:57 UTC, 30 November), so most likely in
  the wake that took it.
- **Fixed (coded, not built):** the semaphore leaks, a time limit on the CLI task's wait, and the
  I2C receive paths that left the IF task waiting for a reply that never comes.
- **Diagnostics (coded, not built)** so a repeat shows its cause: who holds the semaphore, a stuck
  summary on the console, `/MANIFEST/ERRORS.CSV` on the SD card, and `simfault`, a command to simulate
  the fault. A self-reset to escape a hang is wanted later; finding the cause comes first.
- **Recovery today:** `reset` on the BLE processor (its boot pulses /RST), or a power cycle. `reset`
  on the AI processor's console does not work while it is hung.
- **For decision:** should the BLE processor pulse /RST after repeated failures? It only detects
  and reports today (ww-hardware #69).

Branch `261202_errorRecovery`, from `261125_countersLost` at `8e891fb7`. Committed 2 December 2026;
[PR #308](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/308).

## Documents

| Document | What it is | State |
|---|---|---|
| [CLAUDE_cli_task_hang.md](CLAUDE_cli_task_hang.md) | The hang: symptoms, timeline, evidence, diagnosis, the fixes, the diagnostics, how to test, bench results | HM0360 image benched, all pass |
| [logs/](logs) | `ai1`/`ble1`: first bench test. `ai2`/`ble2`: retest. `ERRORS.TXT`, `ERRORS.CSV`: the cards' error logs | Evidence |

## Outcome

Not yet.

## Open items

| Item | Issue | State |
|---|---|---|
| AI processor hung awake, console dead (the fault and fixes 1 to 4) | [#307](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/307) | HM0360 image benched, all pass; RP3 image to build |
| BLE processor to pulse /RST after repeated AI processor failures (fix 5) | To raise in ww-hardware, follows #69 | Decision needed |
| Diagnostics: stuck summary, `ERRORS.CSV`, `simfault` | [#307](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/307) | HM0360 image benched, all pass; RP3 image to build |
| AI processor resets itself when stuck, to escape a hang | To raise | Later: find the cause first |
| Agent layer: add the hang to `references/hardware-traps.md` | None, with the commit | Done, to commit |
