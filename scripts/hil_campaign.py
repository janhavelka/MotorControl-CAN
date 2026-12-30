# SPDX-License-Identifier: MIT
"""One-shot attendance, instrument selection, effect accounting and evidence."""
import json
import os
from pathlib import Path
import re
import secrets
import subprocess
import sys
import time

import bench_session
import paired_motion
import s2_bench as s2
from hil_instruments import Instruments, arm_pair, route
from hil_observations import check_readings, check_state, communication_fields, integer, label
from hil_plan import DRIVER, ROOT, digest, encoded, inventory, order, require

LIVE = "attended-v1"
FAKE = "synthetic-v1"
MOTION = {"enable", "peer-enable", "cancel", "absolute", "relative", "velocity", "quick", "halt", "replace", "ramp", "fast"}
TRAVEL = MOTION - {"enable", "peer-enable", "cancel", "fast"}
WITNESSES = ("tap", "shaft1", "shaft2", "cutoff", "clock", "torque", "meter", "switches")


def document(path):
    def unique(pairs):
        require(len(dict(pairs)) == len(pairs), "duplicate evidence key")
        return dict(pairs)
    require(path.is_file() and not path.is_symlink(), "missing regular file " + path.name)
    with path.open("rb") as stream:
        raw = stream.read(1024 * 1024 + 1)
    require(len(raw) <= 1024 * 1024, "oversize " + path.name)
    value = json.loads(raw.decode("utf8"), object_pairs_hook=unique)
    encoded(value)  # Reject non-finite numbers.
    return value, digest(raw)


def save(path, data):
    raw = encoded(data) + b"\n"
    with path.open("xb") as stream:
        require(stream.write(raw) == len(raw), "short evidence write")
        stream.flush()
        os.fsync(stream.fileno())
    return digest(raw)


def git(*args):
    return subprocess.check_output(["git", "--no-optional-locks", *args], cwd=ROOT, timeout=15,
                                   encoding="utf8").strip()


def plan_hash(cases):
    return digest(encoded([digest((DRIVER / "SEQUENCE.json").read_bytes()), inventory(cases)]))


def retained(job, procedure, f):
    """Only independent, scope-matched precedents can replace a trial. Never import an unfinished run."""
    item = job["retained"]
    require(set(job) == {"name", "retained"} and procedure.name in ("words", "quick", "absolute", "maps")
            and item["procedure"] == procedure.name and item["package"] == procedure.package
            and item["fixture_id"] == f["fixture_id"] and item["drives"] == f["drives"]
            and item["settings"] == f["baseline"] and item["restored"] is True and item["uncertain"] is False
            and item["kind"] == "independent-observation" and item["reviewer"] != f["operator"]
            and label(item["reviewer"]) and label(item["scope"]) and re.fullmatch("[a-f0-9]{64}", item["sha256"]),
            "retained precedent lacks independent evidence for this scope")


def observations(proc, action):
    key = action.split(":")[1]
    result = set()
    if key in TRAVEL:
        result.update(("travel_um", "direction", "stopped_us", "speed_mrpm"))
    if key == "fast":
        result.update(("stop_one_us", "stop_two_us"))
    if key == "cold":
        result.add("reference_retired")
    if key == "torque":
        result.add("torque_mNm")
    if key == "incident":
        result.update(("emcy", "led"))
    if key in ("enable", "peer-enable", "cancel"):
        result.update(("word6_um", "word7_um"))
        if key in ("enable", "peer-enable"):
            result.add("word15_um")
    if key in ("di1", "di2", "di0"):
        result.update(("effective", "raw", "dicom_mv"))
    if key == "levels" or key == "loads":
        result.update(("do0_mv", "do1_mv", "do2_mv"))
    if key in ("replace", "ramp"):
        result.update(("initial_mrpm", "changed_mrpm", "after_us"))
    if key in ("absolute", "relative"):
        result.add("endpoint")
    return result


