# Error recovery: AI processor hung awake, console dead

#### File: `README.md`
#### Path: `_Documentation/development reports/2026-12-02_errorRecovery/README.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 2 December 2026, closed 3 December 2026

## Status

**Closed, 3 December 2026.** The AI processor fixes and diagnostics for the field hang
([#307](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/307)) are benched on both images, all pass, and committed in
[PR #308](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/308). Their effect in the field is followed up in #307. What is left is tracked as
issues: #307, ww-hardware #96, #310.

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
- **Fixed (benched on both images):** the semaphore leaks, a time limit on the CLI task's wait, and the
  I2C receive paths that left the IF task waiting for a reply that never comes.
- **Diagnostics (benched on both images)** so a repeat shows its cause: who holds the semaphore, a stuck
  summary on the console, `/MANIFEST/ERRORS.CSV` on the SD card, and `simfault`, a command to simulate
  the fault. A self-reset to escape a hang is wanted later; finding the cause comes first.
- **Recovery today:** `reset` on the BLE processor (its boot pulses /RST), or a power cycle. `reset`
  on the AI processor's console does not work while it is hung.
- **Second hang, found benching RP3:** a jammed camera I2C bus also keeps the AI processor awake.
  Separate cause, not yet fixed: [#310](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/310), [CLAUDE_camera_i2c_hang.md](CLAUDE_camera_i2c_hang.md).
- **For decision:** should the BLE processor pulse /RST after repeated failures? It only detects
  and reports today (ww-hardware #69). Raised as provisional [ww-hardware #96](https://github.com/wildlifeai/ww-hardware/issues/96).

Branch `261202_errorRecovery`, from `261125_countersLost` at `8e891fb7`. Committed 2 December 2026;
[PR #308](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/308).

## Documents

| Document | What it is | State |
|---|---|---|
| [CLAUDE_cli_task_hang.md](CLAUDE_cli_task_hang.md) | The hang: symptoms, timeline, evidence, diagnosis, the fixes, the diagnostics, how to test, bench results | Both images benched, all pass |
| [CLAUDE_camera_i2c_hang.md](CLAUDE_camera_i2c_hang.md) | A second, separate hang found benching the RP3 image: a jammed camera I2C bus | Found 3 Dec, not fixed |
| [logs/](logs) | `ai1`/`ble1`: first bench test. `ai2`/`ble2`: retest. `ai3`, `ai4`/`ble4`, `rp3_i2c_hang`: RP3 image. `ERRORS.TXT`, `ERRORS.CSV`: the cards' error logs | Evidence |

## Outcome

- **Fault.** A field camera's AI processor hung awake with a dead console: the CLI task blocked for
  ever on the I2C TX semaphore, so a BLE processor command never got its reply. How the semaphore was
  lost is not proven.
- **Fixed** in [PR #308](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/308), benched on HM0360 and RP3: the semaphore leaks, a 6 s limit on
  the CLI task's wait, and the I2C receive paths that left the IF task waiting for ever.
- **Diagnostics added**, so a repeat shows its cause: a stuck summary on the console after 30 s,
  `/MANIFEST/ERRORS.CSV` on the SD card, and the `simfault` command to simulate faults
  ([ble_commands.md](../../ble_commands.md)).
- **Found on the way:** a jammed camera I2C bus also hangs the AI processor awake
  ([#310](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/310), low priority).
- **Decided:** find the cause before adding a self-reset. Whether the BLE processor should pulse /RST
  after repeated failures waits for field results (ww-hardware #96).
- **Durable docs:** `simfault` in [ble_commands.md](../../ble_commands.md); the hang in
  `.agents/skills/references/hardware-traps.md`.

## Open items

| Item | Issue | State |
|---|---|---|
| AI processor hung awake, console dead (the fault and fixes 1 to 4) | [#307](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/307) | Both images benched, all pass; in field test, review from 5 Dec |
| BLE processor to pulse /RST after repeated AI processor failures (fix 5) | [ww-hardware #96](https://github.com/wildlifeai/ww-hardware/issues/96), provisional, follows #69 | Decision after field results from #307 |
| Diagnostics: stuck summary, `ERRORS.CSV`, `simfault` | [#307](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/307) | Both images benched, all pass; in field test |
| AI processor hung awake by a jammed camera I2C bus ([CLAUDE_camera_i2c_hang.md](CLAUDE_camera_i2c_hang.md)) | [#310](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/310) | Seen once in many HM0360 connector faults: low priority |
| AI processor resets itself when stuck, to escape a hang | Follow-up in [#307](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/307) | Later: find the cause first |
| Agent layer: add the hang to `references/hardware-traps.md` | None, with the commit | Done, committed `5d203af9` |
