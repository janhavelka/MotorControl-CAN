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
import s2_evidence
from hil_instruments import Instruments, arm_pair, checked_route, route, sdo_digest
from hil_observations import check_readings, check_state, communication_fields, integer, label
from hil_plan import DRIVER, PROCEDURES, ROOT, digest, encoded, inventory, order, require

LIVE = "attended-v1"
FAKE = "synthetic-v1"
MOTION = {"enable", "peer-enable", "cancel", "absolute", "relative", "velocity", "quick", "halt", "replace", "ramp", "fast"}
TRAVEL = MOTION - {"enable", "peer-enable", "cancel", "fast"}
WITNESSES = ("tap", "shaft1", "shaft2", "cutoff", "clock", "torque", "meter", "switches")
CONFIRMATIONS = frozenset(("identity", "released", "route_back", "backup", "power_cycle", "reference_retired",
                           "stationary", "cutoff_test", "stop_precedent", "enabled_idle", "guard_terminal",
                           "stale_refused", "binding_retired", "physical_identity", "previous_owner_offline",
                           "passive_start", "disarmed", "receiver_expired", "open_terminals", "end_protection"))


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
            and item["fixture_id"] == f["fixture_id"] and encoded(item["drives"]) == encoded(f["drives"])
            and encoded(item["settings"]) == encoded(f["baseline"]) and item["restored"] is True and item["uncertain"] is False
            and item["fixture_sha256"] == digest(encoded(f))
            and item["kind"] == "independent-observation" and item["reviewer"].casefold() != f["operator"].casefold()
            and label(item["reviewer"]) and label(item["scope"]) and re.fullmatch("[a-f0-9]{64}", item["sha256"]),
            "retained precedent lacks independent evidence for this scope")


def observations(proc, action):
    key = action.split(":")[1]
    result = set()
    if key in TRAVEL:
        result.update(("travel_um", "direction", "stopped_us", "speed_mrpm"))
    if key == "fast":
        result.update(("stop_one_us", "stop_two_us", "wire_skew_us", "shaft_one_um", "shaft_two_um"))
    if key == "cold":
        result.update(("reference_retired", "power_cycle"))
    if key in ("peer", "interrupt"):
        result.add("peer_frames")
    if key == "retire":
        result.update(("binding_retired", "physical_identity", "late_replies", "duplicates"))
    if key == "shutdown10":
        result.update(("disarmed", "sync_gaps_us"))
    if key == "receiver":
        result.update(("receiver_us", "receiver_expired"))
    if key == "timer":
        result.add("tpdo_interval_us")
    if key in ("dip125", "dip250", "dipBack"):
        result.update(("dip_photo", "power_cycle", "reference_retired"))
    if key in ("connected", "broken"):
        result.update(("dicom_mv", "edges", "stationary"))
    if key == "handover":
        result.update(("previous_owner_offline", "passive_start"))
    if key == "backup":
        result.add("backup")
    if key == "torque":
        result.add("torque_mNm")
    if key == "incident":
        result.update(("emcy", "led", "fault_before", "stationary"))
    if key == "clear-alarm":
        result.update(("fault_after", "stationary"))
    if key in ("quick", "halt"):
        result.update(("brake_um", "stationary"))
    if key == "open":
        result.add("open_terminals")
    if key == "interrupt":
        result.add("reference_retired")
    if key in ("both", "peer"):
        result.add("service_gap_us")
    if key in ("enable", "peer-enable", "cancel"):
        result.update(("word6_um", "word7_um"))
        if proc.name == "words":
            result.update(("displacement_um", "word_positions"))
        if key == "cancel":
            result.update(("guard_terminal", "word_positions"))
        if key in ("enable", "peer-enable"):
            result.add("word15_um")
    if key in ("di1", "di2", "di0"):
        result.update(("effective", "raw", "dicom_mv"))
    if key == "levels" or key == "loads":
        result.update(("do0_mv", "do1_mv", "do2_mv"))
    if key in ("replace", "ramp"):
        result.update(("initial_mrpm", "changed_mrpm", "after_us"))
        result.update(("ramp_ms",) if key == "ramp" else ("replacement", "endpoint"))
    if key in ("absolute", "relative"):
        result.update(("endpoint", "scale", "shaft_mdeg"))
    return result


