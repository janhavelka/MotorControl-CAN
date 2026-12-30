# SPDX-License-Identifier: MIT
"""Deterministic specimens and tap, with no serial backend or qualification authority."""
from copy import deepcopy
import time

import s2_bench
from s2_evidence import INVENTORIES
from hil_observations import SNAPSHOTS, communication_fields
from hil_campaign import FAKE, WITNESSES, observations, plan_hash
from hil_instruments import arm_pair, commands, consumer_requests, pdo_steps, route
from hil_plan import PROCEDURES, digest, require


def fixture():
    def board(name, serial):
        return dict(port="fake-" + name, serial=serial, tx=5, rx=6, vid=1, pid=2, baud=s2_bench.BAUD,
                    elf=digest(name.encode()), binary=digest((name + "-bin").encode()),
                    sdk="5.5.5", install_record="simulated-" + name)

    def axis(slot):
        return dict(axis_id=slot, node=slot, target=100 * slot, rpm=30, ramp_up_ms=200, ramp_down_ms=200)

    sections = {k: dict(evidence="synthetic", method="fast") for k in ("command_scale", "reference",
                                                                        "stop", "io", "configuration")}
    pair = dict(protocol="canopen", profile="lichuan_c", model="CL86-C", firmware="fake", dialect="fake",
                capabilities=dict(position=True, stop=True), heartbeat=None, pdo_map=None, **sections)
    comm = []
    for node in (1, 2):
        baseline = {(0x1017, 0): 1000, (0x1800, 1): 0x180 + node, (0x1800, 2): 255, (0x1800, 3): 100,
                    (0x1a00, 0): 3, (0x1a00, 1): 0x60410010, (0x1a00, 2): 0x60610008, (0x1a00, 3): 0x60640020,
                    (0x1403, 1): 0x500 + node, (0x1403, 2): 255, (0x1403, 5): 1000}
        comm.append([baseline.get((i, sub), 0) for i, sub, _ in communication_fields()])
    return dict(fixture_id="fake", operator="simulated", controller="fake", transceiver="fake", version="0.1.0",
                communication=comm,
                s2=board("s2", s2_bench.FIXTURE["usb_serial"]), installed=board("installed", "synthetic-consumer"),
                drives=[dict(label="fake-%d" % slot, model="CL86-C", firmware="fake", mode=1,
                             identity=[1, 2, 3, 4, 5, 6, 7, 8]) for slot in (1, 2)],
                instruments={name: "fake-" + name for name in WITNESSES}, wiring="simulated",
                cutoff_plan="synthetic", return_route="simulated", backup_sha256=digest(b"fake"),
                spare=5, stored=0, review=11, old_id=1281, new_id=1283, event=1000, peer_ids=[0x182, 1282],
                peer_io=[16, 0, 1, 2, 3, 0, 0, 0, 0],
                bitrate=1000000, natural_fault=0xff05, clear_method="2301", layout="zh86", released_status=0x8050,
                start=0, end=100, delta=-100, replacement=120, rpm=30, duration_ms=12000, target=0, speed_target=0,
                pulses_per_turn=1000, shaft_calibration="simulated", angle_error_mdeg=100,
                up_ms=200, down_ms=200, change_ms=400, travel_um=20000, travel_ms=20000, action_ms=120000,
                jitter_us=500, error_mrpm=100, scales=dict(original=1000, first=2000),
                trial_base=0, save_budget=4, pair=dict(signals=[1, 4096, 4096, 1, 1024, 1024, 1], axes=[axis(1), axis(2)], stop_after_ms=1000, fixture=dict(pair, axes=[
                    dict(axis_id=i, node=i, fixture=pair) for i in (1, 2)])),
                baseline=dict(mode=1, bitrate=1000000, route=1, stored=0, heartbeat_ms=1000, scale=1000,
                              rpm=30, up_ms=200, down_ms=200, io=[16, 0, 1, 2, 3, 0, 0, 0, 0], mappings="fake-backup"))


