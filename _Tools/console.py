"""
console.py: serial console logger for the WW500's two processors, shared with Tera Term over TCP.

Author: Claude (Opus 5.5), for Charles Palmer
Date:   10 December 2026 (TrapMesh); adapted for the WW500 23 December 2026;
        typing guard, reconnect and keep-awake added 30 December 2026

Run with Windows Python (a WSL process cannot open COM ports), one logger per processor:
    python.exe _Tools/console.py --board ai  --port COM13 --logdir <thread>/logs   (921600, TCP 4013)
    python.exe _Tools/console.py --board ble --port COM4  --logdir <thread>/logs   (115200, TCP 4004)

--board sets the speed and the typing pace (see BOARDS below); --baud and --char-ms override them.
See _Tools/console_automation.md.

What it does:
- Holds the COM port (only one program can), with DTR and RTS held low: pyserial's default DTR
  reset the bench board's adapter (bench.md).
- Writes every line received, with a PC timestamp to the millisecond, to
  <logdir>/<name>_<YYMMDD_HHMMSS>.log. Colour codes, NULs and blank lines are removed in the
  file. Text sent to the board is logged too, as lines starting ">> ".
- Types to the board one character at a time, --char-ms apart: the AI processor's receive buffer
  holds one character, so a whole line sent at once loses characters (30 ms each, bench.md).
- Serves the console on localhost:<tcp>, raw TCP. The port defaults to 4000 + the COM number
  (COM13 -> 4013, COM4 -> 4004, from 13 December 2026), so the port tells you the COM port.
  Tera Term: File > New connection > TCP/IP, host localhost, port 4013, service "Other" (not Telnet). Everything the
  board sends goes to every connected client, colours included; anything a client types goes to
  the board. Several clients at once: Charles in Tera Term and Claude's scripts.
- AI processor only: refuses to type until the camera's console is up (the Guard class). A
  character that arrives while the camera starts leaves it in the bootloader's update menu. Refused
  text is logged as "NOT TYPED" and every connected terminal sees why.
- If the COM port goes away (adapter unplugged, PC slept), waits for it and carries on in the same
  log.
- Keeps Windows awake while it runs (no setting is changed). --allow-sleep turns that off.
- Control port localhost:<tcp + 100> (COM13: 4113), one line per command:
      mark <text>     write "==== <text>" into the log (to label a test), and show it to every
                      connected terminal as a magenta "[PC hh:mm:ss] <text>" line, so a person
                      watching in Tera Term sees what the scripts are doing
      newlog <name>   close the log file and start a new one named <name>_<time>.log
      status          reply with the camera's state, the log file path and the byte counts
      unlock          allow typing now, when you know the console is up but the logger has not seen
                      it start. Lasts until the camera next sleeps or restarts
      leavemenu       if the camera is in the bootloader's update menu, send the 0 that reboots it
      release         close the COM port (log and TCP clients stay), so another program can use it,
                      for example xmodem_send.py loading an image through the bootloader
      reopen          open the COM port again after release. 'reopen ready' if you have just seen
                      the console start, so typing is allowed at once
  Used by _Tools/console_send.py.

Stop with Ctrl+C. The log file is flushed after every line.
"""

import argparse
import ctypes
import datetime
import os
import queue
import re
import socket
import sys
import threading
import time

import serial   # pyserial

ANSI_RE = re.compile(rb"\x1b\[[0-9;]*[A-Za-z]")
IAC = 0xFF

# The WW500's two consoles. Only the AI processor has a command line.
BOARDS = {
    "ai":  {"baud": 921600, "char_ms": 30, "name": "AI", "guard": True},     # HX6538, connector J2
    "ble": {"baud": 115200, "char_ms": 0,  "name": "BLE", "guard": False},   # nRF52832, log output
}

