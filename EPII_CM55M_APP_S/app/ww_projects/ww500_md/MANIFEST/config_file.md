# Description of the CONFIG.TXT File
#### CGP - 25 April 2026 (updated 8 July 2026: parameters 21-28, immediate persistence; updated 11 July 2026: parameters 29-31 - RP camera auto-exposure and white-balance mode; updated 4 September 2026: parameters 32-36 - ALWAYS_ON/TIME_OF_DAY flash modes, OP_PARAMETER_AE_CHECK_INTERVAL renamed to OP_PARAMETER_FLASH_EVALUATE_INTERVAL; updated 24 October 2026: parameter 33 is now OP_PARAMETER_MD_BLOCK_THRESHOLD, parameter 17 no longer has an 'off' value, parameter 11 maximum noted; updated 25 October 2026: parameter 22 default back to 5, CONFIG.TXT made to match the firmware defaults; updated 28 October 2026: parameters 37-38, RP camera AE state; this is now the canonical copy - see note at the end; updated 29 November 2026: deployment ID and GPS position from flash when CONFIG.TXT has none, #298)

The CONFIG.TXT file contains "Operational Parameters" for the WW500.

## File Format

Entries in CONFIG.TXT are mainly lines with two numbers:
* Index
* Value

Lines starting with '#' are treated as comments and are ignored.

For example two lines might be:
```
5 2
6 500
```

In this example:
* '5' is the index and '2' is the value
* '6' is the index and '500' is the value

ALSO - a different format for GPS location string - see below.

From the table below, 5 is the index for `OP_PARAMETER_NUM_PICTURES` and the value 2 means the WW500 takes 2 
pictures when triggered. 

From the table below, 6 is the index for `OP_PARAMETER_PICTURE_INTERVAL` and the value 500 means 
the pictured are taken at 500ms intervals.

Operational Parameters which are not present in CONFIG.TXT are given their default values.

Parameters changed from the mobile app or the console (`setop`) are written back to
CONFIG.TXT immediately, so a change survives sleep and power-off even if no image is
captured first.

## Operational Parameters Table