def effects(action, f):
    _, key = action.split(":")
    if action == "console:original":
        return []
    if key in ("first", "original"):
        return [[1, 0x2201, 0, 2, f["scales"][key]]]
    if key in ("change-id", "return-id", "shutdown-map"):
        old, new = (1283, 1281) if key == "return-id" else (1281, 1283 if key == "change-id" else 1281)
        prefix = [] if old == new else [[1, 0x1403, 1, 4, old | 0x80000000]]
        return prefix + [[1, 0x1403, 1, 4, new | 0x80000000], [1, 0x1603, 0, 1, 0], [1, 0x1603, 1, 4, 0x60400010],
                [1, 0x1603, 0, 1, 1], [1, 0x1403, 2, 1, 1 if key == "shutdown-map" else 255],
                [1, 0x1403, 5, 2, 1000], [1, 0x1403, 1, 4, new]]
    if key in ("di1", "di2", "di0"):
        return [[1, 0x2400, 1, 2, 1 << int(key[-1])], [1, 0x2400, 1, 2, 0]]
    if key in ("mode1", "mode3"):
        return [[1, 0x6060, 0, 1, int(key[-1])]]
    if key.startswith("E1,"):
        return [[1, 0x1800, 5, 2, int(key.split(",")[1])]]
    if key == "save-return":
        return [[f["spare"], 0x2300, 0, 2, 2]]
    if key in ("set", "restore", "save"):
        return [[f["spare"] if key == "restore" else 1, 0x2300 if key == "save" else 0x2203, 0, 2, {"save": 2, "set": 5, "restore": 0}[key]]]
    if key in ("clear-alarm", "counter-zero"):
        return [[1, 0x2301, 0, 2, 1], [1, 0x2301, 0, 2, 0]] if key == "clear-alarm" else [
            [1, 0x2302, 0, 2, v] for v in (0, 1, 0)]
    if key == "peer-enable":
        return [[2, 0x6040, 0, 2, word] for word in (6, 7, 15)]
    words = {"enable": [6, 7, 15], "cancel": [6, 7, 0], "motor-release": [6], "idle": [0],
             "halt-release": [0], "halt": [6, 7, 15, 271], "quick": [6, 7, 15, 11],
             "velocity": [6, 7, 15, 11], "absolute": [31, 11], "relative": [95, 11],
             "ramp": [31, 15, 63, 11], "replace": [31, 15, 63, 11], "fast": [31, 11]}
    rows = []
    for node in range(1, 3 if key == "fast" else 2):
        if key in ("halt", "quick", "velocity"):
            rows.append([node, 0x60ff, 0, 4, 30])
        if key in ("absolute", "relative", "replace", "ramp", "fast"):
            rows.append([node, 0x607a, 0, 4, (-100 if key == "relative" else node * 100) & 0xffffffff])
        if key in ("absolute", "relative", "replace", "ramp", "fast"):
            rows.append([node, 0x6081, 0, 4, 30])
        if key in ("absolute", "relative", "replace", "ramp", "fast", "halt", "quick", "velocity"):
            rows.extend([[node, 0x6083, 0, 4, 200], [node, 0x6084, 0, 4, 200]])
        for word in words.get(key, ()):
            rows.append([node, 0x6040, 0, 2, word])
            if word == 15 and key in ("replace", "ramp"):
                rows.append([node, 0x607a, 0, 4, 120] if key == "replace" else [node, 0x6083, 0, 4, 400])
                if key == "ramp":
                    rows.append([node, 0x607a, 0, 4, 100])
    return rows