def check_effects(key, writes, f):
    require(type(writes) is list and len(writes) <= 16, "effect count")
    for node, idx, sub, width, value in writes:
        require(integer(node, 1, 127) and integer(idx, 1, 65535) and integer(sub, 0, 255)
                and integer(width, 1, 4) and width != 3 and integer(value, 0, 2**(width*8)-1),
                "invalid reviewed download")
    single = {"mode1": (0x6060, 1, 1), "mode3": (0x6060, 1, 3), "save": (0x2300, 2, 2),
              "set": (0x2203, 2, f["spare"]), "restore": (0x2203, 2, f["stored"])}
    if key in single:
        idx, size, wanted = single[key]
        require(writes == [[f["spare"] if key == "restore" else 1, idx, 0, size, wanted]], "wrong single effect")
    elif key in ("di0", "di1", "di2"):
        require(writes == [[1, 0x2400, 1, 2, v] for v in (1 << int(key[-1]), 0)], "wrong polarity or return")
    elif key in ("first", "original"):
        require(writes == [[1, 0x2201, 0, 2, f["scales"][key]]], "scale change")
    elif key == "counter-zero":
        require(writes == [[1, 0x2302, 0, 2, v] for v in (0, 1, 0)], "counter sequence")
    elif key == "clear-alarm":
        idx, values = (0x2301, (1, 0)) if f["clear_method"] == "2301" else (0x6040, (128, 0))
        require(writes == [[1, idx, 0, 2, v] for v in values], "fault sequence")
    elif key in ("motor-release", "idle", "halt-release", "cancel", "enable", "peer-enable"):
        expected = {"enable": [6, 7, 15], "peer-enable": [6, 7, 15], "cancel": [6, 7, 0], "motor-release": [6]}.get(key, [0])
        require(writes == [[2 if key == "peer-enable" else 1, 0x6040, 0, 2, v] for v in expected], "word sequence")
    elif key in TRAVEL or key == "fast":
        nodes = (1, 2) if key == "fast" else (1,)
        require(all(row[0] in nodes for row in writes), "foreign axis")
        for node in nodes:
            axis = f["pair"]["axes"][node - 1] if key == "fast" else f
            actual = [row[1:] for row in writes if row[0] == node]
            if key in ("quick", "halt", "velocity"):
                allowed = [(0x60ff, f["rpm"]), (0x6083, f["up_ms"]), (0x6084, f["down_ms"]),
                           (0x6040, 6), (0x6040, 7), (0x6040, 15), (0x6040, 0x10f if key == "halt" else 11)]
            else:
                target = axis["target"] if key == "fast" else f["delta"] if key == "relative" else f["end"]
                allowed = [(0x607a, target), (0x6081, axis["rpm"]),
                           (0x6083, axis["ramp_up_ms"] if key == "fast" else f["up_ms"]),
                           (0x6084, axis["ramp_down_ms"] if key == "fast" else f["down_ms"]),
                           (0x6040, 95 if key == "relative" else 31)]
                if key in ("replace", "ramp"):
                    allowed.append((0x6040, 15))
                    if key == "ramp":
                        allowed.append((0x6083, f["change_ms"]))
                    allowed.extend([(0x607a, f["replacement"] if key == "replace" else target), (0x6040, 63)])
                allowed.append((0x6040, 11))
            require(actual == [[i, 0, 2 if i == 0x6040 else 4, v & 0xffffffff] for i, v in allowed],
                    "unreviewed start, target, change or stop")
    elif key == "restore-ramps":
        require(writes == [[1, i, 0, 4, f[name]] for i, name in
                           ((0x6081, "rpm"), (0x6083, "up_ms"), (0x6084, "down_ms"))], "wrong ramp restoration")
    elif key.startswith("E1,"):
        require(writes == [[1, 0x1800, 5, 2, int(key.split(",")[1])]], "timer setting")
    elif key in ("change-id", "return-id", "shutdown-map"):
        old = f["new_id"] if key == "return-id" else f["old_id"]
        new = f["new_id"] if key == "change-id" else f["old_id"]
        ids = [old, new] if old != new else [new]
        expected = [[1, 0x1403, 1, 4, v | 0x80000000] for v in ids]
        expected += [[1, 0x1603, 0, 1, 0], [1, 0x1603, 1, 4, 0x60400010], [1, 0x1603, 0, 1, 1],
                     [1, 0x1403, 2, 1, 1 if key == "shutdown-map" else 255],
                     [1, 0x1403, 5, 2, 1000 if key == "shutdown-map" else f["event"]], [1, 0x1403, 1, 4, new]]
        require(writes == expected, "wrong map or missing disable")
    else:
        require(not writes, "read-only action with a download")


