# File transfer refused while the AI processor is going to sleep

#### File: `README.md`
#### Path: `_Documentation/development reports/2026-12-03_fileTransferFix/README.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 3 December 2026

## Status

**Closed, 5 December 2026.** The #305 fix was merged in [PR #312](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/312)
on 4 Dec. #305 stays open until Update software has been tested end to end with a server build.

## In short

- **The fault ([#305](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/305)).** Update software stops
  at the second image with `ftx err 6`. The card is fine. The AI processor refuses the file because it is going to
  sleep. Seen on WILD-CNKW (29 Nov) and WILD-CAAE (1 Dec), AI processor `dev` 12fa6328, BLE processor 0.30.64.
- **Two failures, one per send.** The app's first FILE_START arrives after the AI processor has started to sleep.
  The resend, after "Sleep", wakes the AI processor and crosses its final `selfTest`, so it waits 4 s, by which time
  the AI processor is going to sleep again.
- **Why the first send waits 4 s.** FILE_START is handled in the IF task, not the CLI, so it misses the #207
  "Error: going to sleep, try again." check. It is only refused once the FatFS task has unmounted the card.
- **The second failure is not specific to file transfer.** Any command the BLE processor sends just after waking the
  AI processor can cross its final `selfTest`.
- **Workaround:** `AI setop 8 5000`, then Update software.
- **Bench, 3 Dec:** the app installs the first image and resets the AI processor before sending the second, which
  arrives 2.5 s after a cold boot. A cold boot slept after 1 s, whatever op 8 says.
- **Fix, AI processor only** ([CLAUDE_fix_proposal.md](CLAUDE_fix_proposal.md)): stay awake 5 s after a cold boot,
  refuse a FILE_START at once if the sleep has started, and stay awake 10 s after a file transfer. The BLE processor
  stays a transparent conduit and the app needs no change. C (a command crossing the final `selfTest`) not done.
- **For the app** ([CLAUDE_app_update_advice.md](CLAUDE_app_update_advice.md)): send both images before installing,
  retry "going to sleep" replies after Sleep, resend only what is missing. Robustness, not needed for #305.
- **Op 8.** The app sets 2000 for multi-photo projects to work around
  [#208](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/208) (Victor, 3 Dec). The #305 fix
  does not depend on op 8. #208 is to be fixed on its own branch, based on this one.

Branch `261203_fileTransferFix`, from `dev` at `734e8e5f`. [PR #312](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/312), 3 Dec.

## Documents

| Document | What it is | State |
|---|---|---|
| [logs/](logs) | `ai1`/`ble1`: first Update software run. `ai2`: cold-boot 5 s benched on both images. `RP3`: a stale RP3 build still at 1 s | Evidence |
| [CLAUDE_fix_proposal.md](CLAUDE_fix_proposal.md) | Why each send fails, the changes, the first bench run, what was coded | Coded 3 Dec |
| [CLAUDE_app_update_advice.md](CLAUDE_app_update_advice.md) | Advice for the app's Update software, and questions for Victor | For Victor and the app agent |

## Outcome

- **Cause of #305.** The AI processor was going to sleep when the file arrived. After the app installs the first
  image it resets the AI processor, and a cold boot slept after 1 s, before the second image came 2.5 s later. A
  FILE_START arriving during the sleep waited 4 s before being refused (`ftx err 6`).
- **Fix, AI processor only, merged 4 Dec ([PR #312](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/312),
  `9a217a24`).** Stay awake 5 s after a cold boot, refuse a FILE_START at once if the sleep has started, and stay
  awake 10 s after a file transfer. Benched on both images, 3 Dec. The BLE processor and the app need no change.
  Durable docs updated in the same commit: `WW500_ble_file_transfer.md`, `ble_commands.md`, `config_file.md`,
  `hardware-traps.md`.
- **Not tested:** Update software end to end with a server build. #305 stays open for it.
- **Item C, a command crossing the final `selfTest`,** moved to the BLE processor as
  [ww-hardware#103](https://github.com/wildlifeai/ww-hardware/issues/103): the likely fix is to read the waiting
  message before writing.
- **Advice for the app** given to Victor ([CLAUDE_app_update_advice.md](CLAUDE_app_update_advice.md)). Robustness
  only, not needed for #305.
- **The SD card fault found while testing** is recorded below and goes to its own thread.

## Open items

| Item | Issue | State |
|---|---|---|
| File transfer refused while the AI processor is going to sleep | [#305](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/305) | PR #312 merged 4 Dec; open until the end-to-end test with a server build |
| Burst photos cut short by inactivity on RP3, so the app needs op 8 at 2000 | [#208](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/208) | Next branch, based on this one |
| A command crossing the AI processor's final `selfTest` waits 4 s (C) | [ww-hardware#103](https://github.com/wildlifeai/ww-hardware/issues/103) | Moved to ww-hardware: likely fixed on the BLE processor (read the waiting message before writing) |
| BLE processor wakes the AI processor and resends (option 3) | [ww-hardware#88](https://github.com/wildlifeai/ww-hardware/issues/88) | Related; not needed if the AI processor fix works |

## Found while testing: SD card fault and low battery

**Not part of #305, and not fixed in this thread.** On 5 Dec, while testing, Charles looked into a field unit whose
SD card had stopped working on 3 Dec. The cause was one AA cell fitted backwards, which left the pack at about 3 V:
too little for the SD card, and the low battery was never reported. The investigation is documented here because
that is where it happened. The four issues it raised will be fixed together in a separate development thread.

| Document | What it is | State |
|---|---|---|
| [CLAUDE_sd_card_fault.md](CLAUDE_sd_card_fault.md) | The investigation, the cause, and the proposed changes | Analysis, 5 Dec; not coded |
| [logs/sd_fault.txt](logs/sd_fault.txt), [logs/sd_fault2.txt](logs/sd_fault2.txt) | The field card in a second WW500, and the empty-slot comparison | Evidence |

| Item | Issue | State |
|---|---|---|
| Stop writing to the SD card when the battery is low | [#315](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/315) | Not coded; with ww-hardware#102 |
| Improve SD card error reporting | [#316](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/316) | Not coded |
| Low battery is never reported | [ww-hardware#101](https://github.com/wildlifeai/ww-hardware/issues/101) | Not coded |
| Send the battery voltage to the AI processor on every wake | [ww-hardware#102](https://github.com/wildlifeai/ww-hardware/issues/102) | Not coded; released after #315 |
