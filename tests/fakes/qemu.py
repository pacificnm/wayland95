#!/usr/bin/env python3
"""Stands in for QEMU (tests/run.sh machines), so no real machine is run:
linked as qemu-system-ARCH and qemu-img in a folder that
W95_MACHINES_QEMU names. Writes what it was asked to W95_FAKE_QEMU_LOG.

qemu-img makes files with a line of text in them. qemu-system-ARCH listens
on its -qmp socket like the real one: a greeting, then an answer a command.
With "-fake-crash" (the machine's extra options) it prints an error and ends."""
import json, os, socket, sys

name, args = os.path.basename(sys.argv[0]), sys.argv[1:]


def log(text):
    with open(os.environ["W95_FAKE_QEMU_LOG"], "a", encoding="utf-8") as f:
        f.write(text + "\n")


if args[:2] == ["-display", "help"]:
    print("Available display backend types:\nnone\ngtk")
    sys.exit()
log(name + " " + " ".join(args))
if name == "qemu-img":
    if args[0] == "create":
        with open(args[4], "w") as f:
            f.write("a disk of " + args[5])
    elif args[0] == "convert":
        with open(args[4], "w") as f:
            f.write("a copy of " + args[3])
    sys.exit()
if "-fake-crash" in args:
    print(name + ": the made-up error", file=sys.stderr)
    sys.exit(1)

path = args[args.index("-qmp") + 1].removeprefix("unix:").split(",")[0]
server = socket.socket(socket.AF_UNIX)
server.bind(path)
server.listen(1)
status = "running"
while True:
    line = server.accept()[0].makefile("rw")

    def say(what):
        line.write(json.dumps(what) + "\r\n")
        line.flush()

    say({"QMP": {"version": {}, "capabilities": []}})
    for text in line:
        asked = json.loads(text)
        command, given = asked["execute"], asked.get("arguments", {})
        if command != "query-status":
            log("qmp " + command + "".join(" " + str(v) for v in given.values()))
        answer = {}
        if command == "query-status":
            answer = {"status": status}
        elif command == "human-monitor-command":
            answer = ""
        elif command in ("stop", "cont"):
            status = "paused" if command == "stop" else "running"
            say({"event": "STOP" if command == "stop" else "RESUME"})
        say({"return": answer})
        if command in ("quit", "system_powerdown"):
            say({"event": "SHUTDOWN", "data": {"guest": command != "quit"}})
            sys.exit()