def validate(plan, cases, kind, run):
    f = plan["fixture"]
    require(plan["kind"] == kind and plan["plan_sha256"] == plan_hash(cases), "wrong plan or evidence class")
    require(re.fullmatch("[0-9a-f]{40}", plan["revision"]) and label(plan["session"]), "no revision or session")
    require(all(label(f[name]) for name in ("fixture_id", "operator", "wiring", "cutoff_plan", "return_route",
                                           "controller", "transceiver", "version")), "unidentified fixture")
    require(set(f["instruments"]) == set(WITNESSES) and all(label(n) for n in f["instruments"].values())
            and len(set(f["instruments"].values())) == len(WITNESSES), "missing or shared witness")
    for name in ("s2", "installed"):
        board = f[name]
        require(label(board["port"]) and label(board["serial"]) and integer(board["baud"], 1, 4000000) and
                all(re.fullmatch("[0-9a-f]{64}", board[k]) for k in ("elf", "binary")) and
                board["sdk"] == "5.5.5" and label(board["install_record"]), "unidentified image")
    require(f["s2"]["serial"] == s2.FIXTURE["usb_serial"] and
            all(f["s2"][k] != f["installed"][k] for k in ("serial", "port", "elf", "binary")),
            "boards must match their distinct images")
    require(len(f["drives"]) == 2 and f["drives"][0]["label"] != f["drives"][1]["label"] and
            all(s2._valid_persistence_specimen(d["label"]) and label(d["firmware"]) and
                d["model"] == "CL86-C" and len(d["identity"]) == 8 and
                all(integer(v, 0, 0xffffffff) for v in d["identity"]) and d["mode"] == 1 for d in f["drives"]),
            "independent specimens required")
    require(integer(f["spare"], 3, 127) and integer(f["stored"], 0, 127) and f["stored"] != f["spare"] and
            integer(f["review"], 1, 0xffffffff) and integer(f["event"], 0, 65535) and
            all(integer(f[k], 0x201, 0x57f) for k in ("new_id", "old_id")) and f["new_id"] != f["old_id"]
            and f["old_id"] == 0x501 and f["new_id"] not in f["peer_ids"] and f["old_id"] not in f["peer_ids"] and
            f["bitrate"] in (500000, 1000000), "invalid address, collision or rate")
    require(integer(f["rpm"], 1, 60) and integer(f["duration_ms"], 3000, 12000) and
            integer(f["up_ms"], 1, 2000) and integer(f["down_ms"], 1, 2000) and
            integer(f["travel_um"], 1) and integer(f["travel_ms"], f["duration_ms"], 55000) and
            integer(f["action_ms"], 1, 180000) and integer(f["jitter_us"], 1, 4999) and
            integer(f["error_mrpm"], 0, f["rpm"] * 1000 - 1), "motion or time bounds")
    require(set(f["scales"]) == {"first", "original"} and len(set(f["scales"].values())) == 2 and
            all(integer(v, 400, 51200) for v in f["scales"].values()), "indistinguishable scales")
    require(f["clear_method"] in ("2301", "controlword") and f["natural_fault"] == 0xff05,
            "unreviewed clear")
    board = f["installed"]
    require(all(integer(board[k], 0, 48) and board[k] not in (19, 20, 43, 44) and not 26 <= board[k] <= 37
                for k in ("tx", "rx")) and board["tx"] != board["rx"], "invalid installed pins")
    require(integer(f["trial_base"], 0, 0xffffffff - 500) and
            re.fullmatch(r"[a-f0-9]{64}", f["backup_sha256"]), "missing trial range or backup")
    if kind == LIVE:
        require(plan["session"] != "simulated" and not any(f[board]["port"].startswith("fake-")
                for board in ("s2", "installed")), "synthetic fixture")
    require(f["baseline"]["mode"] == 1 and f["baseline"]["bitrate"] == f["bitrate"] and
            f["baseline"]["route"] == 1 and f["baseline"]["stored"] == f["stored"] and
            f["baseline"]["scale"] == f["scales"]["original"] and f["baseline"]["heartbeat_ms"] == 1000,
            "baseline does not match fixture")
    require(len(f["communication"]) == 2 and all(len(row) == 95 and all(
            integer(value, 0, (1 << (8 * size)) - 1) for value, (_, _, size) in zip(row, communication_fields()))
            for row in f["communication"]), "incomplete communication baselines")
    jobs = plan["jobs"]
    procedures = order([job["name"] for job in jobs])
    admitted, saves, number = set(), 0, 0
    for p, job in zip(procedures, jobs):
        if p.exclusion or "exclude" in job:
            require(set(job) == {"name", "exclude"} and label(job["exclude"]) and
                    (not p.exclusion or job["exclude"] == p.exclusion), "missing scoped exclusion")
            continue
        require(set(p.needs) <= admitted, "missing prerequisite " + p.name)
        admitted.add(p.name)
        if "retained" in job:
            retained(job, p, f)
            continue
        require([s["action"] for s in job["steps"]] == list(p.actions), "changed procedure " + p.name)
        fields = set()
        prior = job["initial"]
        require(prior and prior == job["restore"] and prior == f["baseline"], "unverified return target")
        for step in job["steps"]:
            number += 1
            tool, key = step["action"].split(":")
            require(step["before"] == prior and step["approval"] == f"{p.name}/{number}/{step['action']}",
                    "state continuity or missing action approval")
            prior = step["after"]
            require(set(prior) == set(f["baseline"]) and observations(p, step["action"]) <= set(step["ranges"]),
                    "missing fields or observations")
            for lo, hi in step["ranges"].values():
                require(integer(lo, -2**63) and integer(hi, lo), "invalid physical acceptance interval")
            fields.update(step["ranges"])
            check_effects(key if step["action"] != "console:original" else "identify", step["writes"], f)
            saves += int(key == "save")
            if tool == "s2" and key not in ("start", "di1", "di2", "di0"):
                route(key, f, number + f["trial_base"], run, run / "check")
            if tool == "pair":
                arm_pair(f, number + f["trial_base"])
                pair = f["pair"]
                paired_motion.validate_plan(pair["axes"], trial=number, stop_kind="fast",
                                            stop_after_ms=pair["stop_after_ms"], timeout_s=30)
                paired_motion.validate_fixture(pair["fixture"], pair["axes"], "fast")
        require(set(p.observes.split()) <= fields and prior == job["restore"], "incomplete measurement or cleanup")
    require("baseline" in admitted and integer(f["save_budget"], saves, s2.CAMPAIGN_SAVES_PER_NODE),
            "no baseline or insufficient per-specimen save budget")
    return procedures


