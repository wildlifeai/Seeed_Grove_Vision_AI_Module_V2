# Hardware behaviour that will trap you

The device does things that look like bugs in your code. Each of these has cost somebody a
session.

# 4. Hardware behaviour that will trap you

Verified on the bench (details and serial evidence in
`_Documentation/development reports/2026-08-06_pr141-camera-features-review/`):

* **Slot labels self-heal at first boot**, flashing clears the target slot's label to
  `unknown`; each image labels its own slot on every boot. `slots` showing `unknown` for
  a never-booted slot is designed behaviour. Never gate the labelling call on cold boot.
* **Deliberate reboots are deferred watchdog resets** (`reset`, `switchslot`,
  auto-switch): they execute at the next sleep and the following boot classifies as a
  **cold** boot (PMU wakeup registers read zero). A `setop 8` does not shorten an
  inactivity countdown already running, so after raising op 8 for a session, follow the
  reboot command with `dpd` or wait out the old period. A cold boot ignores op 8 and sleeps
  after `INACTIVITYTIMEOUTCB` (5 s, 1 s before #305), so raising op 8 does not keep the
  AI processor awake after a reset: the app's Update software resets between its two images
  and lost the second to this (3 Dec 2026, `2026-12-03_fileTransferFix`).
* **Any character typed on the console keeps the AI processor awake for 60 s**, whatever
  op8 says (`CLI-commands.c`, every RX char sets `INACTIVITYTIMEOUTCLI`). So a tool that
  types at the device (e.g. `live_view.py`) holds it awake, and `setop 8` cannot make it
  sleep sooner; send `dpd`. Combined with the cold-boot capture refusal (`Error: no captures
  until after the first sleep.`), this left the live viewer stuck awake after a cold boot
  (23 Oct 2026, `2026-10-23_mdEnhancements`).
* **A print from another task inside a live-preview frame line corrupts that frame.** On the
  HM0360 build it hit every frame: the IF task logs the I2C send of the motion/AE message to
  the BLE processor, which completes mid-frame. `consoleQuiet()` in `if_task.c` now also holds
  while `preview_isSending()`. Other tasks are not held (23 Oct 2026).
* **`setop` saves to CONFIG.TXT at once** (`APP_MSG_FATFSTASK_SAVE_CONFIG`), so a bench
  session's values go to the field with the card. After live-view sessions on 23 Oct 2026 the
  card held op7 = 10 (a wake every 10 s) and op8 = 60000. `live_view.py` now sets lab-safe
  values on close (ops 7 and 8), but its MD controls write ops 11, 17 and 33 and the close
  leaves those as set. After bench work, check ops 7, 8, 11, 17 and 33 with `getop`.
* **`capture N 0` (N > 1) resets the AI processor.** `MIN_IMAGE_INTERVAL` is 0, but the interval
  goes to `xTimerChangePeriod()`, and FreeRTOS asserts on a zero period (`timers.c`), so it
  reaches `configASSERT()` and a reset (a hang before 13 Oct 2026). The old "interval 0 wedges
  the IMX708" note is probably this. Use 1 ms or more (found from code 23 Oct 2026, not yet
  reproduced on the bench).
* **A watchdog runs while the AI processor is awake** (13 Oct 2026, `watchdog.c`). If nothing
  feeds it for 20 s the processor resets and cold-boots. Three things follow. A debugger that
  halts the processor gets reset: type `wdt 0` first, or build without `AWAKE_WATCHDOG`. Code in
  the CLI or IF task that runs for 20 s without blocking stops the feeds (the FreeRTOS timer
  task is priority 2, below both). And the hardware resets at the **second** timeout, so a
  period of N gives a reset at 2N. Flash writes suspend it (`disable_xip()`/`enable_xip()`).
  `freeze` tests it.