def check_effects(key, writes, f):
    require(type(writes) is list and len(writes) <= 16, "effect count")
    for node, idx, sub, width, value in writes:
        require(integer(node, 1, 127) and integer(idx, 1, 65535) and integer(sub, 0, 255)
                and integer(width, 1, 4) and width != 3 and integer(value, 0, 2**(width*8)-1),
                "invalid reviewed download")
    single = {"mode1": (0x6060, 1, 1), "mode3": (0x6060, 1, 3), "save": (0x2300, 2, 2),
              "save-return": (0x2300, 2, 2),
              "set": (0x2203, 2, f["spare"]), "restore": (0x2203, 2, f["stored"])}
    if key in single:
        idx, size, wanted = single[key]
        node = f["spare"] if key in ("restore", "save-return") else 1
        require(writes == [[node, idx, 0, size, wanted]], "wrong single effect")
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


def next_settings(action, before, f):
    """Derive the permitted change independently of the submitted plan."""
    after = dict(before)
    key = action.split(":")[1]
    if key in ("mode1", "mode3"):
        after["mode"] = int(key[-1])
    if key in ("125000", "250000", "rateBack"):
        after["bitrate"] = f["bitrate"] if key == "rateBack" else int(key)
    if key in ("set", "restore"):
        after["stored"] = f["spare"] if key == "set" else f["stored"]
    if key in ("requested", "original") and action.startswith("console:"):
        after["route"] = f["spare"] if key == "requested" else 1
    if action in ("s2:first", "s2:original"):
        after["scale"] = f["scales"][key]
    if key in ("change-id", "shutdown-map", "E1,100", "return-id"):
        after["mappings"] = key
    if key in ("E1,0", "cold"):
        after["mappings"] = f["baseline"]["mappings"]
    if key in ("ramp", "cold"):
        after["up_ms"] = f["change_ms"] if key == "ramp" else f["up_ms"]
    return after


