# Bench test: day/night switching, steps 3 and 4

#### File: `CLAUDE_bench_steps_3_4.md`
#### Path: `_Documentation/development reports/2026-12-20_dayNightSwitching/CLAUDE_bench_steps_3_4.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 23 December 2026

## In short

- **Run by Claude** through the shared consoles (`_Tools/console_automation.md`), with `bench_3_4.sh`. Charles
  presses RESET twice; no changes of light are needed.
- **Step 3:** with both cameras in the slots, a timed light check is armed and runs. With the same camera in both
  slots, there is no light check, no timed wake, and op 25 is not changed by `setop 26`.
- **Step 4:** on the RP3 image with the flash always on (`OP_PARAMETER_FLASH_MODE` (op 34) = 2), the IR LED alone
  (`OP_PARAMETER_FLASH_LED` (op 13) = 2) never turns the capture flash on; with both LEDs (op 13 = 3) it does.
- **Logs:** `logs/AI_261223_145241.log` and `logs/BLE_261223_145242.log`, each step marked `==== bench34 <step>`.

## Steps

The camera starts on the HM0360 image in slot A, the RP3 image in slot B, op 26 = 1.

| Step | How it wakes | What the script does | Pass if |
|---|---|---|---|
| S1 | RESET (Charles) | `setop 24 1` (timed light check every minute), `dpd` | Sleep logs `Will wake to re-evaluate the flash in 60 seconds` |
| S2 | The 60 s timer | Waits for the timed wake, then loads `H6C23E19.IMG` into slot B (the same camera in both slots), `reset`, `dpd` | The wake logs an `AE light check` line |
| S3 | The reset | `slots`; `setop 25 0`, `setop 26 0`, `setop 26 1`; `setop 7 10`, `dpd` | Both slots HM0360; `Auto camera switch is on, but the other slot holds 'HM0360 (night/IR)'`; no `Light decision set` line; op 25 still 0 |
| S4 | 10 s timelapse | `setop 7 0`, `dpd` | No `AE light check` on the timelapse wake; sleep logs `No RTC wake` |
| S5 | RESET (Charles) | Loads `R6C23E18.IMG` into slot A, `reset`, `dpd` | `firmware: slot 0 updated OK` |
| S6 | The reset | `slots`; `setop 26 0`, `setop 13 2`, `setop 34 2`, `setop 7 10`, `dpd` | Slot A RP3, slot B HM0360 |
| S7 | 10 s timelapse | Watches one capture; `setop 13 3`, `dpd` | The RP3 capture logs `ledFlashDisable()` and no `ledFlashEnable()` |
| S8 | 10 s timelapse | Watches one capture; puts the settings back; `dpd` | The capture logs `ledFlashEnable()` (visible LED) |

**Settings put back in S8:** op 7 = 0, op 13 = 0, op 24 = 0, op 25 = 0, op 26 = 0, op 34 = 0, as before the test.
Motion detection (op 11) is left off and op 5 at 1, as found; Charles to decide.

**Not covered here:** the EXIF flash field of the RP3 photos (read the card on a PC), and the HM0360 image's flash,
whose code is unchanged.