* **The HM0360 increments the register address in a burst read**, though its datasheet does
  not say so. The 32 `ROI_OUT` grid bytes read in one `hx_drv_i2cm_write_restart_read()` match 32
  single reads, in 4 ms against 19 ms at 100 kHz (`hm0360_md_getMDOutput()`, 30 Oct 2026).
* **`MD_CTRL1 = 0` does not freeze the HM0360's motion grid.** While the AI processor is awake the
  HM0360 keeps taking motion-detection frames (op 11 apart), and each rewrites `ROI_OUT`. A wake
  grid read later than one op 11 interval after the wake may hold a later frame's motion. It looked
  safe at op 11 = 1000 and failed at 200 (`2026-10-27_XIP_save_state`, log22 and log23).
* **The RP3's first capture after a wake takes longer in dim light**: 24 ms at 273 to 588 lines
  of restored exposure, 54 ms at 2548, 71 to 88 ms at 3816. Before comparing `Boot timing` or
  `Image capture 1/1 took` between two logs, compare their `AE: restored exposure` lines: an
  afternoon of bench runs as the light fell once looked like a 30 ms regression (30 Oct 2026).
* **After a motion wake the HM0360's first frame comes about 92 ms after `app_main()`**, however
  early the capture starts (op 11 = 200 or 1000). Starting the capture sooner only lengthens
  `Image capture 1/1 took`. Cause unknown (30 Oct 2026).
* **Task priorities come from the creation order in `app_main()`** (`ww500_md.c`), descending:
  CLI 4, IF 3, IMAGE 2, FAT 1 since 29 Oct 2026. The `*_task_PRIORITY` defines in the task files
  are not used. The image task must stay above the FatFS task: the card driver busy-waits, and
  with FatFS on top the first frame came about 25 to 90 ms later (`2026-10-27_XIP_save_state`).
* **A fault on the AI processor now ends in a reset, not a hang** (13 Oct 2026). Every fault
  handler prints a report (`Entering HardFault interrupt!`, the status registers, the stacked
  `PC` and `LR`), then `>>> Reset after fault`, and a cold boot follows at once. So an unexpected `Cold Boot` in a log may be a fault: search back for the report. The
  `hardfault` console command forces one for testing. A failed `configASSERT()` does the same,
  printing `ASSERT failed: <file>:<line>` first (`assert` forces one). Both need a **clean
  build** after `FreeRTOSConfig.h` or `WW_ASSERT_RESETS` changes, as the kernel is compiled with
  them.
* **A hung AI processor can stay awake for ever with the watchdog still fed** (2 Dec 2026,
  `2026-12-02_errorRecovery`). If a message to the BLE processor loses the I2C TX semaphore, the CLI
  task blocks on its next reply, the IF task waits in I2C RX, and 'Inactivity' is deferred every
  period: no sleep, no console input, and the BLE processor reports "not responding" while pulsing
  WAKE, which an awake AI processor ignores. Only `reset` on the BLE processor (its boot pulses /RST)
  or a power cycle ends it. The CLI now waits at most 6 s, and a stuck IF task (out of IDLE 30 s with
  'Inactivity' arriving) prints `**** IF task stuck ****` and writes a row to `/MANIFEST/ERRORS.CSV`.
  Read that file first on a camera back from the field. Take and give the semaphore only through
  `ifTask_takeI2cTx()` / `ifTask_giveI2cTx()`, and give it back on every path that drops a message.
  `simfault` reproduces it on the bench.
