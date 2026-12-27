#!/usr/bin/env python3
"""Send shared console lines and bench lines to the S2 bench image, one step at a time; one lead alone runs this.

Each --send is one step, sent only after the previous one was answered:

  @ID COMMAND ...  a console JSONL line (docs/cli_contract.md); waits for its reply record and, when the
                   reply admits an operation, for that operation's terminal record (--no-terminal skips it)
  T...             a bench route line; ",K" and the CRC-32 (zlib) of every byte before it are added as
                   scripts/s2_bench.py adds them; waits for TRIAL admitted or TRIAL_REFUSED, and after an
                   arming route (TY, TB, TX, Ta, Te) for its CONSOLE armed or CONSOLE arm refused notice
  T!dN,T or T!rN,T  dump or release only when a single PONG after the ping lists trial T on node N. The dump waits
                   for that record's END, even if another node's END arrives first.
  c o p s M r x u A n d  one bench byte; waits for its reply. The legacy d/r forms select a single
                   unambiguous record. u gives the console axes' heap blocks back after a session
                   (DISARM freed; DISARM kept names the axis that stayed and why, and counts as refused),
                   then the console's own blocks once it holds nothing (console=closed, else
                   console=kept:REASON); a later @ line or o opens a new console.
                   A paired arming (Ta, Te) prints TRIAL_PAIR and requires a dump before release.
                   Console operations keep their own reply, terminal and release.
  wait ID          waits for the terminal record of console request ID, ok or not; with --no-terminal this
                   lets two axes' moves run while later steps (a stop) are sent
  pause MS         reads and records for MS milliseconds, sending nothing
  release-all      releases every operation this session saw accepted, each with `@ID release OP` under
                   a new ID above every ID sent so far; a refused release ends the run

A console motion line must follow its arming within any configured age cap, so
give both in one invocation. A paired Ta or Te prepares both axes. Single-axis arming can also
prepare an idle peer while the first axis retains a console operation. Opening the port drives neither EN nor BOOT, and the port must be the
recorded ESP-Prog2. Nothing is retried or replayed: a refusal, an ok:false record, a restart or a timeout ends the
run with the remaining steps unsent. Every received byte goes to --output exactly as received; the
console lines are printed with their receive time. --dry-run prints the framed bytes and opens nothing.

--allow-changes explicitly appends the attended-change experiment flag to TY/TB arming lines.
The fresh arming trial identifies this experiment, never measured qualification. Ordinary arming
closes both change kinds; no command/feedback relation is supplied for a different endpoint.

Exit codes: 0 every step answered and admitted, 2 a step was refused, 1 restart, timeout, port or usage problem.
"""

import argparse
from console_baud import add_baud
from s2_bench import (MARKER_OVERLAP, RESTART_OUTPUT, ROUTE_PROTOCOL, RealBackend, ambiguous_ping, partial_restart_marker,
                      pong_values, record_fields, retained_trials)
import json
import os
from pathlib import Path
import re
import sys
import time
import zlib

