# Every string the AI processor sends to the BLE processor, and its message type

#### File: `CLAUDE_send_sites.md`
#### Path: `_Documentation/development reports/2026-12-05_unpromptedMsgType/CLAUDE_send_sites.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 5 December 2026

## In short

- Survey for [#314](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/314), steps 3 and 5 of the
  [BLE processor's brief](ble_brief.md). Read on branch `261205_unpromptedMsgType` at `5a49ca7c`, before any change.
- **Everything goes through one function**, `sendI2CMessage()` in `if_task.c`, with all strings sent as type 4 today.
  There are 13 string call sites. Proposed types: 8 stay type 4 (a reply), 4 become type 12 (unprompted), and one
  CLI-reply site needs splitting (first line 4, later lines 12).
- **Every `sendMsgToMaster()` line becomes type 12.** All 14 calls send lines nobody asked for: NN results, AE and
  motion telemetry, capture and model-update results, light checks.
- **Commands that do not send exactly one line:** `help`, `tasks`, `dir`, `type` and `read` send several. `simfault
  noreply` sends none, by design. Question 3 in the README asks the BLE processor's Claude how the extra lines
  should go.
- **No "RTC set" line is sent at boot.** `RTC set to ...` is only ever the reply to `setutc` (question 2).

## 1. The `sendI2CMessage()` calls in `if_task.c`

Line numbers at `5a49ca7c`.

| Line | Function and event | Text | Why it is sent | Type |
|---|---|---|---|---|
| 700 | `i2cRxDataReady()`, FILE_START | `ftx err <n>` (bad file name) | Reply to FILE_START | 4 |
| 728 | `i2cRxDataReady()`, FILE_START | `ftx err <n>` (going to sleep, #305) | Reply to FILE_START | 4 |
| 739 | `i2cRxDataReady()`, FILE_START | `ftx err <n>` (session refused) | Reply to FILE_START | 4 |
| 1080 | `handleEventForStateIdle()`, CLI_STRING_RESPONSE / CONTINUES | CLI output | A reply that was deferred while the AI processor's own message was unread | 4 for the first line, 12 for later ones (section 3) |
| 1098 | `handleEventForStateIdle()`, MSG_TO_MASTER | Any `sendMsgToMaster()` line (section 2) | Unprompted | **12** |
| 1124 | `handleEventForStateIdle()`, FREERTOS_INIT | `Wake`, `Motion` or `Timer <time>` | Unprompted, the first message after a boot | **12** |
| 1149 | `handleEventForStateIdle()`, INACTIVITY | `Sleep <ops>` | Unprompted, the last message before DPD | **12** |
| 1163 | `handleEventForStateIdle()`, SELFTEST_FINAL | `selfTest <bits>` | Unprompted final self-test after a provisional reply (#290) | **12** |
| 1229 | `handleEventForStateI2CRx()`, CLI_STRING_RESPONSE | CLI output, including `selfTest <bits>` and `RTC set to ...` | Reply to the command | 4 |
| 1543 | `handleEventForStateDiskOp()`, FILE_OPEN | `ftx err <n>` | Reply to FILE_START (file could not be opened) | 4 |
| 1546 | `handleEventForStateDiskOp()`, FILE_OPEN | `ftx ack 0` | Reply to FILE_START | 4 |
| 1579 | `handleEventForStateDiskOp()`, FILE_DATA | `ftx ack <n>` | Reply to FILE_DATA | 4 |
| 1594 | `handleEventForStateDiskOp()`, FILE_CLOSE | `ftx ack end` or `ftx err <n>` | Reply to FILE_END, or to the FILE_DATA whose write failed | 4 |

Binary replies (lines 1089 and 1238, type 6, used by `txfile`) are not strings and are out of scope.

Two CLI-task paths also send a reply through the CLI_STRING_RESPONSE event (`CLI-commands.c` L3513, L3550):
`Wrote <n> bytes ...` and `Read <n> bytes ...` when a disk write or read finishes. These are the replies to
`writefile` and `readfile`, so they are type 4. Still to check: that those commands send nothing earlier.

## 2. `sendMsgToMaster()` callers, all type 12

All go through `APP_MSG_IFTASK_MSG_TO_MASTER` (`if_task.c` L1098), so one change covers them.

| File and line | Function | Text |
|---|---|---|
| `image_task.c` L780 | `handleEventForInit()` | `Camera system not enabled` |
| `image_task.c` L1099 | `handleEventForCapturing()` | `HM0360 AE regs: ...` |
| `image_task.c` L1106 | `handleEventForCapturing()` | Camera switch scheduled, `night (HM0360)` or `colour (RP3)` |
| `image_task.c` L1149 | `handleEventForCapturing()` | `HM0360 woken by motion in <n> blocks: ...` |
| `image_task.c` L1183 | `handleEventForCapturing()` | `HM0360 motion in <n> blocks: ...` |
| `image_task.c` L1504, L1511 | `handleEventForNNUpdate()` | `Updated OK`, `Update failed`, `Erased OK` |
| `image_task.c` L1870 | `captureFailed()` | `Capture failed after <n> of <m> images: ...` |
| `image_task.c` L1924 | `flagUnexpectedEvent()` | `IMAGE task unhandled event ...` |
| `image_task.c` L1951 | `captureSequenceComplete()` | `Captured <n> images. Last is ...` |
| `image_task.c` L2979, L2988 | `processNNOutput()` | `NN+`, `NN-` |
| `lightSensor.c` L180 | `decideDarkBrightGainBased()` | `AE light check: AGain = ...` |
| `lightSensor.c` L346 | `decideDarkBright()` | AE statistics `... -> DARK` or `BRIGHT` |

`Updated OK` and `Captured ...` follow a command (a model update, `capture`), but the command has already had its
reply, so they are extra lines: type 12 under the brief's rule.

## 3. Commands that do not send exactly one line

| Command | Lines sent | Where |
|---|---|---|
| `help` | One per command | FreeRTOS+CLI's built-in help (`FreeRTOS_CLI.c`) |
| `tasks` | Several | `prvTaskStateCmd()`, `CLI-commands.c` L861, L883 |
| `dir` | One per directory entry | `prvDirCommand()`, `CLI-FATFS-commands.c` L337 |
| `type` | One per chunk of the file | `prvTypeCommand()`, `CLI-FATFS-commands.c` L497 |
| `read` | Several | `prvReadCommand()`, `CLI-FATFS-commands.c` L556 |
| `simfault noreply` | None, on purpose: the next command gets no reply | `CLI-commands.c` L3280 |

The later lines go as CLI_STRING_CONTINUES. Under the brief's rule ("any extra line after the one reply") they become
type 12, so the app sees the first line as the reply and the rest as unprompted lines. Not changed until the BLE
processor's Claude answers question 3.

A command that writes nothing still sends a zero-length type 4 reply. Not found in practice; to check while coding.

## 4. As coded, 5 Dec

Coded after the BLE processor's Claude answered (README questions 2 to 4). Built and benched 6 Dec (README
Outcome). Line numbers after the change.

**`if_task.h`:** the enum as in the brief: 10 `AI_PROCESSOR_MSG_FILE_LOOPBACK`, 11 `AI_PROCESSOR_MSG_RESERVED_11`,
12 `AI_PROCESSOR_MSG_RX_EVENT`, `AI_PROCESSOR_MSG_END` now 13. New `IFTASK_LINE_IS_EVENT` (bit 31 of `msg_parameter`).

**`if_task.c`, every string sent:**

| Line | What | Type |
|---|---|---|
| 701, 729, 740 | `ftx err <n>`, replies to FILE_START | 4 |
| 1081 | CLI output handled in IDLE (deferred, or a later line) | 4 if last, 12 if marked (`cliStringType()`) |
| 1100 | Every `sendMsgToMaster()` line | 12 |
| 1126 | `Wake`, `Motion`, `Timer` | 12 |
| 1151 | `Sleep` | 12 |
| 1165 | Final `selfTest` | 12 |
| 1230 | CLI output handled in I2C_RX (the first line) | 4 if last, 12 if marked (`cliStringType()`) |
| 1544, 1547, 1580, 1595 | `ftx ack` / `ftx err`, replies to FILE_START, FILE_DATA, FILE_END | 4 |

**`CLI-commands.c`:**
- Each line of a command's output is marked `IFTASK_LINE_IS_EVENT` while FreeRTOS+CLI returns pdTRUE (more
  follows). The pdFALSE line is not marked, so it is the type 4 reply. This covers `help`, `tasks`, `dir`, `type` and
  `read`, and every other command whatever its event names.
- An empty last line is sent as `OK`.
- **One addition to the survey:** `writefile` and `readfile` reply `About to write/read ...` (type 4), and later the
  CLI task sends `Wrote <n> bytes ...` or `Read <n> bytes ...` through the same reply event. That would have been
  a second type 4 line. Both are now marked, so they go as type 12. Section 1 had them as type 4.

**Console log:** each string sent now ends with its type, for example
`Sending 31 bytes: Header 4, payload 25, checksum 2 'Wake 2026-12-04T21:31:16Z' (type 12)`. The type is after the
text so the existing bench scripts that match `checksum 2 '...` still work.

**Docs:** the rule is in `_Documentation/architecture_of_inter_processor_communications.md` ("Slave-to-master
messages") and `.agents/skills/references/cross-repo-contracts.md`.
