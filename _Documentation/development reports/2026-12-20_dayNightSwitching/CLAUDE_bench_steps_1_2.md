# Bench instructions: day/night switching, steps 1 and 2

#### File: `CLAUDE_bench_steps_1_2.md`
#### Path: `_Documentation/development reports/2026-12-20_dayNightSwitching/CLAUDE_bench_steps_1_2.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 23 December 2026

## In short

- **Checks:** step 1 (two light readings must agree before a switch) and step 2 (op 25 starts from the running image),
  on both images.
- **Setup:** both images are loaded from the SD card with the `firmware` command, one after the other. Each must boot
  once to label its slot.
- **Method:** a timelapse every 10 seconds gives a light reading every 10 seconds. Darkness comes from covering the
  camera completely.
- **Records:** save the AI processor's and the BLE processor's consoles as `logs/ai1.txt` and `logs/ble1.txt`
  (`ai2.txt` and so on for later runs).

## Settings used

- `OP_PARAMETER_NUM_PICTURES` (op 5): photos per wake. Set to 1 for the test, which keeps the log short. The light is
  checked once per wake whatever its value, after the last photo.
- `OP_PARAMETER_TIMELAPSE_INTERVAL` (op 7): seconds between timelapse wakes. Set to 10 for the test, 0 afterwards.
- `OP_PARAMETER_AE_FLASH_STATE` (op 25): the stored light decision, 0 = BRIGHT, 1 = DARK.
- `OP_PARAMETER_SLOT_SWITCH` (op 26): automatic camera switching, 0 = off, 1 = on.
- The flash stays off (`OP_PARAMETER_FLASH_MODE`, op 34 = 0), so it cannot confuse the readings.

## Before you start

- **Type every command at the BLE processor's console**, with the `AI ` prefix as shown. That wakes the AI processor
  if it is asleep. Watch the AI processor's console for the `[LS]` lines.
- **After any reboot, wait for the AI processor's `Sleep` message before typing the next command.** Until its first
  sleep it takes no photos (`Error: no captures until after the first sleep.`), and while it gets ready to sleep it
  refuses settings (`Error: going to sleep, try again.`). If you see either, wait for `Sleep` and send the command
  again.
- **Darkness:** the light sensor is the HM0360, on both images. A hand over the lens is not dark enough: Victor saw
  gain 1 to 3 that way, which hovers on the limit of 2. Use a closed box, or a thick cloth over the whole front of the
  camera.

## Part A: load both images

1. **Build both images and copy each one out of the output folder before building the other.** Building the second
   image deletes the first one's `.IMG` file. You should end with one `R…IMG` (RP3) and one `H…IMG` (HM0360).
2. **Copy both files into `/MANIFEST` on the SD card**, and put the card in the camera.
3. **Type `AI setop 26 0`.** Reply: `Set OpParam 26 = 0`. This keeps automatic switching off while loading.
4. **Type `AI firmware R…IMG`**, using your RP3 file's name. It takes a while. Expected ending:
   `firmware: slot N updated OK.`
5. **Type `AI reset`.** The AI processor reboots at its next sleep. On the AI console, look for `Camera: RP v3
   (IMX708)`, then `Slot A labelled variant 2 = RP3 (day/colour)` (or `Slot B`).
6. **Wait for `Sleep`, then type `AI firmware H…IMG`**, using your HM0360 file's name. Expected ending:
   `firmware: slot N updated OK.`
7. **Type `AI reset`.** Look for `Camera: HM0360`, then `Slot … labelled variant 1 = HM0360 (night/IR)`.
8. **Wait for `Sleep`, then type `AI slots`.** Expected reply:
   `Active slot N running 'HM0360 (night/IR)'. Slot A: '…', Slot B: '…'. Auto-switch: off`. One slot must say
   `'RP3 (day/colour)'` and the other `'HM0360 (night/IR)'`. If either says `'unknown'`, that image has not booted
   since it was loaded: type `AI switchslot`, wait for it to reboot and sleep, and check `AI slots` again.
