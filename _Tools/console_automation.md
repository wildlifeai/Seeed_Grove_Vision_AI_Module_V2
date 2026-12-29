# Console automation: one logger per board, shared by Tera Term and Claude

#### File: `console_automation.md`
#### Path: `_Tools/console_automation.md`
#### Author: `Claude (Opus 5.5)`, for `Charles Palmer`
#### Date: 23 December 2026, updated 30 December 2026 (typing guard, reconnect, `ww_bench.py`, rules for every test)

## In short

- **The problem:** only one program can hold a COM port. Charles wants to watch a board in Tera Term, and Claude wants to log everything and send commands from scripts, at the same time.
- **The answer:** `_Tools/console.py` holds the COM port, writes every line with a timestamp to a log file, and serves the console on a local TCP port. Tera Term connects to that TCP port instead of the COM port; Claude's scripts connect to the same port with `_Tools/console_send.py`. Everything the board sends goes to every client; anything a client types goes to the board.
- **Set up in Tera Term:** File > New connection > TCP/IP, host `localhost`, the logger's port, service "Other"; turn **local echo on**; name the window in Setup > Window.
- **Copied from the TrapMesh project** (`D:\Development\TrapMesh\tools\`) on 23 December 2026 and adapted to the WW500 the same day: two processors at different speeds, only the AI processor has a command line, typing paced for its one-character receive buffer, DTR and RTS held low, logs in the thread's folder (section 6).

- **Since 30 December 2026** the logger refuses to type while the camera is asleep or starting (section 1),
  reconnects by itself if the COM port goes away, and keeps Windows awake. `_Tools/live_view.py` can run
  through it, and `_Tools/ww_bench.py` has the steps every test needs (section 7). **Follow the rules in
  section 8 for every bench test.**

## 1. Starting a logger

Windows Python is needed (`python.exe`, with `pyserial`): a WSL process cannot open COM ports.

```
python.exe _Tools/console.py --board ai  --port COM4  --logdir "<thread folder>\logs"
python.exe _Tools/console.py --board ble --port COM13 --logdir "<thread folder>\logs"
```

| Option | Default | Meaning |
|---|---|---|
| `--board` | (required) | `ai`: the AI processor (HX6538), 921600 baud, typed 30 ms per character. `ble`: the BLE processor (nRF52832), 115200, log output only |
| `--port` | (required) | The COM port: check which is which every session (section 6) |
| `--baud` | the board's | Override the speed |
| `--char-ms` | the board's | Override the gap between typed characters |
| `--tcp` | 4000 + the COM number (COM13: 4013) | The TCP data port; the control port is this + 100 (4113). The port tells you the COM port |
| `--name` | `AI` or `BLE` | Log file prefix: `<name>_<YYMMDD_HHMMSS>.log` |
| `--logdir` | (required) | The thread's logs folder, as a Windows path (`wslpath -w` from WSL) |
| `--allow-sleep` | off | Let Windows sleep while the logger runs. By default it is kept awake, with no setting changed |

- The port opens with DTR and RTS held low: pyserial's default DTR reset the bench board's adapter.
- Each line in the log has the PC's time to the millisecond, in Tera Term's own log format (`[2026-12-10 07:29:20.471] ...`). Colour codes, NULs and blank lines are removed in the file, not on the screen. Text sent to the board is logged as lines starting `>> `.
- The log file is flushed after every line, so it can be read (with `tail`, `grep` or the analysis tools) while the board runs.
- **The typing guard (AI processor only).** The logger follows the camera's own output and types only
  while its console is up: from `Starting CLI Task` until it sleeps or restarts. Anything typed at
  another moment, from a script or from Tera Term, is not sent; the log and every window say
  `NOT TYPED '<text>'` and why. On 30 December 2026 the live viewer typed between the two starts that
  a RESET press causes, and the camera stopped in the bootloader's update menu. Two ways past it:
  - `console_send.py --unlock`, if the logger was started while the camera was already awake and has
    not seen its prompt yet. It lasts until the camera next sleeps or restarts.
  - `console_send.py --leave-menu`, to reboot a camera that is in the update menu.
- **If the COM port goes away** (adapter unplugged, PC slept), the logger says so, waits, and carries on in
  the same log when it returns. What the camera sent meanwhile is missing.
- Pictures from `preview 1` are shortened in the log file (`<48213 characters of picture>`), not on the
  TCP port.
- Stop with Ctrl+C, or by ending the process. Started detached (as Claude does), it keeps running when the terminal closes.

## 2. Tera Term

1. **File > New connection > TCP/IP:** host `localhost`, TCP port the logger's (for example 4013), **service "Other"** (not Telnet: Telnet negotiation bytes would reach the board).
2. **Setup > Terminal: Local echo on.** Over TCP, Tera Term does not see the board echo what you type, so without local echo your typing is invisible.
3. **Setup > Window: Title** sets the text in the window's header bar. Name each window after its board and port (for example `VN4M root 4013`), so several boards are easy to tell apart.
4. Save with Setup > Save setup to a `.ini` per board if wanted, to open the same connection next time.
5. Tera Term's own logging is not needed: the logger keeps the log.

Several Tera Term windows, and Claude's scripts, can be connected to one board at once.

## 3. Sending commands and markers from scripts

```
python.exe _Tools/console_send.py --tcp 4004 "ver"
python.exe _Tools/console_send.py --tcp 4004 "slots" --until "Active slot"
python.exe _Tools/console_send.py --tcp 4004 "slots" --after "Starting CLI Task" --until "Active slot" --timeout 600
python.exe _Tools/console_send.py --tcp 4004 --wait "Reset by watchdog" --timeout 120
python.exe _Tools/console_send.py --tcp 4004 --mark "Test 1 start"
python.exe _Tools/console_send.py --tcp 4004 --newlog stepB
python.exe _Tools/console_send.py --tcp 4013 --listen 60
python.exe _Tools/console_send.py --tcp 4004 --status
```

- Prints every line received until the `--until` pattern matches, or `--quiet` seconds pass with nothing, or `--timeout`. Exit status 0 if matched (or no pattern), 1 on timeout, 2 if the logger could not be reached, 3 if the logger refused to type the command.
- **`--mark`** writes `==== <text>` into the log and shows a magenta `[PC hh:mm:ss] <text>` line in every Tera Term window, so a person watching sees what the scripts are doing, and scripts can find a run in the log by its marker.
- **`--after <regex>`** waits for a line, then types at once; **`--wait <regex>`** waits and sends nothing.
- **Each command is sent as Ctrl-C, then the command, then `\r\n`.** Ctrl-C clears stray characters; the CLI runs a command on `\n`. `console.py` paces the typing, so a whole line is safe.

## 4. The control port (TCP port + 100)

One line per command, for scripts (used by `console_send.py`):

| Command | Effect |
|---|---|
| `mark <text>` | as `--mark` above |
| `newlog <name>` | close the log and start `<name>_<time>.log` |
| `status` | reply with the camera's state (`waiting`, `ready`, `asleep`, `starting`, `menu`, `released`, `port-lost`), the COM port, the log file's path and byte counts |
| `unlock`, `leavemenu` | as `--unlock` and `--leave-menu` in section 1 |
| `release` | close the COM port (log and TCP clients stay), so another program can use it, for example a programmer loading over a serial bootloader |
| `reopen` | open the COM port again. `reopen ready` if you have just seen the console start, so typing is allowed at once |

## 5. Keeping runs alive

- **Windows Modern Standby** can stop everything during a long run even with sleep set to never (seen in TrapMesh, 15 December 2026). For long runs, keep Windows awake. `console.py` does this itself since 30 December 2026. Without it, use a PowerShell script (TrapMesh keeps it at `C:\Users\Public\keepawake_trapmesh.ps1`; it changes no settings and works only while it runs):

```
$sig = '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint esFlags);'
$k = Add-Type -MemberDefinition $sig -Name KA -Namespace W -PassThru
while ($true) { [void]$k::SetThreadExecutionState([uint32]"0x80000003"); Start-Sleep -Seconds 50 }
```

  Start it detached from WSL with `nohup setsid powershell.exe -NoProfile -ExecutionPolicy Bypass -File <script>`, and stop it after the run.
- A Windows restart ends the loggers, and an unplugged USB hub leaves a gap: check the log's last lines before trusting a run.
- Logs can grow to tens of MB over days: read them with `grep`, `tail` and analysis scripts, never whole.

## 6. In this project

**Charles's bench (23 December 2026):**

| Processor | Speed | COM port | Tera Term port | Command line |
|---|---|---|---|---|
| AI processor (HX6538), connector J2 | 921600 | COM4 | 4004 | Yes |
| BLE processor (nRF52832), connector J5 | 115200 | COM13 | 4013 | No, log output only |

**Victor's bench (30 December 2026):** AI processor COM6 (Tera Term port 4006), BLE processor COM5 (4005).

- **Check which port is which every session.** They move between adapters, and a wrong guess shows as garbage at the wrong speed (on 23 December the AI processor's boot arrived on COM4, which had been guessed as the BLE processor). Both ports are silent while the AI processor sleeps, so the first boot or wake tells you.
- **Logs go in the thread's folder,** `_Documentation/development reports/<thread>/logs`. They are evidence: `.gitattributes` keeps their line endings.
- **The AI processor never wakes on serial input.** A command reaches it only after a boot or a wake: use `--after "Starting CLI Task"`, or ask for a RESET press. A keystroke in the first ~30 ms after a reset leaves it in the bootloader's menu, so `--after` waits for the CLI.
- **Typing on its console extends its time before sleep to 60 seconds.** So `reset` (which happens at the next sleep) takes a minute: send `reset` then `dpd`. Finish any script with `dpd`, so the board is not left awake.
- **Loading both images from the SD card** (`/MANIFEST`), 23 December 2026: after a RESET, `firmware R….IMG`, `reset`, `dpd`; wait for `Starting CLI Task`; `firmware H….IMG`, `reset`, `dpd`; wait again; `slots` should show both cameras labelled.
- **XMODEM through the bootloader** needs the port: send `release` to the control port first and `reopen` after. `bench_daemon.py` and `ww500_ship_check.py` do the X-Modem catching (`.agents/skills/references/bench.md`).

## 7. The steps every test needs: `ww_bench.py`

Use it instead of writing them again, or copying them from an old test's folder.

```
python _Tools/ww_bench.py --tcp 4006 record --out <test folder>/before.json
python _Tools/ww_bench.py --tcp 4006 restore <test folder>/before.json
python _Tools/ww_bench.py --tcp 4006 flash --rp3 R6C30A01.IMG --hm0360 H6C30A02.IMG
```

- Each waits for a wake or a RESET press if the camera is not awake (`--wait`, 600 s by default).
- **`restore`** leaves the firmware's own counters alone (photo number, folder number, boot counts, the saved
  exposure), so new photos never reuse old names.
- **`flash`** loads both images by X-Modem, borrowing the port from the logger and giving it back. It puts each
  image in its own camera's slot, boots both to label them, and checks the version each one reports. Ask the
  camera's owner first.

In a test script:

```python
from ww_bench import Bench
cam = Bench(4006)
cam.wait_ready(600)                        # a wake or a RESET press
with cam.settings({24: 1, 26: 1}):         # sets and checks them, puts the old values back at the end
    cam.mark("Victor: door shut")
    p = cam.pos(); cam.cmd("dpd")
    print(cam.wait(r"AE light check: .*", 90, p))
cam.cmd("dpd")
```

`python3 -m pytest _Tools/test_shared_bench.py` checks these tools against a simulated camera, with no
hardware (Linux or WSL). Run it after any change to them.

## 8. Rules for every bench test

1. **Work on the PC that has the cable.** An agent running in the cloud cannot open a COM port: it needs a
   session on that PC.
2. **One tester per camera.** Run `console_send.py --status` first. If a logger is already running, ask who is
   using it.
3. **Start both loggers,** with the logs in the test's own folder.
4. **Record the starting state** with `ww_bench.py record`.
5. **Type through the logger only,** never on the COM port directly. The live viewer too: `live_view.py --tcp 4006`.
6. **Mark every physical action when it happens** (door shut, camera moved, hand waved) with `--mark`. A result
   that depends on an action nobody marked is not evidence: on 30 December 2026 a closet test had to be thrown
   out because the camera had been moved and the log did not say so.
7. **Put the settings back,** check them, send `dpd`, and say when the camera can be unplugged.
8. **Look through a log before committing it.** This repository is public, and the BLE processor's log has the
   camera's name and its LoRaWAN device ID (DevEUI).
