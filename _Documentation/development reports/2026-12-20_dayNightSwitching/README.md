# Day/night camera switching: guards before it is used in the field (#326)

#### File: `README.md`
#### Path: `_Documentation/development reports/2026-12-20_dayNightSwitching/README.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 20 December 2026

## Status

**Open.** Plan written 20 December 2026; Victor agreed it on 21 December (answers in [CLAUDE_plan.md](CLAUDE_plan.md)).
Steps 1 and 2 coded. Op 23 (`OP_PARAMETER_AE_DARK_THRESHOLD`) is now described as having no effect, in
comments and docs only.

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
| [CLAUDE_bench_steps_1_2.md](CLAUDE_bench_steps_1_2.md) | Bench instructions for steps 1 and 2, both images | 23 Dec, not yet run |
| [CLAUDE_plan.md](CLAUDE_plan.md) | Work plan, differences from PR #325, time-of-day option, questions and Victor's answers | Agreed 21 Dec |

## Progress

| Step | What | State |
|---|---|---|
| 1 | Two readings before a switch, see below | Committed 23 Dec (`789341b5`). To be benched with step 2 |
| 2 | Start op 25 from the running image, see below | Coded 23 Dec |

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

## Outcome

None yet.

## Open items

| Item | Issue | State |
|---|---|---|
| Four guards for day/night switching | [#326](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/326) | This thread, plan agreed 21 Dec |
| The light level that counts as dark is fixed in the code, with no margin between dark and bright | [#204](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/204) | Open, proposed to stay separate |
| Single-camera deployments: no light checks that cannot lead to a switch (item 2) | [#184](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/184) | Step 3 of the plan |
