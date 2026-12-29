"""
test_shared_bench.py: tests console.py, console_send.py, ww_bench.py and live_view.py's serial
side against a simulated camera. No hardware needed. Linux or WSL only (it uses a pty).

    python3 -m pip install pyserial xmodem pillow pytest       (and python3-tk)
    python3 -m pytest -q _Tools/test_shared_bench.py

The simulated camera copies what the real one did on the bench in December 2026: a RESET press
starts it twice about 0.5 s apart, any character within 30 ms of "Please input any key" opens the
bootloader's update menu, it sleeps 2.5 s after the console starts unless something is typed, typing
does not wake it, and its receive buffer holds one character. It is not a substitute for a check on
a real camera.
"""
import contextlib
import glob
import json
import os
import pty
import queue
import re
import select
import socket
import subprocess
import sys
import termios
import threading
import time
import tty

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
CONSOLE = os.environ.get("CONSOLE_PY", os.path.join(HERE, "console.py"))
MENU = "[0] Reboot system\r\n[1] Xmodem download and burn FW image\r\n"
NAMES = {"RP3": "RP3 (day/colour)", "HM0360": "HM0360 (night/IR)"}


class FakeCamera(threading.Thread):
    def __init__(self, link):
        super().__init__(daemon=True)
        self.link, self.events, self.typed = link, queue.Queue(), []
        self.ops = [750, 704, 398, 26, 611, 3, 1000, 0, 2000, 50] + [0] * 29
        self.ops[24], self.ops[26] = 30, 1
        self.slot, self.labels = 0, ["RP3", "HM0360"]
        self.images = ["RP3|01:01:01 Dec 01 2026", "HM0360|02:02:02 Dec 01 2026"]
        self.menu_entered = 0
        self.reset_wanted = self.running = False
        self.running = True
        self.plug()

    def plug(self):
        self.master, self.slave = pty.openpty()
        tty.setraw(self.slave, termios.TCSANOW)
        with contextlib.suppress(FileNotFoundError):
            os.unlink(self.link)
        os.symlink(os.ttyname(self.slave), self.link)

    def unplug(self):
        os.unlink(self.link)
        os.close(self.slave)
        os.close(self.master)
        self.master = None

    def out(self, text):
        with contextlib.suppress(OSError, TypeError):
            os.write(self.master, text.encode())

    def key(self, timeout):
        """One received character. Several that arrive together: only the first survives."""
        if self.master is None:
            time.sleep(0.02)
            return b""
        r, _, _ = select.select([self.master], [], [], timeout)
        return os.read(self.master, 256)[:1] if r else b""

    # ---- behaviour
    def run(self):
        while self.running:
            try:
                what = self.events.get(timeout=0.02)
            except queue.Empty:
                self.key(0)                      # asleep: typing is lost
                continue
            if what == "reset":
                self.boot(cold=True, twice=True)
            elif what == "wake":
                self.boot(cold=False)

    def boot(self, cold, twice=False):
        while True:
            self.out("1st BL Modem Build DATE=Jan 17 2025, Version: 2.12\r\n")
            self.out("Please input any key to enter X-Modem mode in 30 ms \r\nwaiting input key...\r\n")
            while self.key(0):                  # only what arrives inside the window counts
                pass
            if cold and self.key(0.03):
                if not self.menu():
                    return
                twice = False
                continue
            name, built = self.images[self.slot].split("|")
            self.out("**** WW500 MD. (WW500_C02) Built: %s ****\r\n" % built)
            self.out("Wakeup_event = 0x0000, WakeupEvt1 = 0x0000%s\r\n" % (" Cold boot" if cold else ""))
            self.out("### %s Boot ###\r\n" % ("Cold" if cold else "Warm"))
            if not twice:
                break
            time.sleep(0.4)
            twice = False
        time.sleep(0.5 if cold else 0.02)
        self.labels[self.slot] = name
        while self.key(0):
            pass
        self.out("Starting CLI Task\r\nEnter 'help' to view a list of available commands.\r\ncmd> ")
        self.out("Image sensor and data path initialised\r\n")
        if self.cli():
            self.boot(cold=True)

    def cli(self):
        """The console, until it sleeps. Returns True if it resets instead."""
        idle, line, last = 2.5, b"", time.time()
        while time.time() - last < idle:
            if self.master is None:
                last = time.time()
            c = self.key(0.01)
            if not c:
                continue
            last, idle = time.time(), 60
            if c == b"\x03":
                line = b""
                self.out("^C\r\ncmd> ")
            elif c == b"\n":
                if line:
                    text = line.decode()
                    self.typed.append(text)
                    self.out(text + "\r\n" + self.reply(text) + "\r\ncmd> ")
                    if text == "dpd":
                        break
                line = b""
            elif c != b"\r":
                line += c
        if self.reset_wanted:
            self.reset_wanted = False
            self.out("\r\n>>> Reset by watchdog\r\n")
            time.sleep(0.2)
            return True
        self.out("\r\n>>> Entering DPD at 2026:12:30 00:00:00\r\n")
        return False

    def reply(self, text):
        w = text.split()
        if w[0] == "ver":
            return "WW500_C02 " + self.images[self.slot].split("|")[1]
        if w[0] == "slots":
            a, b = (NAMES.get(n, "unknown") for n in self.labels)
            return ("Active slot %d running '%s'. Slot A: '%s', Slot B: '%s'. Auto-switch: off"
                    % (self.slot, (a, b)[self.slot], a, b))
        if text == "getop -1":
            return "OpParams " + "".join("%d " % v for v in self.ops)
        if w[0] == "getop":
            return "OpParam %s = %d" % (w[1], self.ops[int(w[1])])
        if w[0] == "setop":
            self.ops[int(w[1])] = int(w[2])
            return "Set OpParam %s = %s" % (w[1], w[2])
        if w[0] == "reset":
            self.reset_wanted = True
            return "Forcing reset soon."
        if w[0] == "dpd":
            return "Forcing DPD by clearing inactivity period"
        if w[0] == "switchslot":
            self.slot, self.reset_wanted = 1 - self.slot, True
            return "Switched"
        if w[0] == "picture":
            return '{"type": 1, "name": "INVOKE", "data": {"image": "%s"}}' % ("A" * 50000)
        return ""

    def menu(self):
        """The bootloader's update menu. Returns True when it reboots."""
        self.menu_entered += 1
        self.out("2nd BL Build DATE=Jan  7 2025, Version: 2.03\r\n" + MENU)
        while self.running:
            c = self.key(0.02)
            if c == b"0":
                return True
            if c == b"1":
                self.receive_image()
                return True
            if c:
                self.out(MENU)

    def receive_image(self):
        import io
        import xmodem
        self.out("Send data using the xmodem protocol from your terminal\r\n")
        end = time.time() + 1.3
        while time.time() < end:
            self.key(0.05)

        def getc(n, timeout=1):
            data = b""
            while len(data) < n:
                if not select.select([self.master], [], [], timeout)[0]:
                    return data or None
                data += os.read(self.master, n - len(data))
            return data
        got = io.BytesIO()
        assert xmodem.XMODEM(getc, lambda d, timeout=1: os.write(self.master, d)).recv(got, crc_mode=1)
        self.slot = 1 - self.slot                # a transfer writes the slot not in use, then runs it
        self.images[self.slot] = got.getvalue().split(b"\n")[0].decode()
        self.labels[self.slot] = "unknown"
        self.out("Do you want to end file transmission and reboot system? (y)\r\n")
        while self.key(1) != b"y":
            pass