# The recorded fixture, as in s2_bench.py, s2_soak.py and s2_flash.py. A changed fixture needs a reviewed edit.
FIXTURE = {"port": "COM15", "usb_serial": "94A990398B40", "vid": 0x303A, "pid": 0x1002}
SCHEMA = "motorcontrolcan.console/1"
ARMING = frozenset("YBXae")
# Each bench byte's reply lines: (prefix, refused).
BYTE_REPLIES = {
    "[": (("PROBE_DROP armed ", False), ("PROBE_DROP refused ", True)),
    "]": (("PROBE_DROP status ", False),),
    "c": (("CAN ready ", False), ("CAN start refused", True)),
    "o": (("CONSOLE open ", False), ("CONSOLE refused ", True)),
    "p": (("PONG ", False),),
    "s": (("STATS ", False),),
    "M": (("HEAP ", False),),
    "x": (("SESSIONS closed ", False), ("SESSIONS refused ", True)),
    "u": (("DISARM freed ", False), ("DISARM kept ", True), ("DISARM refused ", True)),
    "A": (("TRIAL_ABORTING", False), ("TRIAL_ABORT refused", True)),
    "n": (("NETWORK ", False),),
    # A route record's dump starts with its header; a paired arming's waits for the console's results.
    "d": (("TRIAL id=", False), ("DUMP unavailable", True), ("DUMP refused ", True), ("TRIAL_REFUSED ", True)),
    "r": (("TRIAL record released", False), ("TRIAL release refused", True), ("TRIAL_REFUSED ", True), ("RELEASED record", False),
          ("RELEASE refused", True), ("PDO record released", False), ("PDO release refused", True),
          ("NMT result released", False), ("NMT release refused", True), ("CAP record released", False),
          ("CAP release refused", True), ("DISC record released", False), ("DISC release refused", True),
          ("COMM record released", False), ("COMM release refused", True), ("HB record released", False),
          ("HB release refused", True)),
}
CONSOLE_ID = re.compile(r"@([1-9][0-9]{0,9})(?:[ \t]|$)")
LOCAL_STEP = re.compile(r"(wait|pause) ([1-9][0-9]{0,6})$")
# The console takes at most 831 text bytes per line (ProbeConsole.h CONSOLE_LINE_CAPACITY, sized for a
# record line). The S2 UART driver's receive ring holds 256 bytes (EspProbePlatform.cpp) and the
# firmware moves at most 8 bytes per pass out of it (ProbePlatform.h INPUT_BUDGET), so a longer line is
# written in 32-byte pieces 30 ms apart: about 1 byte/ms, under the ~2 bytes/ms a 3.5 ms pass drains.
CONSOLE_LINE_BYTES = 831
PACED_ABOVE, PACE_BYTES, PACE_GAP_S = 256, 32, 0.03


class Failure(RuntimeError):
    """The run ends here; code is its exit status."""

    def __init__(self, message, code):
        super().__init__(message)
        self.code = code


def sign_line(body):
    """The T line with its integrity field: CRC-32 (zlib, IEEE) of every byte before ",K"."""
    return "%s,K%08x" % (body, zlib.crc32(body.encode("ascii")))


def change_arming(step, allow):
    """Make the optional TY/TB experiment flag explicit before CRC framing; never overwrite intent."""
    if not step.startswith(("TY", "TB")):
        return step
    baseline = 26 if step.startswith("TY") else 21
    fields = step.split(",")
    if len(fields) == baseline:
        return step + ",1" if allow else step
    if len(fields) == baseline + 1:
        if fields[-1] not in ("0", "1"):
            raise Failure("arming change flag must be 0 or 1", 1)
        if (fields[-1] == "1") != allow:
            raise Failure("arming change flag conflicts with --allow-changes", 1)
        return step
    if allow:
        raise Failure("--allow-changes requires a complete TY or TB arming line", 1)
    return step


def frame(step):
    """The bytes one step sends, and what answers it: ("console", id), ("route", arming) or ("byte", c)."""
    if not step or any(ord(c) < 32 or ord(c) > 126 for c in step if c != "\t"):
        raise Failure("step %r: printable ASCII only" % step, 1)
    if step.startswith("@"):
        match = CONSOLE_ID.match(step)
        if not match or int(match.group(1)) > 0xFFFFFFFF or len(step) > CONSOLE_LINE_BYTES:
            raise Failure("step %r: a console line is @ID with ID 1..4294967295, at most %d bytes"
                          % (step, CONSOLE_LINE_BYTES), 1)
        return (step + "\n").encode("ascii"), ("console", int(match.group(1)))
    if step.startswith("T"):
        if len(step) < 3 or ",K" in step:
            raise Failure("step %r: give the route line without its integrity field" % step, 1)
        signed = sign_line(step)
        if len(signed) - 1 > 256:
            raise Failure("step %r: longer than the firmware's route line" % step, 1)
        if step.startswith("T!"):
            record = re.fullmatch(r"T!([dr])([1-9][0-9]{0,2}),([1-9][0-9]{0,9})", step)
            if not record or int(record[2]) > 127 or int(record[3]) > 0xffffffff:
                raise Failure("record command needs d or r, node 1..127 and trial 1..4294967295", 1)
            return (signed + "\n").encode("ascii"), ("record", (record[1], record[2], record[3]))
        route = re.match(r"T[A-Za-z]([1-9][0-9]{0,2}),([1-9][0-9]{0,9})(?:,|$)", step)
        if not route or int(route[1]) > 127 or int(route[2]) > 0xffffffff:
            raise Failure("route needs a physical node 1..127 and trial 1..4294967295", 1)
        return (signed + "\n").encode("ascii"), ("route", step[1] in ARMING)
    if len(step) == 1 and step in BYTE_REPLIES:
        return step.encode("ascii"), ("byte", step)
    local = LOCAL_STEP.match(step)
    if local:
        return b"", (local.group(1), int(local.group(2)))
    if step == "release-all":
        return b"", ("release", None)
    raise Failure("step %r: only @ lines, T lines, wait ID, pause MS, release-all and the bytes %s" %
                  (step, " ".join(sorted(BYTE_REPLIES))), 1)


