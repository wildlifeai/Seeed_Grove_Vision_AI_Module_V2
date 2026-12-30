# Day/night camera switching: guards before it is used in the field (#326)

#### File: `README.md`
#### Path: `_Documentation/development reports/2026-12-20_dayNightSwitching/README.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 20 December 2026

## Status

**Open.** Plan written 20 December 2026; Victor agreed it on 21 December (answers in [CLAUDE_plan.md](CLAUDE_plan.md)).
Steps 1 to 4 coded, committed and benched on 23 December (both pass). Handed to Victor for the
testing Charles's bench cannot do: see **Handover to Victor** below. Step 5 (durable docs) not started. Op 23
(`OP_PARAMETER_AE_DARK_THRESHOLD`) is now described as having no effect, in comments and docs only.

## In short

- **Aim:** run the HM0360 image (IR flash) at night and the RP3 image (colour, no flash) by day, switching
  automatically (`OP_PARAMETER_SLOT_SWITCH` (op 26) = 1).
- **Problem:** one odd light reading can reboot the camera into the wrong image.
- **Request:** [#326](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/326) asks for four guards.
  Victor's closed [PR #325](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/325) is a benched
  reference version.
- **Plan:** implement the four guards one at a time, with two simplifications.
- **Also raised:** switching by time of day, which may be more reliable than light in many cases.

Branch `261220_DayNightSwitching`, from `dev` at `f21e7702`.

## Documents

| Document | What it is | State |
|---|---|---|
| [CLAUDE_bench_steps_3_4.md](CLAUDE_bench_steps_3_4.md), [bench_3_4.sh](bench_3_4.sh) | Bench test for steps 3 and 4, run by Claude through the shared consoles | 23 Dec, run 2: pass |
| [CLAUDE_bench_steps_1_2.md](CLAUDE_bench_steps_1_2.md) | Bench instructions for steps 1 and 2, both images | 23 Dec, not yet run |
| [CLAUDE_plan.md](CLAUDE_plan.md) | Work plan, differences from PR #325, time-of-day option, questions and Victor's answers | Agreed 21 Dec |

## Progress

| Step | What | State |
|---|---|---|
| 1 | Two readings before a switch, see below | Committed 23 Dec (`789341b5`). To be benched with step 2 |
| 2 | Start op 25 from the running image, see below | Coded 23 Dec, benched with step 1 (run 1, below): pass |
| 3 | Check the light only if a switch is possible, see below | Coded 23 Dec, benched (run 2, below): pass |
| 4 | No IR LED in the RP3 capture flash, see below | Coded 23 Dec, benched (run 2, below): pass |

### Step 1: two readings before a switch

- `cameraSwitch_autoSwitchCheck()` (`camera_switch.c`) switches only when the latest light decision matches the one
  before it. The one before is op 25 (`OP_PARAMETER_AE_FLASH_STATE`), kept through sleep, so the two readings can be
  in different wakes. Otherwise it logs `Auto camera switch: light is DARK, waiting for the next check to agree before
  switching`.
- `lightSensor.c`: a flag, `decisionConfirmed`, set by both ways of deciding and read by
  `lightSensor_decisionConfirmed()`. It is cleared at the start of every reading, so a failed reading never counts as
  agreeing (PR #325 did not do this).
- A `light` command's reading counts as one of the two.
- Comments corrected: the decision has no hysteresis of its own (#204).

### Step 2: start op 25 from the running image

- New `cameraSwitch_alignDecisionToImage()` (`camera_switch.c`): sets op 25 to the running image's own value, DARK for
  the HM0360 image and BRIGHT for the RP3 image, and logs `Light decision set to ... to match the running ... image`.
  It does nothing unless `OP_PARAMETER_SLOT_SWITCH` (op 26) = 1.
- Called at cold boot (`image_task.c`, after the slot is labelled and before the flash is set up, so the flash uses
  the new value), and after `setop 26` (`CLI-commands.c`). Not after `setop 25`, so the `setop` reply always shows
  the value written. Victor confirmed the app writes op 26 last.
- Covers a manual `switchslot`, a firmware update, and the app's deployment reset (op 25 = 0, then op 26 = 1).
- **Side effect:** an HM0360 image that starts in daylight now starts with op 25 = DARK. If the flash follows the
  light (`OP_PARAMETER_FLASH_MODE` (op 34) = 1), it is armed until the first reading says BRIGHT. That reading does
  not switch the camera on its own; the second one does. After `setop 26`, the flash picks up the new op 25 at the
  next wake.
- Until step 3, this also runs on a single-camera device with op 26 = 1. Step 3 limits it to devices that can
  switch.

### Step 3: check the light only if a switch is possible

- New `cameraSwitch_isPossible()` (`camera_switch.c`): true only when `OP_PARAMETER_SLOT_SWITCH` (op 26) = 1, this
  build takes part in switching, and the other slot is labelled with the opposite camera. Otherwise it logs once per
  wake `Auto camera switch is on, but the other slot holds '...', not '...': no light checks for switching`.
- The other slot's label is read from flash once per wake and kept; op 26 is read every time.
- `lightSensor_isRequired()` (`lightSensor.c`) uses it in place of `op 26 == 1`. A single-camera device with op 26 = 1
  therefore takes no light readings and no `OP_PARAMETER_FLASH_EVALUATE_INTERVAL` (op 24) timed wakes for switching,
  unless the flash follows the light (`OP_PARAMETER_FLASH_MODE` (op 34) = 1) (#184 item 2).
- `cameraSwitch_alignDecisionToImage()` (step 2) uses it too, so op 25 is no longer changed on a device that cannot
  switch.
- **Cost:** with op 26 = 1, each wake reads the slot label from flash before the first photo. To measure on the bench.

### Step 4: no IR LED in the RP3 capture flash

- All our RP3 modules have an IR-cut filter (Victor, 21 Dec), so an IR flash adds nothing to an RP3 photo. In the RP3
  build, `captureLeds()` (`ledFlash.c`) removes the IR LED from the capture flash, always, not only when switching is
  possible (one of the two differences from PR #325). A visible LED, if `OP_PARAMETER_FLASH_LED` (op 13) selects it
  as well (op 13 = 3), still fires.
- `ledFlashActivate()` leaves the flash off when no LED is left, so with op 13 = 2 the RP3 capture flash never fires.
- New `ledFlashCaptureLed()`: the LEDs that really light the capture. It feeds the EXIF flash field
  (`lastCaptureFlashState`) and the white-balance correction (`img_correct_process_mode()`, `image_task.c`), so an RP3
  photo is no longer described as IR-lit.
- Unchanged: `ledFlashIsActive()` still decides whether the HM0360 STROBE lights motion-detection frames (with
  `OP_PARAMETER_MD_FLASH_LED`, op 21), as the HM0360 sees IR; and the console's `Flash is currently armed`. The HM0360
  build is unchanged, except that it no longer enables the flash when op 13 = 0 selects no LED.

## Bench run 1: steps 1 and 2 (23 December 2026)

Build 12:56:13 23 Dec 2026, both images loaded with `firmware`. Following
[CLAUDE_bench_steps_1_2.md](CLAUDE_bench_steps_1_2.md), with op 5 = 1, op 7 = 10, and motion detection off (op 11 = 0)
for Part D. AI processor console in [logs/log1](logs/log1).

| Part | What | Result |
|---|---|---|
| B | `setop 26 1` on the HM0360 image with op 25 = 0 | `Light decision set to DARK to match the running 'HM0360 (night/IR)' image`, op 25 = 1. Pass |
| C | HM0360 image in bright light | BRIGHT (change) and `waiting` at 13:40:42; BRIGHT and the switch to the RP3 at 13:40:49. Pass |
| D | RP3 image, covered for one reading | DARK (change) and `waiting` at 13:45:10; BRIGHT (change) at 13:45:24, no switch. Pass |
| E | Covered for two readings, then uncovered | DARK at 13:43:34 and 13:43:47, switch to the HM0360; BRIGHT at 13:44:16 and 13:44:29, switch back. Pass. No `Light decision set` line at either boot: op 25 already matched |

**Finding: the two images read the same light differently.** In bench daylight (13:38 to 13:40), the HM0360 image read
analog gain 2 (BRIGHT) and the RP3 image read gain 3 (DARK). Each image decided it was the wrong camera, so the device
switched back and forth about every 40 seconds, each switch after two agreeing readings. In the RP3 image the HM0360
is only the motion detector, set up differently, which probably shifts its gain by a step; the cause is not yet found.
With a lamp close, both images read gain 0 and the switching stopped. In the field this would happen at dusk and dawn,
while the light sits at gain 2 to 3. Steps 1 and 2 cannot prevent it. Needs a decision: a margin in the decision (#204),
or making the two images read alike.

**Also seen:** `conv=N` (auto-exposure not settled, just after a change of light) counts as DARK, giving single false
dark readings; two readings cover it. Separately, every sleep logged `RTC correction` of about -45,200 ppm (about
4.5%), far from the near-zero values of #245; to look at.

## Bench run 2: steps 3 and 4 (23 December 2026)

Builds 14:18:49 (RP3, `R6C23E18.IMG`) and 14:20:18 (HM0360, `H6C23E19.IMG`), loaded from the card by Claude through
the shared consoles (`_Tools/console_automation.md`). Run by `bench_3_4.sh`; Charles pressed RESET twice. AI
processor console in [logs/AI_261223_145241.log](logs/AI_261223_145241.log), steps marked `==== bench34`.

| Step | Check | Result |
|---|---|---|
| S1 | HM0360 image, both cameras in the slots, op 24 = 1 | `Will wake to re-evaluate the flash in 60 seconds` (14:59:54). Pass |
| S2 | The timed wake | `AE light check: AGain = 0 ... BRIGHT (change)` and `waiting for the next check to agree` (15:00:54). Pass |
| S3 | HM0360 in both slots; `setop 25 0`, `setop 26 1` | `Auto camera switch is on, but the other slot holds 'HM0360 (night/IR)', not 'RP3 (day/colour)': no light checks for switching`; no `Light decision set` line; op 25 stayed 0. Pass |
| S4 | Timelapse wake, then op 7 = 0 | No `AE light check` on the wake (15:01:28); sleep logged `No RTC wake` (15:01:32). Pass |
| S6 | RP3 image back in slot A | `Slot A: 'RP3 (day/colour)', Slot B: 'HM0360 (night/IR)'`. Pass |
| S7 | RP3, flash always on (op 34 = 2), IR LED only (op 13 = 2) | Only `ledFlashDisable()` around the capture, no `ledFlashEnable()` (15:02:07, photo `B2B2BA10.JPG`). Pass |
| S8 | Same, both LEDs (op 13 = 3) | `ledFlashEnable()` before the capture (15:02:25, photo `B2B2BB30.JPG`). Pass |

- **Wake time (step 3's flash read):** HM0360 timed wakes reached `frame ready` at 100 ms after `app_main()` (S4),
  against 101 to 104 ms on the steps 1 and 2 build (run 1). No measurable cost.
- **Not checked:** the EXIF flash field of the two RP3 photos. `B2B2BA10.JPG` should report no flash and
  `B2B2BB30.JPG` the visible LED (1).
- **Settings put back:** op 7, 13, 24, 25, 26 and 34 to 0. Left as found: op 5 = 1, op 11 = 0 (motion detection off).

## Handover to Victor: not yet tested

Steps 1 to 4 passed on the bench, with the HM0360 image in slot A and the RP3 image in slot B. Not tested:

1. **A real dusk and dawn with op 26 = 1.** The bench had only a lamp and tape over the lens. Watch for the
   back-and-forth switching that bench run 1 suggests (investigations 1 to 3 below).
2. **EXIF flash field of the RP3 photos.** `B2B2BA10.JPG` (op 13 = 2, IR only) should report no flash, and
   `B2B2BB30.JPG` (op 13 = 3) the visible LED. Both on the bench card.
3. **The HM0360 image's IR flash at night** (op 13 = 2 or 3). Its code is unchanged by step 4, but not re-checked.
4. **Motion-triggered photos on the RP3 image with op 13 = 2.** Step 4 leaves `ledFlashIsActive()` alone, so the
   motion sensor's flash timing is still set up; the capture should still have no flash.
5. **The other slot unlabelled** (a fresh `firmware` load, before that image has booted). Step 3 should treat it as
   no switch possible. Only "same camera in both slots" was benched.
6. **Settings from the app over BLE** (`setop 26 1` sent by the app, then a day of timed light checks): only the
   console was used.

## Investigations suggested for Victor

Charles's bench has only a lamp and tape over the lens, so these are left to Victor, who has a closet and field cameras.

1. **Why the two images read the same light differently** (bench run 1: gain 2 on the HM0360 image, 3 on the RP3
   image). In the HM0360 image the HM0360 is the main camera, set up by `configure_image_sensor()`. In the RP3 image
   it is only the motion detector, set up by `hm0360_md_init()`. Compare the two set-ups (auto-exposure target and
   window, context A or B, frame rate, binning) and the registers read with `camreg` in each image, in the same light.
2. **How big the difference is across a real dusk and dawn.** One camera, both images, the same scene: log the
   `AE light check` lines from each image (switching off, `switchslot` between runs) as the light falls.
3. **Then choose the fix:** make the two images read alike, or give the decision a margin, for example colour only at
   gain 1 or less and night only at gain 3 or more (#204). Without one of these, the camera switches back and forth
   whenever dusk or dawn sits between the two readings.
4. **`RTC correction` of about -45,200 ppm on every sleep** (bench run 1). Check on another board whether this is
   real; #245's values were near zero.

## Outcome

None yet.

## Open items

| Item | Issue | State |
|---|---|---|
| Four guards for day/night switching | [#326](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/326) | This thread, plan agreed 21 Dec |
| The light level that counts as dark is fixed in the code, with no margin between dark and bright | [#204](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/204) | Open, proposed to stay separate |
| Single-camera deployments: no light checks that cannot lead to a switch (item 2) | [#184](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/184) | Step 3 of the plan |
