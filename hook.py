"""Claude Code hook -> Claude Buddy bridge.

Claude Code runs this on every hook event (see settings.json), passing the
event name as an argument and details as JSON on stdin. It fires one UDP
message at bridge.py and quits. It must be fast and must never fail:
if the bridge isn't running, the message just goes nowhere.
"""
import json
import socket
import sys


def main():
    event = sys.argv[1] if len(sys.argv) > 1 else ""
    try:
        # utf-8-sig skips the invisible "BOM" marker some programs (PowerShell) add
        data = json.loads(sys.stdin.buffer.read().decode("utf-8-sig", "replace") or "{}")
    except Exception:
        data = {}
    msg = {
        "e": event,                                   # start / prompt / pre / post / notify / stop / substop / end
        "sid": data.get("session_id", ""),            # which Claude window
        "tool": data.get("tool_name", ""),            # e.g. Read, Bash, Edit
        "nt": data.get("notification_type", ""),      # e.g. permission_prompt
        "msg": str(data.get("message", ""))[:200],
    }
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.sendto(json.dumps(msg).encode(), ("127.0.0.1", 47321))
    except OSError:
        pass


if __name__ == "__main__":
    main()
