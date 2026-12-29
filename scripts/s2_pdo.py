#!/usr/bin/env python3
"""Run one planned PDO stream session on the S2 bench, or analyze a retained one; one lead alone runs this.

run: validates the recorded USB identity, opens only that port (neither EN nor BOOT is driven),
pings, refuses unless the image speaks the lines the plan uses (PONG pdo=1: N, P, R, W; pdo=2 adds
E; pdo=3 adds C, the bounded silent capture; pdo=4 adds D, K and H: the discovery scan, the typed
communication reads and the guarded heartbeat commissioning; pdo=5 adds the N line's r and c, NMT Reset
Node and Reset Communication; pdo=6 adds J, the isolated TPDO1 transmission-type experiment; pdo=8 adds
prompt 55's L, the owner's link lines, U, the unplug watch that restarts the controller itself once
when a TX lifetime expires, which runs beside a soak the plan started, and y and z, one explicit marker
read on node 1 or 2 for a route that no owner resync step reopens)
with no soak, trial, watch or capture
held, then sends the plan's steps in order and captures every byte to rx.bin. A step sends one
console command (a single byte, or an N, P, R, W, E, J, C, D, K, H, S line of
examples/s2_bench/PdoCommand.h and the soak) and
waits for its expected reply; a refusal or a missing reply ends the plan. The plan is the
only source of device commands: nothing is retried, replayed or added, and no NMT, write or stop
is sent on the plan's behalf. A reset (N<node>,r or N<node>,c) is an attended fault-recovery experiment:
it invalidates every fact about that node, nothing else in the firmware sends one, and the plan must start
a watch (P<seconds>) before it and not end it, so that the record holds the boot-up frame if one follows;
the watch must last past the reset. If the plan ends early while a watch runs (admitted, even before
its PDOW_BEGIN line), only "P0" is sent, and while a capture collects, only "C0"; each ends local work
and sends nothing on CAN. Whatever state the drives were left in, Operational included, is recorded
and reported, not repaired.

An n step waits for its listing's "END network" line, named or not: the firmware refuses most commands
until then. A record whose terminal copy cannot be parsed (console loss) is printed once more with one
"d" and the reprint is checked instead; if that copy cannot be parsed either, or the record has no dump
(an NMT result), one "r" releases it, so that it does not block the next session, and the plan still
ends. d and r are local: they send nothing on CAN, and a release keeps configuration and uncertainty.

--campaign names an s2_bench.py campaign ledger: the session holds its lock file from before the ledger
is read until session.json is written, refuses a busy, missing or broken ledger, and records the
ledger's entry count and last digest. It appends no entry: the ledger counts s2_bench.py's motion and
settings sends only. --watch-wait-s lets the preflight wait, bounded, for a watch an earlier session
left running to print its PDOW_END, then ping once more; it sends nothing else meanwhile.

analyze: replays rx.bin offline through the s2_evidence grammar and reports, per received ID, the
watch's frames and on-device statistics, every NMT request with its TX completion time, the first
and last frame of each ID around each NMT request, for each reset the first boot-up frame (0x700 + node,
one byte 00) printed after it, heartbeat states, every PDO record read or
write with its raw values, every capture record with its frames per ID, and every D, K and H
record with its header and typed lines. For a complete watch, a preceding TPDO readback
can interpret the copied payload by its actual standard data identifier. Visible map
changes, reused identifiers with different layouts and incomplete captures suppress
interpretation where provenance is ambiguous. Times are the S2's monotonic microseconds: a frame's hi is its ISR clock
sample at enqueue, an upper bound, never an exact bus timestamp. A watched frame is not a qualified
PDO sample.

A session directory holds plan.json (the plan as given), session.json (request, fixture, steps and
their outcomes), rx.bin and rx.txt (identical bytes). The directory must not exist beforehand.
"""

import argparse
from console_baud import add_baud
import json
from pathlib import Path
import subprocess
import sys

import s2_bench as bench
import s2_evidence as evidence

ROOT = Path(__file__).resolve().parents[1]
FIXTURE = {"port": "COM15", "usb_serial": "94A990398B40", "vid": 0x303A, "pid": 0x1002}
CAPTURE_LIMIT = 64 << 20
PING_TIMEOUT_S = 3.0
DEFAULT_TIMEOUT_S = 3.0
WATCH_STOP_S = 5.0
CAPTURE_STOP_S = 30.0  # A stopped capture's record prints after the end: up to 137 lines.
DUMP_S = 30.0  # A d reprints a whole held record, a capture's up to 137 lines.
DUMP_REFUSALS = ("DUMP unavailable", "DUMP refused")
# The n listing ends with this line; until then the firmware refuses most commands (main.cpp networkDump).
# Prompt 66 run 294 sent N2,r on the listing's first NETWORK line and it was refused (backlog S46).
NETWORK_END = "END network"
NETWORK_END_S = 5.0  # What the retained prompt 66 plans gave the two-node listing.
WATCH_WAIT_LIMIT_S = 3600  # The longest watch a P line starts.
# Replies that end a plan: the firmware refused the command, so nothing after it may follow.
REFUSALS = ("PDO_LINE refused", "PDO_READ refused", "PDO_WRITE refused", "PDO_CONFIG refused", "PDOW refused",
            "PDOW_STOP refused",
            "NMT refused", "NMT release refused", "RELEASE refused", "PDO release refused", "SOAK_REFUSED",
            "TRIAL_REFUSED", "UNKNOWN command", "HEARTBEAT refused", "PDO refused", "IDENTITY refused",
            "CAN start refused", "DUMP unavailable", "OUTPUT_FORMAT_ERROR", "CAP refused",
            "CAP_STOP refused", "CAP release refused", "DISC refused", "COMM refused", "HB refused",
            "DISC release refused", "COMM release refused", "HB release refused", "NETWORK refused",
            "LINK_WATCH refused", "MARKER refused")
LINE_COMMANDS = ("N", "P", "R", "W", "E", "J", "C", "D", "K", "H", "S")
# The PDO line letters each image protocol (PONG pdo=) serves. An older image answers an unknown
# letter as single-byte commands: E1,100 there would start a node-1 identity read, and C1,10,64 the
# same through its digits. Neither is ever sent to an image that does not serve it.
# pdo=4 adds D, K and H; on a pdo=3 image "K1" would be UNKNOWN then a node-1 identity read.
PDO_PROTOCOLS = {"1": frozenset("NPRW"), "2": frozenset("NPRWE"), "3": frozenset("NPRWEC"),
                 "4": frozenset("NPRWECDKH"), "5": frozenset("NPRWECDKH"),
                 "6": frozenset("NPRWEJCDKH"), "7": frozenset("NPRWEJCDKH"), "8": frozenset("NPRWEJCDKH")}
# Prompt 55's single bytes (pdo=8): L prints link lines and U arms the unplug watch. Older images answer
# both as UNKNOWN, so neither is ever sent to one.
LINK_PROTOCOL = 8
LINK_BYTES = frozenset("LUyz")
PDO_LETTERS = "NPRWEJCDKH"
# q, w (NMT Pre-operational) and m (the fixed TPDO1 map experiment) are not offered: their terminals
# are not checked here. NMT goes through N lines.
# M (pdo=4) prints one HEAP line: internal heap totals and regions; it sends nothing on CAN.
SINGLE_BYTES = set("cpsrdnhjX34MLUyz")
# The admission line and end line of every command whose firmware terminal decides whether later
# steps may follow, keyed by the command itself, never by the plan's own expect text.
CHECKED = {"N": ("NMT admitted", "NMT request"), "R": ("PDO_READ admitted", "END raw"),
           "W": ("PDO_WRITE admitted", "END raw"), "E": ("PDO_CONFIG admitted", "END PDO"),
           "J": ("PDO_CONFIG admitted", "END PDO"),
           "h": ("HEARTBEAT experiment admitted", "END raw"),
           "j": ("HEARTBEAT experiment admitted", "END raw"), "3": ("IDENTITY admitted", "END raw"),
           "4": ("IDENTITY admitted", "END raw"), "C": ("CAP admitted", "END capture"),
           "D": ("DISC admitted", "END discovery"), "K": ("COMM admitted", "END comm"),
           "H": ("HB admitted", "END heartbeat"), "U": ("LINK_WATCH armed", "LINK_WATCH_END"),
           "y": ("MARKER admitted", "MARKER node="), "z": ("MARKER admitted", "MARKER node=")}
NMT_NAMES = {1: "start", 2: "stop", 0x80: "pre-operational", 0x81: "reset-node", 0x82: "reset-communication"}
# The N line's letter for each command (examples/s2_bench/PdoCommand.cpp). r and c, the two resets, need PONG
# pdo=5: an older image refuses them as syntax. They are attended fault-recovery experiments only.
NMT_LETTERS = {"o": 1, "s": 2, "p": 0x80, "r": 0x81, "c": 0x82}
RESET_COMMANDS = frozenset((0x81, 0x82))
RESET_PROTOCOL = 5
# The record each command leaves held, and the reply of the r that releases it. The bench firmware
# admits R, W, E, h, j, 3, 4 and m only with no NMT result and no PDO record held, and N only with
# no record of any kind held; while a D, K or H record is held it admits nothing but p, s, n, d and r
# (examples/s2_bench/main/main.cpp, each command's accepted condition).
# The 2026-11-06 replay plans stopped twice: once expecting the wrong release line after E, once
# leaving node 2 Operational because an N's result was never released before the next N.
HOLDS = {"R": "raw", "W": "raw", "h": "raw", "j": "raw", "3": "raw", "4": "raw", "E": "pdo", "N": "nmt",
         "J": "pdo", "C": "capture", "D": "discovery", "K": "comm", "H": "heartbeat"}
RELEASE_LINES = {"raw": "RELEASED record", "pdo": "PDO record released", "nmt": "NMT result released",
                 "capture": "CAP record released", "discovery": "DISC record released",
                 "comm": "COMM record released", "heartbeat": "HB record released"}
DISCOVERY_MODES = {"o": 0, "p": 1, "i": 2}  # Passive observation, one probe, nine identity uploads.