def console_record(line):
    """The console's JSON record, or None for any other line."""
    if not line.startswith("{"):
        return None
    try:
        record = json.loads(line)
    except ValueError:
        return None
    return record if isinstance(record, dict) and record.get("schema") == SCHEMA else None


class Session:
    """Lines from one port; every byte is copied to the transcript as received."""

    def __init__(self, port, clock, transcript, echo, sleep=time.sleep):
        self.port, self.clock, self.transcript, self.echo = port, clock, transcript, echo
        self.sleep = sleep
        self.pending = b""
        self.restart_seen = False
        self.record_open = set()  # (node, trial) admissions still awaiting END on this wire.
        self.pair_undumped = False  # A paired arming's TRIAL_PAIR line came, and no dump has started.
        self.pair = None  # The latest TRIAL_PAIR's trial and both physical nodes.
        self.terminals = {}  # Console request ID -> its terminal record, as seen.
        self.operations = []  # Operation IDs of accepted replies, in order, once each.
        self.highest = 0  # The highest console request ID sent.

    def check_restart(self):
        if self.restart_seen:
            raise Failure("unexpected MCU restart", 1)

    def send(self, data):
        self.check_restart()  # An addressed release or dump sends a second line after its ping.
        pieces = [data] if len(data) <= PACED_ABOVE else \
            [data[i:i + PACE_BYTES] for i in range(0, len(data), PACE_BYTES)]
        for index, piece in enumerate(pieces):
            if index:
                self.sleep(PACE_GAP_S)
            if self.port.write(piece) != len(piece):
                raise Failure("short write", 1)

    def receive(self, size):
        data = self.port.read(size)
        if data:
            self.transcript.write(data)
            # A read may span both the expected reply and a restart, or split the marker.
            start = max(0, len(self.pending) - MARKER_OVERLAP)
            self.pending += data
            if RESTART_OUTPUT.search(self.pending, start):
                self.restart_seen = True

    def check_inventory_buffer(self, reply):
        # A PONG may end exactly at the read boundary. Inspect one bounded
        # snapshot of waiting bytes without polling a busy port indefinitely.
        waiting = self.port.in_waiting
        if waiting:
            self.receive(min(waiting, 4096))
        self.check_restart()
        if partial_restart_marker(self.pending):
            raise Failure("incomplete restart marker", 1)
        if self.port.in_waiting or ambiguous_ping(self.pending, reply, b"TRIAL_REFUSED "):
            raise Failure("ambiguous inventory or premature response at ping", 2)

    def until(self, predicate, timeout):
        """The first line for which predicate returns a value other than None, within timeout seconds."""
        end = self.clock() + timeout
        found = None
        while True:
            while found is None and b"\n" in self.pending:
                raw, self.pending = self.pending.split(b"\n", 1)
                # Escapes keep a damaged line (a panic at another baud, a lost byte) printable on any
                # console code page; the transcript still holds the raw bytes.
                line = raw.decode("ascii", "backslashreplace").rstrip("\r")
                self.echo("%.3f %s" % (self.clock(), line))
                if line.startswith("TRIAL admitted "):
                    fields = pong_values(line)
                    self.record_open.add((fields.get("node"), fields.get("trial")))
                elif line.startswith("END trial "):
                    fields = pong_values(line)
                    if "node" in fields and "trial" in fields:
                        self.record_open.discard((fields["node"], fields["trial"].rstrip(";")))
                    elif len(self.record_open) == 1:  # Older firmware's single untagged END.
                        self.record_open.clear()
                elif line.startswith("TRIAL_PAIR "):
                    self.pair_undumped = True
                    fields = pong_values(line)
                    self.pair = (fields.get("id"), fields.get("nodes", "").split(","))
                elif line.startswith("TRIAL id="):
                    self.pair_undumped = False
                record = console_record(line)
                if record and record.get("type") == "terminal":
                    self.terminals[record.get("id")] = record
                elif record and record.get("type") == "reply" and record.get("result") == "accepted" and \
                        isinstance(record.get("operation_id"), int) and \
                        record["operation_id"] not in self.operations:
                    self.operations.append(record["operation_id"])
                found = predicate(line)
            self.check_restart()
            if found is not None and not partial_restart_marker(self.pending):
                return found
            if self.clock() >= end:
                if found is not None:
                    raise Failure("incomplete restart marker", 1)
                raise Failure("no answer within %.1f s" % timeout, 1)
            self.receive(256)


