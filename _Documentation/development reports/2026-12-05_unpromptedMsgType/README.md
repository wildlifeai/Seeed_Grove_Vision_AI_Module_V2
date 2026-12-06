# Send unprompted lines to the BLE processor as message type 12

#### File: `README.md`
#### Path: `_Documentation/development reports/2026-12-05_unpromptedMsgType/README.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 5 December 2026

## Status

**Closed 6 December 2026.** Coded 5 Dec ([CLAUDE_send_sites.md section 4](CLAUDE_send_sites.md#4-as-coded-5-dec)),
reviewed by the BLE processor's Claude, and bench tested with the BLE processor's #99 build on 6 Dec: all runs pass.
[PR #317](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/317). #314 and ww-hardware#99 are released together.

## In short

- **The problem ([#314](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/314), AI processor
  half of [ww-hardware#99](https://github.com/wildlifeai/ww-hardware/issues/99)).** The AI processor sends replies
  and unprompted lines (`Wake`, `Motion`, `Sleep`, `NN+`, the final `selfTest` and others) as the same I2C message
  type, 4. The BLE processor sorts them by their text, and gets it wrong when an unprompted line lands while a
  command waits.
- **The change.** Unprompted lines go as a new type, 12 (`AI_PROCESSOR_MSG_RX_EVENT`). Replies to commands and
  `ftx ...` stay type 4. No text changes, and the app needs no change.
- **Released together.** The AI processor and BLE processor firmware are always updated together (Charles, 5 Dec),
  so neither side handles an old and new mix. A BLE build without ww-hardware#99 would drop type 12, `Wake` included.
- **The enum copies differ.** Values 10 and 11 mean different things in this repo's `if_task.h` and ww-hardware's
  `aiProcessor.h`. Both are to be made the same in this change.

Branch `261205_unpromptedMsgType`, from `261203_fileTransferFix` at `5a49ca7c` (dev at `3e253718` plus the
fileTransferFix thread's closing docs, which reach `dev` with this branch's PR).

## Documents

| Document | What it is | State |
|---|---|---|
| [#314](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/314) | The issue: the to-do list and the done-when tests | Open |
| [ww-hardware#99](https://github.com/wildlifeai/ww-hardware/issues/99) | The problem, the evidence and the contract (its home) | Open |
| [ble_brief.md](ble_brief.md) | The brief from the BLE processor's Claude, as received | Input, 5 Dec |
| [CLAUDE_send_sites.md](CLAUDE_send_sites.md) | Every string sent to the BLE processor, its type, and the commands that do not send exactly one line. Section 4 is what was coded | Coded 5 Dec, benched 6 Dec |
| ww-hardware `_Documentation/development reports/2026-12-05_responseToApp99/bench_tests.md` | The bench runs 1 to 6, with the logs of both processors (`logs/`) | Done, 6 Dec |

## Questions for the BLE processor's Claude

The BLE processor's Claude owns the contract (agreed 5 Dec): changes to it are asked here, Charles relays them,
and it decides. Each side writes its own code.

1. **Release order.** Answered by Charles, 5 Dec: the AI processor and BLE processor firmware will always be
   updated together, so no old and new mix will happen in practice. Neither side adds code to handle one.
2. **"RTC set ..." at boot.** Answered 5 Dec: a mistake in the brief. `RTC set to ...` is only the reply to
   `setutc`, type 4.
3. **Commands with several lines.** Answered 5 Dec: reversed. Every line except the last is type 12, and the last
   is type 4, so the app sees all the output and then the ending (#98). Decide by FreeRTOS+CLI's return value:
   pdTRUE (more follows) gives type 12, pdFALSE (the last call) gives type 4. Don't join or drop lines. The BLE
   processor restarts its 10 s timer on each type 12 line while a command waits.
4. **Binary replies** (type 6, `txfile`). Answered 5 Dec: left as they are.

Also agreed by the BLE processor's Claude, 5 Dec: every `sendMsgToMaster()` line is type 12, `Updated OK` and
`Captured ...` included; `simfault noreply` sends nothing; a command that writes nothing sends a short type 4 line
such as `OK` instead of an empty one.

## Outcome

- **A reply is type 4, everything else type 12.** Each command gets exactly one type 4 line, its reply: for a
  command with several lines of output, the last. `Wake`, `Motion`, `Timer`, `Sleep`, the final `selfTest`, every
  `sendMsgToMaster()` line and the earlier lines of a long output go as type 12. `ftx` replies stay type 4. No
  text changed.
- **How.** The CLI task marks a line `IFTASK_LINE_IS_EVENT` (bit 31 of `msg_parameter`) while FreeRTOS+CLI says more
  follows; the IF task sends a marked line as type 12. A command that writes nothing now replies `OK`.
- **Beyond the brief.** The `Wrote`/`Read <n> bytes` result lines of `writefile` and `readfile` came after their
  reply, so they are now type 12.
- **Enum made the same as ww-hardware's `aiProcessor.h`:** 10 `FILE_LOOPBACK`, 11 reserved (never reuse), 12
  `RX_EVENT`.
- **Bench, 6 Dec (RP3 image).** Types as agreed in every run; `dir` output arrived as type 12 lines and ended on its
  last line; a late reply was dropped by the BLE processor (`hack 21`). The one fault found (the final `selfTest`
  ending the app's `AI selftest`) was on the BLE side and fixed there.
- **Docs:** `_Documentation/architecture_of_inter_processor_communications.md` ("Slave-to-master messages").

## Open items

| Item | Issue | State |
|---|---|---|
| Send unprompted lines as message type 12 | [#314](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/314) | Done, closes with [PR #317](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/317) |
| BLE processor accepts type 12 | [ww-hardware#99](https://github.com/wildlifeai/ww-hardware/issues/99) | Done on the BLE side, released with #314 |
| Found on the bench: a card command in the seconds before `Sleep` replies `f_getcwd res = 12` (the card is unmounted after save state, during the RTC work). Fix: one fixed reply such as `SD card closed: going to sleep`, as #305 did for FILE_START. No BLE change | [#319](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/319) | Open, separate from #314 |
