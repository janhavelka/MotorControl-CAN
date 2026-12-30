# SPDX-License-Identifier: MIT
"""Concrete adapters for the S2 bench, isolated S3 consumer and independent records."""
from contextlib import closing, redirect_stdout
import time
from types import SimpleNamespace

import bench_session
import paired_motion
import s2_bench as s2
import s2_bench_console as console
import s2_evidence
import s2_pdo as pdo
from hil_plan import digest, encoded, require


def route(key, fixture, number, run, target, baseline=None):
    """Compile exactly one typed trial. Never accept free-form argument strings."""
    f = fixture
    node = 2 if key in ("peer-snapshot", "peer-enable") else 1
    command = key
    extra = []
    if key == "peer-snapshot":
        command = "limits-snapshot"
    elif key in ("first", "original"):
        command, extra = "subdivision", ["--value", f["scales"][key]]
    elif key in ("save", "save-return"):
        command = "save"
        # A restore changes the stored value. The confirmed peer remains
        # on the spare binding until a separately witnessed restart.
        if key == "save-return":
            node = f["spare"]
        extra = ["--persistent", "--persistence-specimen", f["drives"][0]["label"]]
    elif key in ("mode1", "mode3"):
        extra = ["--cycles", 4, "--interval-ms", 200]
    elif key in ("cancel", "enable", "peer-enable"):
        command = "enable"
        extra = ["--released", "--status", f["released_status"], "--position-target", f["target"],
                 "--velocity-target", f["speed_target"], "--deadline-ms", 10000, "--interval-ms", 1300]
        if key == "cancel":
            extra.extend(["--cancel-at-seven", "--word-seven-release-experiment"])
    elif key in ("motor-release", "idle", "halt-release"):
        command, extra = "motor-release", ["--cycles", 4, "--interval-ms", 500]
        if key != "motor-release":
            extra.extend(["--experiment", "--word", 0])
    elif key in ("quick", "halt", "velocity"):
        command = "velocity"
        extra = ["--kind", "halt" if key == "halt" else "quick", "--layout", f["layout"],
                 "--duration-ms", f["duration_ms"], "--rpm", f["rpm"], "--record", number,
                 "--ramp-up-ms", f["up_ms"], "--ramp-down-ms", f["down_ms"], "--interval-ms", 5000,
                 "--stop-interval-ms", 2700, "--deadline-ms", 20000]
        for name, value in zip(("device-type", "hardware-version", "software-version", "vendor-id",
                                "product-code", "revision", "model-code", "firmware-code"),
                               f["drives"][0]["identity"], strict=True):
            extra.extend(["--" + name, value])
    elif key in ("absolute", "relative", "replace", "ramp"):
        change = key in ("replace", "ramp")
        command = "position-change" if change else "position" if key == "absolute" else "relative"
        extra = ["--start-position", f["start"], "--target", f["delta"] if key == "relative" else f["end"],
                 "--rpm", f["rpm"], "--ramp-up-ms", f["up_ms"], "--ramp-down-ms", f["down_ms"],
                 "--cycles", 6, "--interval-ms", 500, "--stop-kind", "quick",
                 "--stop-deadline-ms", 4000, "--stop-best-effort-ms", 4000, "--stop-interval-ms", 800]
        if change:
            extra.extend(["--change-case", 6 if key == "replace" else 9, "--change-after-cycle", 2,
                          "--change-value", 0 if key == "replace" else f["change_ms"],
                          "--replacement-target", f["replacement"] if key == "replace" else 0,
                          "--duration-ms", 3000])
        else:
            extra.extend(["--stop-after", 6])
    elif key in ("clear-alarm", "counter-zero"):
        extra = ["--deadline-ms", 5000, "--interval-ms", 500]
        if key == "clear-alarm":
            extra.extend(["--method", f["clear_method"]])
    elif key in ("di1", "di2", "di0"):
        command = "input-trial"
        extra = ["--input-baseline", baseline, "--input", key[-1],
                 "--input-edit", "isolated-polarity", "--value", 1]
    argv = list(map(str, ["--port", f["s2"]["port"], "--serial", f["s2"]["serial"], "--baud", f["s2"]["baud"],
                          "--command", command, "--node", node, "--trial", number, "--attended",
                          "--campaign", run / "ledger.jsonl", "--output", target, *extra]))
    args, fields = s2.arguments(argv)
    args.expected_elf = f["s2"]["elf"]
    s2.check_bounds(command, fields)
    return argv, args, fields


