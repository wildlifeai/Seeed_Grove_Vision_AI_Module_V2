"""
ww_bench.py: the steps every bench test needs, on top of the shared logger (console.py).

Author: Claude (Opus 5.6), for Victor Anton and Charles Palmer
Date:   30 December 2026

Run with Windows Python while console.py is running for the AI processor. --tcp is the logger's
port: 4000 + the COM number (COM6 -> 4006). See _Tools/console_automation.md.

From the command line:
    python _Tools/ww_bench.py --tcp 4006 record --out <test folder>/before.json [--wait 600]
    python _Tools/ww_bench.py --tcp 4006 restore <test folder>/before.json [--wait 600]
    python _Tools/ww_bench.py --tcp 4006 flash --rp3 R.IMG --hm0360 H.IMG [--wait 600]

    record   save the firmware version, the slots and every op parameter
    restore  put back every setting that differs from the saved file, and read them back. The
             firmware's own counters, such as the photo number, are left alone
    flash    X-Modem: load both images, label both slots, and check the version each one reports

    Each waits up to --wait seconds for the camera to start (a wake or a RESET press) if its
    console is not already up. The camera never wakes on typing.

From a test script in Python:
    from ww_bench import Bench
    cam = Bench(4006)
    cam.wait_ready(600)                          # a wake or a RESET press
    with cam.settings({24: 1, 26: 1}):           # sets them, puts the old values back afterwards
        cam.mark("Victor: door shut")            # log every physical action when it happens
        p = cam.pos(); cam.cmd("dpd")            # let it sleep, and note where the log is
        cam.wait(r"AE light check: .*", 90, p)
    cam.cmd("dpd")

Settings are written to the camera's SD card, so a script that is killed leaves its test values
there. 'record' first, and 'restore' from that file if it happens.
"""

import argparse
import datetime
import json
import os
import re
import socket
import sys
import threading
import time

ANSI_RE = re.compile(r"\x1b\[[0-9;]*[A-Za-z]")
PC_LINE_RE = re.compile(r"\[PC \d\d:\d\d:\d\d\] [^\n]*\n")      # lines from console.py itself
CLI_START = r"Starting CLI Task"
SECOND_START_S = 5.0        # after a RESET press the BLE processor can restart the camera again
OPS_RE = r"OpParams((?: -?\d+)+) *\n"
VERSION_RE = r"WW500_C02[^\r\n]*?(\d\d:\d\d:\d\d \w{3} +\d+ \d{4})"
SLOTS_RE = r"Active slot (\d) running '([^']*)'\. Slot A: '([^']*)', Slot B: '([^']*)'"
OP_SLOT_SWITCH = 26         # OP_PARAMETER_SLOT_SWITCH: automatic day/night camera switching
# Counters and state that the firmware writes itself (fatfs_task.h). Never put back: an old image
# number (op 0) or folder number (op 20) would make new photos reuse old names.
FIRMWARE_OPS = {0, 1, 2, 3, 4, 19, 20, 25, 37, 38}


class BenchError(Exception):
    pass


def say(text):
    print("[%s] %s" % (datetime.datetime.now().strftime("%H:%M:%S"), text), flush=True)


