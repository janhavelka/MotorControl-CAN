# SPDX-License-Identifier: MIT
"""Replay the independent, loss-accounted classical CAN tap and physical witnesses."""
import re
from collections import Counter, defaultdict

from hil_plan import require, encoded
from s2_evidence import INVENTORIES, sdo_mux, sdo_reply
from sync_watch import TPDO_IDS, TPDO_DLC


SNAPSHOTS = {"readiness-actions": "trial_actions", "readiness-io": "trial_io",
             "readiness-tuning": "trial_tuning", "limits-snapshot": "trial_limits-snapshot",
             "peer-snapshot": "trial_limits-snapshot"}


def communication_fields():
    yield from ((0x1005, 0, 4), (0x1014, 0, 4), (0x1017, 0, 2), (0x1200, 0, 1),
                (0x1200, 1, 4), (0x1200, 2, 4), (0x2203, 0, 2))
    for base in (0x1800, 0x1a00, 0x1400, 0x1600):
        sizes = (1, 4, 4, 4, 4) if base in (0x1600, 0x1a00) else (1, 4, 1, 2, 1, 2)
        for offset in range(4):
            for sub, width in enumerate(sizes):
                yield base + offset, sub, width


# Only the frozen service groups may appear on this owner's tap. The
# snapshot and route checks below further constrain counts and values.
UPLOADS = {(i, sub) for name in ("identity", *set(SNAPSHOTS.values()))
           for i, sub, _ in INVENTORIES[name][0]}
UPLOADS.update((i, sub) for i, sub, _ in communication_fields())
UPLOADS.update((0x1003, sub) for sub in range(5))
UPLOADS.update(((0x2200, 0), (0x2201, 0), (0x2300, 0), (0x2500, 0), (0x2501, 0)))


def identity(reads, f, node):
    expected = f["drives"][int(node == 2)]["identity"]
    keys = [(0x1000, 0), (0x1009, 0), (0x100a, 0), (0x1018, 1), (0x1018, 2),
            (0x1018, 3), (0x2000, 0), (0x2001, 0)]
    for (index, sub), value in zip(keys, expected, strict=True):
        entries = reads[node, index, sub]
        widths = (1, 2) if index in (0x1009, 0x100a) else (2,) if index in (0x2000, 0x2001) else (4,)
        require(entries and all(w in widths and v == value for w, v in entries), "wire identity differs")
    counts = reads[node, 0x1018, 0]
    require(counts and counts[0][0] == 1 and len(set(counts)) == 1, "identity count missing or changed")


def integer(value, low=0, high=2**63 - 1):
    return type(value) is int and low <= value <= high


def label(value):
    return (type(value) is str and value == value.strip() and value.isprintable()
            and 0 < len(value) <= 256 and value.casefold() not in ("unknown", "none"))


IDENTITY = {(i, sub) for i, sub, _ in INVENTORIES["identity"][0]}
STATUS = {(0x6041, 0), (0x6061, 0)}
MONITORS = {(0x2100, 0), (0x2101, 0), (0x2102, 0)}
STATE = {(i, sub) for i, sub, _ in INVENTORIES["trial_actions"][0][:9]}
PARAMETERS = {(i, 0) for i in (0x6081, 0x6083, 0x6084)}
SCALE = {(0x2200, 0), (0x2201, 0)}
TIMER = {(0x1800, s) for s in (1, 2, 3, 5)} | {(0x1a00, s) for s in range(5)}
LIVE_IDS = [(base + n, 1) for base in (0x1400, 0x1800) for n in range(4)]
RPDO_CHECK = [(0x1403, 1), (0x1403, 2), (0x1403, 5), (0x1603, 0), (0x1603, 1)]