9. **Type `AI ver`** for each image as it runs, so the logs record which build was tested.

## Part B: step 2 when switching is turned on

Start on the HM0360 image (where Part A finished), in room light.

10. **Type `AI setop 25 0`.** Reply: `Set OpParam 25 = 0`. This makes op 25 out of date on purpose: BRIGHT while the
    night image runs.
11. **Type `AI setop 26 1`.** Reply: `Set OpParam 26 = 1`. On the AI console, expect:
    `[LS] Light decision set to DARK to match the running 'HM0360 (night/IR)' image: a switch now needs two readings that disagree with it`.
    If this line is missing, step 2 is not working: stop and send me the logs.
12. **Type `AI getop 25`.** Expected: 1.

## Part C: one bright reading does not switch, two do

Still on the HM0360 image, in room light.

13. **Type `AI setop 5 1`**, then **`AI setop 7 10`**. Reply: `Set OpParam 7 = 10`. The camera now wakes every 10 seconds, takes a photo, then
    reads the light.
14. **At the first timelapse wake, expect on the AI console:**
    `[LS] AE light check: AGain = 0, conv=Y -> BRIGHT (change)`, then
    `[LS] Auto camera switch: light is BRIGHT, waiting for the next check to agree before switching`.
    This is step 1: one reading is not enough.
15. **At the next wake, expect:** `-> BRIGHT` (no `(change)`), then
    `[LS] Auto camera switch: light is BRIGHT -> slot N ('RP3 (day/colour)'). Reset scheduled.`, then at sleep
    `>>> Reset by watchdog`, and the RP3 image's banner with `Camera: RP v3 (IMX708)`.
16. **As the RP3 image starts, there should be no `Light decision set to ...` line:** op 25 is already BRIGHT. If the
    line appears, op 25 was not saved before the reboot. Not a failure, but tell me.

## Part D: on the RP3 image, a short dark spell does not switch

17. **Wait for the timelapse wakes to resume on the RP3 image**, each ending `-> BRIGHT` with no switch line.
18. **Cover the camera just after one wake, and uncover it just after the next.** The aim is one dark reading:
    - expect one `-> DARK (change)` with `waiting for the next check to agree before switching`
    - at the next wake, `-> BRIGHT (change)` and no switch.

    If two readings were dark, the camera switches to the HM0360 image. That is correct behaviour: run step 18 again
    from the RP3 image after the switch back in Part E.

## Part E: real darkness switches to night, light switches back

19. **Cover the camera and leave it covered.** Expect `-> DARK (change)` and `waiting ...`, then `-> DARK` and
    `[LS] Auto camera switch: light is DARK -> slot N ('HM0360 (night/IR)'). Reset scheduled.`, then the HM0360
    image's banner.
20. **Leave it covered for two more wakes.** Expect `-> DARK` each time and no switch line, as the night image is
    already running.
21. **Uncover it.** Expect `-> BRIGHT (change)` and `waiting ...`, then `-> BRIGHT` and the switch back to
    `'RP3 (day/colour)'`.

## Part F: put the settings back

22. **Wait for `Sleep`, then type `AI setop 7 0`.** Reply: `Set OpParam 7 = 0`. The timelapse stops.
23. **Type `AI setop 26 0`.** Reply: `Set OpParam 26 = 0`.
24. **Type `AI setop 25 0`.** Reply: `Set OpParam 25 = 0`.
25. **Save both consoles** as `logs/ai1.txt` and `logs/ble1.txt` in this folder.

## What counts as a pass

- Step 11: the `Light decision set to DARK` line, and op 25 = 1.
- Steps 14 and 15: one `waiting` line, then a switch at the second reading.
- Step 18: no switch on a single dark reading.
- Steps 19 to 21: one switch each way, each after two readings that agree, and no switch while the light matches the
  running image.