class Bench:
    """One camera's AI processor console, through console.py."""

    def __init__(self, tcp):
        self.tcp = tcp
        self.lock = threading.Lock()
        self.buf = ""
        try:
            self.sock = socket.create_connection(("127.0.0.1", tcp), timeout=5)
        except OSError as e:
            raise BenchError("cannot reach console.py on port %d: %s" % (tcp, e))
        self.sock.settimeout(None)
        self.alive = True
        threading.Thread(target=self._receive, daemon=True).start()

    def _receive(self):
        partial = b""
        while True:
            try:
                data = self.sock.recv(65536)
            except OSError:
                data = b""
            if not data:
                self.alive = False
                return
            # Whole lines only, so a colour code or a console.py line is never cut in two
            partial += data
            cut = partial.rfind(b"\n") + 1
            text, partial = partial[:cut].decode("utf-8", "replace"), partial[cut:]
            text = PC_LINE_RE.sub("", ANSI_RE.sub("", text).replace("\0", "").replace("\r", ""))
            with self.lock:
                self.buf += text

    # ---- the logger -----------------------------------------------------------------------

    def control(self, line):
        with socket.create_connection(("127.0.0.1", self.tcp + 100), timeout=6) as s:
            s.sendall((line + "\n").encode())
            return s.makefile("rb").readline().decode().strip()

    def mark(self, text):
        """Writes a line into the log. Use it for every physical action, when it happens."""
        say(text)
        self.control("mark " + text)

    def state(self):
        """'ready', 'asleep', 'starting', 'menu', 'waiting' (not known yet), 'released', 'port-lost'"""
        m = re.search(r"state=(\S+)", self.control("status"))
        return m.group(1) if m else "unknown"

    # ---- the console ----------------------------------------------------------------------

    def pos(self):
        """The present end of the received text: pass it to wait() as 'since'."""
        with self.lock:
            return len(self.buf)

    def text(self, since=0):
        with self.lock:
            return self.buf[since:]

    def wait(self, pattern, timeout, since=None):
        """Waits for a regular expression in what arrives after 'since' (default: now)."""
        since = self.pos() if since is None else since
        regex, end = re.compile(pattern), time.time() + timeout
        while True:
            with self.lock:
                m = regex.search(self.buf, since)
            if m or time.time() >= end:
                return m
            if not self.alive:
                raise BenchError("console.py has stopped")
            time.sleep(0.02)

    def cmd(self, command, expect=None, timeout=5.0, tries=1, quiet=0.6):
        """Types a command. With 'expect', returns its match, typing again up to 'tries' times.
        Without, returns the text received until the console has been quiet for 'quiet' seconds."""
        for _ in range(tries):
            state = self.state()
            if state != "ready":
                raise BenchError("'%s' not sent: the camera is %s" % (command, state))
            since = self.pos()
            self.sock.sendall(b"\x03" + command.encode() + b"\r\n")
            typing = 0.03 * (len(command) + 3)
            if expect:
                m = self.wait(expect, timeout + typing, since)
                if m:
                    return m
                continue
            time.sleep(typing)
            last, end = self.pos(), time.time() + timeout
            changed = time.time()
            while time.time() < end and time.time() - changed < quiet:
                time.sleep(0.05)
                if self.pos() != last:
                    last, changed = self.pos(), time.time()
            return self.text(since)
        raise BenchError("no reply to '%s'" % command)

    def wait_start(self, timeout, since=None):
        """Waits for the camera's console to start, and keeps it up for about 60 s.

        Types one command at once, because the camera sleeps about 2.5 s after it starts. Then
        stays quiet for 5 s, in case the BLE processor restarts it a second time."""
        m = self.wait(CLI_START, timeout, since)
        if not m:
            raise BenchError("the camera did not start within %.0f s" % timeout)
        while m:
            start = m.end()
            self.sock.sendall(b"\x03ver\r\n")
            m = self.wait(CLI_START, SECOND_START_S, start)
            if m:
                say("second start seen")

    def wait_ready(self, timeout=0, since=None):
        """Returns when commands can be typed: at once if the console is up, or at the next start."""
        if self.state() == "ready":
            try:
                self.version()
                return
            except BenchError:
                pass                    # it went to sleep as we typed
        say("waiting up to %.0f s for the camera to wake, or for a RESET press" % timeout)
        self.wait_start(timeout, since)

    # ---- what the camera is ---------------------------------------------------------------

    def version(self):
        """The running image's build time, such as '09:10:51 Dec 29 2026'."""
        return self.cmd("ver", VERSION_RE, tries=3).group(1)

    def slots(self):
        m = self.cmd("slots", SLOTS_RE, tries=3)
        return {"active": int(m.group(1)), "running": m.group(2), "A": m.group(3), "B": m.group(4)}

    def ops(self):
        """Every op parameter, by index."""
        return [int(v) for v in self.cmd("getop -1", OPS_RE, tries=3).group(1).split()]

    def set_op(self, index, value):
        """Sets one op parameter and reads it back."""
        for _ in range(3):
            self.cmd("setop %d %d" % (index, value), quiet=0.3)
            if self.ops()[index] == value:
                return
        raise BenchError("op %d did not take the value %d" % (index, value))

    def record(self):
        return {"time": datetime.datetime.now().isoformat(timespec="seconds"),
                "version": self.version(), "slots": self.slots(), "ops": self.ops()}

    def restore(self, ops):
        """Puts back every setting that differs, but not the firmware's own counters
        (FIRMWARE_OPS). Returns {index: (was, now)}."""
        now = self.ops()
        if len(now) != len(ops):
            raise BenchError("this firmware has %d op parameters, the saved list has %d" % (len(now), len(ops)))
        changed = {i: (a, b) for i, (a, b) in enumerate(zip(now, ops))
                   if a != b and i not in FIRMWARE_OPS}
        for i, (_, value) in changed.items():
            self.set_op(i, value)
        return changed

    def settings(self, values, wait=600):
        return _Settings(self, values, wait)

    # ---- firmware -------------------------------------------------------------------------

    def switch_slot(self):
        since = self.pos()
        self.cmd("switchslot", quiet=0.3)
        self.cmd("dpd", quiet=0.3)
        self.wait_start(120, since)

    def flash(self, rp3, hm0360, com=None):
        """X-Modem: loads both images and checks them. The camera must be ready.

        A transfer always writes the slot that is not running, so the first image goes into the
        inactive slot. Its own camera's image goes there if the slot has a label."""
        import ww500_ship_check as ship         # needs tkinter, xmodem and Pillow
        for path in (rp3, hm0360):
            if not os.path.isfile(path):
                raise BenchError("no such file: %s" % path)
        images = {"RP3": rp3, "HM0360": hm0360}
        before, slots = self.ops(), self.slots()
        other = slots["B" if slots["active"] == 0 else "A"]
        first = "HM0360" if "HM0360" in other else "RP3"
        order = [first, "RP3" if first == "HM0360" else "HM0360"]
        com = com or re.search(r"port=(\S+)", self.control("status")).group(1)
        if before[OP_SLOT_SWITCH]:
            self.set_op(OP_SLOT_SWITCH, 0)
        self.mark("flash: %s, then %s" % tuple(order))
        self.cmd("reset", quiet=0.3)
        reply = self.control("release")
        if not reply.startswith("ok"):
            raise BenchError("console.py did not release the port: " + reply)
        con, up = None, False
        try:
            con = ship.Console(com)
            con.set_log(os.path.join(os.path.dirname(os.path.abspath(self.log_path())), "xmodem_raw.log"))
            con.type_cmd("dpd")
            if not con.wait_for(b"Reset by watchdog", 90, keep=True):
                raise BenchError("the camera did not restart")
            for name in order:
                if not con.flood_until_download(30):
                    raise BenchError("could not catch the bootloader for the %s image" % name)
                say("loading the %s image" % name)
                if not con.xmodem_send(images[name], lambda percent: None):
                    raise BenchError("the %s image did not load" % name)
                if not con.wait_for(ship.REBOOT_Q, 15, keep=True):
                    raise BenchError("no reboot question after the %s image" % name)
                time.sleep(0.3)
                con.buf = b""
                con.ser.write(b"y")
            # Keep the port until the console is up, so nothing is typed while the camera starts
            up = bool(con.wait_for(CLI_START.encode(), 40, keep=True))
            if not up:
                raise BenchError("the new image did not start")
            con.type_cmd("ver")
        finally:
            if con:
                con.set_log(None)
                con.ser.close()
            self.control("reopen ready" if up else "reopen")
        time.sleep(1)
        versions = {}
        for step in range(2):
            versions[self.slots()["running"]] = self.version()
            if step == 0:
                self.switch_slot()
        slots = self.slots()
        if before[OP_SLOT_SWITCH]:
            self.set_op(OP_SLOT_SWITCH, before[OP_SLOT_SWITCH])
        labels = slots["A"] + " " + slots["B"]
        if len(versions) != 2 or "RP3" not in labels or "HM0360" not in labels:
            raise BenchError("the slots are not one of each camera: %s" % slots)
        self.mark("flash finished: %s" % versions)
        return versions

    def log_path(self):
        return re.search(r"log=(.*) rx=", self.control("status")).group(1)