def capture_stop(text):
    """True for the C0 line, which ends a running capture: it holds no record and has no terminal."""
    return text[:1] == "C" and len(text) > 1 and text[1:].isdigit() and int(text[1:]) == 0


def capture_plan(text):
    """(identity, seconds, frames) of a C start line, or None when it is not one."""
    fields = text[1:].split(",")
    if text[:1] != "C" or len(fields) != 3 or not all(f.isdigit() for f in fields):
        return None
    return tuple(int(f) for f in fields)


def discovery_plan(text):
    """(mode, seconds, select, expect) of a D line, or None when it is not one the firmware admits."""
    fields = text[1:].split(",")
    if text[:1] != "D" or len(fields) != 4 or fields[0] not in DISCOVERY_MODES or \
            not all(f.isdigit() for f in fields[1:]):
        return None
    mode = DISCOVERY_MODES[fields[0]]
    seconds, select, expect = (int(f) for f in fields[1:])
    if not 1 <= seconds <= 60 or select > 2 or expect > 1 or (expect and mode != 2):
        return None
    return mode, seconds, select, expect


def nmt_plan(text):
    """(node, command byte) of an N line, or None when it is not one the firmware admits."""
    fields = text[1:].split(",")
    if text[:1] != "N" or len(fields) != 2 or fields[0] not in ("1", "2") or fields[1] not in NMT_LETTERS:
        return None
    return int(fields[0]), NMT_LETTERS[fields[1]]


def line_problem(text):
    """Why a checked line is not one the firmware admits, or None. Checked before anything is sent:
    an H line names prompt 38's one reviewed value, raw 1000, and no reverse transition exists."""
    if text[0] == "N" and nmt_plan(text) is None:
        return "%r is not N<1|2>,<o|s|p|r|c>" % text
    if text[0] in "RW" and not pdo_selection(text):
        return "invalid PDO selection %r" % text
    if text[0] == "E" and text not in ("E1,0", "E1,100", "E2,0", "E2,100"):
        return "invalid event timer selection %r" % text
    if text[0] == "D" and discovery_plan(text) is None:
        return "%r is not D<o|p|i>,<seconds 1..60>,<select 0..2>,<expect 0|1, 1 only with i>" % text
    if text[0] == "K" and text not in ("K1", "K2"):
        return "%r is not K1 or K2" % text
    if text[0] == "H" and text not in ("H1,1000", "H2,1000"):
        return "%r is not H1,1000 or H2,1000: only raw 0 to raw 1000 is reviewed" % text
    if text[0] == "J" and text not in ("J1,1", "J1,255", "J2,1", "J2,255"):
        return "%r is not J<1|2>,<1|255>: only the isolated transmission-type transition is reviewed" % text
    return None


class SessionError(RuntimeError):
    """Nothing was sent, or the session could not continue; the message names the failed fact."""


def check_plan(plan):
    """Validate a plan without touching anything; returns the normalized steps."""
    if not isinstance(plan, dict) or not isinstance(plan.get("steps"), list) or not plan["steps"]:
        raise SessionError("a plan is an object with a non-empty steps list")
    for key in ("purpose", "authorization"):
        if not isinstance(plan.get(key), str) or not plan[key].strip():
            raise SessionError("the plan must state its %s" % key)
    steps = []
    held = None  # (kind, step number) of the record the plan has not released yet.
    watching = False  # A P<seconds> step was sent and no P0 has ended it.
    for number, step in enumerate(plan["steps"], 1):
        if not isinstance(step, dict):
            raise SessionError("step %d is not an object" % number)
        unknown = set(step) - {"send", "expect", "end", "timeout_s", "end_timeout_s", "wait_s", "note",
                               "require"}
        if unknown:
            raise SessionError("step %d has unknown keys %s" % (number, sorted(unknown)))
        if "send" in step:
            text = step["send"]
            if not isinstance(text, str) or not text:
                raise SessionError("step %d sends nothing" % number)
            if len(text) == 1:
                if text not in SINGLE_BYTES:
                    raise SessionError("step %d: %r is not a reviewed single-byte command" % (number, text))
            elif text[0] not in LINE_COMMANDS or any(c in text for c in "\r\n") or not text.isascii():
                raise SessionError("step %d: %r is not an N, P, R, W, E, J, C, D, K, H or S line" % (number, text))
            elif line_problem(text):
                raise SessionError("step %d: %s" % (number, line_problem(text)))
            if not isinstance(step.get("expect"), str) or not step["expect"]:
                raise SessionError("step %d: a send needs the reply it expects" % number)
            if text == "n":
                step = network_step(number, step)
        elif "wait_s" not in step:
            raise SessionError("step %d neither sends nor waits" % number)
        for key in ("timeout_s", "end_timeout_s", "wait_s"):
            if key in step and not (isinstance(step[key], (int, float)) and 0 < step[key] <= 900):
                raise SessionError("step %d: %s must be 0..900 s" % (number, key))
        if "end" in step and "send" not in step:
            raise SessionError("step %d: end needs a send" % number)
        # Work whose terminal decides whether later steps may follow names its exact admission and end.
        if "send" in step and step["send"][0] in CHECKED and not capture_stop(step["send"]):
            admission, end = CHECKED[step["send"][0]]
            if step["expect"] != admission or step.get("end") != end:
                raise SessionError("step %d: %r needs expect %r and end %r" % (number, step["send"], admission, end))
            plan = capture_plan(step["send"]) if step["send"][0] == "C" else ()
            if plan is None:
                raise SessionError("step %d: %r is not C<capture>,<seconds>,<frames>" % (number, step["send"]))
            # The record prints after the capture's own duration: the end must be waited for past it.
            if plan and step.get("end_timeout_s", DEFAULT_TIMEOUT_S) <= plan[1]:
                raise SessionError("step %d: a %d s capture needs end_timeout_s above %d" %
                                   (number, plan[1], plan[1]))
            # A discovery record can end only at its window; a passive one always does.
            scan = discovery_plan(step["send"]) if step["send"][0] == "D" else None
            if scan and step.get("end_timeout_s", DEFAULT_TIMEOUT_S) <= scan[1]:
                raise SessionError("step %d: a %d s discovery needs end_timeout_s above %d" %
                                   (number, scan[1], scan[1]))
        if "require" in step:
            check_requirements(number, step["require"])
        text = step.get("send", "")
        if text[:1] == "P" and text[1:].isdigit():
            watching = int(text[1:]) > 0
        reset = nmt_plan(text) if text[:1] == "N" else None
        if reset and reset[1] in RESET_COMMANDS and not watching:
            raise SessionError("step %d: %r is an NMT reset; start a watch (P<seconds>) before it, so that the "
                               "record holds the boot-up frame if one follows" % (number, text))
        held = check_release(number, step, held)
        steps.append(step)
    return steps


def network_step(number, step):
    """The step to run for an n: it ends at the listing's END network line, whether the plan names it or
    not, so that no later step is sent while the listing still prints. Without a named end the wait is
    NETWORK_END_S. A step that expects the END line itself already ends there."""
    if step["expect"].startswith(NETWORK_END):
        if "end" in step:
            raise SessionError("step %d: n expects %r, its own end; name no other" % (number, step["expect"]))
        return step
    if step.get("end", NETWORK_END) != NETWORK_END:
        raise SessionError("step %d: the n listing ends at %r, not %r" % (number, NETWORK_END, step["end"]))
    return dict(step, end=NETWORK_END, end_timeout_s=step.get("end_timeout_s", NETWORK_END_S))


def check_release(number, step, held):
    """One held record at a time, released by an r that expects that record's own release line.
    An r before any record of this plan may release one left by an earlier session. Returns the
    record held after this step. A plan may end with a record held."""
    text = step.get("send")
    if text == "r":
        if held is None:
            # A record left by an earlier session: the plan cannot know which, the firmware does.
            if not any(line.startswith(step["expect"]) for line in RELEASE_LINES.values()):
                raise SessionError("step %d: r expects %r, which is no release line" % (number, step["expect"]))
            return None
        wanted = RELEASE_LINES[held[0]]
        if not wanted.startswith(step["expect"]):  # The runner matches a reply by prefix.
            raise SessionError("step %d: r releases the %s record of step %d; expect %r" %
                               (number, held[0], held[1], wanted))
        return None
    if text and text[0] in HOLDS and (len(text) == 1) == (text[0] in SINGLE_BYTES) and not capture_stop(text):
        if held is not None:
            raise SessionError("step %d: %r while the %s record of step %d is held; release it first" %
                               (number, text, held[0], held[1]))
        return (HOLDS[text[0]], number)
    return held


def check_requirements(number, require):
    """A requirement names a record kind, optional fields selecting the latest such record, and the
    fields it must hold; RESULT objects are written "1800:05". Checked before the step is sent."""
    if not isinstance(require, list) or not require:
        raise SessionError("step %d: require is a non-empty list" % number)
    for item in require:
        if not isinstance(item, dict) or set(item) - {"kind", "where", "match"} or \
                not isinstance(item.get("kind"), str) or not isinstance(item.get("match"), dict) or \
                not item["match"] or not isinstance(item.get("where", {}), dict):
            raise SessionError("step %d: each requirement has kind, optional where, and match" % number)


def _field(name, value):
    if name == "object" and isinstance(value, str):
        index, _, sub = value.partition(":")
        return [int(index, 16), int(sub, 16)]
    return value


def requirement_problem(require, lines):
    """None when every requirement holds on the latest matching parsed record, else why not."""
    records = [evidence.parse_line(number, text) for number, text in enumerate(lines, 1)]
    parsed = [r for r in records if r.status == "parsed"]
    for item in require:
        where = {k: _field(k, v) for k, v in item.get("where", {}).items()}
        candidates = [r for r in parsed if r.kind == item["kind"] and
                      all(r.values.get(k) == v for k, v in where.items())]
        if not candidates:
            return "no %s record%s" % (item["kind"], " with %s" % item["where"] if where else "")
        latest = candidates[-1].values
        for key, wanted in item["match"].items():
            if latest.get(key) != _field(key, wanted):
                return "%s %s=%r, required %r" % (item["kind"], key, latest.get(key), wanted)
    return None


