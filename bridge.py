"""Claude Buddy bridge: Claude Code hooks -> this program -> the Arduino.

Why a middleman? Opening the Uno's USB port restarts the board, so ONE
program has to hold the port open all day. Each Claude Code hook runs
hook.py, which fires a tiny UDP message here and quits, so Claude never
waits on the Arduino.

    pyw bridge.py             run with no window (the Startup shortcut does this)
    py  bridge.py --verbose   run in a terminal and watch every event
    py  bridge.py --pause 60  let go of the USB port for 60 s (to upload a sketch)
    py  bridge.py --stop      stop the running bridge
"""
import argparse
import ctypes
import datetime
import json
import os
import socket
import time

import serial
from serial.tools import list_ports

UDP_ADDR = ("127.0.0.1", 47321)       # where hook.py sends its messages
BAUD = 9600                           # must match Serial.begin() in the sketch
HEARTBEAT = 2.0                       # seconds; the Uno says "Lost the PC" after 8 s of silence
OPEN_CHECK = 2.0                      # seconds between "is Claude Code still open?" checks
WORK_STALE = 2 * 3600                 # "working" but silent this long = assume it's over
KNOCK_STALE = 4 * 3600
USB_IDS = {0x2341, 0x2A03, 0x1A86, 0x0403, 0x10C4}   # Arduino + common clone USB chips

HERE = os.path.dirname(os.path.abspath(__file__))
STATS_FILE = os.path.join(HERE, "stats.json")
LOG_FILE = os.path.join(HERE, "bridge.log")

# What the LCD says for each tool (9 letters max so the dots fit)
TOOL_LABELS = {
    "Read": "Reading", "Edit": "Writing", "MultiEdit": "Writing", "Write": "Writing",
    "NotebookEdit": "Writing", "Bash": "Running", "PowerShell": "Running",
    "Grep": "Searching", "Glob": "Searching", "WebSearch": "Searching",
    "WebFetch": "Web page", "Agent": "Helpers", "Task": "Helpers",
    "TodoWrite": "Planning", "Skill": "Skill", "Workflow": "Workflow",
    "ToolSearch": "Tools", "Monitor": "Watching",
}
PREFIX_LABELS = [
    ("mcp__playwright", "Browsing"), ("mcp__claude-in-chrome", "Browsing"),
    ("mcp__claude_ai_Gmail", "Email"), ("mcp__Roblox", "Roblox"),
    ("mcp__claude-artifacts", "Artifact"), ("mcp__", "Connector"),
]
# Tools that mean "Claude is waiting on YOU" -> knock, with this reason
ASK_TOOLS = {"AskUserQuestion": "Question 4u", "ExitPlanMode": "Plan ready"}

VERBOSE = False


def log(msg, keep=False):
    """Print in --verbose mode; important lines also go to bridge.log."""
    line = f"{datetime.datetime.now():%Y-%m-%d %H:%M:%S}  {msg}"
    if VERBOSE:
        print(line, flush=True)
    if keep:
        try:
            if os.path.exists(LOG_FILE) and os.path.getsize(LOG_FILE) > 1_000_000:
                os.remove(LOG_FILE)                       # keep the log small
            with open(LOG_FILE, "a", encoding="utf-8") as f:
                f.write(line + "\n")
        except OSError:
            pass


def tool_label(tool):
    if tool in TOOL_LABELS:
        return TOOL_LABELS[tool]
    for prefix, label in PREFIX_LABELS:
        if tool.startswith(prefix):
            return label
    return tool[:9] or "Thinking"