def validate(plan, cases, kind, run):
    f = plan["fixture"]
    require(plan["kind"] == kind and plan["plan_sha256"] == plan_hash(cases), "wrong plan or evidence class")
    require(re.fullmatch("[0-9a-f]{40}", plan["revision"]) and label(plan["session"]), "no revision or session")
    require(all(label(f[name]) for name in ("fixture_id", "operator", "wiring", "cutoff_plan", "return_route",
                                           "controller", "transceiver", "version")), "unidentified fixture")
    require(set(f["instruments"]) == set(WITNESSES) and all(label(n) for n in f["instruments"].values())
            and len({n.casefold() for n in f["instruments"].values()}) == len(WITNESSES), "missing or shared witness")
    for name in ("s2", "installed"):
        board = f[name]
        require(label(board["port"]) and label(board["serial"]) and integer(board["baud"], 1, 4000000) and
                all(re.fullmatch("[0-9a-f]{64}", board[k]) for k in ("elf", "binary")) and
                board["sdk"] == "5.5.5" and label(board["install_record"]), "unidentified image")
    require(f["s2"]["serial"] == s2.FIXTURE["usb_serial"] and
            all(f["s2"][k] != f["installed"][k] for k in ("serial", "port", "elf", "binary")),
            "boards must match their distinct images")
    require(len(f["drives"]) == 2 and f["drives"][0]["label"].casefold() != f["drives"][1]["label"].casefold() and
            all(s2._valid_persistence_specimen(d["label"]) and label(d["firmware"]) and
                d["model"] == "CL86-C" and len(d["identity"]) == 8 and
            all(integer(v, 0, (1 << bits) - 1) for v, bits in
                zip(d["identity"], (32, 16, 16, 32, 32, 32, 16, 16))) and d["mode"] == 1 for d in f["drives"]),
            "independent specimens required")
    require(integer(f["spare"], 3, 127) and integer(f["stored"], 0, 127) and f["stored"] != f["spare"] and
            integer(f["review"], 1, 0xffffffff) and integer(f["event"], 0, 65535) and
            all(integer(f[k], 0x201, 0x57f) for k in ("new_id", "old_id")) and f["new_id"] != f["old_id"]
            and f["old_id"] == 0x501 and (f["new_id"] & 0xff) in range(1, 128)
            and f["peer_ids"] and all(integer(i, 1, 2047) for i in f["peer_ids"])
            and f["new_id"] not in f["peer_ids"] and f["old_id"] not in f["peer_ids"] and
            f["bitrate"] == 1000000, "invalid address, collision or S2 startup rate")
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
    require(all(integer(board[k], 0, 65535) for k in ("vid", "pid")), "missing installed USB identity")
    require(all(integer(board[k], 0, 48) and board[k] not in (19, 20, 43, 44) and not 26 <= board[k] <= 37
                for k in ("tx", "rx")) and board["tx"] != board["rx"], "invalid installed pins")
    require(integer(f["trial_base"], 0, 0xffffffff - 500) and
            re.fullmatch(r"[a-f0-9]{64}", f["backup_sha256"]), "missing trial range or backup")
    if kind == LIVE:
        require(not plan.get("synthetic") and not plan.get("simulated") and
                plan["session"] != "simulated" and f["operator"] != "simulated" and f["fixture_id"] != "fake"
                and all(not n.startswith("fake-") for n in f["instruments"].values())
                and all(not f[b]["port"].startswith("fake-") and not f[b]["install_record"].startswith("simulated-")
                        for b in ("s2", "installed")), "synthetic fixture")
    require(integer(f["change_ms"], 1, 2000) and f["change_ms"] != f["up_ms"] and
            all(integer(f[name], -2**31, 2**31 - 1) for name in
                ("start", "end", "delta", "replacement", "target", "speed_target")) and
            f["start"] != f["end"] != f["replacement"] and f["delta"] and
            integer(f["start"] + f["delta"], -2**31, 2**31 - 1), "invalid position or ramp change")
    require(f["baseline"]["mode"] == 1 and f["baseline"]["bitrate"] == f["bitrate"] and
            f["baseline"]["route"] == 1 and f["baseline"]["stored"] == f["stored"] and
            f["baseline"]["scale"] == f["scales"]["original"] and f["baseline"]["heartbeat_ms"] == 1000 and
            all(f["baseline"][k] == f[k] for k in ("up_ms", "down_ms", "rpm")) and
            len(f["baseline"]["io"]) == 9 and all(integer(v, 0, 65535) for v in f["baseline"]["io"]),
            "baseline does not match fixture")
    require(len(f["peer_io"]) == 9 and all(integer(v, 0, 65535) for v in f["peer_io"]), "missing peer settings")
    require(len(f["communication"]) == 2 and all(len(row) == 95 and all(
            integer(value, 0, (1 << (8 * size)) - 1) for value, (_, _, size) in zip(row, communication_fields()))
            for row in f["communication"]), "incomplete communication baselines")
    maps = [{(idx, sub): v for (idx, sub, _), v in zip(communication_fields(), row)} for row in f["communication"]]
    require(maps[0][0x2203, 0] == f["stored"] and maps[0][0x1017, 0] == f["baseline"]["heartbeat_ms"],
            "inconsistent address or heartbeat in communication backup")
    routes = [{value & 0x7ff for (idx, sub), value in row.items()
               if sub == 1 and (0x1400 <= idx <= 0x1403 or 0x1800 <= idx <= 0x1803) and value & 0x7ff}
              for row in maps]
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
        if p.name in ("changed-id", "shutdown", "timer"):
            require(all(maps[0][i, s] == v for i, s, v in (
                (0x1800, 1, 0x181), (0x1800, 2, 255), (0x1800, 3, 100), (0x1800, 5, 0),
                (0x1a00, 0, 3), (0x1a00, 1, 0x60410010), (0x1a00, 2, 0x60610008),
                (0x1a00, 3, 0x60640020), (0x1a00, 4, 0))), "unsupported TPDO1 baseline")
        if p.name in ("changed-id", "shutdown"):
            require(routes[1] <= set(f["peer_ids"]) and f["new_id"] not in routes[0] and
                    f["event"] > 0 and
                    all(maps[0][field] == value for field, value in (
                        ((0x1403, 1), f["old_id"]), ((0x1403, 2), 255), ((0x1403, 5), f["event"]),
                        ((0x1603, 0), 0))), "unsupported return map")
        if p.name in ("absolute", "relative"):
            require(label(f["shaft_calibration"]) and integer(f["pulses_per_turn"], 1, 2**31 - 1) and
                    integer(f["angle_error_mdeg"], 0, 359999), "missing independent shaft calibration")
        require([s["action"] for s in job["steps"]] == list(p.actions), "changed procedure " + p.name)
        fields = set()
        prior = job["initial"]
        require(prior and encoded(prior) == encoded(job["restore"]) == encoded(f["baseline"]),
                "unverified return target")
        for step in job["steps"]:
            number += 1
            tool, key = step["action"].split(":")
            require(encoded(step["before"]) == encoded(prior) and
                    encoded(step["after"]) == encoded(next_settings(step["action"], prior, f)) and
                    step["approval"] == f"{p.name}/{number}/{step['action']}",
                    "state continuity or missing action approval")
            prior = step["after"]
            require(set(prior) == set(f["baseline"]) and observations(p, step["action"]) <= set(step["ranges"]),
                    "missing fields or observations")
            for name, (lo, hi) in step["ranges"].items():
                require(integer(lo, -2**63) and integer(hi, lo), "invalid physical acceptance interval")
                if name in CONFIRMATIONS or name in ("duplicates", "late_replies"):
                    require(lo == hi == int(name in CONFIRMATIONS), "unsafe acceptance for " + name)
                if key == "incident" and name == "led":
                    require(lo == hi == 5, "unreviewed LED class")
            if key in ("enable", "peer-enable", "cancel"):
                require(all(-f["travel_um"] <= lo <= hi <= f["travel_um"] for name, (lo, hi)
                            in step["ranges"].items() if name.endswith("_um")),
                        "unbounded enable displacement")
            if key in ("di1", "di2", "di0"):
                s2_evidence.input_trial_candidate(f["baseline"]["io"], int(key[-1]), 2, 1)
            fields.update(step["ranges"])
            check_effects(key if step["action"] != "console:original" else "identify", step["writes"], f)
            saves += int(key in ("save", "save-return"))
            if tool == "s2" and key not in ("start", "di1", "di2", "di0"):
                route(key, f, number + f["trial_base"], run, run / "check")
            if tool == "pair":
                arm_pair(f, number + f["trial_base"])
                pair = f["pair"]
                require([(axis["axis_id"], axis["node"]) for axis in pair["axes"]] == [(1, 1), (2, 2)],
                        "wrong paired binding for the two S2 slots")
                require(pair["stop_after_ms"] <= f["travel_ms"] and all(
                    (axis["rpm"], axis["ramp_up_ms"], axis["ramp_down_ms"]) ==
                    (f["rpm"], f["up_ms"], f["down_ms"]) for axis in pair["axes"]),
                    "paired travel window or restored parameters differ")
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
    require(ledger.specimen_attempts(f["drives"][0]["label"]) +
            sum(s["action"] in ("s2:save", "s2:save-return") for j in plan["jobs"] for s in j.get("steps", []))
            <= f["save_budget"], "specimen save budget already consumed")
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