def commands(key, f, number, position):
    """One-use console recipes. Numeric fields are checked before constructing lines."""
    addr, record = f["spare"], f["review"]
    change = f"released-state dip={record}:0 route-back={record}"
    review = f"fixture={record} firmware={record} procedure={record} authorization={record}"
    # Commissioning is placed over an attached stationary axis. TX names
    # no motion prerequisites. Release its dump before borrowing the arena.
    def attach(node):
        return [f"TX{node},{number},1,{position}", "r", f"useaddr {node}"]
    if key in ("125000", "250000", "rateBack"):
        rate = f["bitrate"] if key == "rateBack" else int(key)
        return [f"bitrate reopen {rate}", "useaddr 1", "read identity 1000"]
    if key in ("change-id", "return-id"):
        cob = f["new_id" if key == "change-id" else "old_id"]
        return [*attach(1), f"rpdo configure 4 cobid={cob} event={f['event']} {review} 5000",
                *(["u"] if key == "return-id" else [])]
    return {
        "identify": ["useaddr 1", "read identity 1000", "read state status 1000"],
        "scale": ["useaddr 1", "driver read driver"],
        "parameters": ["useaddr 1", "driver read motion-parameters"],
        "set": [*attach(1), f"node-setting set {addr} {change}"],
        "before": ["node-setting confirm before 500"],
        "requested": ["u", f"nodes rebind 1 {addr}", *attach(addr), "read identity 1000",
                      "node-setting confirm requested 800"],
        "restore": [f"node-setting restore {f['stored']} {change}"],
        "original": ["u", "o", "host 0", f"nodes rebind {addr} 1", "useaddr 1", "read identity 1000",
                     "read state status 1000"],
        "shutdown-map": [*attach(1), f"rpdo shutdown-map 4 cobid=1281 event=1000 {review} trial={record} 5000"],
        "operational": ["useaddr 1", "nmt start addressed"],
        "receiver": ["rpdo send 4 0006"],
        "preop": ["nmt preop addressed", "u"],
        "shutdown10": ["sync arm", f"rpdo shutdown10 4 trial={record} released8050={record} 2000"],
    }[key]


def arm_pair(f, number):
    settings = f["pair"]
    signals = settings["signals"]
    require(len(signals) == 7 and all(type(v) is int and 0 <= v <= 65535 for v in signals)
            and all(src in (1, 2) and mask and not value & ~mask
                    for src, mask, value in (signals[:3], signals[3:6])) and signals[6] in (1, 2),
            "missing reviewed pair signals")
    require(f["drives"][0]["identity"] == f["drives"][1]["identity"], "different pair identity tuples")
    fields = [1, number, 1, f["start"], 500, f["review"], *signals, *f["drives"][0]["identity"],
              0, 0, 4000, 4000, 800, f["start"]]
    return "Ta" + ",".join(map(str, fields))


def checked_route(path, key):
    report = s2_evidence.replay_capture(path, manifest=path / "absent.json")
    require(not (report.errors or report.trace_lost or report.tail_lost or report.malformed or report.unknown or
                 report.unknown_fields or report.uncertain), "damaged or uncertain native evidence")
    if key == "cancel":
        # The parent stays cancelled. No second release or inference from a CAN ACK.
        guards = [r.values for r in report.records if r.kind == "TRIAL_GUARD"]
        parents = [r.values for r in report.records if r.kind == "TRIAL_ENABLE"]
        require(report.verdict == "failed-evidence" and len(guards) == len(parents) == 1 and
                parents[0]["enableOutcome"] == 5 and guards[0]["state"] == 4 and guards[0]["experiments"] == 6 and
                guards[0]["releaseOutcome"] == guards[0]["releaseExec"] == 1 and not guards[0]["uncertain"],
                "word-seven withdrawal or release unresolved")
    else:
        require(report.verdict == "complete" and not report.failure, "native route failed")
    result = dict(native=report.verdict, digest=report.sha256, terminals=report.terminals)
    # Compare both directions of the independent tap with the S2, excluding
    # local transmit notices (k=2) and unrelated asynchronous traffic.
    result["sdo"] = sdo_digest((r.values["id"], r.values["data"]) for r in report.records
                               if r.kind == "TRAFFIC" and r.values["k"] in (0, 1))
    if key == "cancel":
        result.update(cancelled=parents[0], guard=guards[0])
    return result