def claude_open():
    """Is terminal Claude Code running? Looks for claude.exe in the process list.

    The Claude desktop app is also named claude.exe, so we read each one's
    full path and skip the desktop app's own files. Returns None if Windows
    won't tell us (then we just go by the hook messages instead).
    """
    try:
        from ctypes import wintypes

        class Entry(ctypes.Structure):            # Windows' PROCESSENTRY32W record
            _fields_ = [("size", wintypes.DWORD), ("usage", wintypes.DWORD),
                        ("pid", wintypes.DWORD), ("heap", ctypes.c_size_t),
                        ("module", wintypes.DWORD), ("threads", wintypes.DWORD),
                        ("parent", wintypes.DWORD), ("prio", ctypes.c_long),
                        ("flags", wintypes.DWORD), ("exe", ctypes.c_wchar * 260)]

        k32 = ctypes.WinDLL("kernel32")
        k32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
        k32.OpenProcess.restype = wintypes.HANDLE
        snap = k32.CreateToolhelp32Snapshot(2, 0)          # 2 = list every process
        if not snap or snap == ctypes.c_void_p(-1).value:
            return None
        found = False
        try:
            e = Entry()
            e.size = ctypes.sizeof(Entry)
            ok = k32.Process32FirstW(wintypes.HANDLE(snap), ctypes.byref(e))
            while ok and not found:
                if e.exe.lower() == "claude.exe":
                    h = k32.OpenProcess(0x1000, False, e.pid)  # 0x1000 = just ask its name
                    if h:
                        buf = ctypes.create_unicode_buffer(1024)
                        n = wintypes.DWORD(1024)
                        if k32.QueryFullProcessImageNameW(wintypes.HANDLE(h), 0, buf, ctypes.byref(n)):
                            path = buf.value.lower()
                            if "\\windowsapps\\" not in path and "\\claude-data\\" not in path:
                                found = True               # not the desktop app = terminal Claude
                        k32.CloseHandle(wintypes.HANDLE(h))
                ok = k32.Process32NextW(wintypes.HANDLE(snap), ctypes.byref(e))
        finally:
            k32.CloseHandle(wintypes.HANDLE(snap))
        return found
    except Exception:
        return None


def clock_text():
    now = datetime.datetime.now()
    return f"{now.hour % 12 or 12}:{now.minute:02d}{'am' if now.hour < 12 else 'pm'}"