class _Settings:
    """with cam.settings({op: value}): sets op parameters, and puts the old values back."""

    def __init__(self, cam, values, wait):
        self.cam, self.values, self.wait_s = cam, values, wait

    def __enter__(self):
        ops = self.cam.ops()
        self.before = {i: ops[i] for i in self.values}
        self.cam.mark("settings before the test: %s" % self.before)
        try:
            for i, v in self.values.items():
                self.cam.set_op(i, v)
        except BaseException:
            self._put_back()
            raise
        return self.cam

    def __exit__(self, *exc):
        self._put_back()

    def _put_back(self):
        since = self.cam.pos()
        try:
            self.cam.wait_ready(self.wait_s, since)
            for i, v in self.before.items():
                self.cam.set_op(i, v)
            self.cam.mark("settings put back: %s" % self.before)
        except BenchError as e:
            say("WARNING: settings NOT put back, set these by hand: %s (%s)" % (self.before, e))
            raise


def main():
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    p = argparse.ArgumentParser(description="Bench steps for a WW500 camera, through console.py.")
    p.add_argument("--tcp", type=int, required=True, help="console.py's port: 4000 + the COM number")
    sub = p.add_subparsers(dest="what", required=True)
    a = sub.add_parser("record", help="save the version, the slots and every op parameter")
    a.add_argument("--out", required=True)
    b = sub.add_parser("restore", help="put the saved op parameters back")
    b.add_argument("file")
    c = sub.add_parser("flash", help="load both images by X-Modem and check them")
    c.add_argument("--rp3", required=True)
    c.add_argument("--hm0360", required=True)
    for s in (a, b, c):
        s.add_argument("--wait", type=float, default=600, help="seconds to wait for a wake or RESET (600)")
    args = p.parse_args()
    try:
        cam = Bench(args.tcp)
        if args.what == "record" and os.path.exists(args.out):
            raise BenchError("%s exists already" % args.out)
        cam.wait_ready(args.wait)
        if args.what == "record":
            state = cam.record()
            with open(args.out, "w", encoding="utf-8") as f:
                json.dump(state, f, indent=1)
            say("%(version)s, %(slots)s" % state)
            say("ops " + " ".join("%d=%d" % iv for iv in enumerate(state["ops"])))
        elif args.what == "restore":
            with open(args.file, encoding="utf-8") as f:
                changed = cam.restore(json.load(f)["ops"])
            say("put back: %s" % ({i: v for i, (_, v) in changed.items()} or "nothing, all as saved"))
        else:
            say("versions: %s" % cam.flash(args.rp3, args.hm0360))
    except BenchError as e:
        say("STOPPED: %s" % e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