| Index | Name                                  | Default Value | Notes                                                |
| ----- | ------------------------------------- | ------------- | ---------------------------------------------------- |
|     0 | OP_PARAMETER_SEQUENCE_NUMBER          | 1             | Image file number. Increments when the file is written.  |
|     1 | OP_PARAMETER_NUM_NN_ANALYSES          | 0             | The number of times the neural network model has run. |
|     2 | OP_PARAMETER_NUM_POSITIVE_NN_ANALYSES | 0             | The number of times the neural network model detects the target. |
|     3 | OP_PARAMETER_NUM_COLD_BOOTS           | 0             | The number of AI processor cold boots.  |
|     4 | OP_PARAMETER_NUM_WARM_BOOTS           | 0             | The number of AI processor warm boots. |
|     5 | OP_PARAMETER_NUM_PICTURES             | 1             | The number of images to capture each time the processor receives a motion detect event or a time lapse event. |
|     6 | OP_PARAMETER_PICTURE_INTERVAL         | 500           | The interval (in ms) between each of the above images. Limited to about 2000 for HM0360. Must be less than OP_PARAMETER_INTERVAL_BEFORE_DPD |
|     7 | OP_PARAMETER_TIMELAPSE_INTERVAL       | 0             | The interval (in s) between entering DPD and waking again to take the next timelapse image (0 inhibits) |
|     8 | OP_PARAMETER_INTERVAL_BEFORE_DPD      | 1000          | The interval (in ms) between when all FreeRTOS task activity ceases and the AI processor entering DPD. Not used after a cold boot, which always uses 5000 ms.|
|     9 | OP_PARAMETER_LED_BRIGHTNESS_PERCENT   | 5             | Flash LED duty cycle (brightness) in percent (approximately, 0 means 'dim', not 'off') |
|    10 | OP_PARAMETER_CAMERA_ENABLED           | 1             | Camera and NN system disabled, 1 = Camera and NN system enabled |
|    11 | OP_PARAMETER_MD_INTERVAL              | 0             | Interval (ms) between frames in motion detect mode (0 inhibits motion detection; this is the only way to switch motion detection off). The HM0360 sleep register stops at about 1997 ms, so longer values run at that |
|    12 | OP_PARAMETER_FLASH_DURATION           | 100           | Duration (ms) that LED flash is on (RP camera only)                 |
|    13 | OP_PARAMETER_FLASH_LED                | 0             | LED bit mask: visible LED used = 1, infra-red LED used =2, none = 0              |
|    14 | OP_PARAMETER_MODEL_PROJECT            | 0             | Model project ID used for the NN model (0 disables NN)|
|    15 | OP_PARAMETER_MODEL_VERSION            | 0             | Model version number used for the NN model |
|    16 | OP_PARAMETER_MODEL_THRESHOLD          | 60            | Detection threshold, a percentage (0-100): a detection is when the model is at least this sure of class 1, the target. The same percentage the console and EXIF show. Same meaning for every model, but worth checking per model. Values above 100 are rejected by `setop` and replaced by 60 when CONFIG.TXT is loaded (issue #270, 6 November 2026; before that it was a raw-value threshold, 0-127, default 18, and an old card's 18 now means 18%) |
|    17 | OP_PARAMETER_MD_SENSITIVITY           | 1             | Motion Detection Sensitivity: 1=low, 2=medium, 3=high. Other values are rejected by `setop`, and replaced by 1 when CONFIG.TXT is loaded (until 24 October 2026, 0 meant off; use op 11 = 0 instead). Takes effect at once |
|    18 | OP_PARAMETER_TEST_MODE_BITS           | 0             | To manage test configurations: bit or bits indicate a test function |
|    19 | OP_PARAMETER_IMAGES_COUNT     		| 0             | Count of images in the current image folder. Use this to decide to create a new image folder. |
|    20 | OP_PARAMETER_IMAGES_FILE_INDEX 		| 0             | Count of image folders |
|    21 | OP_PARAMETER_MD_FLASH_LED 			| 2             | LED used to illuminate motion-detection frames while asleep: 0 = none, 1 = visible, 2 = IR |
|    22 | OP_PARAMETER_MD_FLASH_BRIGHTNESS_PERCENT | 5          | Brightness of the motion-detection illumination (percent; 16 hardware levels; approximately, 0 means 'dim', not 'off' - op21 = 0 is the off switch). The firmware default was 50 from 8 July to 25 October 2026, when it was set back to 5 to match CONFIG.TXT. Raise it if night MD is too dim; the LED remains STROBE-gated to each MD frame's ~15 ms integration window, so this scales pulse amplitude, not duty cycle |
|    23 | OP_PARAMETER_AE_DARK_THRESHOLD 		| 65            | AE Mean (0-255) below this means the scene is dark and the flash is needed |
|    24 | OP_PARAMETER_FLASH_EVALUATE_INTERVAL 	| 15            | Interval (minutes) between periodic flash-mode re-evaluations (AE light level or time-of-day window). 0 disables. No periodic wake while op 34 = 0 (flash off), bench-checked 26 October 2026 |
|    25 | OP_PARAMETER_AE_FLASH_STATE 			| 0             | Last AE flash decision (0/1). Runtime state - leave as 0 |
|    26 | OP_PARAMETER_SLOT_SWITCH 				| 0             | Automatic light-based camera image switching: 0 = off (manual `switchslot` only), 1 = automatic (night image in the dark, colour image in daylight; reboots at the next sleep). Only acts when the other slot holds the opposite camera, and switches only when two light checks in a row agree (16 December 2026). While it can act, op 25 is set to match the running camera at cold boot and after any `setop 25` or `setop 26`, so a stale op 25 never counts as one of the two (18 December 2026). The colour image never fires the IR capture flash while switching can happen. The mobile app writes 1 for a light-sensor IR project on a camera with both images. On a single-camera device (one image only) leave it at 0; with 1 it does nothing, and since 18 December 2026 it no longer wakes for light checks it cannot act on (#184, see `doc/slot_selector.md`) |
|    27 | OP_PARAMETER_WB_RED_GAIN 				| 286           | Software white-balance RED gain, Q8.8 (256 = 1.0x, 0 = correction off). RP3 colour camera only |
|    28 | OP_PARAMETER_WB_BLUE_GAIN 				| 326           | Software white-balance BLUE gain, Q8.8 (256 = 1.0x, 0 = correction off). RP3 colour camera only |
|    29 | OP_PARAMETER_CAM_AE_ENABLE 			| 1             | RP camera auto-exposure: 0 = off (init-table exposure), 1 = on. Highlight-metered loop steps sensor exposure (8-5000 lines) then analog gain (to 16x) toward the target - see `ae.c` |
|    30 | OP_PARAMETER_CAM_AE_TARGET 			| 110           | Auto-exposure target: raw bright-quartile (p75) luma, 0-250 (0 = built-in default 95). Bright parts of the scene render just below white after the tone curve |
|    31 | OP_PARAMETER_CAM_WB_MODE 				| 1             | RP camera white balance: 0 = off (hardware JPEG), 1 = auto (warmth-biased grey-world measured per frame), 2 = manual op27/op28. Auto falls back to manual for flash-lit or too-dark frames - see `img_correct.c` |
|    32 | OP_PARAMETER_LORAWAN_PING_MINUTES 	| 0             | LoRaWAN ping period in minutes, read by the BLE processor. 0 = never join the network |
|    33 | OP_PARAMETER_MD_BLOCK_THRESHOLD 		| 4             | Motion detection wake threshold: the device wakes when **more than** this many of the HM0360's motion-detection cells (16 x 16 grid) show motion. 1-255; other values are rejected by `setop`, and replaced by 4 when CONFIG.TXT is loaded (it was RFU_2, 0, until 24 October 2026). Takes effect at once |
|    34 | OP_PARAMETER_FLASH_MODE 				| 0             | Capture flash mode: 0 = off, 1 = AE-driven, 2 = always on, 3 = time of day |
|    35 | OP_PARAMETER_FLASH_TOD_START 			| 0             | FLASH_MODE_TIME_OF_DAY only: minutes after midnight UTC when the flash turns on |
|    36 | OP_PARAMETER_FLASH_TOD_DURATION 		| 0             | FLASH_MODE_TIME_OF_DAY only: duration (minutes) the flash stays on, wraps past midnight |
|    37 | OP_PARAMETER_CAM_AE_EXPOSURE 		| 0             | RP camera AE state, not user-set: the exposure (lines, 8-5000) the AE loop last reached. Restored at the next wake when op 29 = 1, so AE starts from it instead of the init-table 2368 lines (#158). 0 = none saved. Other values are rejected by `setop`, and replaced by 0 when CONFIG.TXT is loaded |
|    38 | OP_PARAMETER_CAM_AE_GAIN 			| 0             | RP camera AE state, not user-set: the analog gain code (0-960 = 1x-16x) reached with op 37. Restored with op 37. Other values are rejected by `setop`, and replaced by 0 when CONFIG.TXT is loaded |

## GPS location

This can be set by the app and needs to be saved while the AI processor is in deep sleep.
This is done with a line starting "G " followed by a string. Examples follow.

```
G 36°49'55" S 174°47'51" E 31 Above
G 36°49'55.5" S 174°47'51.8" E 31.2 Above
G 36°49'55.68" S 174°47'51.83" E 31.234 Above
G 51°30'26.123" N 0°7'39.456" W 11.5 Above
G 90°0'0" S 180°0'0" W 0 Above
G 0°0'0" N 0°0'0" E 8848.86 Above
G 27°59'17.28" N 86°55'30.12" E 8848.86 Above
G 35°41'22.2" N 139°41'30.5" E 40 Below

The reasoning behind each:

Line 1–3: Auckland roughly, progressively adding decimal places to seconds — good for checking the fractional parsing at different precisions
Line 4: London — tests a near-zero longitude (single digit degrees, W direction)
Line 5: Extreme corner case — maximum lat/lon values, all zeros for seconds
Line 6: Null Island (0,0) with a non-zero altitude — isolates altitude parsing from coordinate parsing
Line 7: Mount Everest summit — realistic high altitude with decimal seconds in both coordinates
Line 8: Tests Below sea level, e.g. Dead Sea area — the only case that exercises the alt->ref == 1 path

```

## Deployment ID

Originally the 128-bit deployment ID was saved in eight 16-bit operational parameter values. 
Since 1 April 2026 there is an ability to save and restore this as a single line string beginning 
with "I " with the string following. Example:

```
I 12345678-0000-0000-0000-000000abc666
```

The earlier OP_PARAMETER_DEPLOYMENT_ID_CHUNK_1 - OP_PARAMETER_DEPLOYMENT_ID_CHUNK_8
block has been removed.

## Deployment ID and GPS position when CONFIG.TXT has none

Since 27 November 2026 (#298) the AI processor also keeps a copy of the `I` and `G` lines in
flash, and uses it for whichever of them CONFIG.TXT does not give: no card, a blank card, a
damaged file (which also sets self-test bit 12), or a line removed by hand. A line in CONFIG.TXT
always wins. So a blank card for a new deployment keeps the old deployment ID until the app sets
one; `setdid` with the zero UUID clears it. Detail in
[The deployment record](../doc/WW500_XIP_saved_state.md#the-deployment-record).


## LED Flash operation

The capture flash has four modes, set by OP_PARAMETER_FLASH_MODE:

| Mode          | Value | Behaviour |
|---------------|-------|-----------|
| Off           | 0     | Never fires |
| AE-driven     | 1     | Fires when the AE light sensor judges the scene dark - see OP_PARAMETER_AE_DARK_THRESHOLD |
| Always on     | 2     | Fires on every capture |
| Time of day   | 3     | Fires within a UTC window: OP_PARAMETER_FLASH_TOD_START (minutes after midnight) for OP_PARAMETER_FLASH_TOD_DURATION minutes (wraps past midnight) |

OP_PARAMETER_FLASH_LED selects which LED colour(s) are used when the flash is active
(0 = none, 1 = visible, 2 = IR) - independent of which mode is selected; brightness is
OP_PARAMETER_LED_BRIGHTNESS_PERCENT.

OP_PARAMETER_FLASH_EVALUATE_INTERVAL (minutes) paces how often the mode is periodically
re-evaluated while asleep with nothing else waking the device (AE light level, or the
time-of-day window) - 0 disables the periodic wake. Time-of-day is also re-evaluated
immediately whenever the RTC is set (e.g. from the app). Neither mode adjusts for date,
season, or sunrise/sunset - the flash does not need to switch at precise times.

Motion-detection illumination is independent of the capture-flash mode - see
OP_PARAMETER_MD_FLASH_LED / OP_PARAMETER_MD_FLASH_BRIGHTNESS_PERCENT below, also gated
by whether the capture flash is currently armed.

| Case                       | Setting |
|----------------------------|---------|
| MD illumination            | OP_PARAMETER_MD_FLASH_LED / OP_PARAMETER_MD_FLASH_BRIGHTNESS_PERCENT |

Tuning: OP_PARAMETER_AE_DARK_THRESHOLD (dark below this AE Mean value; default 65) and
OP_PARAMETER_FLASH_EVALUATE_INTERVAL (minutes between re-evaluations when no timelapse
runs). See _Documentation/AE_Light_Sensor_Roadmap.md and
_Documentation/development reports/2026-08-24_light_sensor_review/flash_led_modes_proposal.md
in the firmware repository.

## Canonical copy

This file is the canonical description of CONFIG.TXT / the Operational Parameters -
it ships alongside the firmware it describes. `_Documentation/Operational_Parameters.md`
now just points here instead of duplicating the table, after the two drifted out of
sync (4 September 2026).
