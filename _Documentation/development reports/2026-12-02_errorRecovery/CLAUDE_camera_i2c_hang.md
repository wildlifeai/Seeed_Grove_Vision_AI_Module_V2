# AI processor hung awake by a jammed camera I2C bus

#### File: `CLAUDE_camera_i2c_hang.md`
#### Path: `_Documentation/development reports/2026-12-02_errorRecovery/CLAUDE_camera_i2c_hang.md`
#### Author: Claude (Opus 5.5), for Charles Palmer
#### Date: 3 December 2026

## In short

- **What.** On the first boot of the RP3 image, a badly seated camera connector jammed the sensor I2C
  bus. The image task busy-waited in its camera init, so the AI processor never slept. The console
  still worked. Found on the bench, not in the field.
- **Not the [#307](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/307) fault**, and
  not caused by its changes, but the same result: awake for ever with the watchdog still fed.
- **A missing camera is handled.** Only a jammed bus hangs.
- **Low priority.** Probably a one-off side effect of a bad HM0360 connector: seen once, in many HM0360
  connector faults (Charles, on #310).
- **Issue:** [#310](https://github.com/wildlifeai/Seeed_Grove_Vision_AI_Module_V2/issues/310).

## Evidence

Console output: [logs/rp3_i2c_hang.txt](logs/rp3_i2c_hang.txt). Boots after re-seating: [logs/ai3.txt](logs/ai3.txt).

The I2C error codes (`hx_drv_iic.h`) tell the two cases apart:

| Boot | Codes at the boot probe | Meaning | Result |
|---|---|---|---|
| The hang | PCA9574 -64 `LOST_BUS`; HM0360 and IMX708 -62 `TIMEOUT` | Nothing on the bus answers: the bus is jammed | Hang |
| `ai3.txt`, after re-seating | HM0360 -60 `ADDR_NO_ACK`; others present | Bus works, the HM0360 is not connected | Normal sleep |

During the hang:

- The output stops after `Initialising IMX708` (image task) and `Mounting FatFS on SD card` (FatFS
  task), with no `CIS Init fail`, `OK` or `Failed` after them.
- `ps`, twice, a few seconds apart: IMAGE, FAT and IDLE all ready (R), unchanged. The image task never
  blocks.
- `states`: IMAGE and FAT both `Uninitialised`. The image task never reached its main loop.

## Diagnosis

- The image task (priority 2) busy-waits inside the Himax I2C master library (prebuilt, no source), on
  the first register write in `cisdp_sensor_init()`. The exact line is not proven.
- The FatFS task (priority 1) and the idle task are starved, so the card never mounts and the
  processor never sleeps.
- The FreeRTOS timer task has the same priority as the image task (`configTIMER_TASK_PRIORITY` 2) and
  time slicing is on, so it still runs and feeds the awake watchdog.
- The #307 stuck summary does not trigger: it runs on the inactivity event, which needs every task idle.

## Possible fixes (not coded)

- Skip the camera init when the boot probe found no camera.
- A time limit around the camera init.
- The AI processor self-reset when stuck, already an open item in this thread.

First, see if it reproduces: power off, unplug the camera ribbon, cold boot. An open bus may give -60
and no hang, as in `ai3.txt`; a jammed bus is harder to reproduce.