def run_step(session, step, args):
    data, (kind, key) = frame(step)
    if kind == "wait":
        if key not in session.terminals:
            session.until(lambda line: True if key in session.terminals else None, args.terminal_timeout)
        return
    if kind == "pause":
        end = session.clock() + key / 1000.0
        try:
            session.until(lambda line: None, key / 1000.0)
        except Failure:
            if session.clock() < end:
                raise
        return
    if kind == "release":
        for operation in list(session.operations):
            session.highest += 1
            line = "@%d release %d" % (session.highest, operation)
            session.echo("SEND %s" % line)
            run_step(session, line, args)
        session.operations = []
        return
    if kind == "console":
        session.highest = max(session.highest, key)
    if kind == "byte" and key == "r" and len(session.record_open) == 1 and not session.pair_undumped:
        # The record is dumped whole after it ends, and released only then.
        session.until(lambda line: None if session.record_open else True, args.terminal_timeout)
    if kind == "record":
        action, node, trial = key
        prefix = "DUMP trial " if action == "d" else "RELEASED trial "
        reply = prefix.encode("ascii")
        session.check_inventory_buffer(reply)

        def inventory(line):
            if line.startswith("PONG "):
                return record_fields(line)
            if line.startswith(("PONG_REFUSED ", "TRIAL_REFUSED ", prefix)):
                return {}

        session.send(b"p")
        pong = session.until(inventory, args.timeout)
        if pong.get("routes") != str(ROUTE_PROTOCOL) or pong.get("baud") != str(args.baud):
            raise Failure("record operation requires matching route protocol and UART rate", 2)
        records = retained_trials(pong.get("records", ""))
        if records is None or records.get(int(node)) != int(trial) or pong.get("trial", "1") != "1":
            raise Failure("record operation requires the exact retained node and trial", 2)
        session.check_inventory_buffer(reply)
        session.send(data)

        def exact(line, expected):
            if not line.startswith((expected, "TRIAL_REFUSED ")):
                return None
            fields = record_fields(line)
            if not fields:
                return False
            match = fields.get("node") == node and fields.get("trial", "").rstrip(";") == trial
            if line.startswith("TRIAL_REFUSED ") and ("node" not in fields or match):
                return False
            return True if match and line.startswith(expected) else None

        if not session.until(lambda line: exact(line, prefix), args.timeout):
            raise Failure("refused: %s" % step, 2)
        if action == "d" and not session.until(lambda line: exact(line, "END trial "), args.terminal_timeout):
            raise Failure("dump refused: %s" % step, 2)
        return
    session.send(data)
    if kind == "byte":
        def reply(line):
            for prefix, refused in BYTE_REPLIES[key]:
                if line.startswith(prefix):
                    return refused
            return None
        if session.until(reply, args.timeout):
            raise Failure("refused: %s" % step, 2)
        return
    if kind == "route":
        node, trial = step[2:].split(",")[:2]

        def matches(line):
            fields = pong_values(line)
            nodes = fields.get("nodes", fields.get("node", "")).split(",")
            if fields.get("trial", "").rstrip(";") != trial:
                return False
            if node in nodes:
                return True
            return (step[1] in "ae" and session.pair and session.pair[0] == trial and node in session.pair[1]
                    and fields.get("node") in session.pair[1])

        def admitted(line):
            if line.startswith("TRIAL admitted ") and matches(line):
                return True
            if line.startswith("TRIAL_REFUSED ") and ("node=" not in line or matches(line)):
                return False
            return None
        if not session.until(admitted, args.timeout):
            raise Failure("refused: %s" % step, 2)
        if key:
            def armed(line):
                if line.startswith("CONSOLE armed ") and matches(line):
                    return True
                if line.startswith("CONSOLE arm refused ") and matches(line):
                    return False
                return None
            if not session.until(armed, args.timeout):
                raise Failure("arming refused: %s" % step, 2)
        return

    def reply(line):
        if line.startswith("CONSOLE_REFUSED "):
            return {"ok": False}
        record = console_record(line)
        return record if record and record.get("id") == key and record.get("type") == "reply" else None
    record = session.until(reply, args.timeout)
    if record.get("ok") is False:
        raise Failure("refused: %s" % step, 2)
    if record.get("result") != "accepted" or args.no_terminal:
        return

    def terminal(line):
        found = console_record(line)
        return found if found and found.get("id") == key and found.get("type") == "terminal" else None
    if not session.until(terminal, args.terminal_timeout).get("ok"):
        raise Failure("terminal not ok: %s" % step, 2)