def candidate(cases, revision):
    f = fixture()
    jobs = []
    number = 0
    for p in PROCEDURES:
        if p.exclusion:
            jobs.append(dict(name=p.name, exclude=p.exclusion))
            continue
        initial = f["baseline"]
        prior = initial
        steps = []
        for action in p.actions:
            number += 1
            key = action.split(":")[1]
            after = dict(prior)
            if key in ("ramp", "cold"):
                after["up_ms"] = 400 if key == "ramp" else 200
            if key in ("mode1", "mode3"):
                after["mode"] = int(key[-1])
            if key in ("125000", "250000", "rateBack"):
                after["bitrate"] = f["bitrate"] if key == "rateBack" else int(key)
            if key in ("set", "restore"):
                after["stored"] = f["spare"] if key == "set" else 0
            if key in ("requested", "original") and action.startswith("console:"):
                after["route"] = f["spare"] if key == "requested" else 1
            if key in ("first", "original") and action.startswith("s2:"):
                after["scale"] = f["scales"][key]
            if key in ("change-id", "shutdown-map", "return-id", "E1,100"):
                after["mappings"] = key
            if key in ("E1,0", "cold"):
                after["mappings"] = initial["mappings"]
            fields = observations(p, action)
            if action == p.actions[-1]:
                already = {name for s in steps for name in s["ranges"]}
                fields.update(set(p.observes.split()) - already)
            if key == "enabled-idle":
                fields.add("enabled_idle")
            ranges = {name: [1, 1] for name in sorted(fields)}
            for name, value in dict(travel_um=-100 if key == "relative" else 100,
                                    shaft_mdeg=-36000 if key == "relative" else 36000,
                                    direction=-1 if key == "relative" else 1, speed_mrpm=30000,
                                    endpoint={"relative": -100, "replace": 120}.get(key, 100), emcy=0xff05,
                                    heartbeat_us=1000000, stopped_us=3500000, initial_mrpm=20000,
                                    changed_mrpm=28000, after_us=1200000, ramp_ms=400, torque_mNm=75,
                                    raw=0, effective=1 << int(key[-1]) if key in ("di0", "di1", "di2") else 0,
                                    dicom_mv=24000, scale=1000, coordinate_before=100, replacement=120,
                                    stop_one_us=1200, stop_two_us=1300, wire_skew_us=1200,
                                    peer_frames=1, receiver_us=1000000, tpdo_interval_us=100000,
                                    late_replies=0, duplicates=0, mapping_words=190, peer_ids=2,
                                    fault_before=0xff05, fault_after=0, led=5, brake_um=25,
                                    sync_gaps_us=10000).items():
                if name in ranges:
                    ranges[name] = [value, value]
            steps.append(dict(action=action, approval=f"{p.name}/{number}/{action}", before=prior, after=after,
                              writes=effects(action, f), ranges=ranges))
            prior = after
        jobs.append(dict(name=p.name, initial=initial, restore=initial, steps=steps))
    return dict(kind=FAKE, revision=revision, session="simulated", fixture=f, jobs=jobs, plan_sha256=plan_hash(cases))


