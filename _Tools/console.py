"""
console.py: serial console logger for the WW500's two processors, shared with Tera Term over TCP.

Author: Claude (Opus 5.5), for Charles Palmer
Date:   10 December 2026 (TrapMesh); adapted for the WW500 23 December 2026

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
- Control port localhost:<tcp + 100> (COM13: 4113), one line per command:
      mark <text>     write "==== <text>" into the log (to label a test), and show it to every
                      connected terminal as a magenta "[PC hh:mm:ss] <text>" line, so a person
                      watching in Tera Term sees what the scripts are doing
      newlog <name>   close the log file and start a new one named <name>_<time>.log
      status          reply with the log file path and the byte counts
      release         close the COM port (log and TCP clients stay), so another program can use it,
                      for example xmodem_send.py loading an image through the bootloader
      reopen          open the COM port again after release
  Used by _Tools/console_send.py.

Stop with Ctrl+C. The log file is flushed after every line.
"""

import argparse
import datetime
import os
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
    "ai":  {"baud": 921600, "char_ms": 30, "name": "AI"},    # HX6538, connector J2
    "ble": {"baud": 115200, "char_ms": 0,  "name": "BLE"},   # nRF52832, log output
}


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
        self.clients = []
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
        """Splits received bytes into lines; writes each non-blank line with a timestamp."""
        self.partial += data
        while b"\n" in self.partial:
            line, self.partial = self.partial.split(b"\n", 1)
            line = ANSI_RE.sub(b"", line).replace(b"\r", b"").replace(b"\x00", b"")
            if line.strip():
                self.write_line(line.decode("utf-8", errors="replace"))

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
                try:
                    self.ser.open()
                except serial.SerialException as e:
                    self.write_line("==== console.py: reopen failed: %s" % e)
                    print("Reopen failed: %s" % e, flush=True)
                    os._exit(1)
                self.released.clear()
                self.write_line("==== console.py: %s reopened" % self.args.port)
                continue
            try:
                data = self.ser.read(4096)
            except serial.SerialException as e:
                self.write_line("==== console.py: serial error: %s" % e)
                print("Serial error: %s" % e, flush=True)
                os._exit(1)
            if not data:
                continue
            self.rx_bytes += len(data)
            self.log_received(data)
            with self.lock:
                clients = list(self.clients)
            for c in clients:
                try:
                    c.sendall(data)
                except OSError:
                    self.drop_client(c)

    # ---- data port: clients to serial -------------------------------------------------------

    def drop_client(self, c):
        with self.lock:
            if c in self.clients:
                self.clients.remove(c)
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
            if self.released.is_set():
                continue                        # port released: typed text is dropped
            self.type_bytes(data)
            self.tx_bytes += len(data)
            # Log what was sent, a whole line at a time.
            sent += data
            while b"\n" in sent or b"\r" in sent:
                cut = min(i for i in (sent.find(b"\n"), sent.find(b"\r")) if i >= 0)
                line, sent = sent[:cut], sent[cut + 1:]
                line = bytes(ch for ch in line if ch >= 32 or ch == 9)   # Ctrl-C and other controls
                if line.strip():
                    self.write_line(">> " + line.decode("utf-8", errors="replace"))
        self.drop_client(c)
        self.write_line("==== console.py: client %s:%d disconnected" % addr)

    def type_bytes(self, data):
        """Writes to the board, one character every --char-ms if set; one client at a time."""
        with self.write_lock:
            if self.args.char_ms <= 0:
                self.ser.write(data)
                return
            for i in range(len(data)):
                self.ser.write(data[i:i + 1])
                time.sleep(self.args.char_ms / 1000.0)

    def data_server(self):
        srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        srv.bind(("127.0.0.1", self.args.tcp))
        srv.listen(4)
        while True:
            c, addr = srv.accept()
            c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            with self.lock:
                self.clients.append(c)
            threading.Thread(target=self.client_loop, args=(c, addr), daemon=True).start()

    def show(self, text):
        """Shows a line from the PC side to every connected terminal (not sent to the board)."""
        line = "\r\n\x1b[35m[PC %s] %s\x1b[0m\r\n" % (datetime.datetime.now().strftime("%H:%M:%S"), text)
        with self.lock:
            clients = list(self.clients)
        for c in clients:
            try:
                c.sendall(line.encode("utf-8"))
            except OSError:
                self.drop_client(c)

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
                self.want_release.clear()
                end = time.time() + 3
                while self.released.is_set() and time.time() < end:
                    time.sleep(0.05)
                reply = "error: port not reopened" if self.released.is_set() else "ok"
            elif cmd == "status":
                reply = "ok log=%s rx=%d tx=%d clients=%d" % (
                    self.log_path, self.rx_bytes, self.tx_bytes, len(self.clients))
            else:
                reply = "error: unknown command '%s'" % cmd
            f.write((reply + "\n").encode())
        c.close()

    def control_server(self):
        srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        srv.bind(("127.0.0.1", self.args.tcp + 100))
        srv.listen(4)
        while True:
            c, _ = srv.accept()
            threading.Thread(target=self.control_client, args=(c,), daemon=True).start()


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
        con = Console(args)
    except serial.SerialException as e:
        print("Cannot open %s: %s (is Tera Term still connected to it?)" % (args.port, e))
        sys.exit(1)

    threading.Thread(target=con.serial_loop, daemon=True).start()
    threading.Thread(target=con.data_server, daemon=True).start()
    threading.Thread(target=con.control_server, daemon=True).start()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    print("Console %s: Tera Term to localhost:%d (TCP, service Other); control on %d. Ctrl+C to stop."
          % (args.port, args.tcp, args.tcp + 100), flush=True)
    try:
        threading.Event().wait()
    except KeyboardInterrupt:
        con.write_line("==== console.py: stopped")


if __name__ == "__main__":
    main()