_ports = iter(range(12000 + os.getpid() % 200 * 200, 60000))


def free_port():
    """A data port whose control port (100 higher) is free too."""
    for port in _ports:
        with socket.socket() as a, socket.socket() as b:
            try:
                a.bind(("127.0.0.1", port))
                b.bind(("127.0.0.1", port + 100))
                return port
            except OSError:
                continue


class Rig:
    def __init__(self, tmp):
        self.tmp, self.tcp = str(tmp), free_port()
        self.cam = FakeCamera(os.path.join(self.tmp, "COM6"))
        self.cam.start()
        self.logger = subprocess.Popen(
            [sys.executable, CONSOLE, "--board", "ai", "--port", self.cam.link, "--tcp", str(self.tcp),
             "--logdir", os.path.join(self.tmp, "logs")], stdout=subprocess.DEVNULL)
        until(lambda: self.send("--mark", "up").returncode == 0, 10)

    def send(self, *args):
        return subprocess.run([sys.executable, os.path.join(HERE, "console_send.py"), "--tcp", str(self.tcp), *args],
                              capture_output=True, text=True, timeout=60)

    def state(self):
        return re.search(r"state=(\S+)", self.send("--status").stdout).group(1)

    def log(self):
        return open(glob.glob(os.path.join(self.tmp, "logs", "*.log"))[0], encoding="utf-8").read()


