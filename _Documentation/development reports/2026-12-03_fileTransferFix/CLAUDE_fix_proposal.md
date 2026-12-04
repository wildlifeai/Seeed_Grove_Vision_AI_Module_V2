# #305: the fix, AI processor only

#### File: `CLAUDE_fix_proposal.md`
#### Path: `_Documentation/development reports/2026-12-03_fileTransferFix/CLAUDE_fix_proposal.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 3 December 2026

## In short

**Where this ended up (3 December 2026).** What is coded, AI processor only:

- **Stay awake 5 s after a cold boot**, was 1 s (`INACTIVITYTIMEOUTCB`). This is the fix for what the user sees: the
  app resets the AI processor between the two images, and the second arrives 2.5 s after the cold boot. Not in the
  original proposal; it came from the first bench run (below).
- **B:** refuse a FILE_START at once with `ftx err 6` if the sleep has started.
- **A:** stay awake at least 10 s after a file transfer. It does not help today's app, but it does if the app sends
  both images before installing ([CLAUDE_app_update_advice.md](CLAUDE_app_update_advice.md)).
- **C: not done.** With 5 s after a cold boot the app should rarely need to resend, so the crossing with the final
  `selfTest` should rarely happen. Left as an open item in the README.
- **Op 8:** answered by Victor. The app sets 2000 for multi-photo projects to work around #208.

The rest of this document is the record as it happened: the original proposal, then the dated sections at the end.

**The original proposal:**