def sdo_digest(frames):
    return digest(encoded([(address, payload.lower()) for address, payload in frames
                           if 0x580 < address < 0x600 or 0x600 < address < 0x680]))


def check_terminal(line, terminal, operations):
    """Keep local NMT transmission distinct from the independent remote observation."""
    command = line.split(" ", 1)[1]
    require(terminal.get("ok") is True and operations == [terminal.get("operation_id")],
            "uncertain or mismatched console terminal")
    if command in ("nmt start addressed", "nmt preop addressed"):
        # ProbeConsole reports transmissionPossible even after confirmed NMT TX.
        # There is no remote ACK. check_readings still needs the fresh heartbeat.
        require(terminal.get("command") == "nmt" and terminal.get("outcome") == "TRANSMITTED"
                and terminal.get("uncertain") is True, "missing local NMT transmission")
    else:
        require(terminal.get("uncertain") is False, "uncertain or mismatched console terminal")


def consumer_requests(f, key):
    board = f["installed"]
    if key == "start":
        return [(0, f"start-exclusive {board['tx']} {board['rx']} {f['bitrate']} 1 2")]
    require(key in ("both", "peer"), "unknown consumer request")
    return [(slot, f"mode {slot}") for slot in ((2,) if key == "peer" else (1, 2))]


def pdo_steps(key, f):
    begin, end = pdo.CHECKED[key[0]]
    return pdo.check_plan(dict(purpose=key, authorization=str(f["review"]), steps=[
        dict(send=key, expect=begin, end=end, end_timeout_s=60),
        dict(send="r", expect=pdo.RELEASE_LINES[pdo.HOLDS[key[0]]])]))