def check_budget(plan, ledger):
    """Reserve room for the entire return path before the first admission."""
    f = plan["fixture"]
    shadow = s2.Campaign(ledger.path, False, ledger.caps)
    shadow.entries = list(ledger.entries)
    number = f["trial_base"]
    for job in plan["jobs"]:
        for step in job.get("steps", []):
            number += 1
            tool, key = step["action"].split(":")
            if tool == "pair":
                pair = f["pair"]
                shadow.append = shadow.entries.append
                shadow.reserve_pair(trial=number, axes=pair["axes"], stop_kind="fast",
                                    stop_after_ms=pair["stop_after_ms"])
            if tool != "s2" or key == "start":
                continue
            if key in ("di1", "di2", "di0"):
                command, specimen = "input-trial", None
                fields = [1, number, 1, int(key[-1]), 2, 1, *f["baseline"]["io"]]
            else:
                _, args, fields = route(key, f, number, ledger.path.parent, ledger.path)
                command, specimen = args.command, args.persistence_specimen
            shadow.check(command, fields, specimen)
            motion, stop = s2.motion_weight(command, fields)
            shadow.entries.append(dict(event="send", command=command, settings=command in s2.SETTINGS_ROUTES,
                                       route=s2.TRIALS[command][0], node=fields[0], trial=number, motion=motion,
                                       stop=stop, line=s2.encode(command, fields).decode(), persistence_specimen=specimen))
            if command == "input-trial":
                shadow.entries.append(dict(event="result", trial=number, input_settled=True))