class Stats:
    """Today's totals for the long-press screen, saved so restarts keep them."""

    def __init__(self):
        try:
            with open(STATS_FILE, encoding="utf-8") as f:
                d = json.load(f)
        except (OSError, ValueError):
            d = {}
        self.day = d.get("day", "")
        self.done = d.get("done", 0)
        self.work = d.get("work_sec", 0.0)
        self.rollover()

    def rollover(self):
        today = datetime.date.today().isoformat()
        if self.day != today:                             # new day, fresh count
            self.day, self.done, self.work = today, 0, 0.0

    def save(self):
        try:
            with open(STATS_FILE, "w", encoding="utf-8") as f:
                json.dump({"day": self.day, "done": self.done, "work_sec": round(self.work)}, f)
        except OSError:
            pass

    def lines(self):
        h, m = divmod(int(self.work) // 60, 60)
        worked = f"Worked {h}h{m:02d}m" if h else f"Worked {m}m"
        return f"Today: {self.done} done", worked


class Buddy:
    """Tracks every Claude Code session and decides what the buddy shows."""

    def __init__(self, stats):
        self.sessions = {}      # session id -> {state, label, reason, t, stopped}
        self.idle_cmd = "I"     # "D" right after a task finishes (he celebrates), else "I"
        self.stats = stats
        self.open = True        # is Claude Code open? False = lights off, he floats around

    def set_open(self, is_open):
        """Claude Code opened or closed. Closing wipes the slate, so reopening
        starts fresh at "Ready" (no old "Your turn" left over)."""
        if is_open == self.open:
            return False
        self.open = is_open
        self.sessions.clear()
        self.idle_cmd = "I"
        return True

    def busiest(self):
        """Knocking beats working beats idle, across all sessions."""
        live = list(self.sessions.values())
        knocks = [s for s in live if s["state"] == "knock"]
        if knocks:
            return "K", max(knocks, key=lambda s: s["t"])["reason"]
        works = [s for s in live if s["state"] == "work"]
        if works:
            return "W", max(works, key=lambda s: s["t"])["label"]
        return "idle", ""

    def state_line(self):
        if not self.open:
            return "C"                                     # closed: lights off, floating
        kind, text = self.busiest()
        return self.idle_cmd if kind == "idle" else kind + text

    def handle(self, ev):
        e, sid, tool = ev.get("e", ""), ev.get("sid") or "?", ev.get("tool") or ""
        now = time.time()
        was_busy = self.busiest()[0] != "idle"
        s = self.sessions.setdefault(
            sid, {"state": "idle", "label": "Thinking", "reason": "", "t": now, "stopped": True})
        finished = False

        if e == "start":                                   # a Claude window opened
            pass
        elif e == "prompt":                                # you sent a message
            s.update(state="work", label="Thinking", stopped=False)
        elif e == "pre":                                   # about to use a tool
            if tool in ASK_TOOLS:
                s.update(state="knock", reason=ASK_TOOLS[tool])
            else:
                s.update(state="work", label=tool_label(tool))
        elif e == "post":                                  # a tool finished
            s.update(state="work", label="Helpers" if s["stopped"] else "Thinking")
        elif e == "notify":                                # Claude wants your attention
            nt, msg = ev.get("nt", ""), (ev.get("msg") or "").lower()
            if nt == "permission_prompt" or "permission" in msg:
                s.update(state="knock", reason="Approve?")
            elif nt == "elicitation_dialog":
                s.update(state="knock", reason="Input?")
            elif nt == "idle_prompt" and s["state"] == "work":
                s["state"] = "idle"                        # was interrupted (Esc): no Stop comes
            else:
                return
        elif e == "stop":                                  # Claude finished its turn
            finished = s["state"] != "idle"
            s.update(state="idle", stopped=True)
        elif e == "substop":                               # a background helper finished
            if s["stopped"] and s["state"] == "work":
                s["state"] = "idle"
                finished = True
        elif e == "end":                                   # session closed
            self.sessions.pop(sid, None)
        else:
            return

        if sid in self.sessions:
            s["t"] = now
        if finished:
            self.stats.rollover()
            self.stats.done += 1
            self.stats.save()
        if was_busy and self.busiest()[0] == "idle":
            self.idle_cmd = "D" if finished else "I"

    def tick(self, now, dt):
        """Runs every loop: count working time, forget sessions that went silent."""
        self.stats.rollover()
        if self.busiest()[0] == "W":
            self.stats.work += dt
        was_busy = self.busiest()[0] != "idle"
        for sid, s in list(self.sessions.items()):
            age = now - s["t"]
            if (s["state"] == "work" and age > WORK_STALE) or (s["state"] == "knock" and age > KNOCK_STALE):
                s["state"] = "idle"
            elif s["state"] == "idle" and age > 24 * 3600:
                del self.sessions[sid]
        if was_busy and self.busiest()[0] == "idle":
            self.idle_cmd = "I"


class Link:
    """The USB serial connection to the Uno, reconnecting by itself."""

    def __init__(self, port=None):
        self.port = port
        self.ser = None
        self.fresh = False
        self.next_try = 0

    def find_port(self):
        if self.port:
            return self.port
        for p in list_ports.comports():
            if p.vid in USB_IDS or "arduino" in (p.description or "").lower():
                return p.device
        return None

    def connect(self):
        if self.ser:
            return True
        if time.time() < self.next_try:
            return False
        self.next_try = time.time() + 5                    # try again every 5 s
        name = self.find_port()
        if not name:
            return False
        try:
            self.ser = serial.Serial(name, BAUD, timeout=0, write_timeout=2)
        except (serial.SerialException, OSError) as ex:
            log(f"can't open {name} (in use by the IDE or demo?): {ex}", keep=True)
            return False
        log(f"connected to {name}", keep=True)
        time.sleep(2.5)                                    # opening the port restarts the Uno
        self.fresh = True
        return True

    def send(self, lines):
        try:
            for line in lines:
                self.ser.write((line + "\n").encode("ascii", "replace"))
                time.sleep(0.03)                           # small gaps: the Uno's inbox is tiny
            if self.ser.in_waiting:
                self.ser.reset_input_buffer()
        except (serial.SerialException, OSError) as ex:
            log(f"lost the Arduino: {ex}", keep=True)
            self.close()

    def close(self):
        if self.ser:
            try:
                self.ser.close()
            except Exception:
                pass
        self.ser = None


def tell_bridge(msg):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.sendto(json.dumps(msg).encode(), UDP_ADDR)


def main():
    global VERBOSE
    ap = argparse.ArgumentParser(description="Claude Buddy bridge")
    ap.add_argument("--port", help="COM port (default: find the Arduino)")
    ap.add_argument("--verbose", action="store_true", help="print every event")
    ap.add_argument("--stop", action="store_true", help="stop the running bridge")
    ap.add_argument("--pause", type=int, metavar="SECS", help="free the USB port for a while")
    args = ap.parse_args()
    VERBOSE = args.verbose

    if args.stop:
        tell_bridge({"e": "quit"})
        print("asked the bridge to stop")
        return
    if args.pause:
        tell_bridge({"e": "pause", "secs": args.pause})
        print(f"bridge lets go of the port for {args.pause} s")
        return

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.bind(UDP_ADDR)            # only one program can own this address...
    except OSError:
        print("the bridge is already running")   # ...so this also stops double-starts
        return
    sock.settimeout(0.25)

    stats = Stats()
    buddy = Buddy(stats)
    link = Link(args.port)
    last_tick = time.time()
    last_beat = 0.0
    last_save = time.time()
    last_sent = None
    paused_until = 0.0
    next_check = 0.0                   # when to look for claude.exe again
    log("bridge started", keep=True)

    while True:
        # 1. Any news from the hooks?
        try:
            data, _ = sock.recvfrom(4096)
            ev = json.loads(data.decode("utf-8"))
            if ev.get("e") == "quit":
                log("stopping", keep=True)
                break
            if ev.get("e") == "pause":
                paused_until = time.time() + int(ev.get("secs", 60))
                link.close()
                log(f"paused {ev.get('secs')} s", keep=True)
            else:
                buddy.handle(ev)
                if ev.get("e") in ("start", "end"):
                    next_check = time.time() + (0 if ev.get("e") == "start" else 1.5)
                log(f"{ev.get('e'):7} {ev.get('tool', '')[:30]:30} -> {buddy.state_line()}")
        except socket.timeout:
            pass
        except (ValueError, UnicodeDecodeError, ConnectionResetError):
            pass

        # 2. Housekeeping
        now = time.time()
        if now >= next_check:                              # is Claude Code open or closed?
            next_check = now + OPEN_CHECK
            running = claude_open()
            if running is None:                            # couldn't tell: go by the hooks
                running = buddy.open or bool(buddy.sessions)
            if buddy.set_open(running):
                log("Claude Code opened -> Ready" if running else "Claude Code closed -> lights off",
                    keep=True)
        buddy.tick(now, now - last_tick)
        last_tick = now
        if now - last_save > 60:
            stats.save()
            last_save = now

        # 3. Talk to the Arduino
        if now < paused_until or not link.connect():
            continue
        state = buddy.state_line()
        if link.fresh or now - last_beat >= HEARTBEAT:     # full update + heartbeat
            a, b = stats.lines()
            link.send(["H", "T" + clock_text(), "A" + a, "B" + b, state])
            link.fresh = False
            last_beat = now
            last_sent = state
        elif state != last_sent:                           # something changed: tell it now
            link.send([state])
            last_sent = state

    stats.save()
    link.close()


if __name__ == "__main__":
    main()