def tool_digests():
    """SHA-256 of the runner and parser that ran, so a session names its exact tools."""
    import hashlib
    here = Path(__file__).resolve().parent
    return {name: hashlib.sha256((here / name).read_bytes()).hexdigest()
            for name in ("s2_pdo.py", "s2_evidence.py")}


def encode(text):
    return text.encode("ascii") if len(text) == 1 else text.encode("ascii") + b"\n"


class Capture:
    """Raw bytes as received; lines are split only to know when a step is answered."""

    def __init__(self, port, clock):
        self.port, self.clock = port, clock
        self.data = bytearray()
        self.partial = bytearray()
        self.lines = []

    def read(self):
        chunk = self.port.read(min(max(self.port.in_waiting, 1), 4096))
        if chunk:
            self.data.extend(chunk)
            self.partial.extend(chunk)
            while b"\n" in self.partial:
                line, _, rest = self.partial.partition(b"\n")
                self.lines.append(line.rstrip(b"\r").decode("utf-8", errors="replace"))
                self.partial = bytearray(rest)
            if len(self.data) > CAPTURE_LIMIT:
                raise SessionError("bounded capture capacity exceeded")
        return chunk

    def until(self, seconds, done, start=None):
        """Read until done(line) for a line at or after index start; returns (index, line) or None."""
        deadline = self.clock.monotonic() + seconds
        seen = len(self.lines) if start is None else start
        while True:
            for index in range(seen, len(self.lines)):
                if done(self.lines[index]):
                    return index, self.lines[index]
            seen = len(self.lines)
            if self.clock.monotonic() >= deadline:
                return None
            self.read()

    def send(self, data):
        if self.port.write(data) != len(data):
            raise SessionError("short command write; do not replay")


def _answer(expect):
    def done(line):
        return line.startswith(expect) or line.startswith(REFUSALS)
    return done


def watch_running(lines):
    """True when the last watch admitted or begun in the capture has no PDOW_END after it. The admission
    counts: while an n listing prints, PDOW_BEGIN follows the listing's end (prompt 66 run 294, whose
    60 s watch was left running and refused runs 295 and 297; backlog S46)."""
    running = False
    for line in lines:
        if line.startswith(("PDOW admitted", "PDOW_BEGIN ")):
            running = True
        elif line.startswith("PDOW_END "):
            running = False
    return running


def pdo_selection(text):
    """Fields echoed on admission by the S2 R and W commands."""
    parts = text[1:].split(",")
    read = text[0] == "R"
    if len(parts) != (3 if read else 5) or (read and parts[1] not in ("r", "t")):
        return None
    fields = [parts[0], parts[2]] if read else parts
    if any(not p.isascii() or not p.isdigit() or len(p) > 10 for p in fields):
        return None
    node, slot, *edit = map(int, fields)
    if node not in (1, 2) or slot > 3 or any(value > 0xffffffff for value in edit):
        return None
    if read:
        return dict(node=node, dir=parts[1], set=slot)
    sub, baseline, value = edit
    if sub not in (1, 2, 3, 5):
        return None
    return dict(node=node, set=slot, sub=sub, baseline=baseline, value=value)


def captured_terminal(step, capture, start, end, admission=None):
    lines = capture.lines[start:end + 1]
    if admission is not None:
        # A dump repeats the held record, without a new admission.
        lines.insert(0, admission)
    if any(line.startswith("PC ") for line in lines):
        # The watch can span several records. A compact frame needs its own
        # BEGIN origin even when the command started in the middle of it.
        for i in range(start - 1, -1, -1):
            line = capture.lines[i]
            if line.startswith(("PDOW_END ", "S2_BENCH ready", "rst:0x")):
                break
            if line.startswith("PDOW_BEGIN "):
                lines.insert(0, line)
                break
    return terminal_problem(step, lines)


def terminal_problem(step, lines):
    """Check the firmware's own terminal for a step's work, parsed through the s2_evidence grammar.

    lines runs from the admission reply to the end marker. A raw record must hold its RAW header with
    failure 0 and no loss, on the step's node, with every RESULT successful and the expected count; an
    NMT request must carry the sent node and command, outcome 0 and a confirmed TX. An E record must
    show the confirmed event-timer change itself (config_problem). Returns None when the work
    succeeded, otherwise why the plan must stop. An end marker alone never counts.
    """
    records = list(evidence.iter_capture_records(line.encode("utf-8") for line in lines))
    parsed = [r for r in records if r.status == "parsed"]
    text = step["send"]
    command = text[0]
    if command in "RWEJ":
        if line_problem(text):
            return "pdo_command_invalid"
        # A reprint can recover a damaged header, never an intervening boot.
        node = int(text[1:].partition(",")[0])
        if any(r.kind != "ADMITTED" and record_breaks_map(r, node) for r in parsed):
            return "pdo_record_interrupted"
    count = {"R": 9, "W": 3, "h": 3, "j": 3, "3": 26, "4": 26}.get(command)
    if count is not None:
        headers = [r for r in parsed if r.kind == "RAW"]
        results = [r for r in parsed if r.kind == "RESULT"]
        ends = [r for r in parsed if r.kind == "END" and r.raw.startswith("END raw")]
        if len(headers) != 1 or len(ends) != 1:
            return "raw_terminal_unparsed"
        header = headers[0].values
        if command in "RW":
            selection = pdo_selection(text)
            node = selection["node"]
        else:
            node = 1 if text in "h3" else 2
        if header.get("failure") != 0 or header.get("lost") != 0 or ends[0].values.get("lost") != 0:
            return "raw_failure_%s" % header.get("failure")
        if node is not None and header.get("node") != node:
            return "raw_wrong_node"
        if len(results) != count or header.get("terminals") != count or \
                any(r.values.get("outcome") != 0 for r in results):
            return "raw_results_incomplete"
        if command in "RW":
            groups = _raw_records(records)
            if len(groups) != 1 or groups[0]["values"] != selection:
                return "pdo_admission_differs"
            return pdo_record_problem(groups[0])
    if command in ("E", "J"):
        if any(r.status == "malformed" for r in records):
            return "pdo_terminal_unparsed"
        return config_problem(text, parsed)
    if command == "C":
        return capture_problem(text, parsed)
    if command == "D":
        return discovery_problem(text, parsed)
    if command == "K":
        return comm_problem(text, parsed)
    if command == "H":
        return heartbeat_problem(text, parsed)
    if command == "N":
        nmts = [r for r in parsed if r.kind == "NMT"]
        if len(nmts) != 1:
            return "nmt_result_unparsed"
        v = nmts[0].values
        wanted = NMT_LETTERS[text.split(",")[1]]
        if v.get("target") != int(text[1]) or v.get("cmd") != wanted:
            return "nmt_wrong_request"
        if v.get("outcome") != 0 or v.get("txConfirmed") != 1:
            return "nmt_not_transmitted"
    return None


CONFIG_FIELDS = ("node", "transition", "raw", "lastStep", "effectStep", "failedStep")


def sdo_request(index, sub, width=0, value=0):
    """Expected expedited request bytes. A zero width denotes an upload."""
    command = {0: 0x40, 1: 0x2f, 2: 0x2b, 4: 0x23}[width]
    return (bytes([command]) + index.to_bytes(2, "little") + bytes([sub]) + value.to_bytes(4, "little")).hex()


def sent_payload(frame, node):
    if frame["id"] != 0x600 + node or frame["ext"] or frame["rtr"] or frame["dlc"] != 8 or not frame["ok"]:
        return None
    return frame["data"]


def config_problem(text, parsed):
    """Check one E or J record: its PDO header, nineteen RESULTs and the sole wire write.

    Success is the firmware's own confirmed readback of the requested change on the sent node:
    failure 0, nothing lost, transition 2 (event timer), the requested raw literal, map confirmed,
    no uncertainty, write acknowledged (ackMask 01) and the epoch migrated, steps 1..10 confirmed
    and none failed; every RESULT successful, the tenth the 1800:05 download, the readback of
    1800:05 the literal, and exactly one non-upload frame to the node, 2B 00 18 05 then the literal.
    J instead needs transition 3 and an exact 1800:02 U8 download. Both complete nine-field
    baseline and readback, operation/request/step identities and terminal evidence are checked;
    type 1 is still an experiment, never a sample-provenance or drive-effect qualification.
    """
    headers = [r for r in parsed if r.kind == "PDO"]
    results = [r for r in parsed if r.kind == "RESULT"]
    ends = [r for r in parsed if r.kind == "END" and r.raw.startswith("END PDO")]
    if len(headers) != 1 or len(ends) != 1 or any(key not in headers[0].values for key in CONFIG_FIELDS):
        return "pdo_terminal_unparsed"  # Includes an image whose record lacks the configuration fields.
    header = headers[0].values
    node, raw = (int(field) for field in text[1:].split(","))
    admissions = [r for r in parsed if r.kind == "ADMITTED"]
    if len(admissions) != 1 or not admissions[0].raw.startswith("PDO_CONFIG admitted") or \
            admissions[0].values != dict(node=node, raw=raw):
        return "pdo_admission_differs"
    if not admissions[0].number < headers[0].number < ends[0].number or \
            any(not headers[0].number < r.number < ends[0].number for r in results):
        return "pdo_record_incomplete"
    transmission = text[0] == "J"
    subindex, width, transition = (2, 1, 3) if transmission else (5, 2, 2)
    if header["failure"] != 0 or header["lost"] != 0:
        return "pdo_failure_%s" % header["failure"]
    if header["node"] != node:
        return "pdo_wrong_node"
    if header["transition"] != transition or header["raw"] != raw:
        return "pdo_wrong_request"
    if (header["confirmed"], header["uncertain"], header["ackMask"], header["migrated"], header["lastStep"],
            header["effectStep"], header["failedStep"]) != (1, 0, 1, 1, 10, 1, 0):
        return "pdo_not_confirmed"
    if len(results) != 19 or header["terminals"] != 19 or any(r.values.get("outcome") != 0 for r in results):
        return "pdo_results_incomplete"
    if results[9].values["object"] != [0x1800, subindex] or results[9].values.get("dir") != 1 or \
            any(r.values.get("dir") != 0 for i, r in enumerate(results) if i != 9):
        return "pdo_write_differs"
    readbacks = [r.values for r in results[10:] if r.values["object"] == [0x1800, subindex]]
    if len(readbacks) != 1 or readbacks[0]["size"] != width or \
            int.from_bytes(bytes.fromhex(readbacks[0]["data"])[:width], "little") != raw:
        return "pdo_readback_differs"
    expected_write = sdo_request(0x1800, subindex, width, raw)
    # dumpPdo can append tail copies while printing. END PDO does not
    # repeat the counts, so the header gives only the minimum to expect.
    if header["tailLost"] or not header["effects"] or sum(r.kind == "TAIL" for r in parsed) < header["tail"]:
        return "pdo_evidence_incomplete"
    traffic = [r.values for r in parsed if r.kind == "TRAFFIC"]
    sent = [t for t in traffic if t["k"] == 1]
    writes = [(t["id"], t["data"]) for t in sent if not t["data"].startswith("40")]
    if writes != [(0x600 + node, expected_write)]:
        return "pdo_write_bytes_differ"
    problem = config_snapshot_problem(node, raw, transmission, results)
    if problem:
        return problem
    if len(traffic) != header["traffic"] or len(sent) != len(results):
        return "pdo_evidence_incomplete"
    for frame, result in zip(sent, results):
        index, sub = result.values["object"]
        expected = expected_write if result.values["dir"] else sdo_request(index, sub)
        if sent_payload(frame, node) != expected:
            return "pdo_wire_evidence_differs"
    return None


