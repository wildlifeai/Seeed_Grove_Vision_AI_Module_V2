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
- Two parts would be simpler than PR #325: when the stored light decision (`OP_PARAMETER_AE_FLASH_STATE`) is
  corrected, and when the IR flash is blocked.
- Switching by time of day may be more reliable than light in many cases. It does not exist yet, and we would like
  Victor's view on it.
- There are four questions for Victor at the end.

## The settings involved

Each is named in full where it is first used below, then by number.

| Op | Name | What it does |
|---|---|---|
| 24 | `OP_PARAMETER_FLASH_EVALUATE_INTERVAL` | Minutes between timed wakes to check the light |
| 25 | `OP_PARAMETER_AE_FLASH_STATE` | The last light decision: 0 = bright, 1 = dark. Set by the firmware, and kept through sleep |
| 26 | `OP_PARAMETER_SLOT_SWITCH` | Automatic camera switching: 0 = off, 1 = on |
| 34 | `OP_PARAMETER_FLASH_MODE` | When the flash is used: 0 = off, 1 = when dark, 2 = always, 3 = time of day |
| 35 | `OP_PARAMETER_FLASH_TOD_START` | Time of day: start, in minutes after midnight UTC |
| 36 | `OP_PARAMETER_FLASH_TOD_DURATION` | Time of day: how long it lasts, in minutes |

## Process

For each step, Claude explains the change, Charles agrees, Claude edits, and Charles reviews, builds both images and
commits. One commit per step, so each can be understood alone.

## Steps

1. **Two readings before a switch** (`lightSensor.c`, `camera_switch.c`). Switch only if this light decision matches
   the previous one, held in `OP_PARAMETER_AE_FLASH_STATE` (op 25), which survives sleep.
2. **Start op 25 from the running image** (`camera_switch.c`, `image_task.c`, `CLI-commands.c`): dark for the HM0360
   image, bright for the RP3 image. Otherwise an out-of-date op 25 counts as the first reading, as Victor found on
   the bench. Done at cold boot and whenever `OP_PARAMETER_SLOT_SWITCH` (op 26) is set.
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
   - an out-of-date op 25 does not cause a switch on one reading
   - with only one slot labelled, there are no light checks for switching
   - the IR flash is off on RP3 photos and on for HM0360 photos
   - wake-to-frame time is not noticeably longer, as step 3 adds a flash memory read

## Differences from PR #325

- **The stored light decision, op 25 (step 2).** PR #325 also corrects op 25 after `setop 25`, so `setop 25 0` can reply
  `Set OpParam 25 = 1`. The app may expect its own value back. Correcting only after `setop 26` avoids this, as #326
  says the app writes op 26 last.
- **IR flash (step 4).** PR #325 blocks the IR flash on the RP3 only when switching is possible. If IR never helps the
  RP3, always blocking it is simpler.

## Not fixed by this work

### How dark is decided (#204)

[#204](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/204) is about the light decision itself.
This work changes what we do with that decision, not how it is made.

- **The rule today.** The HM0360 raises its analog gain as the light falls. The firmware says dark if the gain is above
  2, or if the HM0360's automatic exposure has not settled. Otherwise it says bright.
- **The 2 is fixed in the code.** Nobody can adjust it for a site. The old setting for this,
  `OP_PARAMETER_AE_DARK_THRESHOLD` (op 23), no longer has any effect. Its descriptions in the
  code comments and docs now say so (20 December). It stays in place until #204 decides what should replace it.
- **There is no margin (hysteresis).** The same value is used for going dark and for going bright, so a scene close to
  it can flip between the two. Victor's bench tests were close to it: gain 1 to 3 with the camera covered by hand, and
  3 to 4 in a closet.
- **Why it matters here.** Needing two readings stops a single odd one. It does not stop a scene near the limit from
  giving two dark readings, then later two bright ones, with a reboot each time. If the bench or the field shows that,
  #204 is the place to fix it.

### A later switch at dusk when nothing is moving

The light is checked after each photo request, and on a timer set by `OP_PARAMETER_FLASH_EVALUATE_INTERVAL` (op 24).
The app sets op 24 to 30 minutes. By a "quiet dusk" we mean one with no animals about, so that only the timer wakes the
camera. For example:

| Time | What happens | Today | With two readings |
|---|---|---|---|
| 18:00 | Timer check: bright | RP3 stays | RP3 stays |
| 18:30 | Timer check: dark | Switches to HM0360 | Waits for a second reading |
| 19:00 | Timer check: dark | | Switches to HM0360 |

So the switch comes one interval, 30 minutes, later. If an animal appears at 18:45, its photos are taken by the RP3 in
the dark with no flash, and are probably of little use. The light check after them is the second dark reading, so
the camera then switches. The cost is about one visit's photos each evening, at most.

## Option: switch by time of day

Charles points out that the firmware already has a time-of-day switch, which may be more reliable in many cases.

- **What exists today:** `OP_PARAMETER_FLASH_MODE` (op 34) = 3 turns the *flash* on in a fixed daily window.
  `OP_PARAMETER_FLASH_TOD_START` (op 35) is the start (minutes after midnight, UTC) and
  `OP_PARAMETER_FLASH_TOD_DURATION` (op 36) the duration. It does not choose the camera: op 26 uses only the light
  reading.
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

**Victor's answers (21 December 2026)**

1. Yes, the plan matches #326, including both differences. Four guards, one commit each, nothing else.
2. No. When deploying, the app resets every op to its default in index order, so op 25 = 0 is written before op 26,
   and op 26 = 1 is the last write. Device Check and the light sensor screen do not write op 25. So aligning op 25 at
   cold boot and after `setop 26` is enough.
3. Yes, all our RP3 modules are the standard version with an IR-cut filter, not NoIR. So step 4 always blocks the IR
   capture flash on the RP3.
4. The light sensor proved reliable in Victor's tests. Time of day becomes a separate issue only if the field shows
   otherwise.

**For Charles**

1. Is the later switch at dusk (example above) acceptable, or should a first dark reading trigger an early re-check,
   say after one minute? Suggestion: accept it for now.
2. Should #204 (how dark is decided) stay a separate piece of work? Suggestion: yes, unless the bench shows the camera
   switching back and forth.

**Charles's answers (21 December 2026)**

1. No change for the later switch at dusk: accepted as it is.
2. #204 is not part of this work.