def until(test, timeout):
    end = time.time() + timeout
    while time.time() < end:
        if test():
            return
        time.sleep(0.05)
    raise AssertionError("not true within %s s" % timeout)


@pytest.fixture
def rig(tmp_path):
    r = Rig(tmp_path)
    yield r
    r.cam.running = False
    r.logger.kill()
    r.logger.wait()


# ---- the logger: typing guard ----------------------------------------------------------------

def test_typing_through_a_reset_never_opens_the_update_menu(rig):
    """The fault of 30 December 2026: something types all the time while RESET is pressed."""
    s = socket.create_connection(("127.0.0.1", rig.tcp))
    rig.cam.events.put("reset")
    end = time.time() + 2.5
    while time.time() < end:
        s.sendall(b"ver\r\n")
        time.sleep(0.02)
    s.close()
    until(lambda: "Starting CLI Task" in rig.log(), 5)
    assert rig.cam.menu_entered == 0
    assert "NOT TYPED 'ver'" in rig.log()


def test_refused_while_asleep_and_the_script_is_told(rig):
    rig.cam.events.put("wake")
    until(lambda: "Entering DPD" in rig.log(), 6)
    r = rig.send("ver", "--until", "WW500")
    assert r.returncode == 3 and "asleep" in r.stdout
    assert rig.cam.typed == []


def test_after_a_wake_the_command_goes_through(rig):
    threading.Timer(1, rig.cam.events.put, ("wake",)).start()
    r = rig.send("getop 24", "--after", "Starting CLI Task", "--until", "OpParam 24 = 30", "--timeout", "15")
    assert r.returncode == 0, r.stdout
    assert rig.state() == "ready"


def test_a_marker_does_not_count_as_the_camera(rig):
    threading.Timer(1, rig.send, ("--mark", "waiting for Starting CLI Task")).start()
    assert rig.send("--wait", "Starting CLI Task", "--timeout", "3").returncode == 1


def test_leave_the_update_menu(rig):
    assert rig.send("--leave-menu").returncode == 1
    rig.cam.out("[1] Xmodem download and burn FW image\r\n")
    until(lambda: rig.state() == "menu", 5)
    assert rig.send("--leave-menu").returncode == 0


def test_pictures_are_shortened_in_the_log(rig):
    rig.cam.events.put("wake")
    until(lambda: rig.state() == "ready", 5)
    rig.send("picture", "--until", "INVOKE")
    until(lambda: "<50000 characters of picture>" in rig.log(), 5)
    assert len(rig.log()) < 5000


# ---- the logger: lost port, slow client ------------------------------------------------------

def test_carries_on_in_the_same_log_after_the_port_is_lost(rig):
    rig.cam.unplug()
    until(lambda: "lost (" in rig.log(), 5)
    assert rig.logger.poll() is None and rig.state() == "port-lost"
    time.sleep(1)
    rig.cam.plug()
    until(lambda: "is back" in rig.log(), 5)
    rig.cam.events.put("wake")
    until(lambda: rig.state() == "ready", 5)
    assert rig.send("ver", "--until", "WW500_C02").returncode == 0
    assert len(glob.glob(os.path.join(rig.tmp, "logs", "*.log"))) == 1


def test_a_client_that_stops_reading_does_not_stop_the_log(rig):
    s = socket.create_connection(("127.0.0.1", rig.tcp))
    rig.cam.events.put("wake")
    until(lambda: rig.state() == "ready", 5)
    for _ in range(200):
        rig.cam.out("x" * 50000 + "\r\n")
    rig.cam.out("the end\r\n")
    until(lambda: "the end" in rig.log(), 20)
    s.close()