def successful_stages(result):
    # resultLine reports queued, possible TX and protocol ACK in bits 2, 3
    # and 5. A local TX confirmation can arrive separately. Bits 6 and 7
    # indicate uncertainty or cleanup and contradict an ordinary success.
    return result.get("st", 0) & ~0x13 == 0x2c


def config_snapshot_problem(node, raw, transmission, results):
    """The E and J candidates: nine exact baseline uploads, one write, nine exact final uploads.

    This mirrors the public workflow's observable contract, including the opposite type at the
    baseline and unchanged map/timers. No default or stale RESULT can fill a missing field.
    """
    objects = ((0x1800, 1, 4), (0x1800, 2, 1), (0x1800, 3, 2), (0x1800, 5, 2),
               (0x1a00, 0, 1), (0x1a00, 1, 4), (0x1a00, 2, 4), (0x1a00, 3, 4), (0x1a00, 4, 4))
    before = [0x180 + node, 255, 100, 0, 3,
              0x60410010, 0x60610008, 0x60640020, 0]
    changed = 1 if transmission else 3
    before[changed] = (255 if raw == 1 else 1) if transmission else (0 if raw == 100 else 100)
    after = before[:]
    after[changed] = raw
    values = [r.values for r in results]
    operation = values[0].get("op", 0)
    epoch = values[0].get("ne", 0)
    previous_completed = 0
    owner_requests = []
    for i, value in enumerate(values):
        native_step = i + 1 if i < 9 else i - 8
        native_operation = operation if i < 9 else operation + 1
        native_request = native_step if i < 9 else native_operation
        if not operation or not epoch or value.get("op") != native_operation or \
                value.get("req") != native_request or value.get("step") != native_step or \
                value.get("ne") != epoch or not value.get("oreq") or value.get("node", node) != node:
            return "pdo_result_identity_differs"
        owner_requests.append(value["oreq"])
        if value.get("ack") != 1 or value.get("possible") != 1 or value.get("uncertain") != 0 or \
                value.get("abort") != 0 or value.get("cleanup") != 0 or value.get("reason") != 0 or \
                len(value["data"]) != 8 or not successful_stages(value) or \
                value["admitted"] < previous_completed or value["completed"] < value["admitted"]:
            return "pdo_result_evidence_differs"
        previous_completed = value["completed"]
        if i == 9:
            if value["size"] != 0:
                return "pdo_write_differs"
            continue
        slot = i if i < 9 else i - 10
        index, sub, width = objects[slot]
        if value["object"] != [index, sub] or value["size"] != width:
            return "pdo_snapshot_shape_differs"
        data = bytes.fromhex(value["data"])
        wanted = before[slot] if i < 9 else after[slot]
        if len(data) != 4 or int.from_bytes(data[:width], "little") != wanted:
            return "pdo_baseline_differs" if i < 9 else "pdo_snapshot_readback_differs"
    if len(set(owner_requests)) != len(owner_requests) or owner_requests != sorted(owner_requests):
        return "pdo_result_identity_differs"
    return None


def capture_problem(text, parsed):
    """Check one capture record: its own identity throughout, an orderly end at its duration, nothing
    lost, overflowed or refused at the gate, the normal level requested and the gate open again, and
    exactly the CAP_F lines it says it stored. A record with zero frames passes: a silent S2 beside
    silent drives can legitimately see nothing, and frames prove neither capture nor silence."""
    identity, seconds, frames = capture_plan(text)
    rows = {kind: [r.values for r in parsed if r.kind == kind and r.values.get("cap") == identity]
            for kind in ("CAP_REC", "CAP_TIME", "CAP_LEVEL", "CAP_CTRL", "CAP_OWNER", "CAP_IMAGE", "CAP_F",
                         "CAP_END")}
    if any(len(rows[k]) != 1 for k in ("CAP_REC", "CAP_TIME", "CAP_LEVEL", "CAP_IMAGE", "CAP_END")) or \
            len(rows["CAP_CTRL"]) != 2 or len(rows["CAP_OWNER"]) != 2:
        return "capture_record_unparsed"
    if any(r.kind.startswith("CAP_") and r.values.get("cap") != identity for r in parsed if "cap" in r.values):
        return "capture_wrong_identity"
    record, level, timing = rows["CAP_REC"][0], rows["CAP_LEVEL"][0], rows["CAP_TIME"][0]
    if record["reason"] != "duration":
        return "capture_ended_%s" % record["reason"]
    if record["seconds"] != seconds or record["capacity"] != frames or \
            timing["end"] - timing["begin"] < seconds * 1000000:
        return "capture_wrong_plan"
    if record["lost"] or record["tapDropped"] or record["overflow"] or rows["CAP_END"][0]["lost"]:
        return "capture_incomplete"
    if record["txRefused"]:
        return "capture_send_attempted"  # Something was admitted and refused at the closed gate.
    if (level["begin"], level["exit"], level["reopened"]) != (1, 1, 1):
        return "capture_exit_not_normal"
    if len(rows["CAP_F"]) != record["stored"] or rows["CAP_END"][0]["stored"] != record["stored"] or \
            [f["i"] for f in rows["CAP_F"]] != list(range(record["stored"])):
        return "capture_frames_differ"
    return None


def discovery_problem(text, parsed):
    """Check one D record: the scan the line asked for, both nodes settled without cancellation,
    interface change, refused progression or unresolved route, and the host selection it asked for,
    which sends nothing. Passive mode sends nothing and a silent node is a legitimate NO_RESPONSE
    (heartbeat disabled); a probe or identity scan needs every upload successful and both nodes
    PRESENCE or GENERIC_IDENTITY, with EXPECTATION_MATCH when the line compares the fixture identity.
    Success is an evidenced responder or raw identity, never a model, firmware or motor fact."""
    mode, seconds, select, expect = discovery_plan(text)
    headers = [r.values for r in parsed if r.kind == "DISC"]
    targets = [r.values for r in parsed if r.kind == "DISC_T"]
    selections = [r.values for r in parsed if r.kind == "DISC_SELECT"]
    ends = [r for r in parsed if r.kind == "END" and r.raw.startswith("END discovery")]
    results = [r.values for r in parsed if r.kind == "RESULT"]
    if len(headers) != 1 or len(targets) != 2 or len(selections) != 1 or len(ends) != 1:
        return "discovery_record_unparsed"
    header = headers[0]
    if (header["mode"], header["seconds"], header["targets"], header["completed"]) != (mode, seconds, 2, 2):
        return "discovery_wrong_request"
    if header["cancelled"] or header["changed"] or header["failed"] or header["lost"]:
        return "discovery_interrupted"
    if [t["node"] for t in targets] != [1, 2]:
        return "discovery_wrong_targets"
    if any(t["unresolved"] for t in targets) or header["unresolved"]:
        return "discovery_unresolved"
    if mode == 0:
        if results or header["admitted"] or header["terminals"]:
            return "discovery_passive_sent"
        if any(t["outcome"] not in (1, 3) for t in targets):  # PRESENCE or NO_RESPONSE
            return "discovery_passive_outcome"
    else:
        count = 2 if mode == 1 else 18
        if len(results) != count or header["terminals"] != count or header["admitted"] != count:
            return "discovery_results_incomplete"
        if any(r.get("dir") != 0 or r["outcome"] != 0 for r in results):
            return "discovery_service_failed"
        wanted, confidence = (1, 1) if mode == 1 else (2, 3 if expect else 2)
        for target in targets:
            if target["outcome"] != wanted or target["confidence"] != confidence or not target["current"]:
                return "discovery_outcome_%d" % target["outcome"]
    selection = selections[0]
    if selection["node"] != select:
        return "discovery_wrong_selection"
    if select and (not selection["attempted"] or not selection["selected"] or
                   selection["tx0"] != selection["tx1"]):
        return "discovery_selection_refused"
    return None


COMM_ORDER = ([("COMM_NETWORK", None, None), ("COMM_NODE", None, None)] +
              [("COMM_PDO", "t", n) for n in range(1, 5)] + [("COMM_MAP", "t", n) for n in range(1, 5)] +
              [("COMM_PDO", "r", n) for n in range(1, 5)] + [("COMM_MAP", "r", n) for n in range(1, 5)])