def attended(args, cases, pending):
    require(not pending, "host exits outstanding")
    plan, fingerprint = document(args.attended)
    decision, pin = document(args.review)
    require(pin == args.pin and decision["candidate_sha256"] == fingerprint and decision["stage"] == "19" and
            decision["independent_review"] == "18" and decision["approved"] is True and
            decision["reviewer"] != plan["fixture"]["operator"] and label(decision["reviewer"]),
            "independent review and frozen candidate required")
    rev = git("rev-parse", "HEAD")
    require(rev == plan["revision"] == decision["verified_revision"] and git("branch", "--show-current") == "main"
            and not git("status", "--porcelain", "--untracked-files=normal"), "candidate differs from clean main")
    for board in ("s2", "installed"):
        for key in ("elf", "binary"):
            image = bench_session._image(args.attended.parent / (board + "." + key))
            require(image["bytes"] and image["sha256"] == plan["fixture"][board][key], "image differs")
    root = args.attended.resolve().parent
    require(not root.is_relative_to(ROOT) and not args.review.resolve().is_relative_to(ROOT)
            and not args.out.resolve().is_relative_to(ROOT) and not args.out.exists() and not args.out.is_symlink(),
            "private handoff and evidence must be outside the repository")
    require(sys.stdin.isatty() and sys.stdout.isatty(), "interactive attendance required")
    validate(plan, cases, LIVE, args.out)
    for job in plan["jobs"]:
        if "retained" in job:
            prior, sha = document(root / (job["name"] + ".observation.json"))
            require(sha == job["retained"]["sha256"] and prior["kind"] == "independent-observation"
                    and prior["procedure"] == job["name"] and prior["observations"] and
                    prior["reviewer"] == job["retained"]["reviewer"] and prior["uncertain"] is False,
                    "missing or changed retained observations")
    import serial
    require(serial.VERSION == "3.5", "pyserial 3.5 required")
    ledger = root / "ledger.jsonl"
    lock_root = Path.home() / ".motorcontrolcan-campaign"
    lock_root.mkdir(exist_ok=True)
    owner = s2.CampaignLock(lock_root / s2.FIXTURE["usb_serial"]).acquire(s2.RealClock())
    lock = s2.CampaignLock(ledger)
    fixture = None
    try:
        lock.acquire(s2.RealClock())
        require(ledger.stat().st_size <= 16 * 1024 * 1024 and digest(ledger.read_bytes()) == decision["ledger_sha256"],
                "specimen ledger changed")
        campaign = s2.Campaign(ledger, False, True).load()
        check_budget(plan, campaign)
        require(bench_session._image(root / "backup.json")["sha256"] == plan["fixture"]["backup_sha256"],
                "backup changed")
        require(input("Present throughout this reviewed session with independent cutoff and visible marks? ").strip().lower()
                in ("yes", "y"), "attendance absent")
        require(integer(decision["expires"]) and time.time() < decision["expires"], "expired decision")
        save(lock_root / (fingerprint + ".used"), dict(session=plan["session"], revision=rev))
        fixture = Station(plan, args.out, campaign, decision["expires"])
        return execute(plan, cases, args.out, fixture, decision)
    finally:
        if not getattr(fixture, "ledger_error", False):
            lock.release()
        owner.release()


class Station(Instruments):
    kind = LIVE

    def __init__(self, plan, run, ledger, expires):
        super().__init__(plan["fixture"], run, ledger)
        self.expires = expires

    def hold(self, request, step, directory):
        # The attendant supplies only fresh instrument records. No prompt text is a command.
        print(request["phase"], request["approval"], "record required in", directory, flush=True)
        path = directory / (request["phase"] + ".input.json")
        limit = time.monotonic() + 120
        while not path.exists():
            require(time.monotonic() < limit and time.time() < self.expires, "hold expired")
            time.sleep(.1)
        return document(path)[0]


def check_hold(data, request, f, now):
    require(encoded(data["request"]) == encoded(request) and data["present"] is True and data["exclusive"] is True
            and data["cutoff_ready"] is True and data["ready"] is True and data["operator"] == f["operator"]
            and data["instruments"] == f["instruments"] and data["fixture"] == f["fixture_id"]
            and data["elf"] == f[request["board"]]["elf"] and data["approved"] is True and
            data["installation"] == f[request["board"]]["install_record"] and
            data["wiring"] == f["wiring"] and data["cutoff_plan"] == f["cutoff_plan"] and
            integer(request["issued_ms"], now - 120000, now) and
            integer(data["time_ms"], max(request["issued_ms"], now - 5000), now),
            "stale hold, missing approval or changed instrument")


