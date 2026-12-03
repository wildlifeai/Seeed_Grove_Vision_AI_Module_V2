# File transfer refused while the AI processor is going to sleep

#### File: `README.md`
#### Path: `_Documentation/development reports/2026-12-03_fileTransferFix/README.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 3 December 2026

## Status

**Open, 3 December 2026.** Fix for [#305](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/305)
coded on the AI processor only. The 5 s cold-boot period benched on both images, 3 Dec. The end-to-end test needs a server build. Advice for the
app written, with questions for Victor.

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

Branch `261203_fileTransferFix`, from `dev` at `734e8e5f`.

## Documents

| Document | What it is | State |
|---|---|---|
| [logs/](logs) | `ai1`/`ble1`: first Update software run. `ai2`: cold-boot 5 s benched on both images. `RP3`: a stale RP3 build still at 1 s (`HM0360.txt` is a copy of it) | Evidence |
| [CLAUDE_fix_proposal.md](CLAUDE_fix_proposal.md) | Why each send fails, the changes, the first bench run, what was coded | Coded 3 Dec |
| [CLAUDE_app_update_advice.md](CLAUDE_app_update_advice.md) | Advice for the app's Update software, and questions for Victor | For Victor and the app agent |

## Outcome

Not yet decided.

## Open items

| Item | Issue | State |
|---|---|---|
| File transfer refused while the AI processor is going to sleep | [#305](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/305) | Coded, needs bench and a server build |
| Burst photos cut short by inactivity on RP3, so the app needs op 8 at 2000 | [#208](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/208) | Next branch, based on this one |
| A command crossing the AI processor's final `selfTest` waits 4 s (C) | None yet: file if still seen after the fix | Not done |
| BLE processor wakes the AI processor and resends (option 3) | [ww-hardware#88](https://github.com/wildlifeai/ww-hardware/issues/88) | Related; not needed if the AI processor fix works |