def comm_problem(text, parsed):
    """Check one K record: all eighteen typed groups of the sent node published in their fixed order,
    95 successful uploads and no download among them. The values are raw stored settings: no route,
    map, unit or active setting is established by a complete record."""
    node = int(text[1:])
    headers = [r.values for r in parsed if r.kind == "COMM"]
    ends = [r for r in parsed if r.kind == "END" and r.raw.startswith("END comm")]
    groups = [r for r in parsed if r.kind in ("COMM_NETWORK", "COMM_NODE", "COMM_PDO", "COMM_MAP")]
    results = [r.values for r in parsed if r.kind == "RESULT"]
    if len(headers) != 1 or len(ends) != 1:
        return "comm_record_unparsed"
    header = headers[0]
    if header["node"] != node:
        return "comm_wrong_node"
    if header["failure"] != 0 or header["outcome"] != 1:
        return "comm_failure_%s" % header["failure"]
    if header["published"] != 18 or header["group"] != 18 or len(groups) != 18 or \
            any(g.values["node"] != node for g in groups):
        return "comm_groups_incomplete"
    if [(g.kind, g.values.get("dir"), g.values.get("pdo")) for g in groups] != COMM_ORDER:
        return "comm_groups_out_of_order"
    if len(results) != 95 or header["terminals"] != 95 or any(r["outcome"] != 0 for r in results):
        return "comm_results_incomplete"
    if any(r.get("dir") != 0 for r in results):
        return "comm_write_present"
    return None


def heartbeat_problem(text, parsed):
    """Check one H record: the profile's own confirmed result on the sent node. Success is failure 0,
    nothing lost, state SUCCEEDED with the write acknowledged, the migration done, readback raw 1000
    matched and published without uncertainty; three RESULTs, 1017:00 upload of 0000, its download
    and its upload of e803; and exactly one non-upload frame to the node, 2B 17 10 00 E8 03 00 00.
    A stored readback is not active producer timing, persistence or a host-loss reaction."""
    node = int(text[1:].split(",")[0])
    headers = [r.values for r in parsed if r.kind == "HB"]
    preparations = [r.values for r in parsed if r.kind == "HB_PREP"]
    ends = [r for r in parsed if r.kind == "END" and r.raw.startswith("END heartbeat")]
    results = [r.values for r in parsed if r.kind == "RESULT"]
    if len(headers) != 1 or len(preparations) != 1 or len(ends) != 1:
        return "heartbeat_record_unparsed"
    header = dict(preparations[0], **headers[0])
    if header["node"] != node:
        return "heartbeat_wrong_node"
    if header["failure"] != 0 or header["lost"] != 0 or ends[0].values.get("lost") != 0:
        return "heartbeat_failure_%s" % header["failure"]
    if (header["state"], header["ack"], header["matched"], header["published"], header["readback"],
            header["raw"], header["uncertain"], header["migrated"]) != (4, 1, 1, 1, 1000, 1000, 0, 1):
        return "heartbeat_not_confirmed"
    if len(results) != 3 or header["terminals"] != 3 or any(r["outcome"] != 0 for r in results):
        return "heartbeat_results_incomplete"
    if [r["object"] for r in results] != [[0x1017, 0]] * 3 or [r.get("dir") for r in results] != [0, 1, 0]:
        return "heartbeat_steps_differ"
    if (results[0]["size"], results[0]["data"][:4], results[2]["size"], results[2]["data"][:4]) != \
            (2, "0000", 2, "e803"):
        return "heartbeat_values_differ"
    writes = [r.values["data"] for r in parsed if r.kind == "TRAFFIC" and r.values.get("k") == 1 and
              r.values.get("id") == 0x600 + node and not r.values["data"].startswith("40")]
    if writes != ["2b171000e8030000"]:
        return "heartbeat_write_bytes_differ"
    return None


def capture_running(lines):
    """True when the last CAP admitted in the capture has no CAP_REC after it: still collecting."""
    running = False
    for line in lines:
        if line.startswith("CAP admitted"):
            running = True
        elif line.startswith("CAP_REC "):
            running = False
    return running


def redump(step, entry, capture, clock):
    """Recheck an unparsed terminal on one reprint of the held record (d); returns the reprint's
    problem, or the first copy's when the record has no dump or no complete reprint arrives.

    Backlog S39: J1 on fbb506ac (prompt 66 g13) lost bytes of its PDO header on the console; the device
    had confirmed 1800:02=ff, but the host stopped with the record held and the next J was refused."""
    problem = entry["unparsed"]
    if HOLDS[step["send"][0]] == "nmt":
        return problem  # An NMT result has no dump: main.cpp answers d with DUMP unavailable.
    end = CHECKED[step["send"][0]][1]
    start = len(capture.lines)
    capture.send(b"d")
    item = {"sent": "d", "tx_hex": b"d".hex(), "utc": clock.utc()}
    entry["redump"] = item
    found = capture.until(DUMP_S, lambda line: line.startswith((end,) + DUMP_REFUSALS), start)
    if found is None:
        item["outcome"] = "no_end"
        return problem
    item.update(end=found[1], end_line=found[0] + 1)
    if not found[1].startswith(end):
        item["outcome"] = "refused"
        return problem
    admission = entry["reply"] if step["send"][0] in "RWEJ" else None
    problem = captured_terminal(step, capture, start, found[0], admission)
    item["outcome"] = "unparsed" if problem and problem.endswith("_unparsed") else \
        "failed" if problem else "parsed"
    return problem


def release_unparsed(step, capture, clock):
    """One r for a record whose terminal no copy showed: it would otherwise refuse the next session's
    work. The release is local and keeps the firmware's configuration and uncertainty."""
    wanted = RELEASE_LINES[HOLDS[step["send"][0]]]
    start = len(capture.lines)
    capture.send(b"r")
    item = {"step": "cleanup", "sent": "r", "tx_hex": b"r".hex(), "utc": clock.utc(), "expect": wanted}
    found = capture.until(DEFAULT_TIMEOUT_S, _answer(wanted), start)
    if found is None:
        item["outcome"] = "no_release_reply"
    else:
        item.update(reply=found[1], outcome="released" if found[1].startswith(wanted) else "release_refused")
    return item


def run_steps(steps, capture, clock):
    """Send the plan; returns (step results, stop reason). Stops at the first refusal or silence."""
    results = []
    reason = "completed"
    for number, step in enumerate(steps, 1):
        entry = {"step": number, "note": step.get("note", "")}
        results.append(entry)
        if "require" in step:
            # Fail closed: a prerequisite that the capture does not show stops the plan unsent.
            problem = requirement_problem(step["require"], capture.lines)
            if problem:
                entry.update(outcome="requirement_failed", problem=problem)
                reason = "requirement_failed"
                break
        if "send" in step:
            text = step["send"]
            start = len(capture.lines)
            entry.update(sent=text, tx_hex=encode(text).hex(), utc=clock.utc(), monotonic=clock.monotonic())
            capture.send(encode(text))
            found = capture.until(step.get("timeout_s", DEFAULT_TIMEOUT_S), _answer(step["expect"]), start)
            if found is None:
                entry["outcome"] = "no_reply"
                reason = "no_reply"
                break
            index, line = found
            entry.update(reply=line, reply_line=index + 1)
            if not line.startswith(step["expect"]):
                entry["outcome"] = "refused"
                reason = "refused"
                break
            if "end" in step:
                end = capture.until(step.get("end_timeout_s", DEFAULT_TIMEOUT_S),
                                    lambda line: line.startswith(step["end"]), index + 1)
                if end is None:
                    entry["outcome"] = "no_end"
                    reason = "no_end"
                    break
                entry.update(end=end[1], end_line=end[0] + 1)
                problem = captured_terminal(step, capture, index, end[0])
                if problem and problem.endswith("_unparsed"):
                    # A damaged copy is no device result: the held record is printed once more.
                    entry["unparsed"] = problem
                    problem = redump(step, entry, capture, clock)
                if problem:
                    # The work ended without its stated success: nothing that depends on it is sent.
                    entry["outcome"] = "terminal_failed"
                    entry["problem"] = problem
                    reason = "terminal_failed"
                    if problem.endswith("_unparsed"):
                        results.append(release_unparsed(step, capture, clock))
                    break
            entry["outcome"] = "answered"
        else:
            entry.update(wait_s=step["wait_s"], utc=clock.utc())
            capture.until(step["wait_s"], lambda line: False)
            entry["outcome"] = "waited"
    if reason != "completed" and watch_running(capture.lines):
        # Only the local watch is ended; it sends nothing on CAN. Device state stays as it is.
        start = len(capture.lines)
        capture.send(b"P0\n")
        results.append({"step": "cleanup", "sent": "P0", "tx_hex": b"P0\n".hex(), "utc": clock.utc()})
        end = capture.until(WATCH_STOP_S, lambda line: line.startswith("PDOW_END "), start)
        results[-1]["outcome"] = "watch_ended" if end else "no_watch_end"
    if reason != "completed" and capture_running(capture.lines):
        # Only the local capture is ended; it sends nothing on CAN, and its record stays held.
        start = len(capture.lines)
        capture.send(b"C0\n")
        results.append({"step": "cleanup", "sent": "C0", "tx_hex": b"C0\n".hex(), "utc": clock.utc()})
        end = capture.until(CAPTURE_STOP_S, lambda line: line.startswith("END capture"), start)
        results[-1]["outcome"] = "capture_ended" if end else "no_capture_end"
    return results, reason


def repository_state():
    try:
        revision = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "HEAD"], capture_output=True, text=True,
                                  timeout=30, check=False).stdout.strip()
        # Tracked files only: untracked editor or evidence files do not change the code that ran.
        status = subprocess.run(["git", "-C", str(ROOT), "status", "--porcelain", "--untracked-files=no"],
                                capture_output=True, text=True, timeout=30, check=False).stdout
        return {"host_revision": revision, "host_dirty": bool(status.strip())}
    except OSError:
        return {"host_revision": None, "host_dirty": None}