def check_sequence(action, frames):
    """Verify the acquisition window as well as each value. wire() already paired each reply."""
    tool, key = action.split(":")
    requests = [bytes.fromhex(raw) for _, _, addr, raw in frames if 0x600 < addr < 0x680]
    sequence = [tuple(sdo_mux(data)) if data[0] == 0x40 else None for data in requests]
    uploads = [field for field in sequence if field is not None]
    if tool == "s2" and key not in SNAPSHOTS:
        # A reviewed object in one route is not permission to sample it in another.
        allowed = set()
        if key in ("enable", "peer-enable", "cancel", "mode1", "mode3", "motor-release", "halt-release",
                   "save", "save-return", "quick", "halt", "velocity", "di0", "di1", "di2"):
            allowed.update(IDENTITY)
        if key not in ("start", "counter-zero", "save", "save-return", "first", "original"):
            allowed.update(STATE)
        elif key != "start":
            allowed.update(STATUS | MONITORS)
            if key == "counter-zero":
                allowed.update(((0x6064, 0), (0x606c, 0)))
        if key in ("first", "original", "absolute", "relative", "replace", "ramp", "quick", "halt", "velocity"):
            allowed.update(SCALE)
        if key in ("mode1", "save", "save-return", "absolute", "relative", "replace", "ramp"):
            allowed.update(PARAMETERS)
        if key == "mode1":
            allowed.add((0x1017, 0))
        if key in ("di0", "di1", "di2"):
            allowed.update((0x2400, s) for s in range(9))
            allowed.add((0x60fd, 0))
        # wire() separately gates these reads by route, subindex and count.
        require(all(pair in allowed or pair[0] in (0x607a, 0x60ff, 0x2500, 0x2501, 0x2300, 0x1003)
                    for pair in uploads), "unapproved acquisition on S2 route")
    if tool == "pair":
        require(set(uploads) <= IDENTITY | STATE | SCALE | PARAMETERS, "unexpected paired acquisition")
    if key in ("change-id", "return-id", "shutdown-map"):
        # TX acquires two complete stationary cycles before the eight live COB-IDs.
        first = sequence.index(None)
        require(Counter(sequence[:first-8]) == Counter(list(STATE) * 2) and
                sequence[first-8:first] == LIVE_IDS and sequence[-5:] == RPDO_CHECK and
                not any(sequence[first:-5]), "missing live route, misplaced write or stale RPDO readback")
    elif key.startswith("E1,"):
        require(len(sequence) == 19 and set(sequence[:9]) == set(sequence[10:]) == TIMER
                and sequence[9] is None, "timer reads must bracket the one edit")
    elif key in ("set", "restore"):
        prior = Counter(STATUS | MONITORS)
        if key == "set":
            prior.update(list(STATE) * 2)
        require(Counter(sequence[:-3]) == prior and sequence[-3:] == [(0x2203, 0), None, (0x2203, 0)],
                "missing released-state acquisition or unbracketed node edit")
    elif tool == "console":
        expected = {
            "parameters": PARAMETERS, "scale": SCALE, "before": {(0x2203, 0)},
            "identify": IDENTITY | STATUS, "original": IDENTITY | STATUS,
            "requested": IDENTITY | {(0x2203, 0)}, "125000": IDENTITY, "250000": IDENTITY,
            "rateBack": IDENTITY, "shutdown10": STATUS,
        }
        counts = Counter(expected.get(key, ()))
        if key == "requested":
            counts.update(list(STATE) * 2)
            require(sequence[-1:] == [(0x2203, 0)], "confirmation before identification")
        require(Counter(uploads) == counts, "unexpected or missing console acquisition")
    elif key in ("enable", "peer-enable", "cancel"):
        require(Counter(sequence[:sequence.index(None)]) == Counter(IDENTITY | STATE | {(0x607a, 0), (0x60ff, 0)}),
                "missing or late enable prerequisites")
        if key == "cancel":
            second = sequence.index(None, sequence.index(None) + 1)
            last = len(sequence) - 1 - sequence[::-1].index(None)
            require(STATE | {(0x2500, 0)} <= set(sequence[second+1:last]), "incomplete word seven cycle")
    elif key in ("absolute", "relative", "replace", "ramp"):
        trigger = next(i for i, tx in enumerate(requests) if tx[0] == 0x2b and tx[1:3] == b"\x40\x60")
        require({(0x6064, 0), (0x606c, 0)} <= set(sequence[trigger+1:]), "no feedback after position trigger")
    elif key in ("first", "original"):
        require(sequence.count((0x2201, 0)) == 3 and sequence.index((0x2201, 0)) < sequence.index(None)
                and sequence[sequence.index(None)+1:].count((0x2201, 0)) == 2, "subdivision acquisition order")
    elif key == "clear-alarm":
        require(sequence[:3] == [(0x1001, 0), (0x603f, 0), (0x1003, 0)] and
                sequence[-2:] == [(0x1001, 0), (0x603f, 0)] and
                not any(field and field[0] == 0x1003 for field in sequence[sequence.index(None):]),
                "alarm incident or final errors out of order")


