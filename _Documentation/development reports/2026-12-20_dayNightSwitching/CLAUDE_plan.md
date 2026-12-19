# Day/night camera switching: work plan

#### File: `CLAUDE_plan.md`
#### Path: `_Documentation/development reports/2026-12-20_dayNightSwitching/CLAUDE_plan.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 20 December 2026

Thread: [README.md](README.md). Request:
[#326](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/326). Reference code:
[PR #325](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/pull/325) (closed, not merged).

## In short

- We agree with all four guards in #326 and will write them one at a time, using PR #325 as reference.
- Two parts would be simpler than PR #325: when op 25 is corrected, and when the IR flash is blocked.
- Switching by time of day may be more reliable than light in many cases. It does not exist yet, and we would like
  Victor's view on it.
- There are four questions for Victor at the end.

## Process

For each step, Claude explains the change, Charles agrees, Claude edits, and Charles reviews, builds both images and
commits. One commit per step, so each can be understood alone.

## Steps

1. **Two readings before a switch** (`lightSensor.c`, `camera_switch.c`). Switch only if this light decision matches
   the previous one, held in op 25, which survives sleep.
2. **Start op 25 from the running image** (`camera_switch.c`, `image_task.c`, `CLI-commands.c`). Otherwise a stale
   op 25 counts as the first reading, as Victor found on the bench. Done at cold boot and after `setop 26`.
3. **Check the light only if a switch is possible** (`camera_switch.c`, `lightSensor.c`): op 26 = 1 and the other
   slot labelled with the other camera. This saves pointless wakes on single-camera units
   ([#184](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/184) item 2).
4. **No IR flash for RP3 photos** (`ledFlash.c`, `image_task.c`). EXIF and white balance then report the flash that
   really fired. Motion-detection flash is unchanged.
5. **Docs:** `config_file.md`, `slot_selector.md`, `light_sensor.md`, `dual_image_build_and_flash.md`,
   `AE_Light_Sensor_Roadmap.md` and the agent notes.
6. **Bench, both images:**
   - a single odd reading does not switch
   - dark then light gives one switch each way
   - a stale op 25 does not cause a switch on one reading
   - with only one slot labelled, there are no light checks for switching
   - the IR flash is off on RP3 photos and on for HM0360 photos
   - wake-to-frame time is not noticeably longer, as step 3 adds a flash memory read

## Differences from PR #325

- **Op 25 (step 2).** PR #325 also corrects op 25 after `setop 25`, so `setop 25 0` can reply
  `Set OpParam 25 = 1`. The app may expect its own value back. Correcting only after `setop 26` avoids this, as #326
  says the app writes op 26 last.
- **IR flash (step 4).** PR #325 blocks the IR flash on the RP3 only when switching is possible. If IR never helps the
  RP3, always blocking it is simpler.

## Not fixed by this work

- **Threshold.** Dark is still decided by one fixed gain value with no hysteresis
  ([#204](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/204)). Two readings stop a blip, but a
  light level that sits on the threshold could still switch back and forth.
- **Delay.** Two readings can be seconds apart (motion) or a full op 24 interval apart. At the app's 30 minutes, a
  quiet dusk switch could come up to 30 minutes later than now.

## Option: switch by time of day

Charles points out that the firmware already has a time-of-day switch, which may be more reliable in many cases.

- **What exists today:** op 34 = 3 turns the *flash* on in a fixed daily window: op 35 is the start (minutes after
  midnight, UTC) and op 36 the duration. It does not choose the camera: op 26 uses only the light reading.
- **Today's two settings can disagree.** With op 34 = 3 and op 26 = 1, the clock controls the flash while the light
  controls the camera, so the HM0360 image could be running with the flash off.
- **What it could become:** a new op 26 value, for example 2, that picks the camera from the same window.
- **For:** at most two switches a day, at known times. No threshold, no chatter, and no effect from a torch, a hand
  over the lens or a shaded site.
- **Against:**
  - it needs a correct clock, so we must decide what to do when the time is not set
  - the window is fixed in UTC, so someone (probably the app) must set it for the site and season
  - it ignores real darkness, such as dense forest or a burrow
- **Cost:** a new op 26 value is a contract change with the app, so it needs Victor's agreement.
- **Suggestion:** do the four guards first, then treat this as a separate issue. Steps 3 and 4 would serve both
  methods with little change.

## Questions

**For Victor**

1. Does this plan match what #326 needs, including the two differences above?
2. Does the app ever write op 25 after op 26, for example when it resets changed settings on connecting? If so,
   step 2 must cover `setop 25` too.
3. Do all RP3 cameras in use have an IR-cut filter? #326 says the RP3 has one.
4. Would time-of-day switching suit your deployments, and could the app set the window from the site's location and
   date?

**For Charles**

1. Is the extra delay at dusk acceptable, or should an unconfirmed reading trigger an early re-check, say after one
   minute? Suggestion: accept it for now.
2. Should #204 stay separate? Suggestion: yes.