def check_identity(port, serial_number, ports):
    if serial_number != FIXTURE["usb_serial"]:
        raise SessionError("USB serial %s is not the recorded fixture %s" % (serial_number, FIXTURE["usb_serial"]))
    named = [item for item in ports if item.device.lower() == port.lower()]
    if len(named) != 1 or named[0].serial_number != serial_number or \
            (named[0].vid, named[0].pid) != (FIXTURE["vid"], FIXTURE["pid"]):
        raise SessionError("port is not the uniquely selected ESP-Prog2")
    return {"port": named[0].device, "serial": named[0].serial_number, "vid": named[0].vid, "pid": named[0].pid}


def ping(capture):
    """(line index, PONG fields) of one p, or (None, None) when no PONG arrives."""
    start = len(capture.lines)
    capture.send(b"p")
    found = capture.until(PING_TIMEOUT_S, lambda line: line.startswith("PONG "), start)
    if found is None:
        return None, None
    return found[0], dict(word.split("=", 1) for word in found[1].split()[1:] if "=" in word)


def preflight(capture, steps=(), watch_wait_s=0.0):
    """Ping; refuse unless the image speaks the plan's lines and holds no soak or trial record. With
    watch_wait_s, a watch already running is given that long to print its PDOW_END, then one more p
    decides; nothing else is sent meanwhile."""
    capture.until(0.2, lambda line: False)  # Retain whatever already waits; never flush unseen evidence.
    index, values = ping(capture)
    if values is not None and values.get("watch", "0") != "0" and watch_wait_s > 0 and \
            capture.until(watch_wait_s, lambda line: line.startswith("PDOW_END "), index + 1) is not None:
        index, values = ping(capture)
    if values is None:
        return None, "no_ping"
    letters = {step["send"][0] for step in steps if len(step.get("send", "")) > 1 and step["send"][0] in PDO_LETTERS}
    if values.get("pdo") not in PDO_PROTOCOLS:
        return values, "image_without_pdo_lines"
    if not letters <= PDO_PROTOCOLS[values["pdo"]]:
        return values, "image_without_pdo_config"
    if int(values["pdo"]) < 7 and any(step.get("send", "").startswith("P") and
                                     "," in step["send"] for step in steps):
        return values, "image_without_compact_watch"
    if int(values["pdo"]) < LINK_PROTOCOL and any(step.get("send", "") in LINK_BYTES for step in steps):
        return values, "image_without_link"
    resets = [step for step in steps if step.get("send", "")[:1] == "N" and nmt_plan(step["send"]) and
              nmt_plan(step["send"])[1] in RESET_COMMANDS]
    if resets and int(values["pdo"]) < RESET_PROTOCOL:
        return values, "image_without_nmt_reset"
    if values.get("soak") != "0":
        return values, "soak_running"
    if values.get("trial") != "0":
        return values, "trial_record_held"
    if values.get("watch") != "0":
        return values, "watch_running"
    # Images before pdo=3 have no capture and print no field; from pdo=3 on it is always printed.
    if values.get("capture", "0") != "0":
        return values, "capture_held"
    return values, None


def hold_campaign(path, clock):
    """--campaign: the ledger's lock, held for the whole session as s2_bench.py holds it, and the ledger
    state the session records. A busy, missing or broken ledger refuses the session before anything is
    created or sent. No entry is appended: Campaign.load admits only s2_bench.py's send, result and
    paired reservation entries, and a PDO plan is none of them."""
    lock = bench.CampaignLock(path)
    try:
        lock.acquire(clock)
        ledger = bench.Campaign(path, False).load()
    except bench.Refused as error:
        lock.release()
        raise SessionError(str(error))
    return lock, {"ledger": str(path), "lock": str(lock.path), "entries": len(ledger.entries),
                  "last_digest": ledger.last_digest}


def dry_run(args, plan, steps, output):
    print("plan %s: %d steps; %s" % (args.plan, len(steps), plan["purpose"]))
    for number, step in enumerate(steps, 1):
        print("  %2d %s" % (number, json.dumps(step)))
    if args.campaign is not None:
        lock = bench.CampaignLock(args.campaign).path
        try:
            state = "%d entries" % len(bench.Campaign(args.campaign, False).load().entries)
        except bench.Refused as error:
            state = "would refuse: %s" % error
        print("campaign %s: %s; would hold %s for the whole session%s" %
              (args.campaign, state, lock, "; would refuse now: campaign busy" if lock.exists() else ""))
    print("would write %s; touches nothing now" % output)
    return 0


def run(args, backend=None, clock=None):
    plan = json.loads(Path(args.plan).read_text(encoding="utf-8"))
    steps = check_plan(plan)
    output = Path(args.output)
    if args.dry_run:
        return dry_run(args, plan, steps, output)
    if output.exists():
        raise SessionError("%s exists; evidence is never overwritten" % output)
    backend = backend or bench.RealBackend()
    clock = clock or bench.RealClock()
    usb = check_identity(args.port, args.serial, backend.comports())
    lock, campaign = hold_campaign(args.campaign, clock) if args.campaign is not None else (None, None)
    try:
        return run_session(args, plan, steps, output, backend, clock, usb, campaign)
    finally:
        if lock is not None:
            lock.release()


def run_session(args, plan, steps, output, backend, clock, usb, campaign):
    """Everything after the refusals: the session directory, the plan's steps and the capture."""
    output.mkdir(parents=True)
    (output / "plan.json").write_text(json.dumps(plan, indent=2) + "\n", encoding="utf-8")
    session = {"command": "pdo-session", "started_utc": clock.utc(), "usb": usb, "argv": sys.argv[1:],
               "plan_file": str(args.plan), "baud": args.baud, "reset": False, "retry": False, "tools": tool_digests(),
               "watch_wait_s": args.watch_wait_s, **repository_state()}
    if campaign is not None:
        session["campaign"] = campaign
    port = backend.open(usb["port"], args.baud)
    capture = Capture(port, clock)
    try:
        pong, refusal = preflight(capture, steps, args.watch_wait_s)
        session["pong"] = pong
        if refusal:
            session.update(reason=refusal, steps=[])
        else:
            results, reason = run_steps(steps, capture, clock)
            session.update(reason=reason, steps=results)
            capture.until(args.tail_s, lambda line: False)
    finally:
        try:
            capture.until(0.1, lambda line: False)
        finally:
            port.close()
        session["ended_utc"] = clock.utc()
        session["bytes"] = len(capture.data)
        (output / "rx.bin").write_bytes(bytes(capture.data))
        (output / "rx.txt").write_bytes(bytes(capture.data))
        (output / "session.json").write_text(json.dumps(session, indent=2) + "\n", encoding="utf-8")
    print("session %s: %s, %d bytes" % (output, session["reason"], session["bytes"]))
    return 0 if session["reason"] == "completed" else 1


# ---------------------------------------------------------------- offline analysis

def _raw_records(records):
    """Group RAW headers with their RESULT terminals, in capture order."""
    groups, current = [], None
    for record in records:
        if current is not None and "node" in current["values"] and \
                record_breaks_map(record, current["values"]["node"]):
            current["interrupted"] = True
        if record.status != "parsed":
            continue
        if record.kind == "ADMITTED" and record.raw.startswith(("PDO_READ admitted", "PDO_WRITE admitted",
                                                                 "HEARTBEAT experiment admitted")):
            current = {"admitted": record.raw.partition(";")[0], "line": record.number, "results": [],
                       "traffic_count": 0, "tail_count": 0, "requests": [],
                       "values": dict(record.values)}
            groups.append(current)
        elif record.kind == "RAW" and current is not None:
            if "header" in current:
                current["duplicate_header"] = True
            current["header"] = dict(record.values)
        elif record.kind == "RESULT" and current is not None and "header" in current and "end" not in current:
            v = record.values
            current["results"].append(dict(v, object="%04x:%02x" % tuple(v["object"]),
                                           abort="%08x" % v["abort"], epoch=v.get("ne", v.get("epoch"))))
        elif record.kind in ("TRAFFIC", "TAIL") and current is not None and "header" in current:
            current[record.kind.lower() + "_count"] += 1
            if record.kind == "TRAFFIC" and record.values["k"] == 1 and "node" in current["values"]:
                current["requests"].append(sent_payload(record.values, current["values"]["node"]))
        elif record.kind == "END" and record.raw.startswith("END raw") and current is not None:
            current["end"] = record.number
            current["end_values"] = record.values
            current = None
    return groups


def pdo_record_problem(group):
    """Correlate RawEvidence's operation, owner requests and exact ordered R/W fields."""
    values = group["values"]
    header = group.get("header", {})
    end = group.get("end_values", {})
    write = group["admitted"].startswith("PDO_WRITE")
    count = 3 if write else 9
    results = group["results"]
    if group.get("interrupted") or group.get("duplicate_header") or len(results) != count or \
            not header.get("id") or header.get("node") != values["node"] or header.get("failure") != 0 or \
            any(record.get("lost") != 0 or record.get("tailLost") != 0 or record.get("terminals") != count or
                record.get("traffic") != group["traffic_count"] for record in (header, end)):
        return "pdo_record_incomplete"
    # Tail capture continues while the record is printed. The final count
    # can grow from the header's count, and must match the actual copies.
    if not header["tail"] <= group["tail_count"] == end["tail"]:
        return "pdo_record_incomplete"
    if len(group["requests"]) != count:
        return "pdo_wire_evidence_differs"
    comm = (0x1400 if values.get("dir") == "r" else 0x1800) + values["set"]
    if write:
        sub = values["sub"]
        width = {1: 4, 2: 1, 3: 2, 5: 2}[sub]
        fields = [(comm, sub)] * 3
        sizes = (width, 0, width)
    else:
        fields = [(comm, sub) for sub in (1, 2, 3, 5)] + [(comm + 0x200, sub) for sub in range(5)]
        # R records server-indicated widths. Preserve any mismatch in the raw
        # report but do not use that record for decoding or a dependent edit.
        sizes = (4, 1, 2, 2, 1, 4, 4, 4, 4)
    previous_request = previous_end = 0
    epoch = results[0]["epoch"]
    for step, (r, field, size) in enumerate(zip(results, fields, sizes), 1):
        if r.get("op") != header["id"] or not epoch or r["epoch"] != epoch or \
                r.get("node", values["node"]) != values["node"] or r.get("req") != step or \
                r["step"] != step or r.get("oreq", 0) <= previous_request:
            return "pdo_result_identity_differs"
        download = write and step == 2
        if r["object"] != "%04x:%02x" % field or r.get("dir") != int(download) or \
                len(r["data"]) != 8 or r["size"] != size or \
                r["admitted"] < previous_end or r["completed"] < r["admitted"] or \
                r["outcome"] or not r["ack"] or not r["possible"] or r["uncertain"] or \
                r["abort"] != "00000000" or r.get("cleanup") != 0 or r.get("reason") != 0:
            return "pdo_result_evidence_differs"
        if not successful_stages(r):
            return "pdo_result_stages_differ"
        request = sdo_request(*field, width, values["value"]) if download else sdo_request(*field)
        if group["requests"][step - 1] != request:
            return "pdo_wire_evidence_differs"
        if write and not download:
            expected = values["baseline" if step == 1 else "value"]
            if int.from_bytes(bytes.fromhex(r["data"])[:size], "little") != expected:
                return "write_readback_differs"
        previous_request, previous_end = r["oreq"], r["completed"]
    return None


