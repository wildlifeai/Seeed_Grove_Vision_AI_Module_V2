# Bench results: day/night switching, steps 1 to 4

#### File: bench_results.md
#### Author: Claude, for Victor Anton
#### 29 December 2026

**Date:** 28 and 29 December 2026 (NZ time)
**Board:** WILD-UAXO, BLE firmware 0.30.48, updated to 0.30.66 before the closet tests
**AI firmware:** `261220_DayNightSwitching` at `cc54dc16`, both images built with Arm GNU 14.3.rel1 and loaded by X-Modem

## In short

- **Clear dark and clear light work.** The camera switched to night after two dark readings, stayed there, and switched back after two bright readings.
- **Dim light does not.** In a closet with the door ajar, it went from day to night and back to day 36 seconds later. Each switch followed two agreeing readings, so the step 1 guard worked as designed but cannot prevent this.
- **Suggestion:** fix #204 before relying on switching in the field. Decide on exposure x total gain (analog and digital together), with a gap between the dark and bright limits. The proposed limits and a replay on the December field photos are in #204.
- **The app can turn switching on over Bluetooth** with this firmware.

## 1. The same dim light can read as gain 2 or gain 3

Closet door wedged, switching off, 09:46 to about 09:50:

| Image | Readings | AGain | Digital gain | Mean | Decision |
|---|---|---|---|---|---|
| RP3 | 6 | 3 | 69 | 72 to 73 | DARK |
| HM0360 | 6 | 2 | 119 | 68 | BRIGHT |
| RP3 again | 3 | 3 | 64 | 70 | DARK |

Auto-exposure had settled (`conv=Y`) and exposure was 376 lines in every reading. In a bright room, both images read gain 0 and agreed.

This is not simply a difference between the two images. In the switching test below, the RP3 image later read gain 2 with digital gain 119, the same as the HM0360 image. So auto-exposure can settle at either gain in that light, and the limit (dark above 2) sits between them. Making the two images read alike would not be enough.

If each analog step doubles the gain (not confirmed for this sensor), gain 3 with digital 64 to 69 and gain 2 with digital 119 are within about 16% of each other in total gain.

## 2. Switching on in that light

Op 5 = 1, op 7 = 10, op 26 = 1:

| Time | Image | Readings | Result |
|---|---|---|---|
| 09:52:55, 09:53:07 | RP3 | gain 3, DARK twice | Switched to the HM0360 image |
| 09:53:31, 09:53:43 | HM0360 | gain 2, BRIGHT twice | Switched back, 36 s later |
| 09:54:07 to 09:55:46 | RP3 | gain 2, BRIGHT each time | No switch |

The PC slept at about 09:56, so only about 3 minutes were recorded. At 10:20 the camera was on the HM0360 image again, so it had switched at least once more. The number of switches is unknown, and the light may have changed.

## 3. Real darkness

Op 13 = 2, op 34 = 1, op 7 = 10, op 26 = 1, from 15:19:55:

| Check | Result |
|---|---|
| Switch to the HM0360 image in the dark | Pass: two DARK readings, 39 s after RESET |
| Stays on it while dark | Pass: 22 DARK readings in a row, 4 min 20 s |
| Switch back when the door opened | Pass: two BRIGHT readings about 12 s apart |
| Stays on the RP3 image | Pass: 4 BRIGHT readings in a row |
| No IR flash for RP3 photos (step 4) | Pass: never enabled, even when the flash was armed |
| IR flash for HM0360 photos | Fired for 23 of 24, see section 5. The last photo was taken after the check had read BRIGHT |

## 4. Switched on from the app

29 December, 08:51, from a test copy of the app that accepts these two builds. The release app keeps switching off for them until their versions are added to its list.

- Op 26 = 1 was sent last, with no errors. Op 24 = 30, op 13 = 2, op 34 = 1, op 9 and op 22 = 50, op 25 = 0.
- 43 colour photos after that, none with the flash armed.
- The camera has not been through a dark period since, so this shows the setup, not a switch.

## 5. The photos on the SD card

- **The IR LED almost certainly lit.** All 22 HM0360 photos from the dark closet have a soft bright spot in the middle of the wall, about 20 grey levels above the wall around it. The 9 unflashed HM0360 closet photos have none, but they were taken in dim light, not full darkness, so there is no unflashed photo of the same scene to compare.
- **The EXIF flash field is right.** It says IR for those 22 and for the first photo after the door opened (taken before the next light check), and no flash for the other 13 HM0360 photos and all 614 RP3 photos.
- **The EXIF light values match the console** in all 206 photos that could be paired with the log.
- The flash was at 5% in this test. The app sets 50%.

## 6. Also seen

- **RTC correction** of -46,625 to -46,985 ppm on this board. Yours read about -45,200, so it is not one faulty board.
- **Clock:** it went back to 1 January 2024 at each image switch in the first test, when the BLE firmware was still 0.30.48. Not re-checked on 0.30.66.
- **BLE firmware order:** with BLE 0.30.48, the new AI firmware logged that the BLE processor did not read its first message, and the app could not reach the AI processor. BLE has to be updated before this AI firmware is loaded.

## Not tested

1. A real dusk and dawn.
2. The IR flash against an unflashed photo in the same darkness, and at 50%.
3. Motion-triggered RP3 photos with op 13 = 2.
4. The other slot unlabelled.
5. A switch to night and back during a deployment started from the app.