def wire(record, f, key):
    """Only decode expedited, ordered service pairs on the two frozen routes."""
    frames = record["frames"]
    require(type(frames) is list and len(frames) <= 8192 and integer(record["count"]) and
            record["count"] == len(frames) and record["complete"] is True and
            integer(record["dropped"], 0, 0), "capture truncated or lost")
    pending, reads, writes = {}, defaultdict(list), []
    times = defaultdict(list)
    last = -1
    for sequence, row in enumerate(frames):
        n, us, can_id, raw = row
        require(integer(n) and sequence == n and integer(us, last + 1, f["action_ms"] * 1000)
                and integer(can_id, 0, 2047) and re.fullmatch(r"(?:[\da-fA-F]{2}){0,8}", raw),
                "tap sequence, timestamp, format or payload")
        data = bytes.fromhex(raw)
        last = us
        times[can_id].append(us)
        if can_id in (0x701, 0x702, 0x700 + f["spare"]):
            require(len(data) == 1 and (data[0] in (4, 5, 127) or
                    (data[0] == 0 and key in ("cold", "reconnect", "dip125", "dip250", "dipBack"))),
                    "unexpected boot or heartbeat")
            continue
        if can_id == 0:
            require((key, raw.upper()) in (("operational", "0101"), ("preop", "8001")) and len(times[0]) == 1,
                    "unapproved NMT")
            continue
        if can_id in (0x80, 0x501):
            require(key == "shutdown10" and ((can_id == 0x80 and not data and not times[0x501])
                    or (can_id == 0x501 and data == b"\x06\0" and len(times[0x80]) == 10)),
                    "forbidden SYNC or RPDO")
            continue
        if can_id == f["new_id"]:
            require(key == "receiver" and data == b"\x06\0" and len(times[can_id]) == 1,
                    "unapproved changed-ID RPDO")
            continue
        if can_id in TPDO_IDS:
            require(len(data) == TPDO_DLC, "unexpected TPDO layout")
            continue
        if can_id in (0x81, 0x82):
            require(key == "incident" and can_id == 0x81 and len(data) == 8 and any(data[:2]),
                    "alarm during trial")
            reads["emcy"].append(int.from_bytes(data[:2], "little"))
            continue
        request = can_id > 0x600
        node = can_id - (0x600 if request else 0x580)
        require(node in (1, 2, f["spare"]) and len(data) == 8, "foreign or short frame")
        index, sub = sdo_mux(data)
        if request:
            require(node not in pending and data[0] in (0x40, 0x2f, 0x2b, 0x23), "duplicate or invalid request")
            if data[0] == 0x40:
                require((index, sub) in UPLOADS and
                        (index not in (0x2500, 0x2501) or
                         (key in ("halt-release", "motor-release") or key == "cancel" and index == 0x2500) and
                         not reads[node, index, sub]) and
                        (index != 0x1003 or key == "clear-alarm" and sub <= 4 and not reads[node, index, sub]) and
                        (index not in (0x607a, 0x60ff) or sub == 0 and not reads[node, index, sub] and
                         (key in ("enable", "peer-enable", "cancel", "mode1", "readiness-actions") or
                          index == 0x607a and key in ("absolute", "relative", "replace", "ramp"))),
                        "unapproved diagnostic or target read")
                require(not any(data[4:]) and (index != 0x2300 or
                        key in ("save", "save-return") and node == (1 if key == "save" else f["spare"]) and sub == 0 and
                        len(reads[node, index, sub]) == len(writes) < 2), "invalid or prohibited upload")
            pending[node] = data
            continue
        tx = pending.pop(node, None)
        require(tx and tx[1:4] == data[1:4], "orphan or crossed reply")
        kind, width = sdo_reply(data)
        if tx[0] == 0x40:
            require(kind == "upload" and data[0] in (0x4f, 0x4b, 0x43), "failed or unsized read")
            reads[node, index, sub].append((width, int.from_bytes(data[4:4 + width], "little")))
        else:
            require(kind == "download_ack" and not any(data[4:]), "download not acknowledged")
            if index == 0x2300:
                require(key in ("save", "save-return") and len(reads[node, index, sub]) == 1, "missing pre-save read")
            size = {0x2f: 1, 0x2b: 2, 0x23: 4}[tx[0]]
            require(not any(tx[4 + size:]), "nonzero download padding")
            writes.append([node, index, sub, size, int.from_bytes(tx[4:4 + size], "little")])
    require(not pending, "unconfirmed transfer, possible effects")
    return reads, writes, times