def tpdo_readback(group):
    """Return the standard enabled identifier and layout from a complete R reply."""
    values = group["values"]
    if not group["admitted"].startswith("PDO_READ") or values.get("dir") != "t" or \
            not 1 <= values["node"] <= 127 or not 0 <= values["set"] < 4 or pdo_record_problem(group):
        return None
    results = group["results"]
    data = [int.from_bytes(bytes.fromhex(r["data"])[:r["size"]], "little") for r in results]
    cob_id, _, _, _, count, *words = data
    # Bit 30 governs RTR and does not change the standard data identifier.
    if cob_id & 0xbffff800 or not cob_id & 0x7ff or count > len(words):
        return None
    entries = [(word >> 16, (word >> 8) & 0xff, word & 0xff) for word in words[:count]]
    if any(not index or not bits or bits % 8 for index, _, bits in entries) or \
            sum(bits for _, _, bits in entries) > 64 or len({e[:2] for e in entries}) != count:
        return None
    return (values["node"], values["set"]), ("%03x" % (cob_id & 0x7ff), entries)


def record_breaks_map(record, node):
    """A read already under way cannot establish a map across an interruption."""
    if record.status == "malformed" and record.kind in ("RESULT", "RAW", "END"):
        return True
    boundary = map_invalidation(record)
    return boundary is not None and boundary[0] in (0, node)


def map_invalidation(record):
    """Routes whose map can no longer explain samples after a visible change."""
    if record.role == "boot" or (record.status == "malformed" and record.kind in (
            "ADMITTED", "NMT", "PDOW_BEGIN", "PDOW_F", "PDOW_END", "CORRUPT")):
        return 0, None
    if record.status != "parsed":
        return None
    v = record.values
    if record.kind == "ADMITTED":
        if record.raw.startswith("PDO_WRITE admitted") or (
            record.raw.startswith("PDO_READ admitted") and v["dir"] == "t"
        ):
            return v["node"], v["set"]
        if record.raw.startswith("PDO_CONFIG admitted"):
            return v["node"], 0
        if record.raw.startswith("PDO admitted"):
            return 1, 0  # The S2 m command edits node 1 TPDO1.
        if record.raw.startswith("NMT admitted") and v["cmd"] in RESET_COMMANDS:
            return v["node"], None
    if record.kind == "NMT" and v["cmd"] in RESET_COMMANDS and v["possible"]:
        return v["target"], None
    # Raw traffic records pad to eight bytes, unlike a watch's DLC-sized copy.
    received = record.kind == "PDOW_F" or (record.kind in ("TRAFFIC", "TAIL") and v["k"] == 0)
    if received and not (v["ext"] or v["rtr"]) and 0x701 <= v["id"] <= 0x77f and \
            v["dlc"] == 1 and v["data"][:2] == "00":
        return v["id"] - 0x700, None
    return None


SIGNED = {0x6064, 0x606C, 0x607A, 0x60FF, 0x6062, 0x6063, 0x60F4}


def decode(frame, entries):
    """Decode one payload by a read map; None when the bytes do not fill it exactly."""
    data = frame["data"]
    try:
        payload = bytes.fromhex("" if data == "-" else data)
    except ValueError:
        return None
    if len(payload) != frame["dlc"] or (data != "-" and not payload):
        return None
    out, offset = {}, 0
    for index, sub, bits in entries:
        if bits % 8:
            return None
        size = bits // 8
        if offset + size > len(payload):
            return None
        out["%04x:%02x" % (index, sub)] = int.from_bytes(payload[offset:offset + size], "little",
                                                        signed=index in SIGNED)
        offset += size
    return out if offset == len(payload) else None


