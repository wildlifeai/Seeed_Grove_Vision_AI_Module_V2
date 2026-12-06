# AI processor hung awake, console dead

#### File: `CLAUDE_cli_task_hang.md`
#### Path: `_Documentation/development reports/2026-12-02_errorRecovery/CLAUDE_cli_task_hang.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 2 December 2026

## In short

- **Issue.** [#307](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/307).
- **What.** A camera ran normally for a time, then stopped. The AI processor stayed awake and never
  slept; the BLE processor reported it as not responding.
- **Why.** The CLI task blocked for ever on the I2C TX semaphore, so a BLE processor command never got
  its reply. The IF task waits for that reply with no time limit.
- **Cause of the lost semaphore:** not proven. The start of the fault was not logged.
- **State.** Fixes 1 to 4 benched on both images, HM0360 and RP3, all pass (PR #308). Fix 5, on the BLE processor, is
  provisional: [ww-hardware #96](https://github.com/wildlifeai/ww-hardware/issues/96).
- **Diagnostics added** so that a repeat shows the cause: who holds the semaphore, a stuck summary, an
  error log on the SD card (`/MANIFEST/ERRORS.CSV`), and a `simfault` test command. Benched with the fixes.

## Symptoms

AI processor console, repeating every 2 s:

```
IF Task received event 'Inactivity' (0x070e). Rx data = 0x00000000
Deferring event 0x070e
Inactive for 2000ms
IMAGE Task received event 'Image Event Inactivity' (0x0a00). Rx data = 0x00000000
```

BLE processor: self-test `0002` (AI processor not responding), and for each command:

```
AI processor is in DPD. Waking it. (ver)
No Wake after WAKE pulse: trying once more
AI processor not responding: no Wake after a WAKE pulse. 5 in a row.
```

## Timeline

The last photo's file name holds its UTC time (seconds since 1970 times 16, cut to 32 bits):
`B0DB2590.JPG` is 17:28:57 UTC. The LoRaWAN times are from the server, in NZDT (UTC+13).

| UTC, Mon 30 Nov 2026 | NZDT, Tue 1 Dec | Event |
|---|---|---|
| 17:24:07 | 06:24:07 | Last good LoRaWAN uplink |
| 17:28:57 | 06:28:57 | Last photo, `B0DB2590.JPG` |
| 17:29:15 | 06:29:15 | First uplink with errors |

The hang began within about 18 s of the last photo (allow a few seconds: the AI processor's clock comes
from the BLE processor, and the server time is the arrival time). So it most likely began in the wake
that took that photo. In that wake the image task sends messages to the BLE processor
(`sendMsgToMaster()`: the NN result, AE reports) while the BLE processor sends its own commands
(`selftest`, `setutc`, and probably `sdused` for the uplink). A message crossing a command is when a
dropped message could lose the semaphore. This fits the diagnosis below but does not prove the path.

## Evidence

- **The IF task is not IDLE.** 'Inactivity' is deferred, not acted on, so the IF task is in I2C RX,
  I2C TX or PA0. I2C TX ends within 4 s (the missing-master timer), and PA0 is test-only. That leaves
  I2C RX, entered when a BLE processor message arrives, and left only when the CLI task replies.
- **The CLI task is blocked, not busy.** The console took no input, and typing did not change
  `Inactive for 2000ms` (a handled character sets the longer console period). The CLI task handles
  console characters and re-arms the UART receive itself, so a blocked CLI task explains both.
  'Inactivity' kept firing, so the idle task was running: the CLI task was waiting, not looping.
  ww500_md never disables the UART when no cable is plugged in.
- **The only unbounded wait in the CLI task's reply path** is
  `xSemaphoreTake(xI2CTxSemaphore, portMAX_DELAY)` in `processCommand()` (`CLI-commands.c`).
- **The BLE processor** got no reply, timed out to its SLEEP state, and from then on only pulsed WAKE.
  WAKE only acts in DPD. It pulses /RST only at its own boot.
- **Nothing to recover after the reset.** The AI processor keeps no fault log, and the BLE processor's
  failure counters are RAM only.

## Diagnosis

1. Some time before, the I2C TX semaphore was taken and never given back.
2. A BLE processor command arrived intact. The IF task passed it to the CLI task and went to I2C RX.
3. The CLI task blocked for ever on the semaphore, so no reply was sent.
4. The IF task stayed in I2C RX, deferring 'Inactivity' every 2 s: the device never slept.
5. The BLE processor timed out, went to SLEEP, and pulsed WAKE to an awake AI processor.

Two paths can lose the semaphore. Which one happened is not known:

- `sendMsgToMaster()` (`image_task.c`) takes it, then queues the message to the IF task. If that send
  fails, nothing gives it back.
- `flagUnexpectedEvent()` (`if_task.c`) drops an event the IF task does not expect in its current state,
  without giving the semaphore back. Only `discardEvent()` gives it.

Found on the way, less likely here (the CLI task would have been free): in `i2cRxDataReady()`, a CRC
failure, a bad header, or an unused message type left the IF task in I2C RX with no reply coming. The
CRC failure was silent and did not re-arm the I2C slave.

## Fixes

| # | Change | File |
|---|---|---|
| 1 | `flagUnexpectedEvent()` gives the semaphore back when it drops a message to the BLE processor. Logs `Message to the BLE processor dropped: I2C TX semaphore released` | `if_task.c` |
| 2 | `sendMsgToMaster()` gives the semaphore back if its queue send fails. Logs `... fail: message to master dropped` | `image_task.c` |
| 3 | The CLI task waits at most `I2C_TX_WAIT_MS` (6 s, first 10 s) for the semaphore, then replies anyway. Logs `CLI reply to '...' waited 6000ms for the I2C TX semaphore, sent anyway`, with the last taker and giver. The reply's read gives the semaphore back, so it recovers | `CLI-commands.c` |
| 4 | Every `i2cRxDataReady()` path with no reply returns to IDLE. CRC failure, bad header and a full CLI queue are logged in red and re-arm the I2C slave | `if_task.c` |
| 5 | BLE processor: pulse /RST after repeated failures. Not coded: reverses the ww-hardware #69 "detect only" decision | ww-hardware |

6 s is above the longest normal hold of the semaphore: a message is held until the BLE processor reads
it, or the 4 s missing-master timeout.

With these, a repeat should be a logged pause of about 6 s and then normal operation and sleep. The red
lines show which path lost the semaphore.

A sixth leak was found while coding the diagnostics: if the CLI task's reply could not be queued to the
IF task, the semaphore was not given back. Fixed the same way as fix 2.

## Diagnostics (to find the cause if it recurs)

Added 2 December 2026, at Charles's request. A camera hung in the field has no console attached, so the
evidence also goes to the SD card. Escaping from a hang (a self-reset) is wanted later, not yet: first
find the cause.

- **Who holds the semaphore.** Every take and give of the I2C TX semaphore goes through
  `ifTask_takeI2cTx()` and `ifTask_giveI2cTx()`, which note who and when.
- **Stuck summary.** "Stuck" means the IF task is not IDLE, and 'Inactivity' arrives 30 s or more after it
  entered that state. 'Inactivity' means every task has been idle for the whole period, so the device
  wants to sleep and something stops it. Slow work (`nnfiles`, `format`, a firmware update) keeps the
  processor busy, so it does not count. The summary gives the IF task's state and time in it, the last
  BLE processor command, the semaphore and its last taker and giver, the deferred events, and each task's
  FreeRTOS state, free stack and own state (the CLI task now reports idle, running a command, or waiting
  for the semaphore). Printed once, then every 60 s.
- **`/MANIFEST/ERRORS.CSV`** (a space-separated `ERRORS.TXT` in the first bench test). One CSV row per fault,
  so it opens in a spreadsheet: UTC time, board name, firmware version (build time), camera, then the fault
  in double quotes, so it may contain commas. A header row names the columns. Defined beside `CONFIG.TXT`
  in `directory_manager.h`, and in the same folder. Written by the FatFS task, so the code that finds a fault never waits on the card. If Save State has
  already unmounted the card (always the case for a stuck entry, which comes 30 s after 'Inactivity'),
  the FatFS task mounts it for the write and unmounts it again. Stops growing at 32 KB. Only faults
  that never happen in normal running: stuck (once per stay), the CLI reply's 6 s wait, a message dropped with the semaphore released, a queue full, an I2C message with a bad CRC or
  header. Not logged: the BLE processor not reading a message in time, the BLE processor unresponsive at
  boot, no SD card.
- **`simfault log [message] | crc | sem | noreply`**, a test command: `log` writes your own message to
  `ERRORS.CSV`; the others set up a fault for the next `AI` command. See
  [ble_commands.md](../../ble_commands.md).

Code: `error_log.c/h` (new), `if_task.c/h`, `CLI-commands.c`, `image_task.c`, `fatfs_task.c`,
`app_msg.h` (`APP_MSG_FATFSTASK_LOG_ERROR`).

## To test

1. Build both variants.
2. Regression from the app: commands, a download, a capture, sleep and wake. None of the new red lines
   should appear, and no `ERRORS.CSV` should be created.
3. `AI simfault log bench test 1` (or `simfault log bench test 1` at the AI processor's console). Expect a
   red `Error log:` line ending `bench test 1` and `Error log entry saved to /MANIFEST/ERRORS.CSV`.
4. `AI simfault crc`, then `AI ver`. Expect `ver` to get no reply, a CRC entry in `ERRORS.CSV`, and the
   device to sleep normally. The next `AI ver` works.
5. `AI simfault sem`, then `AI ver`. Expect the `ver` reply after about 6 s, and an entry saying the
   reply waited for the semaphore, last taken by `CLI reply`. Later commands are normal.
6. `AI simfault noreply`, then `AI ver`. This reproduces the field hang, with the console still working.
   Expect no reply, the BLE processor to report the AI processor not responding, and after 30 s the stuck
   summary on the console and a `Stuck:` entry in `ERRORS.CSV`. Type `states` and `ps` to compare. Every
   later `AI` command is ignored too (`IF Task unhandled event 'I2C Rx' in 'I2C RX State'`): the hang is
   meant to persist, like the field hang. End it with `reset` on the BLE processor.

   Bench, 2 December 2026 (HM0360 image): the hang, the stuck summary and its 60 s repeat all worked, and
   the summary told this simulated hang apart from a lost semaphore (semaphore free, CLI task idle). The
   `ERRORS.TXT` entry was lost with `SD card not mounted`: Save State had unmounted the card. Fixed (the
   FatFS task now mounts it for the write). Retested and passed, see Bench results.
7. Read `ERRORS.CSV` from the card, and open it in a spreadsheet. Expect the header row, then one row per
   entry with the time, board name, build, camera and fault in separate columns.

## Bench results, 2 December 2026

Logs [logs/ai1.txt](logs/ai1.txt) and [logs/ble1.txt](logs/ble1.txt). AI processor build
`WW500_C02 17:45:07 Dec 2 2026`, HM0360 image, branch `261202_errorRecovery` (uncommitted). One wake
per test, each started by an `AI simfault ...` command from the app; the BLE processor then sent its
own `sdused`, which triggered the fault.

| Test | Result |
|---|---|
| `simfault log 123 test` | Entry `... HM0360 123 test` saved. Pass |
| `simfault crc` | `sdused` treated as corrupted, logged and saved, no reply. The AI processor then slept normally. Pass |
| `simfault sem` | The `sdused` reply waited 10 s, was sent, and the entry names `CLI reply` as the last taker. The card was remounted for the write. The next command (`ver`) was normal, then normal sleep. Pass, with two findings below |
| `simfault noreply` | Hang as in the field. Stuck summary after 30 s, card remounted, entry saved. Ended by `reset` on the BLE processor. Pass |

Findings:

1. **The CLI task's 10 s wait equals the BLE processor's 10 s response timeout** (`AI_RESPONSE_TIMEOUT_MS`).
   In the `sem` test the late reply arrived about 50 ms before the timeout, and the BLE processor still
   counted a failure. A shorter wait (for example 6 s, still above the 4 s missing-master timeout) would
   get the reply there in time. Changed to 6 s, 2 December 2026, to retest.
2. **A reply delayed past Save State finds the card unmounted.** The late `sdused` answered 255
   (unknown). Only after a lost semaphore, so left as it is.
3. **A clue about the field hang.** In the `noreply` test the BLE processor stayed awake-side: "response
   timeout - recovering to IDLE", "no reply to a command". In the field it had gone to SLEEP ("AI
   processor is in DPD. Waking it."). Its SLEEP state follows either "Sleep" from the AI processor, or
   its progress timeout during the wake sequence (WOKEN, SELFTEST or SETUTC: "Wake arrived but IDLE did
   not follow"). So the field hang most likely began during the wake sequence: the reply to `selftest`
   or `setutc` never came. The semaphore is created afresh each wake, so it was lost earlier in that same
   wake. A motion wake takes its photo within about 0.1 s, so the image task's messages (the NN result)
   overlap `selftest` and `setutc`. This fits the timeline (hang within 18 s of the last photo). Not
   proven: the field BLE processor log from the start of the fault would confirm it.

`ERRORS.TXT` from the card ([logs/ERRORS.TXT](logs/ERRORS.TXT)): four lines, one per test, in order,
each with the UTC time, the build and the camera, CRLF line endings. Pass. The version field was the
build time only (`app_get_version_string()`), so the board name (e.g. `WW500_C02`) was added after
this test, and the file became `ERRORS.CSV` (CSV rows with a header), to retest.

### Retest, 2 December 2026

Logs [logs/ai2.txt](logs/ai2.txt) and [logs/ble2.txt](logs/ble2.txt). Build `WW500_C02 18:20:49 Dec 2 2026`,
HM0360 image: the 6 s wait, the board name and `ERRORS.CSV`.

| Test | Result |
|---|---|
| `simfault log 123` | Row `2026-12-02T05:34:21Z,WW500_C02,18:20:49 Dec  2 2026,HM0360,"123"`. Pass |
| `simfault log 123 "abc" and 'ddd' ok?` | Double quotes became single quotes: `"123 'abc' and 'ddd' ok?"`. Pass |
| `simfault log a, b, c` | Commas kept inside the quoted field: `"a, b, c "`. Pass |
| `simfault 456 "ABC" 'HHH'` | Not an option: the usage reply. Pass |
| `simfault crc` | As before. Pass |
| `simfault sem` | The reply came after 6 s and the BLE processor accepted it, with no "not responding" this time. Pass |
| `simfault noreply` | As before, the entry saved after remounting the card. Pass |

`ERRORS.CSV` from the card ([logs/ERRORS.CSV](logs/ERRORS.CSV)): the header row, then six rows, one per
`log`, `crc`, `sem` and `noreply` entry, CRLF line endings. Every row parses as exactly five fields (checked
with a CSV reader), including the rows whose fault text contains commas. Looks right in a spreadsheet
(Charles). Pass.

### RP3 image, 3 December 2026

Logs [logs/ai3.txt](logs/ai3.txt), [logs/ai4.txt](logs/ai4.txt) and [logs/ble4.txt](logs/ble4.txt). Build
`WW500_C02 11:46:37 Dec 3 2026`, RP3 (IMX708) image, branch `261202_errorRecovery` at `6bc05213`. As
before, the BLE processor's own `sdused` in each wake took the fault, not the later `ver`.

| Test | Result |
|---|---|
| Normal use (`ai3`, `capture 1 1`) | Boots, wakes, NN, captures and sleeps, with no `Error log:` lines and no stuck report. Pass |
| `simfault log RP3 test 1` | Row `...,WW500_C02,11:46:37 Dec  3 2026,RP3,"RP3 test 1"` saved. Pass |
| `simfault crc` | `sdused` treated as corrupted, logged and saved. Normal sleep; the next two `ver` replied. Pass |
| `simfault sem` | The `sdused` reply waited 6 s, the entry names `CLI reply` as the last taker, the card was remounted for the write. The next `ver` replied at once, with no "not responding". Pass |
| `simfault noreply` | Hang as in the field: `ver` got no reply, the BLE processor reported "not responding" (2 in a row, self-test 0x0002). Stuck summary after 30 s (semaphore free, CLI task idle), card remounted, entry saved. Ended by `reset` on the BLE processor, whose boot pulsed /RST. Pass |

No 60 s repeat of the stuck summary: typing `states` at the console restarted the inactivity timer, as
expected. `ERRORS.CSV` was not read back from the card this time.

The first boot of this image found a different hang, a jammed camera I2C bus, written up separately:
[CLAUDE_camera_i2c_hang.md](CLAUDE_camera_i2c_hang.md).