CLIENT_QUEUE_MAX = 5000        # chunks waiting for a client that has stopped reading, then it is dropped
IMAGE_RE = re.compile(r"[A-Za-z0-9+/=]{200,}")      # the base64 picture in a 'preview 1' line


class Guard:
    """Follows the AI processor's own output to know when typing is safe.

    Only READY lets characters through. The bootloader takes any character in the 30 ms after a
    cold start as a request for its update menu, and a RESET press starts the camera twice about
    0.5 s apart, so even the first start's banner does not mean the console is up."""
    WAITING, READY, ASLEEP, STARTING, MENU = "waiting", "ready", "asleep", "starting", "menu"
    WHY = {
        WAITING: "the logger has not seen the camera's console yet. It types after the next wake or "
                 "RESET. If you know the console is up, use console_send.py --unlock",
        ASLEEP: "the camera is asleep, and typing does not wake it",
        STARTING: "the camera is starting. Wait for 'Starting CLI Task'",
        MENU: "the camera is in the bootloader's update menu. Use console_send.py --leave-menu",
    }
    RULES = (                                   # first match wins
        (re.compile(r"\[1\] Xmodem download and burn"), MENU),
        (re.compile(r"1st BL Modem Build|waiting input key|Reset by watchdog"), STARTING),
        (re.compile(r">>> Entering DPD"), ASLEEP),
        (re.compile(r"Starting CLI Task"), READY),
    )

    def __init__(self, enabled):
        self.enabled = enabled
        self.state = self.WAITING if enabled else self.READY

    def line(self, text):
        """Takes one received line. Returns True if the state changed."""
        if not self.enabled:
            return False
        old = self.state
        for pattern, state in self.RULES:
            if pattern.search(text):
                self.state = state
                break
        else:
            if self.state == self.WAITING and text.startswith("cmd> "):
                self.state = self.READY         # the logger was started while the camera was awake
        return self.state != old

    def set(self, state):
        if self.enabled:
            self.state = state

    def open(self):
        return self.state == self.READY

    def why(self):
        return self.WHY.get(self.state, "")


def keep_awake():
    """Asks Windows to stay awake for the next minute or so. Changes no setting."""
    if os.name == "nt":
        ctypes.windll.kernel32.SetThreadExecutionState(ctypes.c_uint(0x80000003))


