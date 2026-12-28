# Suggested rule for the light check: exposure x gain, with separate limits (#204)

#### File: light_rule_204.md
#### Author: Claude, for Victor Anton
#### 29 December 2026

Today a reading counts as dark when the exposure has not settled, or when the analog gain is above 2. On the bench (28 December, branch `261220_DayNightSwitching`), in a closet with the door ajar, that made the camera go day, night, day within 36 seconds, because auto-exposure settled at gain 3 on one image and gain 2 on the other.

**Suggestion**

- `level = integration x 2^analogGain x digitalGain / 64`
- Dark above about 12,000, bright below about 4,000. In between, keep the last decision.
- Do not count "not settled" as dark, but do use unsettled readings. Most night readings never settle, so a camera that ignored them could stay on day all night.
- One op parameter per limit could replace op23 as the operator's light knob.

**Replay on the December field photos**

One light check per wake, using the values saved in the last photo, with two agreeing readings needed to switch. The numbers are switches to night while the sun was up:

| Rule | Spread test (2,977 wakes) | Row test (12,320 wakes) | Five-camera trial (12,300 wakes) |
|---|---|---|---|
| Today's rule | 27 | 8 | 2 |
| Gain only, with a gap | 6 | 8 | 2 |
| Dark above 16,000, bright below 6,000 | 1 | 0 | 0 |
| **Dark above 12,000, bright below 4,000** | **2** | **0** | **1** |

16,000 and 6,000 were chosen on the spread test and scored unchanged on the other two. I lowered them because of the closed closet, where the colour image read 14,758 and the night image 6,674 to 7,426: with 16,000 the camera would not have gone to night there. The lower limits were therefore chosen after seeing all the data.

**Do both images reach the dark limit at night?** Yes. Sun more than 6 degrees below the horizon:

| Test | Image | Night wakes | Above 16,000 | 6,000 to 16,000 | Below 6,000 |
|---|---|---|---|---|---|
| Five-camera trial | RP3 | 10,839 | 99.3% | 0.7% | 0 |
| Five-camera trial | HM0360 | 247 | 100% | 0 | 0 |
| Row test | HM0360 | 10,885 | 93.6% | 6.4% | 6 wakes |
| Spread test | HM0360 | 53 | 100% | 0 | 0 |

The highest level seen is 18,048 on both images. In the door-ajar light above, the levels work out at about 3,240 (RP3) and 2,800 (HM0360), so both would read bright and the camera would stay on day.

**What is still uncertain**

- The higher limits switched later at dusk than today's rule: typically 16 minutes after sunset in the row test, against 2 minutes before. Not measured yet for 12,000 and 4,000.
- Nearly all the daylight evidence is from the spread test. The other two have 307 and 73 daylight wakes.
- RP3 at night comes from three cameras only. Moonlit and lamp-lit nights are not separated out.
- **The camera's own IR flash may lower the level.** In the same closed closet the RP3 image read 14,758 and the HM0360 image, with IR photos at 5%, about 7,000. The light check turns the strobe off, but it reads after a 200 ms wait, which may be too short for auto-exposure to forget the lit photo. Light leaking round the door is another possible cause. At 50%, with something close to the camera, the level could fall below 4,000 and read bright, so check this before relying on the limits.
- The timed checks that take no photo are not recorded, so there are few readings around dusk and dawn.
