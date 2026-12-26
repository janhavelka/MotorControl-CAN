#!/usr/bin/env python3
"""Parse the real shared console output; no copied JSON success records."""

import subprocess
import sys
import tempfile
from pathlib import Path

# The record rules shared with the S2 console runner (scripts/s2_console.py).
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from console_jsonl import parse_record, record_problems  # noqa: E402


def checked(line):
    """parse_record plus every shared record rule, on actual console output."""
    _, problems = record_problems(line if line.endswith(b"\n") else line + b"\n")
    assert not problems, problems
    return parse_record(line)


def main():
    completed = subprocess.run([sys.argv[1], "--json-transcript"], check=True,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=15)
    data = completed.stdout
    assert data and data.endswith(b"\n"), "incomplete output record"
    lines = data.splitlines(keepends=True)
    records = []
    for line in lines:
        assert len(line) <= 511, "record exceeds the documented atomic bound"
        assert line.endswith(b"\n") and b"\r" not in line and b"\x00" not in line
        record = checked(line)
        assert isinstance(record, dict)
        assert record["schema"] == "motorcontrolcan.console/1"
        assert record["protocol"] == 3 and record["profile"] == "lichuan_c"
        assert type(record["id"]) is int and 1 <= record["id"] <= 4294967295
        assert isinstance(record["command"], str)
        records.append(record)
    by_id = {}
    for record in records:
        by_id.setdefault(record["id"], []).append(record)
    assert set(by_id) == set(range(1, 16)) | {4294967295}
    assert any(r.get("product") == "MotorControl-CAN" for r in by_id[1])
    status = by_id[2][0]
    assert status["selected"] is False and status["uncertain"] is False
    assert status["nmt"] is None and status["drive_state"] is None
    config = by_id[5][0]
    assert config["interface"] is None and config["bitrate_bits_per_second"] is None
    assert config["selected_node"] is None and config["bus_traffic"] is False
    assert by_id[6][0]["free_heap"] is None
    assert any(r.get("ok") is False for r in by_id[10])
    exact = [r for r in by_id[8] if r.get("ok") is True]
    assert exact, "exact preparation was not accepted"
    assert all(isinstance(r["error_numerator"], str) and
               isinstance(r["error_denominator"], str) for r in exact)

    def find_exact(value):
        if isinstance(value, dict):
            return any(find_exact(v) for v in value.values())
        if isinstance(value, list):
            return any(find_exact(v) for v in value)
        assert value != 9007199254740993 or isinstance(value, str), "wide integer lost its string type"
        return value == "9007199254740993"

    assert any(find_exact(r) for r in exact), "wide exact target was omitted or rounded"
    terminals = [r for r in by_id[11] if r["type"] == "terminal"]
    assert len(terminals) == 1
    terminal = terminals[0]
    assert terminal["operation_id"] == 1 and terminal["command_id"] == 11
    assert terminal["outcome"] == "RETIRED" and type(terminal["uncertain"]) is bool
    assert isinstance(terminal["completed_us"], str) and terminal["completed_us"].isdigit()
    lookup = [r for r in by_id[12] if r.get("operation_id") == 1]
    assert len(lookup) == 1 and lookup[0]["command_id"] == 11
    for key in ("outcome", "status", "uncertain"):
        assert lookup[0][key] == terminal[key], "lookup changed retained terminal evidence"
    axis = {r.get("part"): r for r in by_id[14] if r["type"] == "axis"}
    assert set(axis) == {"geometry", "feedback", "limits", "provenance"}
    assert axis["geometry"]["command_scale"] == ["1", "1", 1]
    assert any(r.get("result") == "complete" for r in by_id[14])
    receipt, refusal = by_id[15]
    assert receipt["result"] == "accepted" and refusal["type"] == "terminal"
    retained, = by_id[4294967295]
    assert retained["type"] == "reply" and retained["command"] == "result"
    for record in (refusal, retained):
        assert record["operation_id"] == 4294967295 and record["command_id"] == 15
        assert record["admission"] == "IDS_EXHAUSTED" and record["step"] == 2
        assert record["evidence"] is None and record["abort_code"] is None
        assert record["uncertain"] is True and record["accepted_correlation"] is False
    print("console_protocol: parsed {} actual bounded JSONL records".format(len(records)))
    # Execute the separate real native entry too; linked test helpers cannot prove
    # its argument handling or startup wiring. No serial dependency or hardware.
    with tempfile.TemporaryDirectory(prefix="CAN console script ") as directory:
        script = Path(directory) / "commands.txt"
        script.write_bytes(b"@1 version\n@2 axis config set command 1\n"
                           b"@3 prepare absolute 9007199254740993 steps native\n"
                           b"@4 read identity\n")
        native = subprocess.run([sys.argv[2], "--console-fake", str(script)],
                                check=True, capture_output=True, timeout=15)
        actual = [checked(line) for line in native.stdout.splitlines()]
        assert actual[0]["product"] == "MotorControl-CAN"
        assert any(r.get("effective_native") == "9007199254740993" for r in actual)
        assert actual[-1]["id"] == 4 and actual[-1]["ok"] is False
        script.write_bytes(b"@1 host 0\n@2 probe 20\n@3 result 1\n@4 release 1\n"
                           b"@5 read identity 20\n@6 release 2\n@7 read config 20\n"
                           b"@8 profile list\n@9 network\n")
        device = subprocess.run([sys.argv[2], "--console-fake", str(script)],
                                check=True, capture_output=True, timeout=15)
        assert device.stdout.endswith(b"\n") and b"\r" not in device.stdout
        actual = [checked(line) for line in device.stdout.splitlines()]
        assert all(len(line) <= 511 for line in device.stdout.splitlines(keepends=True))
        values = [r for r in actual if r["type"] == "value"]
        assert len(values) == 10 and all(isinstance(r["raw"], str) for r in values)
        assert all(r["current"] is True and r["interpretation"] is None for r in values)
        terminals = [r for r in actual if r["type"] == "terminal"]
        assert [(r["id"], r["command_id"], r["operation_id"], r["outcome"]) for r in terminals] == [
            (2, 2, 1, "SUCCESS"), (5, 5, 2, "SUCCESS")]
        assert any(r["id"] == 7 and r["ok"] is False and "Q20" in r["error"] and r["status"] == "UNSUPPORTED" for r in actual)
        assert any(r["id"] == 8 and r["selected_protocol"] == "canopen" and r["motor_kind"] is None for r in actual)
        script.write_bytes(b"@1 wiring di0 connected\n" + b"x" * 1024 + b"\n")
        refused = subprocess.run([sys.argv[2], "--console-fake", str(script)],
                                 capture_output=True, timeout=15)
        assert refused.returncode == 2 and not refused.stdout
        script.write_bytes(b"@1 wiring di0 connected")
        truncated = subprocess.run([sys.argv[2], "--console-fake", str(script)],
                                   capture_output=True, timeout=15)
        assert truncated.returncode == 2 and not truncated.stdout

        # Actual shared parser -> native preparations -> fake owner terminals, including
        # an unknown motion followed by an independent unqualified best-effort stop.
        transcript = Path(directory) / "motion.jsonl"
        subprocess.run([sys.argv[3], "--transcript", str(transcript)],
                       check=True, capture_output=True, timeout=30)
        raw = transcript.read_bytes()
        assert raw.endswith(b"\n") and b"\r" not in raw and b"\x00" not in raw
        motion = [checked(line) for line in raw.splitlines()]
        assert all(len(line) <= 511 for line in raw.splitlines(keepends=True))
        assert all(r["schema"] == "motorcontrolcan.console/1" and r["protocol"] == 3 for r in motion)
        values = [r for r in motion if r["type"] == "motion_value"]
        assert values and {r["unit"] for r in values} == {"steps", "rpm"}
        for value in values:
            assert isinstance(value["native"], str)
            if value["exact"]:
                requested = value["requested"] if value["unit"] == "rpm" else value["requested_endpoint"]
                assert all(isinstance(n, str) for n in requested[:3])
                assert type(requested[3]) is bool
                assert all(isinstance(n, str) for n in value["error"][:2])
                assert type(value["error"][2]) is bool
            if value["unit"] == "steps":
                assert isinstance(value["endpoint_native"], str) and type(value["relative"]) is bool
        # Prompt 60: an acceleration-form move prints the library's conversion once, after its receipt.
        ramps = [r for r in motion if r["type"] == "ramp_value"]
        assert ramps and all(r["unit"] == "ms" and isinstance(r["native"], str) and
                             r["field"] == "ramp_up" for r in ramps)
        for ramp in ramps:
            receipt = [i for i, r in enumerate(motion) if r["type"] == "reply" and r.get("result") == "accepted"
                       and r["id"] == ramp["id"] and r["operation_id"] == ramp["operation_id"]]
            assert receipt and receipt[0] < motion.index(ramp), "ramp value without an earlier receipt"
        terminals = [r for r in motion if r["type"] == "terminal"]
        assert any(r["command"] == "move" and r["ok"] for r in terminals)
        assert any(r["command"] == "move" and r["uncertain"] for r in terminals)
        assert any(r["command"] == "stop" for r in terminals)
        attempts = [r for r in motion if r["type"] == "stop_attempt"]
        assert any(r["attempt"] == "best_effort" and r["reply_qualifies"] is False for r in attempts)
        assert all(type(r["native_operation"]) is int and isinstance(r["completed_us"], str)
                   for r in terminals)
        # Every terminal carries its status's message, null when the status has none.
        assert all(r["message"] is None or isinstance(r["message"], str) and r["message"] for r in terminals)
        assert any(r["message"] for r in terminals if not r["ok"])
        # A receipt freezes mode/identity until its terminal; later human commands cannot change it.
        accepted = {(r["id"], r["operation_id"]) for r in motion
                    if r["type"] == "reply" and r.get("result") == "accepted"}
        assert all((r["command_id"], r["operation_id"]) in accepted for r in terminals)
        print("console_protocol: parsed {} actual motion/action JSONL records".format(len(motion)))


if __name__ == "__main__":
    main()