* **Only a message sent for a task that took the I2C TX semaphore gives it back** (#318, 6 Dec 2026).
  The IF task's own sends (`Wake`, `Sleep`, final `selfTest`, `ftx`) use `sendI2CMessage()`; a CLI
  reply or `sendMsgToMaster()` line uses `sendLockedI2CMessage()`. Giving after an own send freed the
  lock of a line still deferred, so the next line overwrote `msgToMasterTx`: lines arrived with one
  message's length and the next one's text (`AI light` lost its result after a wake). And a deferred
  lock-holding message replays first and to the front of the queue (`eventHoldsI2cTx()`): replayed to
  the back, a queued BLE command got ahead and the line was dropped in I2C RX. Timing at wake rarely
  shows either fault on the bench; force the overlap with a temporary hook (thread 2026-12-06_AILight).
* **`capture` and `light` are refused between a cold boot and the first sleep** (13 Oct 2026):
  `Error: no captures until after the first sleep.` A cold boot follows power-on, RESET,
  `reset`, `switchslot` and a firmware update. To capture from a script: let the board sleep
  (`setop 7 5` then `dpd` gives a timer wake 5 s later), then send the command. The first frame
  after a cold boot sometimes never arrived, on both cameras, so this was ruled out
  (`development reports/2026-10-12_cameraErrors/`). They are also refused
  (`Error: going to sleep, try again.`) once the image task has started preparing to sleep (#296).
* **Cold-boot IMX708 first captures fail on images built before 30 Sep 2026**. Every
  in-place retry times out (`Frame timed out - restarting sensor, retry n/5`) and the image
  task then goes Uninitialised. The cause was the I2C address left on the HM0360 by nested
  save/restore calls in `hm0360_md.c` (issue #238), fixed in PR #252. On an older image, or
  to rule it out, **get past one wake cycle before believing a capture or light-sensor
  result**: `setop 7 1`, wait for
  `Wakeup_event = 0x0002 ... RTC Timer`, test, then `setop 7 0`. **op7 is in seconds**, so
  that is a one-second timelapse: the device will capture repeatedly and faster than a
  script polling `getop` can follow, which reads as a counter jumping by two. A slower
  way in that scripts well: `setop 7 5`, then `dpd`.
* **Console sessions**: an untouched boot sleeps after ~1 s; most commands hold the
  device awake ~60 s; the `reset` command deliberately does not. Scripting against this
  has its own rules, see §5.
* **`CONFIG.TXT` is also `STATE_FILE`** (`directory_manager.h`), so the device rewrites it
  on the first sleep and after every `setop`. **A card you prepared stops being that card
  before you can read the result**, and the file you then find is the device's own: all 37
  parameters, comments hoisted to the top, LF endings, RTC-unset timestamp. To test how a
  particular file parses, set the **FAT read-only attribute** on it, which the firmware
  respects, and the card survives the boot intact. Two bench runs were spent measuring the
  device's own file before this was understood.
* **The counters (ops 0 to 4) are only in CONFIG.TXT**; the settings are in the fast-start record too.
  So a damaged CONFIG.TXT zeroes the counters while the settings survive (23 Nov 2026, #297). Since 26 Nov
  2026 the device writes `CONFIG.TMP` and renames it, and a boot that finds only `CONFIG.TMP` uses
  it. A CONFIG.TXT that exists but can't be read is not saved over that wake. A read-only
  CONFIG.TXT now leaves a `CONFIG.TMP` behind at each save, deleted at the next boot. When the
  counters are lost, self-test bit 12 is set and photos start a new `IMAGES.NNN` folder. The
  deployment ID and GPS position come from a flash copy (#298, 27 Nov 2026) whenever CONFIG.TXT
  doesn't give them: damage, no card, a blank card, or a missing `I`/`G` line. An `I`/`G` line on
  the card always wins and overwrites the copy at sleep, so a `setgps` made with no card is lost
  when a card with a `G` line goes back in.
* **With no card, settings live only in the fast-start record in flash** (`xip_state.c`). Since
  31 Oct 2026 it is written at every sleep, card or not; before that, a `setop` with no card was
  lost after one sleep (a `setop 7 300` timelapse stopped at the first wake). When a card goes back
  in, its CONFIG.TXT overrides the record, so a change made with the card out is lost.
* **"SD card missing" can be a card with too little supply** (5 Dec 2026). When the card does not
  answer, MISO (PB3) reads low, so the driver takes 0x00 as the CMD0 reply and prints `Card Ready`,
  then `Failed error = 3` after about 700 ms. An empty slot gives the same log and selftest bit 11.
  The 3 Dec field fault was a cell fitted backwards (pack about 3 V; the card needs 2.7 V, so it
  drops out first). Check the battery before blaming the card. Background:
  `2026-12-03_fileTransferFix/CLAUDE_sd_card_fault.md`; #316 will improve the message, #315 and
  ww-hardware #101 cover the low battery.
* **The periodic AE light check only runs if something consumes it.**
  `aeCheckRequired = lightSensor_isRequired()`, which is true when the flash mode is
  `FLASH_MODE_AE` (**op34**, not op13) or automatic camera switching can happen (op26 = 1
  and the other slot labelled with the opposite camera, `cameraSwitch_isPossible()`). With
  both off, captures come and go with no light check at all. The `light` command is the
  exception and always forces a reading. When it is on, the device also wakes every op24
  minutes (15 by default) to take a throwaway frame and read the AE registers, which is a
  battery cost worth knowing about before enabling it.
* **camreg staged registers** (`RPV3_EX.BIN` etc.) are re-applied after the init tables
  at every sensor init, they override defaults, persist on SD, and survive DPD.
* **Pressure on the HM0360 connector (a camera holder, tape) stops the boot or kills a
  running capture**, and nothing restarts the AI processor afterwards. The HM0360 can stay
  unanswered until a power cycle, since RESET does not reach it. Moving the camera or the
  ribbon is harmless. Unplug the board before reseating a ribbon. See
  `2026-10-11_camera_connector_pressure/` (11 Oct 2026, two boards).

Verified 3 and 4 September 2026 (`2026-09-03_capture_bench_findings/`, `ae_review`
e8b7feb5 and nRF 0.30.48). All were open issues when written; check the issue before
building on any of them:

* **The inactivity detector measures idle time only** (the FreeRTOS idle hook), and a capture
  waiting for a frame is idle. A multi-image capture with a gap above op8 is abandoned in
  DPD and `Captured` never comes; the IF task sends `Sleep` and completes the shutdown
  barrier on its own, because the barrier counts calls, not tasks (#208).
* **A command that reaches the AI processor between Save State and DPD** used to strand it awake
  until a power cycle (#205, fixed 4 Sep 2026: the IF task now defers the inactivity event). A
  settings change in that window was acknowledged and never saved (#207). Since 27 Nov 2026
  `setop`, `setdid`, `setgps` and `md` reply `Error: going to sleep, try again.` from the start of
  Save State, as `capture` and `light` do. The window is up to about 5 s when RTC work is due
  (#296).
* **The nRF forwards any command mid-`txfile` and restarts its packet counter** (ww-hardware
  #33); **`Failed to send` on its console is normal back-pressure** (#35); **the app's
  loopback benchmark never echoes** (#36).
* **A `txfile` download moves one packet per BLE connection event**, about 1.3 KB/s at the
  standard 195 ms. The BLE processor holds the fast 15 to 30 ms interval for a download from
  0.30.57 (ww-hardware #34), and Android then picks 30 ms. Both consoles are quiet for download
  packets: the BLE processor from 0.30.56, the AI processor from #264. `txfile` prints a
  `Download timing` block that splits each packet into AI processor and BLE processor time.
  Since 3 Nov 2026 the AI processor keeps `/IP_INT` high at least 20 ms between packets
  (held-low handshake, see the `/IP_INT` entry below). Before 0.30.57 the BLE
  processor's `we waited Nms` counted retries of about 3 ms, not milliseconds. See
  `2026-10-06_speedImageTx`.
* **The bench nRF runs ww-hardware `dev`, not `main`.** `ver` reports the nRF build, `AI ver`
  the Himax build; cite nRF line numbers from `dev`. **The device lags the branch**: it was
  flashed at 0.30.48 (75406df) and moves only when someone runs the app's firmware update,
  most recently to 0.30.51 on 18 September. Read the version off the device rather than
  assuming it matches the tip.
* **Releasing nRF firmware** is two workflows in ww-hardware, Build BLE Firmware then Upload
  BLE Firmware to Supabase, at the version `version.mk` names. The procedure and its traps
  live in ww-hardware's `.agents/skills/references/build-and-release.md`.
* **A model file that is not a TFLite flatbuffer halts the image task** (#241). `loadmodel`
  copies it to flash, prints `No valid TFLite model in flash` and `TFLM: model = NULL`, and
  the camera then answers commands but never captures or sleeps until a reset. A real model
  has `TFL3` at bytes 4 to 7; on 8 Oct 2026 the dev backend's model 7 v1 was a ZIP (`PK`).

* **In the RP builds every HM0360 access must go through `hm0360_md.c`'s
  `saveMainCameraConfig()`/`restoreMainCameraConfig()`** (added 30 Sep 2026, issue #249). The
  sensor I2C bus is shared: the pair switches the I2C address to the HM0360 and back, and the
  bus speed from 400 kHz (for the RP camera) to the 100 kHz Himax requires for the HM0360 in
  motion detection, and back. It is nesting-safe (`idSaveDepth`). A direct `hx_drv_cis_*` call
  to the HM0360 outside the pair talks to the wrong device or at the wrong speed. #238 cost a
  bench session and a PR round.
* **`/IP_INT` low means "a complete message is waiting"** (3 Nov 2026, ww-hardware
  `2026-11-01_AI_RTC/IP_INT_handshake_spec.md`). `sendI2CMessage()` arms the I2C slave, then drives
  PB11 low; `i2csTxDoneEvent()` (ISR) releases it, or the 4 s no-read timeout. Never drive PB11
  low without a message armed: the BLE processor reads it, and a read with nothing armed gives
  `I2C Error: data unready` and corrupts the next message (header zeroed, ai14). That is why the
  `int` test command was removed. PB11 resets with a weak pull-down (HX6538 datasheet), so
  `ifTask_ipIntInit()` pulls it up at the start of `app_main()`; the boot ROM and bootloader
  (about 50 ms after a wake) are still outside our control. Both processors must be updated
  together, AI processor first.
  `I2C master did not read our I2C message` with the pin low throughout: suspect the BLE processor's
  interrupt, not the AI side. On the nRF52 one PORT pin held at its sense level blocks every other
  (the LoRa DIO1 did, ai17; fixed 3 Nov with both edges on every pin, ww-hardware spec section 9).
* **GPIO0, GPIO1 and GPIO2 each appear on two pins** (PB6/PB9, PB7/PB10, PB8/PB11; HX6538
  datasheet 4.5, note 3), and they are one signal each. In `ww500_md` PB7 is SENSOR_ENABLE
  (GPIO1, `rp_sensor_enable()`), so PB10 must not be made GPIO1 as well (the old blue-LED code
  did that; it was removed on 2 Oct 2026). Found in `ww500_minimal`, 27 Sep 2026. Since 2 Oct 2026
  PB7 is a GPIO output in every build (not with `ENABLESWD`), so PB7 (SWCLK) stops being SWD
  once `checkForCameras()` runs. Since 3 Oct 2026 the cold-boot RTC set (about 1.4 s) comes
  first, so SWD can connect for about 1.4 s after a reset; after a DPD wake the window is short.
* **HM0360 MD registers come in three banks, and MD_CTRL differs between them.** The context A
  (0x354B) and B (0x35A5) MD_CTRL hold the light coefficient in [7:1] and enable in [0]; main
  MD_CTRL (0x2080) has latency select in [5:4]. IIR, latency, MD_CTRL1, ROI_OUT and INT_INDIC
  are main-only and shared. Captures run in context A, sleep and wake in B. The image task
  clears all HM0360 interrupt bits at every frame-ready, so read `INT_INDIC` before that clear.
  Details: `2026-10-23_mdEnhancements` thread, 24 Oct 2026.
* **In the HM0360 build the sensor times a burst itself** (`USE_HM0360_CAPTURE_TIMER` is defined in
  `image_task.c`): one frame, a sleep of the capture interval, repeat, with the MD interrupt enabled
  (`MD_CTRL1` = 0x06) until the last frame. The AI processor takes whichever frame comes after it
  has handled the previous one, so at short intervals most sensor frames, and their MD bits, are
  never seen. Found 24 Oct 2026 after it had been assumed to use the software `captureTimer`.
* **The HM0360 sleep between frames stops at about 1997 ms.** `calculateSleepTime()` (`hm0360_md.c`)
  computes interval x 0x8030 / 1000 and caps it at 0xFFFF, so op 11 (MD frame interval) or an HM0360
  capture interval above that silently runs at about 2 s (noted in `config_file.md`, op 11). Noted by
  Charles, 24 Oct 2026.
* **The MD grid (`ROI_OUT`) of the first image of a burst is always empty**: the HM0360 has no
  earlier frame to compare it with, so only images 2 onwards report motion. The grid that woke
  the device is lost once the warm boot reconfigures the sensor, so `app_main()` saves it right
  after reading `INT_INDIC` (`hm0360_md_saveWakeGrid()`) and the image task reports it after the
  first image. Keep work before the first capture to a minimum (wake latency). 26 Oct 2026.
* **The RTC and the DPD alarm run 2 to 5 % fast, differently on each board, and the RC32K trim
  register does not change the DPD alarm** (it does change the clock while awake, and its default
  differs between chips: 31 and 28 seen). `rtc_cal.c` measures the rate while awake and lengthens
  the alarm instead; `_Tools/sleep_timing.py` times sleeps from a Tera Term log. Timing anything
  with the DWT cycle counter needs the core kept busy: it stops in tickless idle. The RTC alarm
  interrupt works while awake; `hx_drv_rtc_set_alarm()` takes about 316 us. The awake rate
  predicts the sleep: corrected 300 s sleeps lasted 298.7 to 299.7 s on three boards and both
  images. `rtccal` shows the value, `xipstate` the board record. 31 Oct 2026, #245.
* **The RTC stops counting in DPD if RTC0 is masked in the PMU** (`pmu_rtc_mask`), which the code
  did whenever no alarm was set (op 7 = 0): the clock lost the whole sleep. `sleep_mode_enter_dpd()`
  now leaves RTC0 unmasked, so it counts. **`RTC_AIE_OFF` does not stop an old alarm waking the
  camera** through the PMU (an alarm from a timer sleep, then `setop 7 0`: one unwanted timer photo,
  2 Nov 2026), so the alarm is also moved to 2020; it fires only when the RTC equals it.
  Separately, **the first fast read after a DPD wake can return the time at sleep** for part of
  the first second (the driver's `RTC_TIME_AFTER_DPD_1ST_READ_YES` read waits for the
  update, about 900 ms). So photos are stamped from one time reference per wake (`setutc`, else
  the RTC once it has ticked) plus the tick count, never from a bare RTC read (`exif_utc.c`). The
  image file name is made from the same photo time (`dir_mgr_generateImageFilename()`). A photo time
  before 2026 gets no EXIF date (#295), and an image file is never overwritten: if the name is taken
  (2024 times repeat after resets), its last hex digit is stepped (`fileWriteImage()`).
  **Writing the RTC (`hx_drv_rtc_set_time()`) blocks interrupts for 1 to 2 s**: `setutc`
  no longer does it, `exif_utc_before_sleep()` does, at sleep, only when over 10 minutes out or
  before 2025. 1 Nov 2026, #56. Since 25 Nov 2026 (#296) the RTC write and calibration come
  **before** the "Sleep" message (`rtcWorkBeforeSleep()`, image task): the BLE processor treats
  "Sleep" as "in DPD" and its WAKE pulse is ignored until DPD, so "Sleep" must be the last thing
  before DPD. An I2C command during the write or the calibration waits and arrives intact.