def _stats(times):
    gaps = [b - a for a, b in zip(times, times[1:])]
    if not gaps:
        return {"count": len(times)}
    mean = sum(gaps) / len(gaps)
    sd = (sum((g - mean) ** 2 for g in gaps) / len(gaps)) ** 0.5
    ordered = sorted(gaps)
    return {"count": len(times), "first": times[0], "last": times[-1], "min_gap": ordered[0],
            "max_gap": ordered[-1], "mean_gap": round(mean, 1), "sd_gap": round(sd, 1),
            "p50_gap": ordered[len(ordered) // 2], "p99_gap": ordered[min(len(ordered) - 1, len(ordered) * 99 // 100)]}


def captures(records):
    """Each capture record: its header lines, and per received ID the stored frames' count, receive
    upper bounds and gaps. hi is the ISR clock sample at enqueue, an upper bound, never a bus time;
    pre and post frames are listed but kept out of the gap statistics."""
    out, current = [], None
    for record in records:
        if record.status != "parsed" or record.role != "capture":
            continue
        v = record.values
        if record.kind == "CAP_REC":
            current = {"record": v, "ids": {}, "frames": 0, "boundary": 0}
            out.append(current)
        elif current is None or v.get("cap") != current["record"]["cap"]:
            continue
        elif record.kind == "CAP_F":
            current["frames"] += 1
            key = "%s%x" % ("x" if v["ext"] else "", v["id"])
            entry = current["ids"].setdefault(key, {"count": 0, "hi": [], "dlc": v["dlc"], "data": v["data"]})
            entry["count"] += 1
            entry["data"] = v["data"]
            if v["pre"] or v["post"]:
                current["boundary"] += 1
            elif v["bounds"] or v["exact"]:
                entry["hi"].append(v["hi"])
        elif record.kind in ("CAP_TIME", "CAP_LEVEL", "CAP_IMAGE"):
            current[record.kind[4:].lower()] = v
        elif record.kind in ("CAP_CTRL", "CAP_OWNER"):
            current.setdefault(record.kind[4:].lower(), {})[v["which"]] = v
        elif record.kind == "CAP_END":
            current["end"] = v
    for item in out:
        for entry in item["ids"].values():
            entry["stats"] = _stats(entry.pop("hi"))
    return out


COMMISSIONING_LINES = ("DISC_T", "DISC_ID", "DISC_PROBE", "DISC_SELECT", "COMM_NETWORK", "COMM_NODE", "COMM_PDO",
                       "COMM_MAP", "HB_PREP")


def commissioning(records):
    """Each D, K and H record: its header and typed lines, in capture order. RESULT and TRAFFIC lines
    stay in the capture; the typed values are raw observations, never interpreted settings."""
    out, current = [], None
    for record in records:
        if record.status != "parsed":
            continue
        if record.kind in ("DISC", "COMM", "HB"):
            current = {"kind": record.kind, "line": record.number, "header": dict(record.values), "lines": []}
            out.append(current)
        elif current is not None and record.kind in COMMISSIONING_LINES:
            current["lines"].append(dict(record.values, kind=record.kind))
        elif current is not None and record.kind == "END" and \
                record.raw.startswith(("END discovery", "END comm", "END heartbeat")):
            current = None
    return out


def nmt_resets(nmts, watches):
    """Each NMT reset with the boot-up frames a watch printed after its TX completion: 0x700 + node, one data
    byte 00, timed. covered says whether a watch began before that completion and had not ended by it; only
    then can the absence of a boot-up mean anything, and only with unprinted 0. A boot-up shows that the node
    reported one, not what it reset or kept."""
    out = []
    for nmt in nmts:
        if nmt["cmd"] not in RESET_COMMANDS:
            continue
        ident = "%03x" % (0x700 + nmt["target"])
        covering = [w for w in watches if w["begin"]["t"] <= nmt["completed"] and
                    (w["end"] is None or w["end"]["t"] > nmt["completed"])]
        boots = sorted(f["hi"] for w in watches for f in w["frames"].get(ident, [])
                       if f["timed"] and f["dlc"] == 1 and f["data"] == "00" and f["hi"] > nmt["completed"])
        last = [(w["end"] or (w["sums"][-1] if w["sums"] else {})) for w in covering]
        out.append({"line": nmt["line"], "target": nmt["target"], "name": nmt["name"],
                    "txConfirmed": nmt["txConfirmed"], "completed": nmt["completed"], "covered": bool(covering),
                    "unprinted": sum(item.get("unprinted", 0) for item in last) if covering else None,
                    "boot_ups": len(boots), "first_boot_up": boots[0] if boots else None,
                    "first_boot_up_delay_us": boots[0] - nmt["completed"] if boots else None})
    return out


def analyze(directory):
    directory = Path(directory)
    data = (directory / "rx.bin").read_bytes()
    records, unterminated = evidence.parse_bytes(data)
    report = {"directory": str(directory), "bytes": len(data), "lines": len(records),
              "unknown": [r.raw for r in records if r.status == "unknown"],
              "malformed": [(r.number, r.reason, r.raw[:120]) for r in records if r.status == "malformed"],
              "unterminated": unterminated}
    session = directory / "session.json"
    if session.is_file():
        meta = json.loads(session.read_text(encoding="utf-8"))
        report["reason"] = meta.get("reason")
        report["steps"] = [(s.get("step"), s.get("sent"), s.get("outcome")) for s in meta.get("steps", [])]
    groups = _raw_records(records)
    report["pdo_records"] = groups
    readbacks = {group["end"]: snapshot for group in groups if (snapshot := tpdo_readback(group)) is not None}
    maps = {}
    seen = {}
    ambiguous = set()
    # Use only a preceding snapshot, and withhold the route from the entire watch
    # if this capture shows a change. The printed frame could have been queued earlier.
    watches, current = [], None
    for record in records:
        invalidated = map_invalidation(record)
        if invalidated is not None:
            node, slot = invalidated
            for key in list(maps):
                if node in (0, key[0]) and (slot is None or key[1] == slot):
                    del maps[key]
                    if current is not None:
                        current["maps"].pop(key, None)
        if record.number in readbacks:
            key, snapshot = readbacks[record.number]
            identifier, entries = snapshot
            previous = seen.setdefault(identifier, (key, entries))
            if previous != (key, entries):
                ambiguous.add(identifier)
            maps[key] = snapshot
            if current is not None:
                for other, (observed, _) in list(current["maps"].items()):
                    if observed == identifier:
                        del current["maps"][other]
        if record.status != "parsed" or record.role != "watch":
            continue
        v = record.values
        if record.kind == "PDOW_BEGIN":
            if current is not None:
                maps.clear()
            current = {"begin": v, "frames": {}, "ids": {}, "sums": [], "end": None, "gaps": [], "next": 1,
                       "maps": {k: m for k, m in maps.items() if m[0] not in ambiguous}}
            watches.append(current)
            continue
        if current is None:
            # A missing BEGIN can also hide a boot before the first copy.
            maps.clear()
            continue
        if v["n"] != current["next"]:
            current["gaps"].append((current["next"], v["n"]))
        current["next"] = v["n"] + 1
        if record.kind == "PDOW_F":
            ident = "%s%s%03x" % ("x" if v["ext"] else "", "r" if v["rtr"] else "", v["id"])
            current["frames"].setdefault(ident, []).append(v)
        elif record.kind == "PDOW_ID":
            current["ids"]["%s%03x" % ("x" if v["ext"] else "", v["id"])] = v
        elif record.kind == "PDOW_SUM":
            current["sums"].append(v)
        elif record.kind == "PDOW_END":
            current["end"] = v
            printed = sum(len(frames) for frames in current["frames"].values())
            current["complete"] = not (current["begin"]["n"] or current["gaps"] or v["unprinted"] or
                                       v["tapDropped"] or v["printed"] != printed or v["frames"] != printed)
            if not current["complete"]:
                maps.clear()
            current = None
    nmts = []
    for record in records:
        if record.status == "parsed" and record.kind == "NMT":
            v = record.values
            nmts.append({"line": record.number, "target": v["target"], "cmd": v["cmd"],
                         "name": NMT_NAMES.get(v["cmd"], "?"), "outcome": v["outcome"],
                         "txConfirmed": v["txConfirmed"], "completed": v["completed"],
                         "admitted": v.get("admitted")})
    report["captures"] = captures(records)
    report["commissioning"] = commissioning(records)
    report["maps"] = {"%d/%d" % key: ["%04x:%02x/%d" % e for e in entries] for key, (_, entries) in maps.items()}
    report["nmt"] = nmts
    report["nmt_resets"] = nmt_resets(nmts, watches)
    report["watches"] = []
    for watch in watches:
        last = watch["end"] or (watch["sums"][-1] if watch["sums"] else {})
        out = {"begin": watch["begin"], "end": watch["end"], "console_gaps": watch["gaps"],
               "last_sum": watch["sums"][-1] if watch["sums"] else None,
               "unprinted": last.get("unprinted"), "tap_dropped": last.get("tapDropped"), "ids": {}}
        # A missing frame can hide a boot-up. Retain the raw counts and timing for
        # incomplete watches without interpreting payloads against a stale map.
        use_maps = watch.get("complete", False)
        for ident, frames in sorted(watch["frames"].items()):
            timed = [f["hi"] for f in frames if f["timed"]]
            # Printed frames only: a frame the console could not take is in the device statistics
            # (PDOW_ID) but absent here, so these gaps, and the first and last frames around an NMT
            # request below, hold only while the watch's unprinted count stays 0.
            entry = {"printed": len(frames), "printed_stats": _stats(timed), "device": watch["ids"].get(ident)}
            standard_data = not (frames[0]["ext"] or frames[0]["rtr"])
            node = frames[0]["id"] & 0x7f if standard_data else None
            kind = frames[0]["id"] & 0x780 if standard_data else None
            matches = [(key[0], entries) for key, (identifier, entries) in watch["maps"].items()
                       if identifier == ident]
            if use_maps and len(matches) == 1:
                node, entries = matches[0]
                decoded = [decode(f, entries) for f in frames]
                entry["decoded_first"] = decoded[0]
                entry["decoded_last"] = decoded[-1]
                entry["decode_failures"] = sum(1 for d in decoded if d is None)
            if kind == 0x700:
                states = []
                for f in frames:
                    if f["dlc"] != 1:
                        continue
                    state = f["data"][:2]
                    if not states or states[-1][1] != state:
                        states.append((f["hi"], state))
                entry["heartbeat_states"] = states
            # Around each NMT request to this node: first and last frame after its TX completion.
            around = []
            for nmt in nmts:
                if nmt["target"] != node or not nmt["txConfirmed"]:
                    continue
                # A frame whose receive sample lies between the request's admission and its TX
                # completion may precede or follow the NMT frame on the wire: it is ambiguous, never
                # counted on either side. Older records carry no admission time.
                admitted = nmt.get("admitted")
                lower = admitted if admitted is not None else nmt["completed"]
                after = [t for t in timed if t > nmt["completed"]]
                before = [t for t in timed if t <= lower]
                ambiguous = [t for t in timed if lower < t <= nmt["completed"]]
                around.append({"nmt": nmt["name"], "completed": nmt["completed"], "admitted": admitted,
                               "last_before": before[-1] if before else None,
                               "ambiguous": len(ambiguous),
                               "first_after": after[0] if after else None,
                               "first_after_delay_us": after[0] - nmt["completed"] if after else None,
                               "frames_after": len(after)})
            entry["around_nmt"] = around
            out["ids"][ident] = entry
        report["watches"].append(out)
    return report


def watch_wait(text):
    value = float(text)
    if not 0 <= value <= WATCH_WAIT_LIMIT_S:
        raise argparse.ArgumentTypeError("%s is not 0..%d s" % (text, WATCH_WAIT_LIMIT_S))
    return value


def arguments(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="action", required=True)
    r = sub.add_parser("run", help="Run one plan on the bench")
    add_baud(r)
    r.add_argument("--port", required=True)
    r.add_argument("--serial", required=True, help="Exact ESP-Prog2 USB serial number")
    r.add_argument("--plan", required=True, help="JSON plan: purpose, authorization, steps")
    r.add_argument("--output", required=True, help="New session directory")
    r.add_argument("--tail-s", type=float, default=1.0, help="Capture after the last step (default 1 s)")
    r.add_argument("--dry-run", action="store_true", help="Print the plan; touches nothing")
    r.add_argument("--campaign", type=Path, help="Existing s2_bench.py campaign ledger: hold its lock for the "
                   "session and record its state; no entry is appended")
    r.add_argument("--watch-wait-s", type=watch_wait, default=0.0,
                   help="Wait up to this long (0..%d s) for a running watch's PDOW_END before refusing "
                        "(default 0)" % WATCH_WAIT_LIMIT_S)
    a = sub.add_parser("analyze", help="Analyze one retained session offline")
    a.add_argument("directory")
    a.add_argument("--json", help="New JSON file for the full report")
    return parser.parse_args(argv)


def main(argv=None):
    args = arguments(sys.argv[1:] if argv is None else argv)
    try:
        if args.action == "run":
            return run(args)
        report = analyze(args.directory)
        if args.json:
            with open(args.json, "x", encoding="utf-8") as handle:
                json.dump(report, handle, indent=2)
        print(json.dumps({k: report[k] for k in ("directory", "bytes", "lines", "reason") if k in report}))
        print("unknown=%d malformed=%d" % (len(report["unknown"]), len(report["malformed"])))
        for watch in report["watches"]:
            print("watch %s console_gaps=%s unprinted=%s tapDropped=%s" % (
                watch["begin"].get("seconds"), watch["console_gaps"], watch["unprinted"], watch["tap_dropped"]))
            for ident, entry in watch["ids"].items():
                print("  %s %s" % (ident, json.dumps({k: entry[k] for k in entry if k != "device"})))
        for item in report["captures"]:
            r = item["record"]
            print("capture %s reason=%s stored=%s overflow=%s tapDropped=%s lost=%s txRefused=%s" % (
                r["cap"], r["reason"], r["stored"], r["overflow"], r["tapDropped"], r["lost"], r["txRefused"]))
            for ident, entry in sorted(item["ids"].items()):
                print("  %s %s" % (ident, json.dumps(entry)))
        for nmt in report["nmt"]:
            print("nmt %s" % json.dumps(nmt))
        for reset in report["nmt_resets"]:
            print("nmt_reset %s" % json.dumps(reset))
        for item in report["commissioning"]:
            print("%s %s" % (item["kind"], json.dumps(item["header"])))
            for entry in item["lines"]:
                print("   %s" % json.dumps(entry))
        for group in report["pdo_records"]:
            print("record %s failure=%s" % (group["admitted"], group.get("header", {}).get("failure")))
            for result in group["results"]:
                print("   %s outcome=%s abort=%s size=%s data=%s" % (
                    result["object"], result["outcome"], result["abort"], result["size"], result["data"]))
        return 0
    except SessionError as error:
        print("refused: %s" % error, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