def check_start(key, data, step, f):
    before = data["state"]
    check_state(before, f, released=key not in ("absolute", "relative", "replace", "ramp",
                "motor-release", "idle", "halt-release", "enabled-idle", "peer-enable", "fast"),
                pair=key == "fast", fault=key in ("incident", "clear-alarm"))
    require(encoded(data["settings"]) == encoded(step["before"]), "starting state changed")
    if key in MOTION or key in ("idle", "enabled-idle", "motor-release", "halt-release"):
        require(data["protected"] is True and data["stop_proved"] is True and
                data["travel_um"] == f["travel_um"] and data["travel_ms"] == f["travel_ms"],
                "motion lacks independent protection")
    if key in ("di1", "di2", "di0", "save", "set", "restore", "shutdown10", "change-id", "cold",
               "return-id", "shutdown-map", "first", "original", "dip125", "dip250", "dipBack", "open"):
        require(data["isolated"] is True and data["power_available"] is True, "isolation missing")
    if key in ("di1", "di2", "di0"):
        require(data["open"] is True, "O2 terminals not open")
    if key in ("enable", "peer-enable", "cancel"):
        axis = before[int(key == "peer-enable")]
        require(axis["mode"] == 1 and axis["status"] == f["released_status"], "released start differs")
    if key in ("quick", "halt", "velocity", "idle", "halt-release"):
        require(before[0]["mode"] == 3, "velocity start mode differs")
    if key in ("change-id", "return-id", "shutdown-map", "E1,0", "E1,100"):
        require(data["preop"] is True and data["buffer_empty"] is True and data["no_collision"] is True,
                "mapping prerequisites missing")
    if key in ("save", "set", "restore", "cold"):
        require(data["backup_sha256"] == f["backup_sha256"] and data["return_verified"] is True,
                "no usable backup and route back")
    if key == "shutdown10":
        require(before[0]["status"] == 0x8050 and before[0]["monitor"] == 0x11 and
                before[0]["mode"] == 1 and data["sync_exclusive"] is True, "unsafe SYNC start")
    require(before[0]["mode"] == (3 if key == "enabled-idle" else step["before"]["mode"]), "wrong start mode")
    if key in ("absolute", "relative", "replace", "ramp", "fast"):
        require(before[0]["position"] == f["start"] and
                (key != "fast" or before[1]["position"] == f["start"]), "position changed")
    if key in ("incident", "clear-alarm"):
        require(before[0]["fault"] == f["natural_fault"], "unreviewed fault")
    return before