def check_decision(plan, fingerprint, decision):
    require(decision["candidate_sha256"] == fingerprint and decision["stage"] == "19" and
            decision["independent_review"] == "18" and decision["approved"] is True and
            decision["verified_revision"] == plan["revision"] and integer(decision["expires"]) and
            not decision.get("synthetic") and not decision.get("simulated") and
            label(decision["reviewer"]) and decision["reviewer"].casefold() != plan["fixture"]["operator"].casefold(),
            "independent review and frozen candidate required")


def attended(args, cases, pending):
    require(not pending, "host exits outstanding")
    plan, fingerprint = document(args.attended)
    decision, pin = document(args.review)
    require(pin == args.pin, "review fingerprint changed")
    check_decision(plan, fingerprint, decision)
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
    prior_records = {}
    for job in plan["jobs"]:
        if "retained" in job:
            prior, sha = document(root / (job["name"] + ".observation.json"))
            check_retained(job, prior, sha, plan["fixture"])
            prior_records[job["name"]] = prior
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
        require(ledger.is_file() and not ledger.is_symlink() and ledger.stat().st_size <= 16 * 1024 * 1024
                and digest(ledger.read_bytes()) == decision["ledger_sha256"],
                "specimen ledger changed")
        campaign = s2.Campaign(ledger, False, True).load()
        check_budget(plan, campaign)
        require(bench_session._image(root / "backup.json")["sha256"] == plan["fixture"]["backup_sha256"],
                "backup changed")
        require(input("Present throughout this reviewed session with independent cutoff and visible marks? ").strip().lower()
                in ("yes", "y"), "attendance absent")
        require(time.time() < decision["expires"], "expired decision")
        # A re-serialized or amended document must not reopen an interrupted session.
        used = dict(session=plan["session"], revision=rev, plan_sha256=fingerprint)
        save(lock_root / (digest(encoded(plan["session"])) + ".session"), used)
        save(lock_root / (fingerprint + ".used"), used)
        fixture = Station(plan, args.out, campaign, decision["expires"])
        # Preserve the reviewed bytes, including whitespace, for independent re-hashing.
        fixture.originals = [(args.attended, "plan.json", fingerprint), (args.review, "review.json", pin)]
        fixture.originals.extend((root / (name + ".observation.json"), name + ".observation.json",
                                  job["retained"]["sha256"]) for job in plan["jobs"]
                                 if (name := job["name"]) in prior_records)
        return execute(plan, cases, args.out, fixture, decision)
    finally:
        if not getattr(fixture, "ledger_error", False):
            lock.release()
        owner.release()


