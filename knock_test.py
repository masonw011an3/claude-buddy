"""Find out what scrambles the screen during the knock.

Runs the knock 3 times, changing ONE thing each time. The test name shows
on the bottom line of the LCD. Watch which tests get garbage.
The 10-second self-heal is turned off so garbage stays visible.
"""
import sys
import time

import serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM3"
ser = serial.Serial(port, 9600, timeout=0)
START = time.time()


def send(line):
    ser.write((line + "\n").encode())


def hold(seconds):
    end = time.time() + seconds
    while time.time() < end:
        send("H")
        ser.read(ser.in_waiting or 1)  # throw away the board's debug chatter
        time.sleep(min(2, max(0, end - time.time())))


time.sleep(3)  # board resets when the port opens
send("P0")     # no 10-second heal during the tests
tests = [
    ("Test A", "X0", "J0", "LEDs OFF, no jolt"),
    ("Test B", "X1", "J0", "LEDs ON,  no jolt"),
    ("Test C", "X0", "J1", "LEDs OFF, jolt ON"),
]
for name, leds, jolt, desc in tests:
    print(f"{time.time() - START:5.1f}s  {name}: {desc}  (15 s)")
    send(leds)
    send(jolt)
    send("K" + name)   # knock, with the test name as the reason (bottom line)
    hold(15)
    send("I")          # idle between tests: the mode change re-syncs the screen
    hold(3)
send("X1")
send("J1")
send("P1")
print("tests done")
ser.close()