def execute(plan, cases, run, station, decision):
    procedures = validate(plan, cases, station.kind, run)
    run.mkdir(exist_ok=False)
    frozen = save(run / "plan.json", plan)
    review = save(run / "review.json", decision)
    f = plan["fixture"]
    report = dict(kind=station.kind, revision=plan["revision"], session=plan["session"], hardware_qualified=False,
                  status="inhibited", cleanup="unverified", uncertain=False, procedures=[], actions=0,
                  plan_sha256=frozen, review_sha256=review)
    try:
        for p, job in zip(procedures, plan["jobs"]):
            trial = dict(name=p.name, trial=p.group, report="docs/reports/" + p.package + ".md", steps=[],
                         verdict="blocked", cleanup="unverified")
            report["procedures"].append(trial)
            if "exclude" in job:
                trial.update(verdict="excluded", reason=job["exclude"], cleanup="no action")
                continue
            if "retained" in job:
                trial.update(verdict="retained", basis=job["retained"], cleanup="prior verified")
                continue
            for step in job["steps"]:
                report["actions"] += 1
                number = report["actions"]
                action = step["action"]
                tool, key = action.split(":")
                directory = run / ("%03d-" % number + p.name)
                directory.mkdir()
                entry = dict(action=action, directory=directory.name, verdict="blocked")
                trial["steps"].append(entry)
                board = "installed" if p.package == "P8" and key != "handover" else "s2"
                for phase in ("before", "after"):
                    request = dict(kind=station.kind, session=plan["session"], board=board, phase=phase,
                                   approval=step["approval"], nonce=secrets.token_hex(16),
                                   issued_ms=time.time_ns() // 1000000)
                    save(directory / (phase + ".request.json"), request)
                    data = station.hold(request, step, directory)
                    entry[phase] = save(directory / (phase + ".json"), data)
                    now = time.time_ns() // 1000000
                    entry[phase + "_ms"] = now
                    check_hold(data, request, f, now)
                    require(now < station.expires * 1000, "expired session")
                    if phase == "before":
                        before = check_start(key, data, step, f)
                        report["uncertain"] = True
                        started = time.monotonic()
                        save(directory / "intent.json", dict(step=step, number=number, specimen=f["drives"][0]["label"]))
                        result = station.execute(action, f["trial_base"] + number, directory)
                        entry["artifacts"] = artifacts(directory)
                        if tool != "hold" and station.kind == LIVE:
                            require(result.get("simulated") is None and len(entry["artifacts"]) > 3,
                                    "missing live instrument artifacts")
                        entry["native"] = save(directory / "native.json", result)
                        require(time.monotonic() - started < f["action_ms"] / 1000, "instrument deadline")
                    else:
                        entry["evidence"] = check_readings(p, action, step, f, data, before)
                        report["uncertain"] = False
                        entry["verdict"] = "observed"
            require(data["restored"] is True and data["settings"] == job["restore"] and
                    all(row["mode"] == drive["mode"] for row, drive in zip(data["state"], f["drives"])),
                    "failed cleanup or wrong mode")
            check_state(data["state"], f)
            trial.update(verdict="observed", cleanup="verified")
        report.update(status="recorded", cleanup="verified")
    except (Exception, KeyboardInterrupt, SystemExit) as exc:
        report.update(error=str(exc) or type(exc).__name__)
    save(run / "summary.json", report)
    return report


def artifacts(directory):
    files = {}
    for path in directory.rglob("*"):
        require(not path.is_symlink(), "linked evidence")
        if path.is_file() and (path.parent != directory or path.name not in (
                "before.input.json", "after.input.json", "after.json", "after.request.json", "native.json")):
            files[path.relative_to(directory).as_posix()] = bench_session._image(path)["sha256"]
    return files


def replay(run, cases):
    """Revalidate recorded observations. No admission, execution or new evidence."""
    plan, fingerprint = document(run / "plan.json")
    summary, _ = document(run / "summary.json")
    decision, review = document(run / "review.json")
    require(fingerprint == summary["plan_sha256"] and review == summary["review_sha256"] and
            (decision.get("synthetic") is True) == (plan["kind"] == FAKE), "changed plan or decision")
    require(plan["kind"] in (LIVE, FAKE) and summary["kind"] == plan["kind"] and
            summary["revision"] == plan["revision"] and summary["session"] == plan["session"] and
            summary["hardware_qualified"] is False and summary["status"] == "recorded" and
            summary["cleanup"] == "verified" and summary["uncertain"] is False, "unfinished or mismatched run")
    procedures = validate(plan, cases, plan["kind"], run)
    number = 0
    f = plan["fixture"]
    for p, job, trial in zip(procedures, plan["jobs"], summary["procedures"], strict=True):
        require(trial["name"] == p.name and trial["trial"] == p.group and
                trial["report"] == "docs/reports/" + p.package + ".md", "crossed trial")
        if "retained" in job:
            require(trial["verdict"] == "retained" and trial["basis"] == job["retained"] and not trial["steps"],
                    "retained observation changed")
            continue
        if "exclude" in job:
            require(trial["verdict"] == "excluded" and trial["reason"] == job["exclude"] and
                    not trial["steps"], "exclusion changed")
            continue
        require(trial["verdict"] == "observed" and trial["cleanup"] == "verified", "trial incomplete")
        for step, entry in zip(job["steps"], trial["steps"], strict=True):
            number += 1
            directory = run / ("%03d-" % number + p.name)
            require(entry["directory"] == directory.name and entry["action"] == step["action"] and
                    entry["verdict"] == "observed", "wrong recorded step")
            native, fingerprint = document(directory / "native.json")
            require(artifacts(directory) == entry["artifacts"], "damaged native files or intent")
            require(fingerprint == entry["native"] and (not native.get("simulated") or plan["kind"] == FAKE),
                    "changed or synthetic native evidence")
            for phase in ("before", "after"):
                request, _ = document(directory / (phase + ".request.json"))
                data, fingerprint = document(directory / (phase + ".json"))
                require(fingerprint == entry[phase] and request["kind"] == plan["kind"] and
                        request["session"] == plan["session"] and request["phase"] == phase and
                        request["approval"] == step["approval"], "capture changed or misbound")
                check_hold(data, request, f, entry[phase + "_ms"])
                if phase == "before":
                    before = check_start(step["action"].split(":")[1], data, step, f)
                else:
                    require(check_readings(p, step["action"], step, f, data, before) == entry["evidence"],
                            "changed verdict")
        require(data["restored"] is True and data["settings"] == job["restore"] and
                all(row["mode"] == drive["mode"] for row, drive in zip(data["state"], f["drives"])),
                "cleanup missing")
        check_state(data["state"], f)
    require(number == summary["actions"], "missing actions")
    return summary