def tap(key, f, writes, settings=None):
    frames = []

    def frame(can_id, raw, gap=100):
        frames.append([len(frames), frames[-1][1] + gap if frames else 0, can_id, raw.hex()])

    def upload(index, value, size=2, node=1, sub=0):
        obj = index.to_bytes(2, "little") + bytes([sub])
        frame(0x600 + node, b"\x40" + obj + bytes(4))
        frame(0x580 + node, bytes([0x43 + (4-size)*4]) + obj + value.to_bytes(4, "little"))

    def identity(node):
        for (i, sub, width), value in zip(INVENTORIES["trial_limits-snapshot"][0][:9], (1, 2, 3, 5, 4, 5, 6, 7, 8)):
            upload(i, value, width, node, sub)

    def stationary(node, full=True, status=0x8050, monitor=17):
        if full:
            upload(0x1001, 0, 1, node)
            upload(0x603f, 0, 2, node)
        for index, value in ((0x2100, monitor), (0x2101, 0), (0x2102, 0), (0x6041, status)):
            upload(index, value, 2, node)
        upload(0x6061, 1, 1, node)
        if full:
            upload(0x6064, 0, 4, node)
            upload(0x606c, 0, 4, node)

    if key in ("change-id", "return-id", "shutdown-map", "set", "requested"):
        node = f["spare"] if key == "requested" else 1
        stationary(node)
        stationary(node)
    if key in ("mode1", "mode3", "quick", "halt", "velocity"):
        identity(1)
    if key in ("absolute", "relative", "replace", "ramp", "quick", "halt", "velocity", "fast"):
        for node in ((1, 2) if key == "fast" else (1,)):
            if key == "fast":
                identity(node)
            upload(0x2200, 0, node=node)
            upload(0x2201, 1000, node=node)
    if key == "counter-zero":
        upload(0x6064, 100, 4)
    if key in ("interrupt", "peer"):
        frame(0x702, b"\x7f")
        if key == "peer":
            upload(0x6041, 0x8050, 2, 2)
            upload(0x6061, 1, 1, 2)
    elif key == "incident":
        frame(0x81, b"\x05\xff\x81" + bytes(5))
    elif key == "cadence":
        for _ in range(3):
            frame(0x701, b"\x7f", 1000000)
    elif key in ("cold", "dip125", "dip250", "dipBack"):
        frame(0x700 + (f["spare"] if settings and settings["stored"] else 1), b"\0")
    elif key == "timer":
        for _ in range(3):
            frame(0x181, b"\x50\x80\x01" + bytes(4), 100000)
    elif key == "receiver":
        frame(f["new_id"], b"\x06\0")
    elif key == "shutdown10":
        for _ in range(10):
            frame(0x80, b"", 10000)
        frame(0x501, b"\x06\0")
        frame(0x181, b"\x31\x80\x01" + bytes(4))
        upload(0x6041, 0x8031)
        upload(0x6061, 1, 1)
    elif key in ("operational", "preop"):
        frame(0, bytes([1 if key == "operational" else 128, 1]))
        frame(0x701, bytes([5 if key == "operational" else 127]), 500000)
    elif key == "both":
        for n in (1, 2):
            upload(0x6041, 0x8050, 2, n)
            upload(0x6061, 1, 1, n)
    elif key in ("enable", "peer-enable", "cancel"):
        node = 2 if key == "peer-enable" else 1
        identity(node)
        stationary(node)
        upload(0x607a, f["target"] & 0xffffffff, 4, node)
        upload(0x60ff, f["speed_target"] & 0xffffffff, 4, node)
    elif key in ("motor-release", "halt-release"):
        identity(1)
        upload(0x2500, 1)
        upload(0x2501, 0)
    elif key in SNAPSHOTS or key in ("identify", "requested", "125000", "250000", "rateBack", "original") and not writes:
        node = 2 if key == "peer-snapshot" else 5 if key == "requested" else 1
        values = {(0x1000, 0): 1, (0x1009, 0): 2, (0x100a, 0): 3, (0x1018, 0): 3, (0x1018, 1): 4,
                  (0x1018, 2): 5, (0x1018, 3): 6, (0x2000, 0): 7, (0x2001, 0): 8,
                  (0x6041, 0): 0x8050, (0x2100, 0): 17, (0x6061, 0): 1, (0x1017, 0): 1000}
        values.update({(0x2400, s): v for s, v in enumerate(f["baseline"]["io"])})
        values.update({(0x6081, 0): 30, (0x6083, 0): 200, (0x6084, 0): 200})
        for i, sub, width in INVENTORIES[SNAPSHOTS.get(key, "identity")][0]:
            upload(i, values.get((i, sub), 0), 2 if (i, sub) == (0x60fe, 0) else width, node, sub)
        if key == "requested":
            upload(0x2203, 5, 2, node)
        if key in ("identify", "original"):
            upload(0x6041, 0x8050)
            upload(0x6061, 1, 1)
    elif key in ("K1", "K2"):
        node = int(key[1])
        for (i, sub, width), value in zip(communication_fields(), f["communication"][node - 1], strict=True):
            upload(i, value, width, node, sub)
    elif key == "before":
        upload(0x2203, 5)
    elif key in ("set", "restore"):
        node = 1 if key == "set" else f["spare"]
        stationary(node, full=False)
        upload(0x2203, f["stored"] if key == "set" else f["spare"], node=node)
    elif key in ("first", "original"):
        upload(0x2200, 0)
        upload(0x2201, 1000 if key == "first" else 2000)
        stationary(1, full=False)
    elif key in ("save", "save-return"):
        node = settings["route"]
        identity(node)
        stationary(node, full=False)
        for idx, value in ((0x6081, 30), (0x6083, 200), (0x6084, 200)):
            upload(idx, value, 4, node)
        upload(0x2300, 0, node=settings["route"])
    elif key == "scale":
        upload(0x2200, 0)
        upload(0x2201, 1000)
    elif key.startswith("E1,"):
        for (i, sub, width), value in zip(communication_fields(), f["communication"][0]):
            if (i == 0x1800 and sub in (1, 2, 3, 5)) or i == 0x1a00:
                upload(i, 100 if key == "E1,0" and sub == 5 else value, width, 1, sub)
    elif key in ("change-id", "return-id", "shutdown-map"):
        previous = {(idx, sub): v for (idx, sub, _), v in zip(communication_fields(), f["communication"][0])}
        for base in (0x1400, 0x1800):
            for n in range(4):
                upload(base+n, f["new_id"] if key == "return-id" and base+n == 0x1403 else
                       previous[base+n, 1], 4, 1, 1)
    elif key == "clear-alarm":
        upload(0x1001, 0x81, 1)
        upload(0x603f, 0xff05)
        upload(0x1003, 0, 1)
        stationary(1, full=False, status=0xc018, monitor=25)
        upload(0x6064, 0, 4)
        upload(0x606c, 0, 4)
    elif key in ("di1", "di2", "di0"):
        identity(1)

        def di_sample(polarity, count):
            for sub, value in enumerate(f["baseline"]["io"]):
                upload(0x2400, polarity if sub == 1 else value, 2, 1, sub)
            for _ in range(count):
                for idx, value, width in ((0x1001, 0, 1), (0x603f, 0, 2), (0x2100, 17, 2),
                                          (0x2101, polarity, 2), (0x2102, 0, 2), (0x6041, 0x8050, 2),
                                          (0x6061, 1, 1), (0x6064, 0, 4), (0x606c, 0, 4), (0x60fd, 0, 4)):
                    upload(idx, value, width)
        di_sample(0, 1)
    else:
        frame(0x701, b"\x7f")
    for node, idx, sub, width, value in writes:
        obj = idx.to_bytes(2, "little") + bytes([sub])
        frame(0x600 + node, bytes([0x23 + (4-width)*4]) + obj + value.to_bytes(4, "little"))
        frame(0x580 + node, b"\x60" + obj + bytes(4))
        if idx == 0x6040 and value in (6, 7) and key in ("enable", "peer-enable", "cancel"):
            stationary(node, full=False, status=0x8033 if value == 7 else 0x8031, monitor=1)
            upload(0x6064, 0, 4, node)
            upload(0x606c, 0, 4, node)
            if key == "cancel" and value == 7:
                upload(0x1001, 0, 1)
                upload(0x603f, 0)
                upload(0x2500, 1)
        if idx == 0x2201:
            for _ in range(2):
                upload(0x2200, 0)
                upload(0x2201, value)
        if idx in (0x2203, 0x6060):
            upload(0x6061 if idx == 0x6060 else idx, value, width, node)
        if idx == 0x2300:
            upload(idx, 0, node=node)
        if idx == 0x2400:
            if value:
                di_sample(value, 3)
            di_sample(value, 1)
    if key in ("change-id", "return-id", "shutdown-map"):
        for k in (-1, -3, -2, -4, -5):
            node, idx, sub, width, value = writes[k]
            upload(idx, value, width, node, sub)
    if key.startswith("E1,"):
        for (i, sub, width), value in zip(communication_fields(), f["communication"][0]):
            if (i == 0x1800 and sub in (1, 2, 3, 5)) or i == 0x1a00:
                upload(i, int(key.split(",")[1]) if sub == 5 else value, width, 1, sub)
    if key == "parameters":
        upload(0x6081, 30, 4)
        upload(0x6083, settings["up_ms"], 4)
        upload(0x6084, 200, 4)
    if key == "clear-alarm":
        stationary(1, full=False)
        upload(0x1001, 0, 1)
        upload(0x603f, 0)
    if key in ("enable", "peer-enable", "cancel", "absolute", "relative", "replace", "ramp",
               "velocity", "halt", "quick", "idle", "halt-release", "motor-release", "fast", "counter-zero"):
        for node in ((1, 2) if key == "fast" else (2,) if key == "peer-enable" else (1,)):
            enabled = key in ("enable", "peer-enable", "halt")
            for idx, value, width in ((0x6041, 0x8037 if enabled else 0x8050, 2), (0x2100, 1 if enabled else 17, 2),
                                      (0x6061, settings["mode"], 1), (0x606c, 0, 4),
                                      (0x6064, {"absolute": 100, "relative": 0xffffff9c, "replace": 120}.get(key, 0), 4)):
                upload(idx, value, width, node)
    return frames