def check_retained(job, prior, sha, f):
    item = job["retained"]
    procedure = next(p for p in PROCEDURES if p.name == job["name"])
    require(sha == item["sha256"] and type(prior["observations"]) is dict and prior["observations"] and
            all(integer(prior["observations"].get(k), -2**63) for k in procedure.observes.split()) and
            not prior.get("synthetic") and not prior.get("simulated") and
            all(encoded(prior[k]) == encoded(item[k]) for k in ("procedure", "package", "fixture_id",
                "fixture_sha256", "drives", "settings", "reviewer", "scope", "restored", "uncertain", "kind")),
            "missing or changed retained observations")
    values = prior["observations"]
    if procedure.name == "words":
        require(values["word_positions"] > 0 and abs(values["displacement_um"]) <= f["travel_um"],
                "incomplete retained enable observations")
    if procedure.name == "quick":
        require(values["stationary"] == 1 and 0 <= values["brake_um"] <= f["travel_um"] and
                0 < values["stopped_us"] <= 1000 * f["travel_ms"],
                "retained stop lacks standstill or timing")
    if procedure.name == "absolute":
        require(values["direction"] in (-1, 1) and 0 < values["direction"] * values["travel_um"] <= f["travel_um"] and
                values["endpoint"] == f["end"] and (f["end"] - f["start"]) * values["direction"] > 0 and
                values["scale"] == item["settings"]["scale"], "retained endpoint lacks signed travel or scale")
    if procedure.name == "maps":
        require(values["mapping_words"] == 190 and values["peer_ids"] > 0, "incomplete retained mapping")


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
    require(not data.get("synthetic") and not data.get("simulated") and
            encoded(data["request"]) == encoded(request) and data["present"] is True and data["exclusive"] is True
            and data["cutoff_ready"] is True and data["ready"] is True and data["operator"] == f["operator"]
            and data["instruments"] == f["instruments"] and data["fixture"] == f["fixture_id"]
            and data["elf"] == f[request["board"]]["elf"] and data["approved"] is True and
            data["installation"] == f[request["board"]]["install_record"] and
            data["wiring"] == f["wiring"] and data["cutoff_plan"] == f["cutoff_plan"] and
            data["binary"] == f[request["board"]]["binary"] and
            integer(request["issued_ms"], now - 120000, now) and
            integer(data["time_ms"], max(request["issued_ms"], now - 5000), now),
            "stale hold, missing approval or changed instrument")


