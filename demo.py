"""Run Claude Buddy through every mode so you can watch them.

Usage:  py demo.py [COM3]
Opening the port resets the Uno, so we wait for it to boot first.
"""
import sys
import time

import serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM3"
ser = serial.Serial(port, 9600, timeout=0)
START = time.time()
buf = b""


def stamp():
    return f"{time.time() - START:5.1f}s"


def listen():
    """Print anything the Arduino has said, tagged with the time."""
    global buf
    buf += ser.read(ser.in_waiting or 1)
    while b"\n" in buf:
        line, buf = buf.split(b"\n", 1)
        print(f"{stamp()}   <- {line.decode(errors='replace').strip()}")


def wait(seconds):
    end = time.time() + seconds
    while time.time() < end:
        listen()
        time.sleep(0.05)


def send(line):
    ser.write((line + "\n").encode())
    print(f"{stamp()} -> {line}")


def hold(seconds):
    """Wait, sending the heartbeat so the board knows we're still here."""
    end = time.time() + seconds
    while time.time() < end:
        send("H")
        wait(min(2, max(0, end - time.time())))


wait(3)  # board resets when the port opens; let it say hi


send(time.strftime("T%I:%M%p").replace("T0", "T").lower().replace("t", "T", 1))
send("AToday: 3 done")
send("BWorked 1h12m")
steps = [
    ("I", 6, "idle: red LED, he hangs out"),
    ("WThinking", 4, "working: green LED, typing"),
    ("WReading", 4, ""),
    ("KApprove?", 7, "knocking: he needs you (tap the button!)"),
    ("WWriting", 5, "back to work"),
    ("D", 6, "done: celebration, then 'Your turn!'"),
]
for cmd, secs, note in steps:
    if note:
        print("   #", note)
    send(cmd)
    hold(secs)
wait(2)
print("demo over: he'll say 'Lost the PC' in ~8 s since nothing is talking to him now")
ser.close()