def check_state(state, f, *, released=True, fault=False, pair=False):
    require(type(state) is list and len(state) == 2, "both axes required")
    for slot, (row, drive) in enumerate(zip(state, f["drives"])):
        require(row["label"] == drive["label"] and encoded(row["identity"]) == encoded(drive["identity"]) and
                row["firmware"] == drive["firmware"] and row["mode"] in (1, 3) and
                integer(row["mode"]) and integer(row["status"], 0, 65535) and integer(row["monitor"], 0, 65535)
                and integer(row["position"], -2**31, 2**31 - 1) and integer(row["velocity"], 0, 0)
                and row["stationary"] is True and row["pending"] is False, "wrong drive or unsafe state")
        alarm = fault and slot == 0
        require(integer(row["fault"], 1 if alarm else 0, 65535 if alarm else 0) and
                bool(row["monitor"] & 8 or row["status"] & 0x88) == alarm and not row["monitor"] & 4,
                "fault or running")
        require(not slot or row["mode"] == drive["mode"], "peer mode changed")
        if released or slot and not pair:
            require(row["monitor"] & 16 and not row["status"] & 6, "release unconfirmed")
        else:
            require(not row["monitor"] & 16 and row["status"] & 7 == 7, "enabled idle required")


def stop_samples(frames, node):
    """Return only uploads requested after the last stop handoff on this route."""
    sampled = None
    for _, _, address, raw in frames:
        if address != 0x600 + node:
            continue
        data = bytes.fromhex(raw)
        if data in (b"\x2b\x40\x60\0\x0b\0\0\0", b"\x2b\x40\x60\0\x0f\x01\0\0"):
            sampled = set()
        elif sampled is not None and data[0] == 0x40:
            sampled.add(tuple(sdo_mux(data)))
    require(sampled and {(0x2100, 0), (0x6041, 0), (0x6061, 0)} <= sampled,
            "missing post-stop monitor, status or mode")
    require(((0x6064, 0) in sampled) == ((0x606c, 0) in sampled), "partial post-stop feedback")
    return sampled


