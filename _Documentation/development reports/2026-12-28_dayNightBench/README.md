# Day/night switching: bench test and a new light rule

#### File: README.md
#### Author: Claude, for Victor Anton
#### 29 December 2026

## Status

Open. Tested `261220_DayNightSwitching` at `cc54dc16`. No firmware was changed here.

## Outcome

- Switching works in clear dark and clear light, and the app can turn it on over Bluetooth.
- In dim light the camera can flip to night and back, because the light rule sits on the edge
  between two gain values. The two-readings guard cannot prevent that.
- Suggested for #204: decide on exposure x gain, dark above about 12,000 and bright below
  about 4,000. The limits are a starting point and need a real dusk and dawn.

## Files

- [bench_results.md](bench_results.md): what was tested, how, and what was not.
- [light_rule_204.md](light_rule_204.md): the rule, and its replay on the December field photos.

## Open items

- [#204](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/204): the light rule.
- [#326](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/326): the switching guards, and the tests still to do.
