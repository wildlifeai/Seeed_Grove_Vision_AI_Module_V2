"""
console_send.py: send a command to a board through _Tools/console.py and print the reply.

Author: Claude (Opus 5.5), for Charles Palmer
Date:   10 December 2026 (TrapMesh); adapted for the WW500 23 December 2026

Run with Windows Python while console.py is running. --tcp is the logger's port: 4000 + the COM
number (COM13 -> 4013). Only the AI processor's console takes commands.
    python.exe _Tools/console_send.py --tcp 4013 "ver"
    python.exe _Tools/console_send.py --tcp 4013 "slots" --until "Active slot"
    python.exe _Tools/console_send.py --tcp 4013 "setop 8 60000" --after "Starting CLI Task" --timeout 120
    python.exe _Tools/console_send.py --tcp 4013 --mark "Test 1 start"
    python.exe _Tools/console_send.py --tcp 4013 --newlog step3
    python.exe _Tools/console_send.py --tcp 4013 --listen 60       (just print what arrives for 60 s)
    python.exe _Tools/console_send.py --tcp 4013 --wait "Reset by watchdog" --timeout 120
    python.exe _Tools/console_send.py --tcp 4013 --status          (awake, asleep, starting, menu?)
    python.exe _Tools/console_send.py --tcp 4013 --leave-menu      (out of the update menu)

The AI processor never wakes on serial input: a command reaches it only while it is awake (after a
boot or a wake, until it sleeps). --after waits for a line that shows it is awake, then types at
once. Typing is paced by console.py (30 ms per character for the AI processor). Each command is
preceded by Ctrl-C, which clears stray characters, and ends with \\r\\n: the CLI runs a command on
\\n (bench.md).

Prints every line received (colour codes and blank lines removed) until the pattern given by
--until matches, or --quiet seconds pass with nothing received, or --timeout. Exit status: 0 if
--until (or --wait) matched, or none was given; 1 if it timed out; 2 if console.py could not be
reached; 3 if console.py refused to type the command, because the camera is asleep or starting.
"""

import argparse
import re
import socket
import sys
import time

PC_LINE = re.compile(r"^\[PC \d\d:\d\d:\d\d\] ")     # a line from console.py, not from the camera
ANSI_RE = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")
CLEAR = b"\x03"        # Ctrl-C before each command
CLEAR_MS = 100


def control(port, line):
    with socket.create_connection(("127.0.0.1", port), timeout=5) as s:
        s.sendall((line + "\n").encode())
        return s.makefile("rb").readline().decode().strip()


class Reader:
    """Lines from console.py's data port, printed as they arrive."""

    def __init__(self, s):
        self.s = s
        self.buf = ""
        self.last_rx = time.time()

    def lines(self, seconds):
        """Yields each line received within the next 'seconds'; yields None every 0.1 s idle."""
        end = time.time() + seconds
        while time.time() < end:
            try:
                data = self.s.recv(4096)
            except socket.timeout:
                yield None
                continue
            if not data:
                return
            self.last_rx = time.time()
            self.buf += data.decode("utf-8", errors="replace")
            while "\n" in self.buf:
                line, self.buf = self.buf.split("\n", 1)
                line = ANSI_RE.sub("", line).replace("\r", "").replace("\x00", "")
                if line.strip():
                    print(line, flush=True)
                    yield line


def main():
    # The firmware prints characters such as an arrow; Windows' console encoding (cp1252) cannot,
    # and the exception would end the script mid-run (bench.md: PYTHONIOENCODING=utf-8)
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    p = argparse.ArgumentParser(description="Send a console command through console.py.")
    p.add_argument("command", nargs="?", help="command line to send, e.g. 'ver'")
    p.add_argument("--tcp", type=int, required=True,
                   help="console.py data port: 4000 + the board's COM number (COM13 -> 4013)")
    p.add_argument("--after", help="regular expression: wait for a line matching it, then send")
    p.add_argument("--wait", help="regular expression: send nothing, wait for a line matching it")
    p.add_argument("--until", help="regular expression: stop when a received line matches")
    p.add_argument("--timeout", type=float, default=10.0, help="seconds to wait in all")
    p.add_argument("--quiet", type=float, default=1.5,
                   help="without --until: stop after this many seconds with nothing received")
    p.add_argument("--listen", type=float, help="send nothing; print what arrives for N seconds")
    p.add_argument("--mark", help="write a marker line into the log")
    p.add_argument("--newlog", help="start a new log file with this name")
    p.add_argument("--status", action="store_true", help="print the camera's state and the log's path")
    p.add_argument("--unlock", action="store_true",
                   help="allow typing now: only if you know the camera's console is up")
    p.add_argument("--leave-menu", action="store_true",
                   help="get the camera out of the bootloader's update menu (it reboots)")
    args = p.parse_args()

    try:
        for wanted, line in ((args.status, "status"), (args.unlock, "unlock"), (args.leave_menu, "leavemenu")):
            if wanted:
                reply = control(args.tcp + 100, line)
                print(reply)
                if reply.startswith("error"):
                    return 1
        if args.mark:
            print(control(args.tcp + 100, "mark " + args.mark))
        if args.newlog:
            print(control(args.tcp + 100, "newlog " + args.newlog))
        if not args.command and args.listen is None and not args.wait:
            return 0
        s = socket.create_connection(("127.0.0.1", args.tcp), timeout=5)
    except OSError as e:
        print("Cannot reach console.py on port %d: %s" % (args.tcp, e))
        return 2

    s.settimeout(0.1)
    reader = Reader(s)
    start = time.time()
    timeout = args.listen if args.listen is not None else args.timeout

    def remaining():
        return max(0.0, timeout - (time.time() - start))

    # Wait for a line first: --wait on its own, or --after before sending
    gate = args.wait or args.after
    if gate:
        pattern = re.compile(gate)
        matched = False
        for line in reader.lines(remaining()):
            if line is not None and not PC_LINE.match(line) and pattern.search(line):
                matched = True
                break
        if not matched:
            print("No line matching '%s' within %.0f s" % (gate, timeout))
            s.close()
            return 1
        if args.wait:
            s.close()
            return 0

    if args.command:
        s.sendall(CLEAR)
        time.sleep(CLEAR_MS / 1000.0)
        s.sendall(args.command.encode() + b"\r\n")
        try:
            control(args.tcp + 100, "mark console_send: " + args.command)   # shown in Tera Term
        except OSError:
            pass

    pattern = re.compile(args.until) if args.until else None
    sent_at = time.time()
    for line in reader.lines(remaining()):
        if line is not None and PC_LINE.match(line):
            if args.command and "NOT TYPED" in line:
                s.close()
                return 3
        elif line is not None:
            if pattern and pattern.search(line):
                s.close()
                return 0
        elif (pattern is None and args.listen is None
              and time.time() - reader.last_rx > args.quiet and time.time() - sent_at > args.quiet):
            break
    s.close()
    return 1 if pattern else 0


if __name__ == "__main__":
    sys.exit(main())