def check_start(key, data, step, f, incident=None):
    before = data["state"]
    check_state(before, f, released=key not in ("absolute", "relative", "replace", "ramp",
                "motor-release", "idle", "halt-release", "enabled-idle", "peer-enable", "fast"),
                pair=key == "fast", fault=key in ("incident", "clear-alarm"))
    require(encoded(data["settings"]) == encoded(step["before"]), "starting state changed")
    if key in MOTION or key in ("idle", "enabled-idle", "motor-release", "halt-release"):
        require(data["protected"] is True and data["stop_proved"] is True and
                data["travel_um"] == f["travel_um"] and data["travel_ms"] == f["travel_ms"],
                "motion lacks independent protection")
        require(data["reference_current"] is True and data["limits_clear"] is True and
                data["no_pending_target"] is True, "stale reference, active input or pending command")
    if key in ("di1", "di2", "di0", "save", "save-return", "set", "restore", "shutdown10", "change-id", "cold",
               "return-id", "shutdown-map", "first", "original", "dip125", "dip250", "dipBack", "open",
               "E1,0", "E1,100", "timer", "receiver", "before", "requested", "operational", "preop",
               "125000", "250000", "rateBack"):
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
    if key in ("save", "save-return", "set", "restore", "cold", "dip125", "dip250", "dipBack",
               "change-id", "shutdown-map", "ramp"):
        require(data["backup_sha256"] == f["backup_sha256"] and data["return_verified"] is True,
                "no usable backup and route back")
    if key in ("save", "save-return"):
        require(step["before"]["route"] == (f["spare"] if key == "save-return" else 1),
                "save on an unconfirmed binding")
    if key in ("shutdown10", "receiver"):
        require(before[0]["status"] == 0x8050 and before[0]["monitor"] == 0x11 and
                before[0]["mode"] == 1 and data["sync_exclusive"] is True and data["operational"] is True and
                data["buffer_empty"] is True, "unsafe Shutdown start")
    require(before[0]["mode"] == (3 if key == "enabled-idle" else step["before"]["mode"]), "wrong start mode")
    if key in ("absolute", "relative", "replace", "ramp", "fast"):
        require(before[0]["position"] == f["start"] and
                (key != "fast" or before[1]["position"] == f["start"]), "position changed")
    if key in ("incident", "clear-alarm"):
        require(before[0]["fault"] == f["natural_fault"], "unreviewed fault")
    if key == "clear-alarm":
        # A stale 603F can name a different alarm. Require the reviewed incident
        # from this procedure and a separate, current approval for this method.
        require(incident and data.get("reset_permitted") is True and
                data.get("fault_review") == incident["fault_review"] and
                data.get("clear_method") == f["clear_method"] and
                encoded(before[0]) == encoded(incident["state"][0]), "incident or reset approval changed")
    return before


def board_for(proc, action):
    return ("installed" if proc.package == "P8" and action != "hold:handover" and
            not action.startswith("s2:") else "s2")


def settle(proc, step, f, data, before, native):
    require(data["safe_to_continue"] is True and data["restored"] is True,
            "step cleanup failed or safety unresolved")
    result = check_readings(proc, step["action"], step, f, data, before)
    if "sdo" in native:
        require(native["sdo"] == sdo_digest((addr, raw) for _, _, addr, raw in data["frames"]),
                "S2 and independent tap SDO evidence differ")
    # A verified release or stop cannot retroactively settle the interrupted parent.
    if step["action"] == "s2:cancel":
        result["parent_uncertain"] = native["cancelled"]["enableUncertain"]
    if step["action"] == "pair:fast":
        result["parent_uncertain"] = {axis: row["move"]["uncertain"] for axis, row in native["axes"].items()}
    return result