class Fake:
    kind = FAKE
    expires = 2**40

    def __init__(self, plan, run):
        self.f, self.run = plan["fixture"], run
        self.sent = []
        self.holds = 0

    def execute(self, action, number, directory):
        tool, key = action.split(":")
        if tool == "hold":
            return dict(manual=key)
        if tool == "console":
            commands_sent = commands(key, self.f, number, self.position)
        elif tool == "installed":
            commands_sent = [command for _, command in consumer_requests(self.f, key)]
        elif tool == "pdo":
            commands_sent = ["x"] + [s["send"] for s in pdo_steps(key, self.f)]
        elif tool == "pair":
            commands_sent = [arm_pair(self.f, number), "paired-position fast"]
        elif tool == "s2" and key != "start":
            if key in ("di1", "di2", "di0"):
                fields = [1, number, 1, int(key[-1]), 2, 1, *self.f["baseline"]["io"]]
                command = "input-trial"
            else:
                _, args, fields = route(key, self.f, number, self.run, directory)
                command = args.command
            commands_sent = [s2_bench.encode(command, fields).decode().strip()]
        else:
            require(action == "s2:start", "unexpected rehearsal action")
            commands_sent = ["c", "o", "host 0"]
        self.sent.append(action)
        result = dict(simulated=True, commands=commands_sent)
        if key == "cancel":
            result.update(cancelled=dict(enableUncertain=True))
        if key == "fast":
            result.update(axes={axis: dict(move=dict(uncertain=True)) for axis in ("1", "2")})
        return result

    def hold(self, request, step, directory):
        self.holds += 1
        key = step["action"].split(":")[1]
        before = request["phase"] == "before"
        f = self.f
        state = [dict(label=d["label"], firmware=d["firmware"], identity=d["identity"], status=0x8050,
                      monitor=17, velocity=0, stationary=True, pending=False, fault=0, mode=1, position=0)
                 for d in f["drives"]]
        a = state[0]
        a["mode"] = step[request["phase"]]["mode"]
        if (before and key in ("absolute", "relative", "replace", "ramp", "idle", "motor-release",
                               "halt-release")) or (not before and key in ("enable", "halt")):
            a.update(status=0x8037, monitor=1)
        if key == "enabled-idle":
            a.update(mode=3, status=0x8037, monitor=1)
        if key == "peer-enable" or key == "fast" and before:
            a.update(status=0x8037, monitor=1)
            if not before or key == "fast":
                state[1].update(status=0x8037, monitor=1)
        if key == "incident" or before and key == "clear-alarm":
            a.update(fault=f["natural_fault"], status=0xc018, monitor=25)
        if before and key == "counter-zero":
            a["position"] = 100
        if not before and key in ("relative", "absolute", "replace"):
            a["position"] = {"relative": -100, "replace": 120}.get(key, 100)
        if not before and key == "shutdown10":
            a["status"] = 0x8031
        row = dict(request=request, operator=f["operator"], instruments=f["instruments"], fixture=f["fixture_id"],
                   elf=f[request["board"]]["elf"], approved=True, present=True, ready=True, exclusive=True,
                   binary=f[request["board"]]["binary"], safe_to_continue=True,
                   cutoff_ready=True, protected=True, stop_proved=True, isolated=True, power_available=True,
                   reference_current=True, limits_clear=True, no_pending_target=True,
                   installation=f[request["board"]]["install_record"], wiring=f["wiring"], cutoff_plan=f["cutoff_plan"],
                   preop=True, operational=True, buffer_empty=True, no_collision=True,
                   sync_exclusive=True, open=True, backup_sha256=f["backup_sha256"], return_verified=True,
                   travel_um=f["travel_um"], travel_ms=f["travel_ms"], state=state,
                   settings=step[request["phase"]], time_ms=time.time_ns() // 1000000)
        if key == "incident" and not before:
            row.update(natural=True, position_deviation_confirmed=True, fault_review="simulated-incident")
        if key == "clear-alarm" and before:
            row.update(reset_permitted=True, clear_method=f["clear_method"], fault_review="simulated-incident")
        if not before:
            frames = tap(key, f, effects(step["action"], f), step["after"])
            row.update(restored=True, count=len(frames), complete=True, dropped=0, frames=frames,
                       observed={k: bounds[0] for k, bounds in step["ranges"].items()})
        return deepcopy(row)
