#!/usr/bin/env python3
"""Measure the S2 application UART using two dumps of one retained long route record.

Open the shared bench console and retain a completed record first. This tool sends
cached drv and STATS queries, pings and addressed dump requests. It leaves the record
held and writes the exact wire capture and its verdict to a new directory.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import time

from console_baud import add_baud
import s2_bench_console as bench
from s2_evidence import parse_bytes


MIN_DUMP_BYTES = 4096
COUNTERS = ("inputDropped", "outputRejected", "consoleDropped")
BEFORE, AFTER = 750001, 750002


def assess(data, baud, node, trial):
    """Compare complete addressed wire records and both sides of the counter window."""
    errors, dumps, pongs, stats, order = [], [], [], [], []
    bench_discards = []
    current = None
    for row in data.splitlines(keepends=True):
        # A read that delivered the final STATS can contain a prefix of its following
        # asynchronous timing diagnostics. The measured interval ends at that STATS.
        if len(bench_discards) == 2:
            break
        line = row.decode("ascii").rstrip("\r\n")
        if not row.endswith(b"\n"):
            errors.append("partial final line")
        facts = bench.pong_values(line)
        if line.startswith("PONG "):
            pongs.append(facts)
            order.append("ping")
        elif line.startswith("STATS "):
            value = facts.get("benchDiscard", "")
            bench_discards.append(int(value) if re.fullmatch(r"[0-9]{1,10}", value) else None)
            order.append("stats")
        elif line.startswith("TRIAL id="):
            if current is not None or (facts.get("node"), facts.get("id")) != (str(node), str(trial)):
                errors.append("unexpected trial header")
            current = bytearray(row)
        elif current is not None:
            current.extend(row)
            if line.startswith("END trial "):
                dumps.append(bytes(current))
                current = None
                order.append("end")
        elif line.startswith("{"):
            reply = bench.console_record(line)
            if reply and reply.get("type") == "reply" and reply.get("command") == "drv":
                stats.append(reply)
                order.append("drv")
    if order != ["stats", "drv", "ping", "end", "ping", "end", "drv", "stats"]:
        errors.append("missing or reordered counter window")
    if len(pongs) != 2 or any(p.get("routes") != str(bench.ROUTE_PROTOCOL) or p.get("baud") != str(baud)
                              for p in pongs):
        errors.append("missing or mismatched protocol/rate on a dump")
    elif not re.fullmatch(r"[0-9a-f]{64}", pongs[0].get("elf", "")) or pongs[0]["elf"] != pongs[1].get("elf"):
        errors.append("missing or changed firmware identity")
    if len(dumps) != 2 or current is not None or dumps[0] != dumps[1]:
        errors.append("two identical complete dumps required")
    if len(dumps) == 2:
        rows, partial = parse_bytes(dumps[0])
        if len(dumps[0]) < MIN_DUMP_BYTES:
            errors.append("dump shorter than %d bytes" % MIN_DUMP_BYTES)
        if partial or any(row.status != "parsed" for row in rows):
            errors.append("malformed dump data")
        else:
            start, end = rows[0].values, rows[-1].values
            counts = Counter(row.role for row in rows)
            if end.get("node") != node or end.get("trial") != trial:
                errors.append("wrong dump terminal identity")
            for flag in ("lost", "tailLost"):
                if start.get(flag) != 0 or end.get(flag) != 0:
                    errors.append("retained record reports %s" % flag)
            for role, name in (("summary", "summaries"), ("terminal", "terminals"), ("traffic", "traffic"),
                               ("tail", "tail")):
                if counts[role] != start.get(name) or (role != "summary" and counts[role] != end.get(name)):
                    errors.append("incomplete %s rows" % role)
    pressure = {"benchDiscard": bench_discards}
    if (len(bench_discards) != 2 or bench_discards[0] is None or
            bench_discards[0] >= 0xffffffff or bench_discards[0] != bench_discards[1]):
        errors.append("bench output discard counter changed, missing or saturated")
    if [r.get("id") for r in stats] != [BEFORE, AFTER] or any(r.get("ok") is not True for r in stats):
        errors.append("missing correlated before/after drv reply")
    else:
        for key in COUNTERS:
            values = [r.get(key) for r in stats]
            pressure[key] = values
            if any(type(v) is not int or not 0 <= v < 0xffffffff for v in values) or values[1] < values[0]:
                errors.append("%s missing, reset or saturated" % key)
            elif key != "outputRejected" and values[0] != values[1]:
                errors.append("%s increased" % key)
    return {"clean": not errors, "errors": errors, "baud": baud, "node": node, "trial": trial,
            "images": [p.get("elf") for p in pongs], "counters_before_after": pressure,
            "dump_bytes": [len(d) for d in dumps], "dump_sha256": [hashlib.sha256(d).hexdigest() for d in dumps]}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    add_baud(parser)
    parser.add_argument("--port", required=True)
    parser.add_argument("--node", type=int, required=True)
    parser.add_argument("--trial", type=int, required=True)
    parser.add_argument("--output", type=Path, required=True, help="new evidence directory")
    parser.add_argument("--dry-run", action="store_true", help="show framing without opening a port")
    args = parser.parse_args(argv)
    if not 1 <= args.node <= 127 or not 1 <= args.trial <= 0xffffffff:
        parser.error("node or trial out of range")
    dump = "T!d%d,%d" % (args.node, args.trial)
    plan = ["--port", args.port, "--baud", str(args.baud)]
    for step in ("s", "@%d drv" % BEFORE, dump, dump, "@%d drv" % AFTER, "s"):
        plan.extend(("--send", step))
    if args.dry_run:
        return bench.main(plan + ["--dry-run"])
    args.output.mkdir(parents=True, exist_ok=False)
    capture = args.output / "rx.bin"
    requested = {"port": args.port, "baud": args.baud, "node": args.node, "trial": args.trial}
    (args.output / "request.json").write_text(json.dumps(requested, indent=2) + "\n", encoding="utf-8")
    started = time.monotonic()
    dump_seconds = []
    try:
        with (args.output / "transcript.txt").open("x", encoding="utf-8") as log:
            dump_start = None

            def observe(message):
                nonlocal dump_start
                print(message, file=log, flush=True)
                if " DUMP trial " in message:
                    dump_start = time.monotonic()
                elif " END trial " in message and dump_start is not None:
                    dump_seconds.append(time.monotonic() - dump_start)
                    dump_start = None

            status = bench.main(plan + ["--output", str(capture)], out=observe)
        report = assess(capture.read_bytes(), args.baud, args.node, args.trial)
        if status:
            report["errors"].append("runner exit %d" % status)
            report["clean"] = False
    except (OSError, ValueError, KeyboardInterrupt) as error:
        report = dict(requested, clean=False, errors=[str(error) or type(error).__name__])
    report["elapsed_s"] = time.monotonic() - started
    report["dump_seconds"] = dump_seconds
    (args.output / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return 0 if report["clean"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
