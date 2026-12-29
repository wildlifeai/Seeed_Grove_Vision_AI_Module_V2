# Driving the bench from a script

How to reproduce on real hardware rather than reasoning about it, and the traps in the
instrumentation itself.

**Start here: `_Tools/console_automation.md`.** Every bench test goes through the shared logger
(`_Tools/console.py`), and its section 8 has the rules for every test: who is using the camera, recording
its settings, marking physical actions, putting it back. `_Tools/ww_bench.py` already has the steps below
(wait for a start, send, set and restore op params, load both images): use it, do not write them again.

# 5. Driving the bench from a script

Section 4 is what the hardware does; this is what your script must do about it. Each of
these has cost a session, and a human at a terminal meets almost none of them. Knowing
the fact is not enough, the timing has to be built in.

* **Send `setop 8 60000` the instant you see `Starting CLI Task`**, before any drain,
  sleep, or banner parsing. On default settings the board sleeps about 2.5 s after the
  console starts, and a bare keystroke does not hold it (2 Oct 2026, op8 = 1000 ms, empty SD
  card: the keystroke was echoed and the board slept anyway). Miss it and every command
  returns nothing, which looks exactly like a dead port rather than a sleeping device. Put
  op8 back (`setop 8 1000`, or the deployment's value) before the board is left to sleep.
  The running countdown keeps the old period, and the app's live monitor polls every 60 s,
  so with the app connected a board left at 60000 never sleeps and motion detection never
  arms (8 Oct 2026). Send `dpd` to put it to sleep.
* **`read <file>` prints only up to the first zero byte**, so it cannot show a JPEG's EXIF.
  Read the card on a PC.
* **Arm the script first, then ask for the reset.** The device does not wake on serial
  input, so opening the port and sending has already lost. Wait for the boot banner.
* **Probe for the console port every session; never hard-code it.** It moves between
  adapters. The wrong one is the BLE UART at a different baud, which returns plausible
  garbage rather than silence, so you cannot tell by whether bytes arrive.
* **Log "no response" explicitly** after each command, so a sleeping device is
  distinguishable from a quiet one when you read the transcript back.
* **Send a `\r\n` keepalive between commands** in long sequences.
* **X-Modem: start `xmodem_send.py` first, then reset.** It drives the handshake itself
  and prints `Please press reset button!!` when it wants the reset. The ROM bootloader
  listens for only 30 ms, so a script must be sending already: stream `1` continuously,
  as `_Tools/ww500_ship_check.py` does. After a burn, answer `Do you want to end file
  transmission and reboot system? (y)` with `y` while still streaming and the next window
  is caught too, so two images need one RESET press.
* **Start streaming only once the reboot is under way.** The streamed `1`s count as console
  typing and hold the board awake, so after `reset` + `dpd` wait for `>>> Reset by watchdog`
  before streaming. And when asking for a RESET press, act only on a `Cold boot`: the hand
  reaching for the button can set off a motion wake first, and the press then kills a
  transfer already running (30 Sep 2026).
* **Only a boot that prints `Cold boot` opens the bootloader's 30 ms window**: power-on, RESET,
  the watchdog reset after `reset` + `dpd`, or the BLE processor resetting the AI processor. A
  wake from DPD (timer, motion, or the BLE processor waking it for a command) has no window, so
  the stream only types `1`s into the console. While the stream runs, the AI processor does not
  answer the BLE processor either (#285): `setutc` goes unanswered, and the BLE processor reports
  `AI processor not responding` and drops the next command, including an `AI reset` sent to start
  a flash (29 Nov 2026).
* **To cold-reset the AI processor with no hand at the board, send `reset` from the app** (no
  `AI ` prefix) and disconnect. The BLE processor restarts once the phone has gone and any LoRaWAN
  join attempt has ended (10 s and 2 min on 29 Nov 2026), and resets the AI processor as it boots
  (ww-hardware 0.30.60 and later), which the stream catches. The camera then advertises only
  after its middle button is pressed.
* **A RESET press resets the AI processor twice** with ww-hardware 0.30.60 and later: the BLE
  processor restarts too and resets the AI processor about 2 s later, which cuts off a transfer
  already started. Keep streaming for 4 s after the first catch and catch the second start if it
  comes, as `_Tools/bench_daemon.py` does (27 Nov 2026). `_Tools/ww500_ship_check.py` does not
  do this yet.
* **To score a model on fixed frames, `nnfiles <folder>`** runs it on raw 640x480 frames from the
  SD card and writes `RESULTS.CSV` (scores and ms per frame); `_Tools/nnfiles_prepare.py` makes
  the frames. Runbook `_Documentation/nn_files_bench.md`. Not while the app transfers a file.
  The rat and cat challenges' models live on the team drive, never in this public repo (some
  trained on non-commercial photos). The camera detects when class 1's percentage is at least op 16
  (0 to 100, default 60; #270, 6 Nov 2026), so choose op 16 from the class 1 `pct` column of
  `RESULTS.CSV`. To see whether a model's outputs are probabilities (it ends
  in softmax) or logits, run `_Tools/tflite_inspect.py` on its `.TFL`: the person model `20V1` and
  the two example models give probabilities.
* **For a batch of boards, use `_Tools/ww500_ship_check.py`** (runbook
  `_Documentation/pcb_batch_flashing.md`): both images, a photo from each camera, one
  button per board.
* **`PYTHONIOENCODING=utf-8` for any serial or flashing tool.** `xmodem_send.py`'s
  progress bar uses a block character cp1252 cannot encode, and the exception lands
  **mid-flash**. Re-running recovers, since the bootloader is in a separate flash region.
* **To command a sleeping device from a script, drive the app's Engineer Console over
  adb**: `adb shell input text` (spaces as `%s`), wait about 1.5 s for the text to land,
  then tap send. It wakes the device, and its typed line bypasses the app's queue, so it
  can land mid-transfer when a test needs that. The device never wakes on serial input.
* **While the device is awake, the Himax console works from a script**, with three rules:
  one character every 30 ms (the receive buffer holds one), end with `\r\n` because the CLI
  runs a command on `\n` only (a bare `\r` does nothing, which looks like a dead console),
  and send Ctrl-C first to clear stray characters. Open the port with DTR and RTS held low:
  pyserial's default DTR reset the bench board's adapter, although neither line reset the
  PCBs flashed on 25 September 2026.
* **Preview frames (`preview 1`) arrive with other prints inside them.** On the HM0360
  image the report to the BLE processor lands in every frame, so parsing each line as JSON
  drops them all. Rebuild the JPEG from the base64 runs of 100+ characters between
  `"image": "` and `"}}` and keep it only if it fully decodes (`ww500_ship_check.py`).
* **The board's RESET reboots both processors.** To reboot only the AI processor, type
  `reset` then `dpd` on its console (a watchdog reset), or let a motion wake do it. After a
  RESET, act only on a `Cold boot` banner: a WAKE or motion boot just before it looks the same,
  and the hand reaching for the button can set one off.
* **Ask for the board to be unplugged before anyone reseats a camera ribbon.** On 11 Oct 2026 a
  ribbon moved with the power on hung the 2nd bootloader until a power cycle, and pressure on
  the HM0360 connector stops the boot or kills a running capture (`development reports/
  2026-10-11_camera_connector_pressure/`). `_Tools/ww500_ship_check.py`'s photo buttons
  report a disconnected camera, a garbled console or a boot that never starts.
* **A keystroke in the first ~30 ms after a reset leaves the board in the 2nd bootloader's
  menu** (`[1] Xmodem download and burn FW image`) and the app never starts. Send `0` to
  reboot from the menu; no RESET needed. After `reset` + `dpd`, wait for `>>> Reset by
  watchdog` before flooding for X-Modem: the flood counts as console typing and holds the
  board awake.
* **To make the BLE processor stop reading the AI processor, send `dfu` from the app and
  disconnect.** It stays in its bootloader for 2 minutes, then restarts its app. DTR and RTS
  on its UART do not reset it.
* **Never stop reading the Himax port, even for a second.** At 921600 baud a boot overflows
  the Windows serial buffer during a plain `time.sleep()`, and the lost chunk reads like the
  firmware skipping steps (a line cut mid-word, then later events). Wait by pumping the port.
  Cross-check a suspicious gap against the nRF log before calling it a firmware fault.
* **Three-way logging** (`bench_log.py`, light sensor thread) is what makes a cross-processor
  finding provable: app over `adb logcat`, nRF and Himax consoles in one file. Its stamps are
  read time and the nRF flushes its deferred log in bursts, so order events by the Himax
  lines. Strip NULs (`tr -d '\000'`) from any excerpt before committing it, or git stores it
  as binary.

* **The device clock is not a stopwatch.** Time every measurement with the PC's clock: the
  AI processor's clock runs about 5 % fast in DPD (#299; #245 measures it but only corrects the
  sleep alarm), and goes back to 2024 on every restart (#152). Since 1 Nov 2026 (#56) it keeps
  running through DPD; before that it stopped for the whole sleep after a motion or BLE wake.
* **`Can't send UTC` after `BLE and AI time differ by ... too much!`** means the BLE
  processor has no time of its own, which happens after its own restart or firmware update.
  Give it one with `setutc <UTC>` from the app (no `AI ` prefix) before any test that
  depends on photo times.
* **`AI txfile <name>` looks only in the current images folder**, which moves on every 100
  photos (`IMAGES.000` to `IMAGES.001`; the boot log's `Retaining existing images directory`
  line names it). An older photo needs its full path, but the app only reassembles a
  download asked for by bare name, so pick a recent photo for a download test.
* **Driving the app over adb**: the phone needs Developer options, Stay awake (the user's
  setting to change, not ours); a locked phone stops the heartbeat and the nRF drops the
  link after 60 s. The camera advertises only after its middle button is pressed, so adb
  alone cannot reconnect: ask. `ec.py` and `ec2.py` in `2026-10-02_todo_rebench/` type into
  the Engineer Console, the second sending a follow-up command a set time after the first.
* **The app's Motion Detection test leaves op9 (LED brightness) and op13 (flash LED) at the
  test's values** (ww-mobile-app #387). Check `AI getop -1` after it and put them back.
* **Shared consoles (23 Dec 2026)**: `_Tools/console.py` holds a COM port, logs it with PC
  timestamps into the thread's `logs` folder, and serves it on TCP (4000 + the COM number), so
  Charles watches in Tera Term while Claude sends with `_Tools/console_send.py` and reads the log.
  `--board ai` types 30 ms per character. Typing extends the AI processor's time before sleep to
  60 s, so `reset` needs `dpd` after it. Since 30 Dec 2026 it also refuses to type while the
  camera sleeps or starts, reconnects when the COM port comes back, and serves `live_view.py`
  (`--tcp`). Never take a boot banner as a reply: on 30 Dec the viewer took `WW500` in the boot banner
  as the reply to its `ver`, and typed into the second start of a RESET press. Ports, the image-loading sequence and Tera Term set-up:
  `_Tools/console_automation.md`.
* **Older bench driver**: `_Tools/bench_daemon.py`, replaced by the shared logger and `ww_bench.py`
  for new tests, because nobody can watch or type while it runs. It holds both consoles open, logs them with
  timestamps and runs a command file (type, catch the next boot, flash both images, wait for a
  regex). The 2 Oct 2026 copy in `2026-10-02_todo_rebench/` misses the second reset above.
  `merge3.py` there merges the Himax, nRF and app logs into one timeline. Each carries its own
  usage notes.

Windows shell, unrelated to the hardware but the same class of silent failure:

* **`MSYS_NO_PATHCONV=1`** for git revspecs (`origin/dev:path`) and for `/tmp` paths passed
  to WSL. MSYS rewrites them into Windows paths and git then reports "not a valid object
  name" about a path you never typed.
* **Write multi-line WSL scripts to a file** and run `wsl bash /tmp/x.sh`. Passing them as
  `wsl -- bash -c '...'` mangles them: variables arrive empty, the script runs in the wrong
  directory, and it still exits 0.
* **Scripts that read or write issue and PR bodies must use UTF-8 everywhere**:
  `encoding="utf-8"` on every `open()` and `subprocess.run()`, and `PYTHONIOENCODING=utf-8`
  for anything printed. Python's default on this PC is cp1252, which turned the ellipsis, dash,
  arrow and section-sign characters into three-byte junk in three issue bodies on 2 Oct 2026
  (repaired the same day).
