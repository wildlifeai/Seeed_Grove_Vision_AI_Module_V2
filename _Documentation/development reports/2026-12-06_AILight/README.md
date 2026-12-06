# A command held at wake-up loses the next message to the BLE processor (#318)

#### File: `README.md`
#### Path: `_Documentation/development reports/2026-12-06_AILight/README.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 6 December 2026

## Status

**Closed 6 December 2026.** Cause confirmed, fixed in two changes in `if_task.c`, proved on the bench with a test
hook that forces the overlap (runs 3 and 4), and checked on both images without it (runs 5 and 6). [PR #320](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/320).

## In short

- **The problem ([#318](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/318), reported by
  Victor, 5 Dec).** With the AI processor asleep, `AI light` (Device Check's Light sensor step) loses its
  `AE light check: ... -> BRIGHT` line, so Device Check fails with "No light reading came back". The lines that do
  arrive have the wrong lengths: each carries the length of one message and the text of the next.
- **Also `capture`.** When `capture` is the first command after a wake, the first photo's `NN-` or `NN+` line goes
  out as `HM0` (the NN line's length with the AE text).
- **Cause proposed in the issue.** `sendMsgToMaster()` takes the I2C TX lock (`xI2CTxSemaphore`) and copies its line
  into one shared buffer, `msgToMasterTx`. `i2cTransmissionComplete()` gives the lock back after every send,
  including the IF task's own final `selfTest`, which never took it. A waiting line then loses its lock, and the
  next line overwrites the buffer.
- **Why only from sleep.** A command that comes first in a wake is held until the settings load, so it runs just as
  the final `selfTest` (#290, 7 Nov) goes out.
- **Not caused by #314** (PR #317), which changed only the message types.
- **Fixes suggested in the issue:** give the lock back only after a send that took it, or give `sendMsgToMaster()` a
  buffer per queued line.

Branch `261206_AILight`, from `261205_unpromptedMsgType` at `6ff97e1b` (#314 and its docs).

## Documents

| Document | What it is | State |
|---|---|---|
| [#318](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/318) | The issue: symptoms, console extract, proposed cause and fixes, bench check | Closes with [PR #320](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/320) |
| [logs/](logs) | Both processors' consoles for bench runs 1 to 6 (`aiN.txt`, `bleN.txt`) | 6 Dec |

## Cause confirmed, and the change (6 Dec)

Victor's analysis is right, and the cause is a little wider than the issue says.

- Two senders take `xI2CTxSemaphore` before filling their buffer: `sendMsgToMaster()` (`image_task.c`) and the
  CLI reply (`CLI-commands.c`). Neither gives it back: `i2cTransmissionComplete()` (`if_task.c`) does, after every
  send, read or not read.
- The IF task's own sends never take it: `Wake`/`Motion`/`Timer`, `Sleep`, the final `selfTest` and every
  `ftx ack`/`ftx err`. When the lock was free, their give did nothing. When a line held it while waiting in the
  deferred queue, their give freed it, and the next line overwrote the buffer. CLI output was exposed the same way.
- **Fix (Victor's first option):** `if_task.c` only. A flag, `txHoldsLock`, says whether the message in flight
  holds the lock; `i2cTransmissionComplete()` gives it back only then. CLI replies (string and binary) and
  `sendMsgToMaster()` lines go through a new `sendLockedI2CMessage()`, which sets the flag; the IF task's own
  messages use `sendI2CMessage()`, which clears it. `simfault sem` now applies only to a message that holds the lock.
- **Second change, found in bench run 3:** a deferred line was replayed to the back of the IF task's queue, so a
  BLE command already queued (`sdused`) got ahead of it, and in I2C_RX the line was dropped (`Busy (state 'I2C RX
  State') - dropping message to master`). Now a deferred message that holds the lock (`eventHoldsI2cTx()`) is
  replayed first among the deferred events, and to the front of the queue. Other deferred events (`Inactivity`, the
  final `selfTest`, a held command) still go to the back: `Inactivity` must not get ahead of a command.
- **Not changed:** a line that arrives in I2C_RX is still dropped, with the lock given back. Deferring it would make
  the command's reply wait 6 s for the lock the line holds. So a new line that lands exactly while a BLE command is
  answered is still lost, as before #318.
- **Kept:** a CLI reply that waited 6 s for the lock is sent without it and still gives it back (the #307
  recovery).
- **Not chosen:** a buffer per `sendMsgToMaster()` line. It would not protect CLI output, and two senders could
  still run at once.
- **Docs:** `_Documentation/architecture_of_inter_processor_communications.md` (after the deferred-events
  paragraph).

**Bench check** (from #318): `AI light` from sleep, 3 times; Device Check's Light sensor step, 3 times; `capture`
as the first command after a wake (the first `NN` line whole). Both images. Device Check from the app was not run:
the forced overlap (runs 3 and 4) replaced it, as the bench card never gave the wake timing Device Check needs.

## Bench

| Run | What | Result |
|---|---|---|
| 1 | HM0360 image: `AI light` from sleep, 3 times (`logs/ai1.txt`, `logs/ble1.txt`) | Every line whole, payload length = text length; the app got `AE light check: ... -> BRIGHT` each time. But the race was not exercised: the final `selfTest` was read before `light` arrived, so no `Message to Master` was deferred |
| 2 | RP3 image: `AI light` from sleep 3 times, then `AI capture 10 500` (`logs/ai2.txt`, `logs/ble2.txt`) | All 67 messages whole; `AE light check` each time; ten `NN-` lines, no `HM0`. Race again not exercised: `FatFs setup took 228ms`, final `selfTest` read before the command arrived |

Runs 1 and 2 never had a line waiting behind the IF task's own message, so the old code would have passed too. For
the next runs a **test-only hook** in `if_task.c` (`TEST_318_OVERLAP`, removed before the commit) forces the
overlap every wake: the first `sendMsgToMaster()` line is deferred behind an IF task message of its own,
`test318`, and the IF task waits 500 ms so the next line is waiting for the lock. `TEST_318_OLD_GIVE` puts back
the old give, to show the hook reproduces the fault.

| Run | What | Result |
|---|---|---|
| 3 | RP3 image, hook on: `AI light` twice, `AI capture 10 500` (`logs/ai3.txt`, `logs/ble3.txt`) | Fault reproduced: `AE light check` lost both times, the first `NN-` lost (9 of 10). Lost by the second path above, the replayed line dropped in I2C_RX behind `sdused` |
| 4 | RP3 image, hook on, both changes: `AI light` twice, `AI capture 10 500` (`logs/ai4.txt`, `logs/ble4.txt`) | Pass. `AE light check` whole both times, all ten `NN-`; 61 messages, every length right, none dropped. The replayed line went ahead of a queued `sdused`, which was deferred and answered after it |

The hook was removed after run 4.

| Run | What | Result |
|---|---|---|
| 5 | RP3 image, no hook: `AI light`, `AI capture 10 500`, then `simfault sem` with op 8 at 30000 (`logs/ai5.txt`, `logs/ble5.txt`) | Pass. 67 messages, every length right. `simfault sem` kept the lock after its own reply; the BLE processor's `sdused` waited 6 s, was sent anyway and logged; the `ver` replies after it were immediate (#307 recovery unchanged). Op 8 put back to 1000 |
| 6 | HM0360 image, no hook: `AI ver`, `AI light`, `AI capture 10 500` (`logs/ai6.txt`, `logs/ble6.txt`) | Pass. 54 messages, every length right; `AE light check` arrived, ten `NN-` |

## Outcome

- **Two faults lost a line to the BLE processor when it queued behind one of the IF task's own messages** (the final
  `selfTest`, at the start of a wake). The lock was given back after the IF task's own message, so the next line
  overwrote the waiting one; and the waiting line, replayed to the back of the queue, could be overtaken by a BLE
  command and dropped. Both fixed in `if_task.c` (`sendLockedI2CMessage()`, `eventHoldsI2cTx()`); no BLE change.
- **Proved with a test hook**, as the wake timing on the bench card (mount 175 to 230 ms) never produced the overlap:
  with the hook, run 3 lost the lines, run 4 (fixed) did not. The hook is not committed.
- **Not run here:** Device Check from the app. Worth Victor repeating his #318 check on the merged build.
- **Known gap, unchanged:** a new line that arrives while a BLE command is being answered is still dropped.
- **Docs:** `_Documentation/architecture_of_inter_processor_communications.md`; `_Documentation/ble_commands.md`
  corrected for `simfault sem` (it acts on its own reply, run 5).

## Open items

| Item | Issue | State |
|---|---|---|
| A command held at wake-up loses the next message to the BLE processor | [#318](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/318) | Fixed, closes with [PR #320](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/320) |