def execute(plan, cases, run, station, decision):
    procedures = validate(plan, cases, station.kind, run)
    run.mkdir(exist_ok=False)
    if station.kind == LIVE:
        for path, name, sha in station.originals:
            with path.open("rb") as source, (run / name).open("xb") as target:
                body = source.read(1024 * 1024 + 1)
                require(digest(body) == sha and target.write(body) == len(body), "changed frozen input")
        frozen, review = station.originals[0][2], station.originals[1][2]
    else:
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
            incident = None
            for step in job["steps"]:
                report["actions"] += 1
                number = report["actions"]
                action = step["action"]
                tool, key = action.split(":")
                directory = run / ("%03d-" % number + p.name)
                directory.mkdir()
                entry = dict(action=action, directory=directory.name, verdict="blocked")
                trial["steps"].append(entry)
                board = board_for(p, action)
                for phase in ("before", "after"):
                    request = dict(kind=station.kind, session=plan["session"], board=board, phase=phase,
                                   approval=step["approval"], nonce=secrets.token_hex(16),
                                   step_sha256=digest(encoded(step)),
                                   issued_ms=time.time_ns() // 1000000)
                    save(directory / (phase + ".request.json"), request)
                    data = station.hold(request, step, directory)
                    entry[phase] = save(directory / (phase + ".json"), data)
                    now = time.time_ns() // 1000000
                    entry[phase + "_ms"] = now
                    check_hold(data, request, f, now)
                    require(now < station.expires * 1000, "expired session")
                    if phase == "before":
                        before = check_start(key, data, step, f, incident)
                        station.procedure = p.name
                        station.position = before[0]["position"]
                        report["uncertain"] = True
                        started = time.monotonic()
                        save(directory / "intent.json", dict(step=step, number=number, trial=f["trial_base"] + number,
                                                           specimens=[d["label"] for d in f["drives"]]))
                        if station.kind == LIVE:
                            now = time.time_ns() // 1000000
                            check_hold(data, request, f, now)
                            require(now + f["action_ms"] < station.expires * 1000, "decision expires during action")
                        result = station.execute(action, f["trial_base"] + number, directory)
                        entry["artifacts"] = artifacts(directory)
                        if tool != "hold" and station.kind == LIVE:
                            require(result.get("simulated") is None and len(entry["artifacts"]) > 3,
                                    "missing live instrument artifacts")
                        entry["native"] = save(directory / "native.json", result)
                        require(time.monotonic() - started < f["action_ms"] / 1000, "instrument deadline")
                    else:
                        entry["evidence"] = settle(p, step, f, data, before, result)
                        if key == "incident":
                            incident = data
                        entry["verdict"] = "observed"
            require(data["restored"] is True and data["settings"] == job["restore"] and
                    all(row["mode"] == drive["mode"] for row, drive in zip(data["state"], f["drives"])),
                    "failed cleanup or wrong mode")
            check_state(data["state"], f)
            trial.update(verdict="observed", cleanup="verified")
            report["uncertain"] = False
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
    if plan["kind"] == LIVE:
        check_decision(plan, summary["plan_sha256"], decision)
    number = 0
    nonces = set()
    f = plan["fixture"]
    for p, job, trial in zip(procedures, plan["jobs"], summary["procedures"], strict=True):
        require(trial["name"] == p.name and trial["trial"] == p.group and
                trial["report"] == "docs/reports/" + p.package + ".md", "crossed trial")
        if "retained" in job:
            check_retained(job, *document(run / (job["name"] + ".observation.json")), f)
            require(trial["verdict"] == "retained" and trial["basis"] == job["retained"] and not trial["steps"],
                    "retained observation changed")
            continue
        if "exclude" in job:
            require(trial["verdict"] == "excluded" and trial["reason"] == job["exclude"] and
                    not trial["steps"], "exclusion changed")
            continue
        require(trial["verdict"] == "observed" and trial["cleanup"] == "verified", "trial incomplete")
        incident = None
        for step, entry in zip(job["steps"], trial["steps"], strict=True):
            number += 1
            directory = run / ("%03d-" % number + p.name)
            require(entry["directory"] == directory.name and entry["action"] == step["action"] and
                    entry["verdict"] == "observed", "wrong recorded step")
            native, fingerprint = document(directory / "native.json")
            intent, _ = document(directory / "intent.json")
            require(encoded(intent) == encoded(dict(step=step, number=number, trial=f["trial_base"] + number,
                                                     specimens=[d["label"] for d in f["drives"]])), "changed intent")
            if plan["kind"] == LIVE and step["action"].startswith("s2:") and step["action"] != "s2:start":
                require(checked_route(directory / "native", step["action"].split(":")[1]) == native,
                        "native route no longer verifies")
            require(artifacts(directory) == entry["artifacts"], "damaged native files or intent")
            require(fingerprint == entry["native"] and (not native.get("simulated") or plan["kind"] == FAKE),
                    "changed or synthetic native evidence")
            for phase in ("before", "after"):
                request, _ = document(directory / (phase + ".request.json"))
                data, fingerprint = document(directory / (phase + ".json"))
                require(fingerprint == entry[phase] and request["kind"] == plan["kind"] and
                        request["session"] == plan["session"] and request["phase"] == phase and
                        request["board"] == board_for(p, step["action"]) and
                        request["step_sha256"] == digest(encoded(step)) and
                        request["approval"] == step["approval"], "capture changed or misbound")
                check_hold(data, request, f, entry[phase + "_ms"])
                require(re.fullmatch("[0-9a-f]{32}", request["nonce"]) and request["nonce"] not in nonces,
                        "missing or repeated hold identity")
                nonces.add(request["nonce"])
                if plan["kind"] == LIVE:
                    original, _ = document(directory / (phase + ".input.json"))
                    require(encoded(original) == encoded(data) and entry[phase + "_ms"] < decision["expires"] * 1000,
                            "changed source observation or expired session")
                if phase == "before":
                    before = check_start(step["action"].split(":")[1], data, step, f, incident)
                else:
                    require(settle(p, step, f, data, before, native) == entry["evidence"],
                            "changed verdict")
                    if step["action"] == "hold:incident":
                        incident = data
        require(data["restored"] is True and data["settings"] == job["restore"] and
                all(row["mode"] == drive["mode"] for row, drive in zip(data["state"], f["drives"])),
                "cleanup missing")
        check_state(data["state"], f)
    require(number == summary["actions"], "missing actions")
    return summary