def check_readings(proc, action, step, f, record, before):
    key = action.split(":")[1]
    values = record["observed"]
    require(set(values) == set(step["ranges"]), "missing or extra physical observation")
    for name, value in values.items():
        low, high = step["ranges"][name]
        require(integer(value, low, high), "outside reviewed acceptance for " + name)
    reads, writes, times = wire(record, f, key)
    require(encoded(writes) == encoded(step["writes"]), "unexpected, missing or repeated download")
    check_sequence(action, record["frames"])
    # A reply on a different SDO channel cannot identify this operation.
    routes = ({1, 2} if key in ("both", "fast") else {2} if key in ("peer", "peer-snapshot", "peer-enable", "K2")
              else {f["spare"]} if key in ("requested", "restore", "save-return") else {1})
    require(all(k[0] in routes for k in reads if isinstance(k, tuple)), "wrong read binding")
    after = record["state"]
    primary = after[0]
    check_state(after, f, released=key not in ("enable", "halt", "enabled-idle", "peer-enable"), pair=key == "peer-enable",
                fault=key == "incident")
    require(encoded(step["after"]) == encoded(record["settings"]), "readback or restoration mismatch")
    if action.startswith("hold:"):
        require(not writes and not any(isinstance(k, tuple) for k in reads), "manual hold received SDO work")
    elif key == "start":
        require(not reads, "unexpected startup request")
    elif key in ("operational", "preop"):
        expected = "05" if key == "operational" else "7f"
        heartbeats = [raw.lower() for _, us, addr, raw in record["frames"] if addr == 0x701 and
                      times[0] and us > times[0][0]]
        require(not reads and len(times[0]) == 1 and heartbeats and heartbeats[-1] == expected,
                "missing NMT or fresh matching heartbeat")
    elif key == "receiver":
        require(not reads and len(times[f["new_id"]]) == 1 and values["receiver_us"] > 0 and
                values["receiver_expired"] == 1, "no independent receiver observation")
    else:
        require(any(isinstance(k, tuple) for k in reads) or writes, "missing independent wire record")
    if key in SNAPSHOTS:
        node = 2 if key == "peer-snapshot" else 1
        # Both specimens answered 60FE:00 in two bytes despite the EDS U8.
        expected = Counter((i, sub, 2 if (i, sub) == (0x60fe, 0) else width)
                           for i, sub, width in INVENTORIES[SNAPSHOTS[key]][0])
        actual = Counter((i, sub, size) for (n, i, sub), entries in reads.items() if n == node
                         for size, _ in entries)
        require(actual == expected, "snapshot inventory differs")
        if key in ("limits-snapshot", "peer-snapshot"):
            identity(reads, f, node)
        if key in ("limits-snapshot", "peer-snapshot", "readiness-io"):
            expected_io = f["peer_io"] if node == 2 else f["baseline"]["io"]
            require([reads[node, 0x2400, s][0][1] for s in range(9)] == expected_io, "DI baseline differs")
        if key == "readiness-actions":
            require(reads[1, 0x1017, 0] == [(2, f["baseline"]["heartbeat_ms"])], "heartbeat setting differs")
    for (node, i, sub), entries in ((k, v) for k, v in reads.items() if isinstance(k, tuple)):
        if i in (0x1001, 0x603f) and key != "clear-alarm":
            require(not sub and all(w == (1 if i == 0x1001 else 2) and v == 0 for w, v in entries),
                    "tap contains a drive error")
    if key in ("K1", "K2"):
        node = int(key[1])
        values_on_wire = []
        for index, sub, size in communication_fields():
            observed = reads[node, index, sub]
            require(len(observed) == 1 and observed[0][0] == size, "communication group short or repeated")
            values_on_wire.append(observed[0][1])
        require(len(reads) == 95 and values_on_wire == f["communication"][node - 1], "stored PDO or network baseline differs")
    if key.startswith("E1,"):
        new = int(key.split(",")[1])
        require(len(reads) == 9, "timer inventory incomplete")
        for (i, s, w), v in zip(communication_fields(), f["communication"][0]):
            if (i == 0x1800 and s in (1, 2, 3, 5)) or i == 0x1a00:
                expected = (100 - new, new) if (i, s) == (0x1800, 5) else (v, v)
                require(reads[1, i, s] == [(w, value) for value in expected], "timer before or after differs")
    if key in ("change-id", "return-id", "shutdown-map"):
        old = f["new_id"] if key == "return-id" else f["old_id"]
        for (i, s, _), v in zip(communication_fields(), f["communication"][0]):
            if s == 1 and (0x1400 <= i <= 0x1403 or 0x1800 <= i <= 0x1803):
                require(reads[1, i, s][:1] == [(4, old if i == 0x1403 else v)], "live prior COB-ID differs")
        for _, idx, sub, width, value in writes[-5:]:
            require(reads[1, idx, sub][-1:] == [(width, value)], "RPDO verification missing")
    if key in ("parameters", "readiness-actions", "save", "save-return"):
        node = step["before"]["route"]
        for idx, value in ((0x6081, f["rpm"]), (0x6083, step["after"]["up_ms"]), (0x6084, f["down_ms"])):
            require(reads[node, idx, 0] == [(4, value)], "ramp readback differs")
    if key == "scale":
        require(reads[1, 0x2201, 0] == [(2, step["after"]["scale"])], "cold subdivision differs")
    if key in ("save", "save-return"):
        # BenchRoute's two scoped acquisitions bracket the one save. The
        # raw values are retained without assigning a completion meaning.
        identity(reads, f, node)
        require([width for width, _ in reads[node, 0x2300, 0]] == [2, 2],
                "missing save evidence")
    if key in ("set", "before", "requested", "restore"):
        node = f["spare"] if key in ("requested", "restore") else 1
        if key in ("set", "restore"):
            require(reads[node, 0x2203, 0][:1] == [(2, step["before"]["stored"])], "node baseline differs")
        require(reads[node, 0x2203, 0][-1:] == [(2, step["after"]["stored"])], "node setting differs")
    if key in ("mode1", "mode3", "quick", "halt", "velocity"):
        identity(reads, f, 1)
    if key in ("mode1", "mode3"):
        expected = int(key[-1])
        require(primary["mode"] == expected and reads[1, 0x6061, 0][-1:] == [(1, expected)], "display differs")
    require(primary["mode"] == record["settings"]["mode"], "unexpected drive mode")
    if key in ("readiness-actions", "limits-snapshot", "peer-snapshot", "readiness-io", "readiness-tuning",
               "enable", "peer-enable", "cancel", "absolute", "relative", "velocity", "halt", "quick",
               "halt-release", "motor-release", "replace", "ramp", "counter-zero", "fast"):
        for node in routes:
            axis = after[node - 1]
            stopped = key in ("absolute", "relative", "velocity", "halt", "quick", "replace", "ramp", "fast")
            sampled = stop_samples(record["frames"], node) if stopped else set()
            for idx, width, field in ((0x6041, 2, "status"), (0x2100, 2, "monitor"), (0x6061, 1, "mode"),
                                      (0x6064, 4, "position"), (0x606c, 4, "velocity")):
                # The mode 1 stop can finish on the monitor and status blocks
                # alone. Keep the last moving sample as trajectory evidence.
                # Endpoint trials still need the drive's actual endpoint.
                if key in ("halt", "replace", "ramp", "fast") and (idx, 0) not in sampled:
                    continue
                if key in ("velocity", "quick"):
                    require((idx, 0) in sampled, "missing post-stop velocity observation")
                require(reads[node, idx, 0][-1:] == [(width, axis[field] & 0xffffffff)],
                        "final " + field + " differs from the tap")
    if key in ("enable", "peer-enable", "cancel"):
        node = 2 if key == "peer-enable" else 1
        identity(reads, f, node)
        require(all(len(reads[node, idx, 0]) == 1 for idx in (0x607a, 0x60ff)), "target read missing or repeated")
        require(reads[node, 0x607a, 0][0] == (4, f["target"] & 0xffffffff) and
                reads[node, 0x60ff, 0][0] == (4, f["speed_target"] & 0xffffffff), "target mismatch")
        if key == "cancel":
            require(all(reads[1, i, 0][-2:-1] == [(w, value)] for i, w, value in (
                        (0x6041, 2, 0x8033), (0x2100, 2, 1), (0x6061, 1, 1), (0x606c, 4, 0))) and
                    [width for width, _ in reads[1, 0x2500, 0]] == [2],
                    "missing word seven evidence")
    if key in ("motor-release", "halt-release"):
        identity(reads, f, 1)
        require(all([width for width, _ in reads[1, idx, 0]] == [2] for idx in (0x2500, 0x2501)),
                "release lacks the prior control group")
    if key in ("absolute", "relative", "velocity", "halt", "quick", "replace", "ramp"):
        require(reads[1, 0x2201, 0] == [(2, step["before"]["scale"])], "motion scale changed")
        require(values["direction"] in (-1, 1) and 0 < abs(values["travel_um"]) <= f["travel_um"] and
                (values["travel_um"] > 0) == (values["direction"] == 1) and
                0 < values["stopped_us"] <= f["travel_ms"] * 1000, "travel or stop limit")
        if key in ("absolute", "relative"):
            expected = f["end"] if key == "absolute" else f["start"] + f["delta"]
            # Use the independently reviewed shaft relation. The subdivision
            # word alone gives no physical calibration. Keep the ratio exact.
            displacement = expected - f["start"]
            error = values["shaft_mdeg"] * f["pulses_per_turn"] - displacement * 360000
            require(primary["position"] == expected == values["endpoint"] and
                    values["scale"] == step["before"]["scale"] and
                    displacement * values["direction"] > 0 and values["shaft_mdeg"] * values["direction"] > 0 and
                    abs(error) <= f["angle_error_mdeg"] * f["pulses_per_turn"], "endpoint or direction")
        if key in ("halt", "quick", "velocity"):
            require(values["direction"] == 1 and values["speed_mrpm"] > 0 and
                    abs(values["speed_mrpm"] - f["rpm"] * 1000) <= f["error_mrpm"],
                    "speed outside calibrated error")
        if key in ("ramp", "replace"):
            require(0 < values["after_us"] < values["stopped_us"] and
                    values["initial_mrpm"] != values["changed_mrpm"] and
                    (values["ramp_ms"] == f["change_ms"] if key == "ramp" else
                     values["replacement"] == f["replacement"] and values["endpoint"] == primary["position"]), "no matching measured trajectory change")
    if key == "cadence":
        ticks = times[0x701]
        require(len(ticks) >= 3 and values["heartbeat_us"] == ticks[-1] - ticks[-2]
                and all(abs(b - a - 1000000) <= f["jitter_us"]
                                        for a, b in zip(ticks, ticks[1:])), "heartbeat cadence")
    if key == "timer":
        ticks = times[0x181]
        expected = primary["status"].to_bytes(2, "little") + bytes([primary["mode"]]) + \
            primary["position"].to_bytes(4, "little", signed=True)
        require(len(ticks) >= 3 and all(bytes.fromhex(raw) == expected
                for _, _, addr, raw in record["frames"] if addr == 0x181) and
                values["tpdo_interval_us"] == ticks[-1] - ticks[-2] and
                all(abs(b - a - 100000) <= f["jitter_us"] for a, b in zip(ticks, ticks[1:])),
                "TPDO event interval not observed")
    if key == "shutdown10":
        pulses = times[0x80]
        require(len(pulses) == 10 and len(times[0x501]) == 1 and
                values["sync_gaps_us"] == max(b - a for a, b in zip(pulses, pulses[1:])) and
                primary["status"] == 0x8031 and primary["monitor"] == 0x11 and
                primary["position"] == before[0]["position"] and
                any(us > times[0x501][0] and addr == 0x181 and bytes.fromhex(raw) ==
                    b"\x31\x80\x01" + primary["position"].to_bytes(4, "little", signed=True)
                    for _, us, addr, raw in record["frames"]) and
                reads[1, 0x6041, 0] == [(2, primary["status"])] and reads[1, 0x6061, 0] == [(1, 1)] and
                values["disarmed"] == 1 and times[0x601] and times[0x501][0] < times[0x601][0] and
                all(abs(b - a - 10000) <= f["jitter_us"] for a, b in zip(pulses, pulses[1:])),
                "independent cycle incomplete")
    if key in ("first", "original") and action.startswith("s2:"):
        require(reads[1, 0x2201, 0] == [(2, step["before"]["scale"])] + [(2, f["scales"][key])] * 2,
                "scale baseline or readback differs")
    if key in ("di1", "di2", "di0"):
        identity(reads, f, 1)
        for s, value in enumerate(f["baseline"]["io"]):
            candidate = 1 << int(key[-1]) if s == 1 else value
            require(reads[1, 0x2400, s] == [(2, v) for v in (value, candidate, candidate, value)],
                    "O2 assignment, polarity or restoration differs")
        for idx in (0x2101, 0x60fd, 0x2100, 0x6041, 0x603f):
            require(len(reads[1, idx, 0]) >= 5, "incomplete O2 state samples")
        require(primary["position"] == before[0]["position"], "O2 displacement")
        require(all(size == 4 for size, _ in reads[1, 0x60fd, 0]) and
                reads[1, 0x2101, 0][2] == (2, values["effective"]) and
                reads[1, 0x60fd, 0][2] == (4, values["raw"]), "O2 raw fields differ")
    if key == "incident":
        # EN86 and ZH86 p.20 distinguish five flashes in five seconds from
        # restart-only classes. Neither LED nor FF05 identifies this incident alone.
        require(values["led"] == 5 and label(record.get("fault_review")) and
                record.get("natural") is True and record.get("position_deviation_confirmed") is True and
                primary["position"] == before[0]["position"], "unidentified or changed incident")
        require(reads["emcy"] == [values["emcy"]] and
                values["emcy"] == primary["fault"] == values["fault_before"] == f["natural_fault"],
                "unknown fault")
    if key == "clear-alarm":
        require(values["fault_after"] == primary["fault"] == 0 and
                primary["position"] == before[0]["position"] and
                all(len(reads[1, idx, 0]) >= 2 and
                    reads[1, idx, 0][0] == (width, before[0][field]) and
                    reads[1, idx, 0][-1] == (width, primary[field]) for idx, width, field in (
                        (0x6041, 2, "status"), (0x2100, 2, "monitor"), (0x6061, 1, "mode"))),
                "fault state or stationary witness differs")
        count = reads[1, 0x1003, 0]
        require(len(count) == 1 and count[0][0] == 1 and count[0][1] <= 4 and
                [s for node, idx, s in reads if idx == 0x1003] == list(range(count[0][1] + 1)) and
                reads[1, 0x603f, 0] == [(2, f["natural_fault"]), (2, 0)] and
                all(len(reads[1, 0x1003, s]) == 1 and reads[1, 0x1003, s][0][0] == 4
                    for s in range(1, count[0][1] + 1)) and
                len(reads[1, 0x1001, 0]) == 2 and reads[1, 0x1001, 0][0][0] == 1 and
                reads[1, 0x1001, 0][-1] == (1, 0),
                "fault history or final errors")
    if key == "counter-zero":
        require(before[0]["position"] == values["coordinate_before"] != 0 and primary["position"] == 0
                and reads[1, 0x6064, 0][:1] == [(4, before[0]["position"] & 0xffffffff)]
                and values["reference_retired"] == 1, "counter change not observed")
    if key == "fast":
        for node in routes:
            identity(reads, f, node)
            require(reads[node, 0x2201, 0] == [(2, step["before"]["scale"])], "paired scale differs")
        stops = {address: us for _, us, address, raw in record["frames"] if address in (0x601, 0x602)
                 and raw.lower() == "2b4060000b000000"}
        require(len(stops) == 2 and abs(stops[0x601] - stops[0x602]) == values["wire_skew_us"] and
                all(0 < values[k] <= f["travel_ms"] * 1000 for k in ("stop_one_us", "stop_two_us")) and
                all(0 < abs(values[k]) <= f["travel_um"] for k in ("shaft_one_um", "shaft_two_um")),
                "missing paired observation or inconsistent stop skew")
    if key in ("interrupt", "peer"):
        require(times[0x702] and not times[0x701] and values["peer_frames"] == len(times[0x702]),
                "peer loss or interrupted axis still present")
    if key in ("quick", "halt"):
        require(0 <= values["brake_um"] <= f["travel_um"], "stop distance outside travel limit")
    if key in ("both", "peer"):
        # LichuanAxisProfile::READ_MODE uses the two fields of StateBlock::STATUS.
        require(len(reads) == 2 * len(routes), "unexpected installed read")
        for node in routes:
            require(reads[node, 0x6041, 0] == [(2, after[node - 1]["status"])] and
                    reads[node, 0x6061, 0] == [(1, after[node - 1]["mode"])], "installed binding not observed")
    if key in ("cold", "dip125", "dip250", "dipBack"):
        boot = 0x700 + (f["spare"] if step["after"]["stored"] == f["spare"] else 1)
        require([addr for _, _, addr, raw in record["frames"] if addr > 0x700 and raw == "00"] == [boot]
                and values["reference_retired"] == values["power_cycle"] == 1, "cold evidence missing")
    if key in ("identify", "requested", "125000", "250000", "rateBack") or action == "console:original":
        identity(reads, f, f["spare"] if key == "requested" else 1)
        if key in ("identify", "original"):
            require(reads[1, 0x6041, 0] == [(2, primary["status"])] and
                    reads[1, 0x6061, 0] == [(1, primary["mode"])], "restored route status differs")
    return dict(count=record["count"], writes=writes, values=values)