def test_a_second_logger_on_the_same_port_says_so(rig):
    r = subprocess.run([sys.executable, CONSOLE, "--board", "ai", "--port", rig.cam.link, "--tcp", str(rig.tcp),
                        "--logdir", rig.tmp], capture_output=True, text=True, timeout=10)
    assert r.returncode == 1 and "already in use" in r.stdout


# ---- the bench helper ------------------------------------------------------------------------

def test_settings_are_put_back_even_when_the_test_fails(rig):
    from ww_bench import Bench
    cam = Bench(rig.tcp)
    rig.cam.events.put("reset")
    cam.wait_ready(10)
    with pytest.raises(ZeroDivisionError):
        with cam.settings({24: 1, 26: 0}):
            assert (rig.cam.ops[24], rig.cam.ops[26]) == (1, 0)
            cam.cmd("dpd")
            until(lambda: cam.state() == "asleep", 5)
            threading.Timer(1, rig.cam.events.put, ("wake",)).start()
            1 / 0
    assert (rig.cam.ops[24], rig.cam.ops[26]) == (30, 1)
    assert rig.cam.menu_entered == 0


def test_record_and_restore_leave_the_counters_alone(rig):
    out = os.path.join(rig.tmp, "before.json")
    tool = [sys.executable, os.path.join(HERE, "ww_bench.py"), "--tcp", str(rig.tcp)]
    rig.cam.events.put("reset")
    subprocess.run(tool + ["record", "--out", out, "--wait", "10"], check=True, timeout=60)
    assert json.load(open(out))["slots"]["running"] == NAMES["RP3"]
    rig.cam.ops[0], rig.cam.ops[24] = 800, 1
    subprocess.run(tool + ["restore", out], check=True, timeout=60)
    assert (rig.cam.ops[0], rig.cam.ops[24]) == (800, 30)


def test_flash_both_images(rig):
    pytest.importorskip("tkinter")
    pytest.importorskip("xmodem")
    from ww_bench import Bench
    paths = {}
    for name, built in (("RP3", "03:03:03 Dec 30 2026"), ("HM0360", "04:04:04 Dec 30 2026")):
        paths[name] = os.path.join(rig.tmp, name + ".IMG")
        with open(paths[name], "wb") as f:
            f.write(("%s|%s\n" % (name, built)).encode() + os.urandom(20000))
    cam = Bench(rig.tcp)
    rig.cam.events.put("reset")
    cam.wait_ready(10)
    versions = cam.flash(paths["RP3"], paths["HM0360"])
    assert versions == {NAMES["RP3"]: "03:03:03 Dec 30 2026", NAMES["HM0360"]: "04:04:04 Dec 30 2026"}
    assert rig.cam.labels == ["RP3", "HM0360"]      # each image is in its own camera's slot
    assert rig.cam.ops[26] == 1                     # automatic switching is back on
    assert rig.state() == "ready"


# ---- the live viewer's serial side -----------------------------------------------------------

@pytest.mark.parametrize("through_logger", [True, False])
def test_live_viewer_does_not_open_the_update_menu(tmp_path, through_logger):
    pytest.importorskip("tkinter")
    lv = pytest.importorskip("live_view")
    if through_logger:
        rig = Rig(tmp_path)
        cam, where = rig.cam, {"port": None, "tcp": rig.tcp}
    else:
        cam = FakeCamera(str(tmp_path / "COM6"))
        cam.start()
        where = {"port": cam.link}
    w = lv.SerialWorker(where.pop("port"), 921600, queue.Queue(), queue.Queue(), wake_s=10, **where)
    w.start()
    time.sleep(4)                                   # it types 'ver' at the sleeping camera
    cam.events.put("reset")
    try:
        until(lambda: "setop 7 10" in cam.typed and "dpd" in cam.typed, 25)
        assert cam.menu_entered == 0
    finally:
        w.stop()
        cam.running = False
        if through_logger:
            assert "Starting CLI Task" in rig.log()  # the shared log kept running
            rig.logger.kill()
            rig.logger.wait()