class Instruments:
    """No connection exists before admission. Only one owner is open at a time."""

    def __init__(self, fixture, run, ledger):
        self.f, self.run, self.ledger = fixture, run, ledger
        self.backend, self.clock = s2.RealBackend(), s2.RealClock()
        self.baseline = None
        self.request = self.installed_request = 0
        self.console_open = False
        self.held = None

    def execute(self, action, number, directory):
        tool, key = action.split(":")
        if tool == "hold":
            return {"manual": key}
        f = self.f
        device = f["installed" if tool == "installed" else "s2"]
        ports = self.backend.comports()
        if tool == "installed":
            targets = [p for p in ports if p.device == device["port"]]
            require(len(targets) == 1 and (targets[0].serial_number, targets[0].vid, targets[0].pid) ==
                    (device["serial"], device["vid"], device["pid"]), "installed USB mismatch")
        else:
            usb = s2.check_identity(device["port"], device["serial"], ports, True)
        if tool == "s2" and key != "start":
            target = directory / "native"
            argv, args, fields = route(key, f, number, self.run, target, self.baseline)
            self.ledger.check(args.command, fields, args.persistence_specimen)
            operator = {}
            s2.before_send(args, fields, input, operator)
            meta = {}
            with (directory / "console.txt").open("x", encoding="utf8") as log, redirect_stdout(log):
                try:
                    code = s2.capture_request(args, argv, fields, self.backend, self.clock, input, usb, operator,
                                              self.ledger, meta)
                finally:
                    self.ledger_error = bool(meta.get("campaign_error"))
            require(code == (3 if key == "cancel" else 0) and meta["reason"] == "ended" and
                    not meta.get("aborted") and not meta.get("campaign_error"), "route refused or interrupted")
            result = checked_route(target, key)
            if key == "limits-snapshot":
                self.baseline = target
            # Release only this retained local result, never drive state.
            with closing(self.backend.open(device["port"], device["baud"])) as port:
                self.console(port, directory, [f"T!r{fields[0]},{fields[1]}"], release=True)
            return result
        with closing(self.backend.open(device["port"], device["baud"])) as port:
            if tool == "installed":
                return self.installed(port, key, directory)
            capture = pdo.Capture(port, self.clock)
            try:
                facts, reason = pdo.preflight(capture)
                require(not reason and s2.ping_well_formed(facts) and facts["elf"] == device["elf"] and
                        facts["routes"] == str(s2.ROUTE_PROTOCOL) and facts["baud"] == str(device["baud"]) and
                        facts["watch"] == "0" and facts["capture"] == "0" and facts["pdo"] == "8" and
                        len(capture.lines) == 1 and facts["records"] == "-" and
                        not capture.partial and not port.in_waiting and not s2.unrequested_restart(capture.data, 0),
                        "S2 image or session differs")
                if key == "start":
                    require(facts["active"] == "0" and facts["motion"] == "0", "previous controller still active")
                    return self.console(port, directory, ["c", "o", "host 0"])
                require(facts["active"] == facts["running"] == "1", "controller inactive")
                if tool == "pdo":
                    self.console(port, directory, ["x"])
                    rows, outcome = pdo.run_steps(pdo_steps(key, f), capture, self.clock)
                    require(outcome == "completed" and not capture.partial and
                            not any("unparsed" in row for row in rows) and
                            not s2.unrequested_restart(capture.data, 0), "incomplete PDO exchange")
                    return dict(steps=rows)
                if tool == "console":
                    lines = commands(key, f, number, self.position)
                    if not self.console_open:
                        lines = ["o", "host 0", *lines]
                    return self.console(port, directory, lines, key=key)
                require(tool == "pair", "unknown instrument")
                if not self.console_open:
                    self.console(port, directory, ["o", "host 0"])
                return self.pair(port, directory, number)
            finally:
                with (directory / "instrument.bin").open("xb") as stream:
                    stream.write(capture.data)

    def console(self, port, directory, lines, release=False, key=None):
        with (directory / "serial.bin").open("xb") as stream:
            disarm = []

            def observe(line):
                reply = line.partition(" ")[2]
                if reply.startswith("DISARM freed "):
                    disarm.append(s2.record_fields(reply).get("console"))

            session = console.Session(port, time.monotonic, stream, observe)
            args = SimpleNamespace(baud=self.f["s2"]["baud"], terminal_timeout=30, timeout=5, no_terminal=False)
            # The original-route confirmation and RPDO submissions borrow a
            # retained commissioning context. A release would destroy it.
            keep = {"change-id": "receiver", "shutdown-map": "shutdown10"}.get(key)
            if key == "set" and self.procedure == "address":
                keep = "before"
            consume = key in ("before", "receiver", "shutdown10")
            if consume:
                require(self.held and self.held[0] == key, "missing retained commissioning result")
            sent = []
            for index, line in enumerate(lines):
                if not release and line not in console.BYTE_REPLIES and not line.startswith("TX"):
                    self.request += 1
                    line = f"@{self.request} {line}"
                sent.append(line)
                console.run_step(session, line, args)
                session.check_restart()
                if line.startswith("TX"):
                    if session.record_open:
                        session.until(lambda _: True if not session.record_open else None, args.terminal_timeout)
                if line == "u":
                    # The restore baseline survives the rebind only in this console.
                    if key == "requested":
                        require(disarm == ["kept:baseline"], "lost node restore baseline")
                    self.console_open = disarm != ["closed"]
                if line == "o":
                    self.console_open = True
                require(not session.pending and not session.record_open and not port.in_waiting, "unsettled console output")
                if line.startswith("@"):
                    asynchronous = line.split()[1] in ("read", "driver", "nmt", "node-setting", "rpdo")
                    if asynchronous or session.operations or self.request in session.terminals:
                        check_terminal(line, session.terminals.get(self.request, {}), session.operations)
                if index == len(lines) - 1 and (keep or consume):
                    require(len(session.operations) == 1 and self.request in session.terminals,
                            "commissioning result not retained")
                    if keep:
                        require(self.held is None, "unreleased commissioning result")
                        self.held = (keep, session.operations.pop())
                    else:
                        session.operations.insert(0, self.held[1])
                        self.held = None
                if session.operations:
                    sent.extend(f"@{self.request + i} release {op}" for i, op in enumerate(session.operations, 1))
                    console.run_step(session, "release-all", args)
                    self.request = session.highest
                    session.check_restart()
                    require(not session.pending and not port.in_waiting, "unsettled release")
            return dict(lines=sent, results=session.terminals, held=self.held)

    def installed(self, port, key, directory):
        require(not port.in_waiting, "unexpected S3 console prefix")
        with (directory / "serial.bin").open("xb") as stream:
            replies = []
            for slot, command in consumer_requests(self.f, key):
                if slot:
                    self.installed_request += 1
                    mode = {1: 1, 3: 2}[self.f["drives"][slot - 1]["mode"]]
                    expected = f"axis {slot} request {self.installed_request} mode {mode} outcome 1 execution 1"
                else:
                    expected = "controller started"
                data = command.encode() + b"\n"
                require(port.write(data) == len(data), "short consumer write")
                until = time.monotonic() + 5
                tail = bytearray()
                while not tail.endswith(b"\n") and time.monotonic() < until and len(tail) < 256:
                    part = port.read(1)
                    tail.extend(part)
                    stream.write(part)
                require(tail.endswith(b"\n") and tail.decode("ascii").rstrip("\r\n") == expected and
                        not port.in_waiting, "installed request or terminal differs")
                replies.append(expected)
            return dict(replies=replies)

    def pair(self, port, directory, number):
        f = self.f
        settings = f["pair"]
        plan = dict(axes=settings["axes"], trial=number, stop_kind="fast",
                    stop_after_ms=settings["stop_after_ms"], timeout_s=30)
        paired_motion.validate_fixture(settings["fixture"], plan["axes"], "fast")

        def run(client, record):
            # Finish probing before arming. A paired grant ages during any subsequent host work.
            with (directory / "arm.bin").open("xb") as stream:
                session = console.Session(port, time.monotonic, stream, lambda _: None)
                opts = SimpleNamespace(baud=f["s2"]["baud"], terminal_timeout=30, timeout=15, no_terminal=False)
                console.run_step(session, arm_pair(f, number), opts)
                require(session.pair == (str(number), ["1", "2"]) and not session.pending, "pair not armed")
                paired_motion.run_pair(client, record, campaign=self.ledger, **plan)
                # run_pair copies the two move and two stop terminals without
                # freeing them. The firmware refuses d with any result held.
                release_pair(client, record)
                console.run_step(session, "d", opts)
                session.until(lambda line: True if line.startswith("END trial ") else None, 30)
                require(not session.pending and not session.record_open, "pair capture unsettled")
                console.run_step(session, "r", opts)
            record["workload_verified"] = True

        # Borrow the already identified connection. The session owns all read and stop handoffs.
        def client(connection, **kwargs):
            self.pair_client = bench_session.probe.Console(connection, first_id=self.request + 1, **kwargs)
            return self.pair_client

        record = bench_session.run_recorded(
            port=f["s2"]["port"], baud=f["s2"]["baud"], out=directory / "pair",
            scenario="paired-position", inputs=plan, run=run, profile="lichuan_c",
            node=1, can_bitrate=f["bitrate"], expected_version=f["version"],
            fixture=settings["fixture"], timeout_s=30, trace_raw=False,
            port_opener=lambda *args: closing(port), console_factory=client)
        self.request = self.pair_client.next_id - 1
        return dict(pair="pair.json", axes=record["paired_axes"])


def release_pair(client, record):
    handles = list(client.operations.values())
    require(len(handles) == 4 and len(record["paired_axes"]) == 2 and
            all("stop" in row and "move" in row for row in record["paired_axes"].values()) and
            all(h.terminal is not None for h in handles), "missing paired result")
    for handle in handles:
        require(client.release(handle)["ok"] is True, "paired result release refused")