- [#305](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/305) can be fixed in the AI processor
  alone. The BLE processor stays a transparent conduit between the app and the AI processor, and the app is not
  changed.
- Three changes, in order: **A** stay awake a few seconds after a file transfer, **B** refuse a FILE_START at once
  if the sleep has started, **C** handle a command that arrives while the AI processor's own message is unread.
- A alone probably cures what the user sees. B is the safety net. C fixes the race for every command, not just
  FILE_START, and stops the final `selfTest` being lost.
- Not proposed: cancelling the sleep (option 1 in the issue), or BLE processor changes (options 3 and 5).
- Code references are to `dev` at `734e8e5f`, in `EPII_CM55M_APP_S/app/ww_projects/ww500_md/`.

## Why each send fails

**Case 1, the first FILE_START.** During a transfer the IF task holds the AI processor awake for
`FILERX_SESSION_INACTIVITY_MS` (15 s). When the file closes, `restoreInactivityPeriod()` (`if_task.c:431`)
puts back the earlier period (op 8, or 1000 ms after a cold boot). If the app takes longer than that to start
the next image, the sleep has begun.

FILE_START is handled in the IF task (`if_task.c:682`), not by the CLI, so it misses the #207 check
(`image_isGoingToSleep()`, `CLI-commands.c:1187`) that refuses other commands with "Error: going to sleep, try
again.". It goes to the FatFS task, which only refuses it after the save state has unmounted the card
(`fatfs_task.c:1019`). Hence the 4 s.

**Case 2, the resend.** The resend wakes the AI processor, which sends its final `selfTest` when the card mounts
(`fatfs_task.c:2206`). The BLE processor writes the FILE_START instead of reading it. In the I2C TX state the IF
task defers anything received (`if_task.c:1392`, which carries a "TODO check this is safe to defer this event")
until its own message is read or 4 s pass (`MISSINGMASTERTIME`). The `selfTest` is never read, the inactivity
detector counts the wait as idle, and the sleep starts again.

Case 2 is not specific to file transfer: any command sent just after the BLE processor wakes the AI processor can
cross the final `selfTest`.

## The changes

### A. Stay awake after a file transfer

When a transfer session closes, keep the extended inactivity period for a few more seconds before restoring the
saved one, so the next FILE_START arrives while the AI processor is fully awake. Transfers only happen when
someone uses the app, so the power cost is negligible. Independent of op 8.

### B. Refuse at once while going to sleep

In the FILE_START handler, if `image_isGoingToSleep()`, reply at once and do not open the file. Reply with the
existing `ftx err 6`, so the app behaves as now (it resends after "Sleep"), only without the 4 s wait. No
contract change. The console says why ("going to sleep").

### C. A command that crosses the AI processor's own message

When a write from the BLE processor arrives while the AI processor's own message is unread:

1. Release /IP_INT, withdrawing the message. A new message replaces the armed one in the I2C slave
   (`if_task.c:1347`), so nothing new is needed to withdraw it.
2. Handle the incoming command now, as from IDLE.
3. Send the withdrawn message again once the reply has been read.

This is the riskiest change: the I2C exchange is where the #307 hang was. To confirm on the bench: why the BLE
processor does not read the waiting `selfTest`. The guess is that it waits for a falling edge on /IP_INT and the
pin is already low, in which case releasing it and pulling it low again for the reply is what is needed.

## Not proposed

- **Cancel the sleep (option 1).** By the time the FILE_START arrives the sleep has unmounted the card, written
  flash and may have done the RTC work. Undoing that is more risk than it saves.
- **Options 3 and 5.** They put logic in the BLE processor.

## Op 8

The bench board in the previous thread was at op 8 = 2000 before its tests began, and none of our records set it.
The app writes op 8 (Start Monitoring sets it back, per #305), so it may be the source. Charles is asking Victor.
The fix does not depend on op 8: a cold boot uses 1000 ms whatever op 8 is, and the 4 s wait in case 2 is longer
than either value.

**Answered by Victor, 3 December 2026:** yes, the app sets 2000 for multi-photo projects, to work around
[#208](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/208). Single-photo projects stay at 1000.

## Testing

As the issue's "done when": Update software finishes on WILD-CAAE without the workaround, with no 4 s wait and
no lost `selfTest`, both consoles logged, on both images. Plus, for C, a command sent just after a wake (for
example `setutc`) gets its reply and the `selfTest` follows.

## A and B coded, 3 December 2026

Both in `if_task.c`, not yet built or benched.

- **A.** New `FILERX_AFTER_SESSION_INACTIVITY_MS` (10 s). `restoreInactivityPeriod()` restores the saved period but
  no less than that. It is not put back to op 8 afterwards: the next wake starts from op 8 anyway. Cost: after a
  transfer, the AI processor stays awake at least 10 s after its last activity, until it sleeps.
- **B.** In the FILE_START handler, before `fileRx_start()` and before the session extends the inactivity period:
  if `image_isGoingToSleep()`, reply `ftx err 6` and print `FileTX: going to sleep - refusing '<name>'`.
- **Durable doc:** `ww500_md/doc/WW500_ble_file_transfer.md`, section 5.
- **10 s is a guess.** The gap the app leaves between images is not in the issue's logs. The bench should show it;
  if it is longer, raise the value.
- **Residual race.** A FILE_START handled in the moment between the inactivity detector firing and the image task
  setting `goingToSleep` is accepted, and the save state then closes the file. Rare, and A makes it rarer, since
  the detector waits 10 s after a transfer.

## First bench run, 3 December 2026: the update flow is not what A assumed

Logs: [logs/ai1.txt](logs/ai1.txt), [logs/ble1.txt](logs/ble1.txt). Board running our build (`WW500_C02 18:25:54 Dec 3
2026`, RP3, slot A; slot B unlabelled), BLE processor 0.30.64, op 8 = 1000. Update software with the server's 3 Dec
builds. The app ended with "1 of 2 camera images updated ... Press retry to finish the pair".

| Time | What happened |
|---|---|
| 18:36:44.011 | First file `H6C03044.IMG` (HM0360) starts, received by our build |
| 18:38:02.983 | `ftx ack end`, 51 packets, CRC OK |
| 18:38:03.431 | App sends `firmware H6C03044.IMG 0xC825`: slot 1 programmed and verified |
| 18:38:14.163 | App sends `reset`, then `dpd` |
| 18:38:16.093 | Cold boot (watchdog reset) into slot 1, the server's HM0360 build `00:44:16 Dec 3 2026`, without A and B |
| 18:38:19.710 | Last app command (`slots`) |
| 18:38:20.754 | `Inactive for 1000ms`: the cold-boot period, so the sleep starts |
| 18:38:22.265 | Second file `R6C03044.IMG` (RP3) arrives, 2.5 s after the last command |
| 18:38:26.118 | `SD card not mounted - refusing`, 3.9 s later: the old behaviour |
| 18:38:27.284 | DPD. The app did not resend; it showed the retry message |

What it shows:

- **The second file is received by the image the first file installed,** after a reset, not by the image that
  received the first file. So a fix only works once the server's build has it. This run tested the old code, and
  reproduced #305 on it.
- **A does not cover this flow.** There is no file session in the boot that receives the second file. The gap is
  from a cold boot, whose inactivity period is always `INACTIVITYTIMEOUTCB` (1000 ms, `ww500_md.h:54`), to the
  FILE_START, here 2.5 s (the app also checks the BLE processor's version in between).
- **B still applies:** it would have refused at 18:38:22 instead of 18:38:26.
- **The app did not resend after "Sleep"** in this run; it asks the user to retry instead.

## Cold-boot period raised, 3 December 2026

Decided with Charles after the first bench run; Victor will not answer today, so the AI processor side is finished
without him.

- **`INACTIVITYTIMEOUTCB` 1000 to 5000 ms** (`ww500_md.h`). Covers the gap the app leaves after the reset (2.5 s on
  the bench). Cost: about 4 s more awake after each cold boot, which only follow power-on, reset or a fault.
- **A kept.** It does not help today's flow, but it covers both images arriving in one wake, which is what
  [CLAUDE_app_update_advice.md](CLAUDE_app_update_advice.md) proposes to the app.
- **B kept.**
- **Durable docs:** `ble_commands.md` (cold boot 5 s), `MANIFEST/config_file.md` (op 8 not used after a cold boot),
  `ww500_md/doc/WW500_ble_file_transfer.md` section 5. Agent layer: `references/hardware-traps.md`, reboot entry.
- **C not done.** Case 2 needs the app's resend to cross a final `selfTest`; with the AI processor awake 5 s after a
  cold boot the first send should not be refused, so C is left for a later issue if it is still seen.
- **Testing:** on the bench, `AI reset` should show `Inactivity period set at 5000ms`. End to end only once the
  server builds include the change, because the second image is received by the image the first installed.

## Cold-boot period benched, 3 December 2026

Log: [logs/ai2.txt](logs/ai2.txt), AI processor console. Both images on the bench board, loaded with `firmware` from
the SD card.

| Image | Build | Cold boot | Result |
|---|---|---|---|
| HM0360 | 19:35:20 | 20:18:36 | `Inactivity period set at 5000ms`, `Inactive for 5000ms` |
| RP3 | 20:15:00 | 20:19:20 | `Inactivity period set at 5000ms` (then `dpd`, so `Inactive for 200ms`) |
| HM0360, after `switchslot` | 19:35:20 | 20:20:00 | `Inactivity period set at 5000ms`, `Inactive for 5000ms` |

Warm boots use op 8 (1000 ms), as before. A first RP3 build (19:34:23) still showed 1000 ms on a cold boot
([logs/RP3.txt](logs/RP3.txt)): a stale build, cured by rebuilding after `make clean`. `logs/HM0360.txt` is a copy of
the same RP3 log, not an HM0360 one.

Not benched: the full Update software flow, which needs a server build containing this change.
