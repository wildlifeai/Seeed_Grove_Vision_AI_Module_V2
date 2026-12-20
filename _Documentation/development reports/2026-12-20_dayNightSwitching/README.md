# Day/night camera switching: guards before it is used in the field (#326)

#### File: `README.md`
#### Path: `_Documentation/development reports/2026-12-20_dayNightSwitching/README.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 20 December 2026

## Status

**Open.** Plan written 20 December 2026, for Charles and Victor to review. No code changed yet.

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
| [CLAUDE_plan.md](CLAUDE_plan.md) | Work plan, differences from PR #325, time-of-day option, questions | For review |

## Outcome

None yet.

## Open items

| Item | Issue | State |
|---|---|---|
| Four guards for day/night switching | [#326](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/326) | This thread, plan in review |
| The light level that counts as dark is fixed in the code, with no margin between dark and bright | [#204](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/204) | Open, proposed to stay separate |
| Single-camera deployments: no light checks that cannot lead to a switch (item 2) | [#184](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/184) | Step 3 of the plan |