def timestamp():
    """PC time in the same form as Tera Term's log: 2026-12-10 07:29:20.471"""
    now = datetime.datetime.now()
    return now.strftime("%Y-%m-%d %H:%M:%S.") + "%03d" % (now.microsecond // 1000)


def strip_telnet(data):
    """Removes Telnet IAC sequences (3 bytes each), in case a client connects in Telnet mode."""
    if IAC not in data:
        return data
    out = bytearray()
    i = 0
    while i < len(data):
        if data[i] == IAC and i + 2 < len(data):
            i += 3
            continue
        out.append(data[i])
        i += 1
    return bytes(out)


class Console:
    def __init__(self, args):
        self.args = args
        self.lock = threading.Lock()          # log file and client list
        self.clients = {}                     # socket -> queue of bytes for its sender thread
        self.guard = Guard(BOARDS[args.board]["guard"])
        self.partial = b""
        self.rx_bytes = 0
        self.tx_bytes = 0
        self.log = None
        self.log_path = None
        self.write_lock = threading.Lock()    # one client types at a time, paced
        self.ser = serial.Serial()
        self.ser.port = args.port
        self.ser.baudrate = args.baud
        self.ser.timeout = 0.05
        self.ser.dtr = False                  # set before open, so the lines never rise
        self.ser.rts = False
        self.ser.open()
        self.want_release = threading.Event()   # set by 'release', cleared by 'reopen'
        self.released = threading.Event()       # set by serial_loop once the port is closed
        self.reopen_state = Guard.WAITING       # what the guard assumes after 'reopen'
        self.open_log(args.name)

    # ---- log file --------------------------------------------------------------------------

    def open_log(self, name):
        os.makedirs(self.args.logdir, exist_ok=True)
        stamp = datetime.datetime.now().strftime("%y%m%d_%H%M%S")
        path = os.path.join(self.args.logdir, "%s_%s.log" % (name, stamp))
        with self.lock:
            if self.log:
                self.log.close()
            self.log = open(path, "a", encoding="utf-8", newline="\n")
            self.log_path = path
        self.write_line("==== console.py: %s at %d baud, %d ms per character typed, log %s"
                        % (self.args.port, self.args.baud, self.args.char_ms, path))
        print("Logging to " + path, flush=True)

    def write_line(self, text):
        with self.lock:
            self.log.write("[%s] %s\n" % (timestamp(), text))
            self.log.flush()

    def log_received(self, data):
        """Splits received bytes into lines; writes each non-blank line with a timestamp.
        Pictures from 'preview 1' are shortened in the file: they are 50 KB a line."""
        self.partial += data
        while b"\n" in self.partial:
            line, self.partial = self.partial.split(b"\n", 1)
            line = ANSI_RE.sub(b"", line).replace(b"\r", b"").replace(b"\x00", b"")
            if line.strip():
                text = line.decode("utf-8", errors="replace")
                self.guard.line(text)
                if '"image"' in text:
                    text = IMAGE_RE.sub(lambda m: "<%d characters of picture>" % len(m.group(0)), text)
                self.write_line(text)

    # ---- serial to clients ------------------------------------------------------------------

    def serial_loop(self):
        while True:
            if self.want_release.is_set():
                # Closed and opened here only, so a read is never cut off by another thread.
                self.ser.close()
                self.write_line("==== console.py: %s released" % self.args.port)
                self.released.set()
                while self.want_release.is_set():
                    time.sleep(0.05)
                self.guard.set(self.reopen_state)
                if self.open_port():
                    self.write_line("==== console.py: %s reopened" % self.args.port)
                else:
                    self.port_lost("could not be reopened")
                self.released.clear()
                continue
            try:
                # Return as soon as anything arrives, so the guard sees a restart without delay
                data = self.ser.read(max(1, self.ser.in_waiting))
            except (serial.SerialException, OSError, TypeError) as e:
                self.port_lost(e)
                continue
            if not data:
                continue
            self.rx_bytes += len(data)
            self.log_received(data)
            with self.lock:
                clients = list(self.clients)
            for c in clients:
                self.send_client(c, data)

    def open_port(self):
        try:
            self.ser.open()
            return True
        except (serial.SerialException, OSError):
            return False

    def port_lost(self, why):
        """The COM port has gone: say so, then wait for it and carry on in the same log."""
        self.guard.set(Guard.WAITING)
        try:
            self.ser.close()
        except (serial.SerialException, OSError):
            pass
        self.write_line("==== console.py: %s lost (%s), waiting for it to come back" % (self.args.port, why))
        self.show("%s lost, waiting for it to come back" % self.args.port)
        while not self.want_release.is_set():
            if self.open_port():
                self.partial = b""
                self.write_line("==== console.py: %s is back. Anything sent meanwhile is missing" % self.args.port)
                self.show("%s is back" % self.args.port)
                return
            time.sleep(0.5)

    # ---- data port: clients to serial -------------------------------------------------------

    def send_client(self, c, data):
        """Queues bytes for a client. Never waits: a client that stops reading must not stop the log."""
        q = self.clients.get(c)
        if q is None:
            return
        try:
            q.put_nowait(data)
        except queue.Full:
            self.drop_client(c)

    def client_sender(self, c, q):
        while True:
            data = q.get()
            if data is None:
                return
            try:
                c.sendall(data)
            except OSError:
                self.drop_client(c)
                return

    def drop_client(self, c):
        with self.lock:
            q = self.clients.pop(c, None)
        if q is not None:
            try:
                q.put_nowait(None)
            except queue.Full:
                pass
        try:
            c.close()
        except OSError:
            pass

    def client_loop(self, c, addr):
        self.write_line("==== console.py: client %s:%d connected" % addr)
        sent = b""
        while True:
            try:
                data = c.recv(1024)
            except OSError:
                data = b""
            if not data:
                break
            data = strip_telnet(data)
            if not data:
                continue
            typed = self.type_bytes(data)
            self.tx_bytes += typed
            if typed < len(data):
                self.refused(data[typed:])
            # Log what was sent, a whole line at a time.
            sent += data[:typed]
            if typed < len(data):
                sent = b""
            while b"\n" in sent or b"\r" in sent:
                cut = min(i for i in (sent.find(b"\n"), sent.find(b"\r")) if i >= 0)
                line, sent = sent[:cut], sent[cut + 1:]
                line = bytes(ch for ch in line if ch >= 32 or ch == 9)   # Ctrl-C and other controls
                if line.strip():
                    self.write_line(">> " + line.decode("utf-8", errors="replace"))
        self.drop_client(c)
        self.write_line("==== console.py: client %s:%d disconnected" % addr)

    def type_bytes(self, data):
        """Writes to the board, one character every --char-ms if set; one client at a time.
        Stops as soon as the guard closes or the port goes. Returns how many bytes were typed."""
        with self.write_lock:
            step = 1 if self.args.char_ms > 0 else len(data)
            for i in range(0, len(data), step):
                if self.want_release.is_set() or not self.guard.open():
                    return i
                try:
                    self.ser.write(data[i:i + step])
                except (serial.SerialException, OSError, TypeError):
                    return i                    # serial_loop reports the lost port
                if self.args.char_ms > 0:
                    time.sleep(self.args.char_ms / 1000.0)
            return len(data)

    def refused(self, data):
        """Says what was not typed and why. Bare control characters (keep-alives) are not reported."""
        text = bytes(ch for ch in data if ch >= 32).decode("utf-8", errors="replace").strip()
        if not text:
            return
        why = "the port is released" if self.want_release.is_set() else self.guard.why()
        why = why or "the camera restarted or the port was lost while typing"
        self.write_line("==== console.py: NOT TYPED '%s': %s" % (text, why))
        self.show("NOT TYPED '%s': %s" % (text, why))

    def data_server(self, srv):
        while True:
            c, addr = srv.accept()
            c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            q = queue.Queue(CLIENT_QUEUE_MAX)
            with self.lock:
                self.clients[c] = q
            threading.Thread(target=self.client_sender, args=(c, q), daemon=True).start()
            threading.Thread(target=self.client_loop, args=(c, addr), daemon=True).start()

    def show(self, text):
        """Shows a line from the PC side to every connected terminal (not sent to the board)."""
        line = "\r\n\x1b[35m[PC %s] %s\x1b[0m\r\n" % (datetime.datetime.now().strftime("%H:%M:%S"), text)
        with self.lock:
            clients = list(self.clients)
        for c in clients:
            self.send_client(c, line.encode("utf-8"))

    # ---- control port -----------------------------------------------------------------------

    def control_client(self, c):
        f = c.makefile("rwb", buffering=0)
        for raw in f:
            line = raw.decode("utf-8", errors="replace").strip()
            cmd, _, rest = line.partition(" ")
            if cmd == "mark":
                self.write_line("==== " + rest)
                self.show(rest)
                reply = "ok"
            elif cmd == "newlog":
                self.open_log(rest or self.args.name)
                reply = "ok " + self.log_path
            elif cmd == "release":
                self.want_release.set()
                reply = "ok" if self.released.wait(3) else "error: port not released"
            elif cmd == "reopen":
                self.reopen_state = Guard.READY if rest == "ready" else Guard.WAITING
                self.want_release.clear()
                end = time.time() + 3
                while self.released.is_set() and time.time() < end:
                    time.sleep(0.05)
                reply = "error: port not reopened" if self.released.is_set() else "ok"
            elif cmd == "unlock":
                self.guard.set(Guard.READY)
                self.write_line("==== console.py: typing unlocked by hand")
                reply = "ok"
            elif cmd == "leavemenu":
                if self.guard.state == Guard.MENU:
                    with self.write_lock:
                        self.ser.write(b"0")
                    self.write_line("==== console.py: sent 0 to leave the update menu")
                    reply = "ok"
                else:
                    reply = "error: the camera is not in the update menu (state: %s)" % self.guard.state
            elif cmd == "status":
                state = "released" if self.released.is_set() else (
                    self.guard.state if self.ser.is_open else "port lost")
                reply = "ok state=%s port=%s log=%s rx=%d tx=%d clients=%d" % (
                    state.replace(" ", "-"), self.args.port, self.log_path, self.rx_bytes, self.tx_bytes, len(self.clients))
            else:
                reply = "error: unknown command '%s'" % cmd
            f.write((reply + "\n").encode())
        c.close()

    def control_server(self, srv):
        while True:
            c, _ = srv.accept()
            threading.Thread(target=self.control_client, args=(c,), daemon=True).start()


def listen(port):
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    if os.name == "nt":                         # Windows would let two loggers share a port
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
    else:
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", port))
    srv.listen(4)
    return srv


def main():
    p = argparse.ArgumentParser(description="Serial console logger, shared over TCP.")
    p.add_argument("--board", choices=sorted(BOARDS), required=True,
                   help="ai (HX6538, 921600, typed 30 ms per character) or ble (nRF52832, 115200)")
    p.add_argument("--port", required=True, help="COM port, e.g. COM13: check it every session")
    p.add_argument("--baud", type=int, default=None, help="default: the board's")
    p.add_argument("--char-ms", type=int, default=None, help="ms between typed characters; default: the board's")
    p.add_argument("--tcp", type=int, default=None,
                   help="data port (default 4000 + the COM number); control port is this + 100")
    p.add_argument("--name", default=None, help="log file name prefix (default: AI or BLE)")
    p.add_argument("--logdir", required=True,
                   help="the thread's logs folder, e.g. '_Documentation/development reports/<thread>/logs'")
    p.add_argument("--allow-sleep", action="store_true",
                   help="let Windows sleep while the logger runs (by default it is kept awake)")
    args = p.parse_args()
    board = BOARDS[args.board]
    args.baud = args.baud or board["baud"]
    args.char_ms = board["char_ms"] if args.char_ms is None else args.char_ms
    args.name = args.name or board["name"]
    if args.tcp is None:
        m = re.search(r"(\d+)$", args.port)
        if not m:
            sys.exit("--tcp is needed when --port has no number: %s" % args.port)
        args.tcp = 4000 + int(m.group(1))

    try:
        data, control = listen(args.tcp), listen(args.tcp + 100)
    except OSError as e:
        print("TCP port %d or %d is already in use: is a logger already running? (%s)"
              % (args.tcp, args.tcp + 100, e))
        sys.exit(1)
    try:
        con = Console(args)
    except serial.SerialException as e:
        print("Cannot open %s: %s (is Tera Term still connected to it?)" % (args.port, e))
        sys.exit(1)

    threading.Thread(target=con.serial_loop, daemon=True).start()
    threading.Thread(target=con.data_server, args=(data,), daemon=True).start()
    threading.Thread(target=con.control_server, args=(control,), daemon=True).start()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    print("Console %s: Tera Term to localhost:%d (TCP, service Other); control on %d. Ctrl+C to stop."
          % (args.port, args.tcp, args.tcp + 100), flush=True)
    try:
        while True:
            if not args.allow_sleep:
                keep_awake()                    # lasts as long as this thread keeps asking
            time.sleep(30)
    except KeyboardInterrupt:
        con.write_line("==== console.py: stopped")


if __name__ == "__main__":
    main()