def check_identity(device, ports):
    named = [item for item in ports if item.device.lower() == device.lower()]
    if len(named) != 1 or named[0].serial_number != FIXTURE["usb_serial"] or \
            (named[0].vid, named[0].pid) != (FIXTURE["vid"], FIXTURE["pid"]):
        raise Failure("port is not the recorded ESP-Prog2 %s" % FIXTURE["usb_serial"], 1)


def main(argv=None, backend=None, clock=time.monotonic, out=print):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    add_baud(parser)
    parser.add_argument("--port", default=FIXTURE["port"])
    parser.add_argument("--send", action="append", required=True, metavar="STEP", help="One step, in order")
    parser.add_argument("--output", type=Path, help="Raw received bytes, appended exactly as received")
    parser.add_argument("--timeout", type=float, default=20.0, help="Seconds for each reply")
    parser.add_argument("--terminal-timeout", type=float, default=90.0, help="Seconds for a terminal record")
    parser.add_argument("--no-terminal", action="store_true", help="Do not wait for terminal records")
    parser.add_argument("--allow-changes", action="store_true",
                        help="Explicit attended-change opt-in on TY/TB arming; no measured qualification")
    parser.add_argument("--dry-run", action="store_true", help="Print the framed bytes; open nothing")
    args = parser.parse_args(argv)
    try:
        if args.allow_changes and not any(step.startswith(("TY", "TB")) for step in args.send):
            raise Failure("--allow-changes requires a TY or TB arming step", 1)
        steps = [change_arming(step, args.allow_changes) for step in args.send]
        framed = [frame(step) for step in steps]
        if args.dry_run:
            for data, (kind, _) in framed:
                if kind == "record":
                    out(repr(b"p"))
                out(repr(data))
            return 0
        backend = backend or RealBackend()
        check_identity(args.port, backend.comports())
        port = backend.open(args.port, args.baud)
        transcript = args.output.open("ab") if args.output else open(os.devnull, "wb")
        try:
            session = Session(port, clock, transcript, out)
            for step in steps:
                out("SEND %s" % step)
                run_step(session, step, args)
                session.check_restart()
        finally:
            transcript.close()
            port.close()
        return 0
    except Failure as failure:
        out("STOPPED: %s; later steps were not sent" % failure)
        return failure.code


if __name__ == "__main__":
    sys.exit(main())
