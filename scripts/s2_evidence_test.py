#!/usr/bin/env python3
"""Replay retained S2 captures and adversarial fixtures through the offline parser."""

import hashlib
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import s2_evidence as evidence  # noqa: E402


ROOT = evidence.ROOT
BENCH = ROOT / "docs/bench"
NODE1 = BENCH / "20261102-final-node1"
NODE2 = BENCH / "20261102-final-node2"
MOTION1 = "motion-readiness1"


def retained():
    return (NODE1 / "rx.bin").read_bytes()


def lines():
    return retained().decode("utf-8").splitlines()


def join(rows):
    return ("\n".join(rows) + "\n").encode("utf-8")


def replay(data, command=MOTION1, **meta):
    fields = {"command": command, "status": "captured", "started_utc": "fixture"}
    fields.update(meta)
    return evidence.replay_bytes(data, fields)


def codes(report):
    return {item["code"] for item in report.errors}


def warnings(report):
    return {item["code"] for item in report.warnings}


def result(step, index, outcome=0, ack=1, possible=1, uncertain=0, abort="00000000", size=2,
           data="37800000", admitted=None, completed=None):
    admitted = 1000 * step if admitted is None else admitted
    completed = admitted + 500 if completed is None else completed
    return ("RESULT step=%d object=%s outcome=%d ack=%d possible=%d uncertain=%d abort=%s cleanup=0 "
            "size=%d data=%s admitted=%d completed=%d" % (step, index, outcome, ack, possible, uncertain,
                                                          abort, size, data, admitted, completed))


def frame(kind, time, identifier, data, ok=1, bounds=None, dlc=8, label="TRAFFIC", extra=""):
    low, high = bounds or (0, 0)
    return ("%s k=%d p=%d id=%x ext=0 rtr=0 dlc=%d data=%s ok=%d exact=0 t=0 bounds=%d lo=%d hi=%d%s" % (
        label, kind, time, identifier, dlc, data, ok, 1 if bounds else 0, low, high, extra))


def request(time, index="4041600000000000"):
    return frame(evidence.TX, time, 0x601, index)


def report_frame(time, ok=1):
    return frame(evidence.TX_REPORT, time, 0, "0" * 16, ok=ok)


def reply(time, data, sent):
    return frame(evidence.RX, time, 0x581, data, bounds=(sent + 10, sent + 20))


def record(failure, terminals, traffic, tail=(), lost=0, tail_lost=0, node=1, end=True):
    """A synthetic record in the current firmware's own line format."""
    out = ["MOTION_READINESS admitted: thirty uploads only; no enable/target/stop/save/retry",
           "RAW id=9 node=%d failure=%d lost=%d terminals=%d traffic=%d tail=%d tailLost=%d gap=2000" % (
               node, failure, lost, len(terminals), len(traffic), len(tail), tail_lost)]
    out += terminals + traffic + list(tail)
    if end:
        out.append("END raw terminals=%d traffic=%d tail=%d tailLost=%d lost=%d; r=release" % (
            len(terminals), len(traffic), len(tail), tail_lost, lost))
    return join(out)


def first_step_ok():
    """Step one of the motion inventory, 1001:00, succeeding with one byte."""
    return (result(1, "1001:00", size=1, data="00000000", admitted=1000, completed=1500),
            [request(1000, "4001100000000000"), report_frame(1500),
             reply(1500, "4f01100000000000", 1000)])


class SharedConsoleRecords(unittest.TestCase):
    @staticmethod
    def console_line(**fields):
        values = dict(schema="motorcontrolcan.console/1", protocol=3, profile="lichuan_c",
                      type="terminal", id=5203, command="sync", outcome="LOCAL_TX")
        values.update(fields)
        return json.dumps(values, separators=(",", ":")).encode("ascii") + b"\n"

    def test_mixed_console_and_passive_watch_keep_distinct_evidence(self):
        capture = BENCH / "20261116-p51-type1-100ms"
        data = (capture / "rx.bin").read_bytes()
        report = evidence.replay_capture(capture)
        console = [r for r in report.records if r.kind == "CONSOLE"]
        self.assertGreater(len(console), 0)
        self.assertEqual(len(console), sum(line.startswith(b"{") for line in data.splitlines()))
        self.assertEqual({r.status for r in console}, {"parsed"})
        self.assertTrue({"reply", "trace", "terminal"} <= {r.values["type"] for r in console})
        self.assertTrue(any(r.kind == "PDOW_F" for r in report.records))
        self.assertEqual((report.unknown, report.malformed, report.errors), ([], [], []))
        self.assertEqual((report.terminals, report.typed_successes), (0, 0))

    def test_console_terminal_does_not_complete_a_bench_operation(self):
        report = evidence.replay_bytes(self.console_line())
        self.assertEqual(report.verdict, "control")
        self.assertEqual((report.terminals, report.typed_successes), (0, 0))
        self.assertFalse(report.ended)
        self.assertEqual(report.records[0].raw.encode("ascii"), self.console_line()[:-1])

    def test_invalid_console_records_stay_malformed_and_visible(self):
        valid = self.console_line()
        invalid = [b"{broken}\n", b"{}\n", valid[:-1], valid[:-1] + b"\r\n",
                   valid.replace(b'"id":5203', b'"id":5203,"id":5204'),
                   valid.replace(b'"id":5203', b'"id":NaN'),
                   valid.replace(b'"id":5203', b'"id":1e999'),
                   valid.replace(b'LOCAL_TX', b'LOCAL\x00TX'),
                   valid.replace(b'LOCAL_TX', b'LOCAL\xffTX'),
                   self.console_line(schema="other"), self.console_line(protocol=True),
                   self.console_line(profile="other"), self.console_line(id=0),
                   self.console_line(id=True), self.console_line(id=4294967296),
                   self.console_line(type=3), self.console_line(command=None),
                   self.console_line(detail="x" * 512)]
        for data in invalid:
            with self.subTest(data=data[:100]):
                report = evidence.replay_bytes(data)
                self.assertEqual(len(report.records), 1)
                self.assertEqual(report.records[0].status, "malformed")
                self.assertTrue(report.records[0].reason)
                self.assertEqual(report.verdict, "incomplete")
                self.assertIn("malformed_line", codes(report))
                self.assertEqual(report.typed_successes, 0)

    def test_console_limit_includes_newline_without_normalization(self):
        valid = self.console_line()
        for size, status in ((511, "parsed"), (512, "malformed")):
            with self.subTest(size=size):
                data = valid[:-1] + b" " * (size - len(valid)) + b"\n"
                records, tail = evidence.parse_bytes(data)
                self.assertIsNone(tail)
                self.assertEqual(records[0].status, status)
                self.assertEqual(records[0].raw.encode("ascii"), data[:-1])

    def test_unrecognized_text_is_not_accepted_as_console(self):
        report = evidence.replay_bytes(b"unrecognized record\n")
        self.assertEqual(len(report.unknown), 1)
        self.assertEqual(report.records[0].raw, "unrecognized record")

    def test_retained_sync_arm_refusal_and_truncated_trace_remain_incomplete(self):
        capture = BENCH / "20261116-audit5051-sync"
        data = (capture / "rx.bin").read_bytes()
        request_bytes = (capture / "request.json").read_bytes()
        self.assertEqual(hashlib.sha256(data).hexdigest(),
                         "a2ed4bf4801b050e98dcb9fd9bd7315cdfd58cdf7078ae0c8c3a275a35513328")
        self.assertEqual(hashlib.sha256(request_bytes).hexdigest(),
                         "d3ea8de4b07103e395ac1d8bcdbde84080587a54f617c3c8e00200d2f6cda1c8")
        self.assertEqual((capture / "rx.txt").read_bytes(), data)
        request = json.loads(request_bytes)
        self.assertEqual([step["send"] for step in request["steps"]],
                         ["P8", "@5200 host 0", "@5201 debug raw", "@5202 sync arm"])
        report = evidence.replay_capture(capture)
        self.assertEqual(report.verdict, "incomplete")
        self.assertEqual(report.errors, [
            {"code": "malformed_line", "line": 14, "detail": "no line terminator"},
            {"code": "truncated_line", "line": 14,
             "detail": '{"schema":"motorcontrolcan.console/1","protocol":3,"profile":"lichuan_c","type":'}])
        self.assertEqual([(r["line"], r["reason"]) for r in report.malformed],
                         [(14, "no line terminator")])
        self.assertFalse(data.endswith(b"\n"))
        self.assertEqual(report.records[-1].raw.encode("ascii"), data.rsplit(b"\n", 1)[-1])
        sync = [r.values for r in report.records
                if r.kind == "CONSOLE" and r.status == "parsed" and r.values["command"] == "sync"]
        self.assertEqual(sync, [dict(schema="motorcontrolcan.console/1", protocol=3,
                                     profile="lichuan_c", type="reply", id=5202, command="sync",
                                     ok=False, status="ILLEGAL_VALUE", detail=0,
                                     error="configured_canopen_interface_and_exclusive_producer_required")])
        # The helper exited at arm refusal: no schedule request, terminal or SYNC traffic follows.
        self.assertFalse(any(r.kind == "PDOW_F" and r.values["id"] == 0x80 or
                             r.kind == "CONSOLE" and r.status == "parsed" and
                             r.values.get("type") == "trace" and r.values.get("can_id") == 0x80
                             for r in report.records))
        self.assertEqual((report.terminals, report.raw_uploads_successful, report.typed_successes),
                         (0, 0, 0))
        self.assertIsNone(report.operation)
        self.assertFalse(report.started or report.ended)


class RetainedCaptures(unittest.TestCase):
    def test_final_nodes_replay_exactly(self):
        for directory, node, operation in ((NODE1, 1, 1), (NODE2, 2, 2)):
            report = evidence.replay_capture(directory)
            self.assertEqual(report.verdict, "complete", report.errors)
            self.assertEqual((report.terminals, report.traffic, report.tail), (30, 90, 0))
            self.assertEqual((report.node, report.operation, report.family), (node, operation, "RAW"))
            self.assertEqual(report.raw_uploads_successful, 30)
            self.assertEqual(report.typed_successes, 0)
            self.assertEqual(report.errors + report.warnings + report.unknown + report.malformed, [])
            self.assertEqual(report.manifest, "match")
            self.assertEqual(report.rx_txt, "identical")
            self.assertTrue(report.started and report.ended and report.inventory_checked)
            self.assertEqual(report.epochs, "not_emitted")

    def test_replay_leaves_retained_bytes_alone(self):
        manifest = json.loads((BENCH / "SHA256SUMS.json").read_text(encoding="utf-8"))
        evidence.replay_capture(NODE1)
        for name in ("rx.bin", "rx.txt", "request.json"):
            digest = hashlib.sha256((NODE1 / name).read_bytes()).hexdigest()
            self.assertEqual(digest, manifest["20261102-final-node1/" + name])

    def test_every_retained_capture_fits_the_grammar(self):
        directories = [p.parent for p in BENCH.glob("*/request.json")]
        self.assertGreater(len(directories), 60)
        # 20261104T1311Z-s2-ping-b: a ping sent while the S2 booted after a reflash. Its capture begins with
        # one "p" (0x70, the byte the host sent) before the boot banner, cause not established, so that line
        # stays unknown, and no PONG followed. The next ping (1311Z-s2-ping-c) was answered.
        # 20261104T154523Z-s2-ping-boot and 20261104T154630Z-s2-ping-boot: the same, after esptool resets.
        unexplained = {"20261104T1311Z-s2-ping-b": 1, "20261104T154523Z-s2-ping-boot": 1,
                       "20261104T154630Z-s2-ping-boot": 1, "20261104T185132Z-s2-ping-boot": 1,
                       "20261105T153655Z-s2-ping-boot": 1}
        # 20261104T1407Z-p1-node2-318: one 64-byte console chunk was lost between the S2 and pyserial
        # inside its TRIAL_LAST line, the UART loss of the soaks, so that one line is malformed.
        # 20261116-audit5051-sync: the helper exited on sync-arm refusal before requesting a
        # schedule, retaining a partial debug JSON line. Its exact negative evidence is tested above.
        console_loss = {"20261104T1407Z-p1-node2-318": 1, "20261116-audit5051-sync": 1}
        # The shared smoke image's console is not the bench image's: s2_smoke_test.py checks those
        # retained captures against the smoke runner's own line patterns.
        # Likewise the shared console image's captures (s2_console.py): s2_console_test.py and
        # console_jsonl.py own their record grammar.
        smoke = {d for d in directories
                 if json.loads((d / "request.json").read_text(encoding="utf-8")).get("tool") in ("s2_smoke",
                                                                                                "s2_console")}
        for directory in sorted(set(directories) - smoke):
            report = evidence.replay_capture(directory)
            self.assertEqual(len(report.unknown), unexplained.get(directory.name, 0), directory.name)
            self.assertEqual(len(report.malformed), console_loss.get(directory.name, 0), directory.name)
            self.assertEqual(report.typed_successes if report.family != "EVIDENCE" else 0, 0)
            request = json.loads((directory / "request.json").read_text(encoding="utf-8"))
            # A run the runner refused before its route line holds only its ping: there is no route
            # to complete, and the runner recorded why.
            refused_before_send = set(request.get("sent", ["?"])) <= {"70"} and bool(request.get("reason"))
            # 20261102-s2-identity1: the retained reset investigation. 20261103T1010Z-s2-ping and
            # 20261103T1642Z-s2-ping-b: pings sent while the S2 was still booting after a reflash, with
            # no PONG; the next ping (1012Z, 1643Z-s2-ping-c) was answered.
            # 2026-11-04: pings sent while the S2 was still booting after an esptool reset, answered only
            # by the boot banner; and trial 318, whose record lost one console chunk mid-line.
            retained_incomplete = ("20261102-s2-identity1", "20261103T1010Z-s2-ping", "20261103T1642Z-s2-ping-b",
                                   "20261104T1311Z-s2-ping-b", "20261104T1406Z-s2-ping-reset",
                                   "20261104T1539Z-s2-ping-reset2", "20261104T154523Z-s2-ping-boot",
                                   "20261104T154630Z-s2-ping-boot", "20261104T154731Z-s2-ping-boot",
                                   "20261104T184948Z-s2-ping-boot", "20261104T185132Z-s2-ping-boot",
                                   "20261105T153655Z-s2-ping-boot", "20261105T154237Z-s2-ping-boot",
                                   "20261104T1407Z-p1-node2-318", "20261116-audit5051-sync")
            if directory.name not in retained_incomplete and not refused_before_send:
                self.assertNotIn(report.verdict, ("inconsistent", "incomplete"),
                                 (directory.name, report.errors))

    def test_client_abort_cleanup_is_its_request_s_own_second_tx(self):
        """2026-11-04 io reads: 60FE:00 answered in two bytes against its U8, so the client aborted with
        80 FE 60 00 10 00 07 06. That cleanup frame (txr=50 txf=2) and its own TX report follow the
        request's (txr=50 txf=1): a consistent record of a failure, not a duplicate report."""
        for name in ("20261104T1309Z-io-node1-303", "20261104T1309Z-io-node2-304"):
            directory = BENCH / name
            report = evidence.replay_capture(directory, manifest=directory / "absent.json")
            self.assertEqual((report.verdict, report.failure_name), ("failed-evidence", "SERVICE"), report.errors)
            self.assertEqual(report.errors, [], name)
            self.assertEqual([(f["object"], f["outcome_name"], f["abort"], f["cleanup"]) for f in report.failed],
                             [("60fe:00", "CLIENT_ABORT", "06070010", 1)])
            data = (directory / "rx.bin").read_bytes()
            meta = json.loads((directory / "request.json").read_text(encoding="utf-8"))
            cleanup = b"data=80fe600010000706"
            self.assertEqual(data.count(cleanup), 1)
            # The cleanup naming another abort code than the terminal's is a contradiction.
            changed = evidence.replay_bytes(data.replace(cleanup, b"data=80fe600011000706"), meta)
            self.assertEqual(changed.verdict, "inconsistent")
            self.assertIn("cleanup_differs_from_terminal", codes(changed))
            # A third TX report in that window is still a duplicate.
            last = data.index(b"TAIL k=2 ")
            line = data[last:data.index(b"\n", last) + 1]
            later = re.sub(rb"p=(\d+)", lambda m: b"p=%d" % (int(m.group(1)) + 1), line, count=1)
            doubled = evidence.replay_bytes(data.replace(line, line + later), meta)
            self.assertIn("duplicate_tx_report", codes(doubled))

    def test_reset_noise_before_the_boot_banner_is_kept_and_accepted(self):
        # The 2026-11-03 10:10Z capture began with one 0xB8 from the S2's UART at reset.
        banner = b"S2_BENCH ready; UART115200; CAN disabled"
        records, _ = evidence.parse_bytes(b"\xb8" + banner + b"\n")
        self.assertEqual((records[0].status, records[0].kind), ("parsed", "BOOT_READY"))
        self.assertEqual(records[0].raw, "\ufffd" + banner.decode())
        self.assertIn("reset noise", records[0].reason)
        # Never on a later line, never three bytes, never before anything but a boot line.
        for data in (b"PONG x\n\xb8" + banner + b"\n",
                     b"\xb8\xb8\xb8" + banner + b"\n",
                     b"\xb8TRIAL record released; sessions and uncertainty retained\n"):
            records, _ = evidence.parse_bytes(data)
            self.assertEqual(records[-1].status, "malformed", data)

    def test_earlier_one_byte_identity_discrepancy_is_preserved(self):
        for name in ("20261102-s2-raw-fixed-node1", "20261102-s2-raw-fixed-node2",
                     "20261102-nmt-pdo-node1", "20261102-nmt-pdo-reboot-node2"):
            report = evidence.replay_capture(BENCH / name)
            conflicts = {(w["object"], w["actual"], w["documented"], w["evidence"])
                         for w in report.width_discrepancies}
            self.assertEqual(conflicts, {("1009:00", 1, 2, "raw upload"), ("100a:00", 1, 2, "raw upload")}, name)
            self.assertEqual(report.typed_successes, 0, "raw bytes are never a typed success")

    def test_measured_width_identity_succeeds_and_keeps_its_discrepancy(self):
        # Outcome 1 is ReadOutcome::SUCCESS. Selecting MEASURED_U8 does not hide the EDS difference.
        for name, operation in (("20261103T0118Z-identity1", 1), ("20261103T0118Z-identity2-b", 2)):
            report = evidence.replay_capture(BENCH / name)
            self.assertEqual((report.verdict, report.family, report.operation),
                             ("complete", "EVIDENCE", operation))
            self.assertEqual(report.typed_successes, 9)
            self.assertEqual({(w["object"], w["actual"]) for w in report.width_discrepancies},
                             {("1009:00", 1), ("100a:00", 1)})

    def test_typed_width_rejection_stays_failed_evidence(self):
        for name, operation in (("20261102-s2-identity1-fixed", 1), ("20261102-s2-identity2", 2)):
            report = evidence.replay_capture(BENCH / name)
            self.assertEqual((report.verdict, report.family, report.operation),
                             ("failed-evidence", "EVIDENCE", operation))
            self.assertEqual(report.typed_successes, 1)  # 1000:00 only.
            self.assertEqual(report.failed[0]["object"], "1009:00")
            self.assertEqual(report.failed[0]["outcome_name"], "CLIENT_ABORT")
            self.assertEqual(report.uncertain[0]["step"], 2)
            self.assertEqual(report.typed_width_failures[0]["actual_wire_width"], 1)
            self.assertEqual(report.typed_width_failures[0]["abort"], "06070010")
            self.assertEqual(report.width_discrepancies, [])

    def test_older_record_with_tail_after_header(self):
        report = evidence.replay_capture(BENCH / "20261102-s2-final-node1")
        self.assertEqual(report.verdict, "complete", report.errors)
        self.assertEqual((report.terminals, report.traffic, report.tail), (20, 59, 1))
        self.assertIn("tail_grew_during_dump", warnings(report))
        self.assertEqual(report.rx_txt, "crlf_only")

    def test_multi_operation_pdo_record(self):
        report = evidence.replay_capture(BENCH / "20261102-nmt-pdo-tpdo1")
        self.assertEqual(report.verdict, "complete", report.errors)
        self.assertEqual((report.terminals, report.traffic, report.tail), (24, 73, 1))
        self.assertEqual(report.raw_uploads_successful, 18)
        self.assertFalse(report.inventory_checked)

    def test_network_listing_without_end_is_not_called_complete(self):
        report = evidence.replay_capture(BENCH / "20261102-nmt-pdo-network1")
        self.assertIn("network_end_absent", warnings(report))

    def test_inventories_match_firmware_source_and_eds(self):
        source = (ROOT / "examples/s2_bench/RawEvidence.cpp").read_text(encoding="utf-8")
        motion = re.search(r"motionReadiness\[\] = \{(.*?)\};", source, re.S).group(1)
        rows = [(int(a, 16), int(b), int(c)) for a, b, c in
                re.findall(r"\{0x([0-9a-f]+), (\d+), (\d+)\}", motion)]
        self.assertEqual(tuple(rows), evidence.INVENTORIES["motion_readiness"][0])
        fields = re.search(r"const Field fields\[\] = \{(.*?)\};", source, re.S).group(1)
        pairs = [(int(a, 16), int(b)) for a, b in re.findall(r"\{0x([0-9a-f]+), (\d+)\}", fields)]
        self.assertEqual(pairs, [row[:2] for row in evidence.INVENTORIES["identity_network"][0]])
        eds = (ROOT / "docs/reference/vendor/LC_StepDriverCAN_V1.1.eds").read_text(encoding="latin-1")
        widths = {"0x0002": 1, "0x0003": 2, "0x0004": 4, "0x0005": 1, "0x0006": 2, "0x0007": 4}
        for name in ("identity_network", "motion_readiness", "persistence_read"):
            for index, subindex, width in evidence.INVENTORIES[name][0]:
                section = "%04Xsub%d" % (index, subindex)
                match = re.search(r"\[" + section + r"\]\r?\n(.*?)\r?\n\r?\n", eds, re.S | re.I)
                if match is None and subindex == 0:
                    section = "%04X" % index
                    match = re.search(r"\[" + section + r"\]\r?\n(.*?)\r?\n\r?\n", eds, re.S | re.I)
                self.assertIsNotNone(match, section)
                kind = re.search(r"DataType=(\S+)", match.group(1)).group(1).lower()
                self.assertEqual(widths[kind], width, section)


class PersistenceRead(unittest.TestCase):
    def test_single_u16_upload_and_contradictory_evidence(self):
        def capture(size=2, tx="4000230000000000", rx="4b00230002000000"):
            terminal = result(1, "2300:00", size=size, data="02000000")
            data = record(0, [terminal], [request(1000, tx), report_frame(1500), reply(1500, rx, 1000)])
            return b"PERSISTENCE_READ admitted: one 2300 upload only\n" + data.split(b"\n", 1)[1]

        report = replay(capture(), "persistence-read1")
        self.assertEqual(report.verdict, "complete", report.errors)
        self.assertTrue(report.inventory_checked)
        self.assertEqual(report.raw_uploads_successful, 1)
        self.assertIn("wrong_node", codes(replay(capture(), "persistence-read2")))
        self.assertIn("wrong_object_for_step", codes(replay(capture().replace(b"2300:", b"2301:"), "persistence-read1")))
        self.assertIn("persistence_read_width", codes(replay(capture(1, rx="4f00230002000000"), "persistence-read1")))
        self.assertIn("wrong_direction", codes(replay(capture(0, "2b00230002000000", "6000230000000000"),
                                                      "persistence-read1")))


class DamagedOutput(unittest.TestCase):
    def test_truncated_mid_line(self):
        data = retained()
        report = replay(data[:int(len(data) * 0.6)])
        self.assertEqual(report.verdict, "incomplete")
        self.assertTrue({"truncated_line", "malformed_line", "count_short", "missing_end"} <= codes(report))

    def test_truncated_on_a_line_boundary_still_lacks_its_end(self):
        report = replay(join(lines()[:40]))
        self.assertEqual(report.verdict, "incomplete")
        self.assertTrue({"count_short", "missing_end"} <= codes(report))

    def test_partial_final_line_that_happens_to_parse_is_not_believed(self):
        report = replay(join(lines())[:-1])
        self.assertIn("truncated_line", codes(report))
        self.assertEqual(report.verdict, "incomplete")

    def test_duplicated_terminal(self):
        rows = lines()
        rows.insert(5, rows[4])
        report = replay(join(rows))
        self.assertEqual(report.verdict, "inconsistent")
        self.assertTrue({"duplicate_result", "count_excess"} <= codes(report))

    def test_duplicated_traffic(self):
        rows = lines()
        rows.insert(40, rows[39])
        report = replay(join(rows))
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("duplicate_record", codes(report))

    def test_repeated_capture_of_a_whole_record(self):
        report = replay(retained() + retained())
        self.assertEqual(report.verdict, "inconsistent")
        self.assertTrue({"duplicate_start", "duplicate_header"} <= codes(report))

    def test_dropped_line_under_backpressure(self):
        rows = lines()
        del rows[9]
        report = replay(join(rows))
        self.assertEqual(report.verdict, "incomplete")
        self.assertIn("count_short", codes(report))

    def test_lost_bytes_merge_two_lines(self):
        rows = lines()
        rows[10:12] = [rows[10] + rows[11]]
        report = replay(join(rows))
        self.assertIn("malformed_line", codes(report))
        self.assertEqual(report.malformed[0]["line"], 11)
        self.assertIn(report.verdict, ("incomplete", "inconsistent"))
        self.assertIn(rows[10], [m["raw"] for m in report.malformed], "raw text survives")

    def test_undecodable_serial_bytes(self):
        data = bytearray(retained())
        data[300] = 0xFF
        report = replay(bytes(data))
        self.assertIn("malformed_line", codes(report))
        self.assertEqual(report.kinds["CORRUPT"], 1)

    def test_firmware_format_failure_line(self):
        rows = lines()
        rows[6] = "OUTPUT_FORMAT_ERROR; evidence incomplete"
        report = replay(join(rows))
        self.assertTrue({"format_error", "count_short"} <= codes(report))

    def test_dropped_admission_line(self):
        report = replay(join(lines()[1:]))
        self.assertEqual(report.verdict, "incomplete")
        self.assertEqual(codes(report), {"missing_start"})

    def test_empty_capture_and_failed_capture(self):
        self.assertEqual(codes(replay(b"", "ping")) & {"empty_capture", "missing_response"},
                         {"empty_capture", "missing_response"})
        report = replay(retained(), status="failed", error="bounded capture capacity exceeded")
        self.assertEqual(report.verdict, "incomplete")
        self.assertIn("capture_failed", codes(report))

    def test_duplicate_field_is_malformed_not_last_wins(self):
        record_line = evidence.parse_line(1, "STATS running=1 running=0 inhibited=0 rx=1 tx=1 dropped=0 "
                                             "errors=0 flags=00000000 stackFree=1")
        self.assertEqual(record_line.status, "malformed")
        self.assertIn("duplicate", record_line.reason)


class ReadRefusal(unittest.TestCase):
    def test_refused_upload_has_no_terminal(self):
        first = [result(1, "1000:00", size=4, data="78563412"), request(1000, "4000100000000000"),
                 report_frame(1500), reply(1500, "4300100078563412", 1000)]
        for completed in (0, 1):
            header = (f"EVIDENCE id=1 node=1 outcome=7 uncertain=1 lost=0 terminals={completed} "
                      f"traffic={3 * completed} gap=100 admission=IDS_EXHAUSTED step={completed + 1}")
            data = join(["IDENTITY admitted; finite experimental uploads; no retry", header,
                         *(first if completed else []), "END evidence retained; r=release"])
            report = replay(data, "identity1")
            self.assertEqual(report.verdict, "failed-evidence", report.errors)
            self.assertEqual(report.public()["read_refusal"], {"admission": "IDS_EXHAUSTED", "step": completed + 1})
            self.assertEqual((report.terminals, report.typed_successes, report.failed), (completed, completed, []))
            self.assertEqual(replay(data.replace(b"uncertain=1", b"uncertain=0"), "identity1").verdict,
                             "inconsistent")

    def test_contradictory_refusals(self):
        header = "EVIDENCE id=1 node=1 outcome=7 uncertain=1 lost=0 terminals=0 traffic=0 gap=100"
        for suffix in (" admission=INVALID", " step=1", " admission=INVALID step=2",
                       " admission=RESULTS_FULL step=1", " admission=ACCEPTED step=1"):
            self.assertEqual(evidence.parse_line(1, header + suffix).status, "malformed")
        failed = result(1, "1000:00", outcome=9, ack=0, possible=0, size=0, data="00000000")
        report = replay(join(["IDENTITY admitted; finite experimental uploads; no retry",
                              header.replace("terminals=0", "terminals=1") + " admission=INVALID step=2",
                              failed, "END evidence retained; r=release"]), "identity1")
        self.assertIn("failure_differs_from_terminal", codes(report))

    def test_owner_reason_is_distinct_from_a_completed_transfer(self):
        for line in (
            "EVIDENCE id=1 node=1 outcome=7 uncertain=1 lost=0 terminals=1 traffic=2 gap=100",
            "DISC_T node=1 slot=0 outcome=8 confidence=0 read=7 state=3 fields=1 uncertain=1 "
            "hb=1 hbp=200 boot=0 bootp=0 pdo=0 pdop=0 dup=0 unresolved=0 current=1 completed=300",
            "SOAK_OP n=1 t=300 node=1 op=1 local=1 kind=1 cursor=1 read=7 detail=1",
        ):
            record = evidence.parse_line(1, line + " admission=IDS_EXHAUSTED step=2")
            self.assertEqual(record.status, "parsed")
            self.assertEqual(record.extra, {})
            self.assertEqual((record.values["admission"], record.values["step"]), ("IDS_EXHAUSTED", 2))


class WrongRun(unittest.TestCase):
    def test_other_node_requested(self):
        report = replay(retained(), "motion-readiness2")
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("wrong_node", codes(report))

    def test_other_operation_expected(self):
        report = evidence.replay_bytes(retained(), {"command": MOTION1}, expect_operation=7)
        self.assertIn("wrong_operation", codes(report))

    def test_other_procedure_requested(self):
        report = replay(retained(), "raw1")
        self.assertEqual(report.verdict, "inconsistent")
        self.assertTrue({"wrong_procedure", "wrong_object_for_step"} <= codes(report))

    def test_request_byte_differs_from_command(self):
        self.assertIn("request_byte_mismatch", codes(replay(retained(), tx_hex="62")))

    def test_record_in_a_control_response(self):
        report = replay(retained(), "ping")
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("wrong_response", codes(report))

    def test_frames_from_the_other_node(self):
        rows = lines()
        for position, row in enumerate(rows):
            if row.startswith("TRAFFIC k=0"):
                rows[position] = row.replace("id=581", "id=582")
                break
        report = replay(join(rows))
        self.assertIn("wrong_channel", codes(report))
        request_rows = lines()
        for position, row in enumerate(request_rows):
            if row.startswith("TRAFFIC k=1"):
                request_rows[position] = row.replace("id=601", "id=602")
                break
        # The first request replaced by another node's: with no own request waiting, that frame reads as
        # other work on the interface, and the own reply and terminal it leaves behind have no request.
        report = replay(join(request_rows))
        self.assertEqual(report.verdict, "inconsistent")
        self.assertTrue({"stale_reply", "success_without_request"} <= codes(report))

    def test_other_channel_exchange_between_own_windows(self):
        # S2 soak 2026-12-11 (c001/0056-enable-n1): a record copies every frame on the interface, and the
        # console's supervision reads of absent node 3 (request and client abort on 0x603) fell between the
        # route's own exchanges. That is other work, not a wrong channel; inside an open own window it is not.
        def frame(p, data):
            return ("TRAFFIC k=1 p=%d id=603 ext=0 rtr=0 dlc=8 data=%s ok=1 exact=0 t=0 bounds=0 lo=0 hi=0"
                    % (p, data))

        def counted(rows, extra):
            return [row.replace("traffic=90", "traffic=%d" % (90 + extra)) for row in rows]

        rows = lines()
        self.assertTrue(rows[34].startswith("TRAFFIC k=0") and rows[35].startswith("TRAFFIC k=1"))
        between = counted(rows[:35] + [frame(195973500, "4018100200000000"), frame(195973600, "8018100200000405")]
                          + rows[35:], 2)
        report = replay(join(between))
        self.assertEqual((report.verdict, report.errors), ("complete", []))
        self.assertIn("foreign_channel_traffic", warnings(report))
        inside = counted(rows[:33] + [frame(195970500, "4018100200000000")] + rows[33:], 1)
        report = replay(join(inside))
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("wrong_channel", codes(report))

    def test_other_node_terminal_and_tail_requests_are_other_work(self):
        # Image R soak 2026-12-11 (c001/0083-enable-n1, retained): with node 3 declared and absent, a supervision
        # read of 1018:01 completed inside the enable route, so the record copied its terminal, and the next two
        # reads fell in the tail with no terminal. The enable passed (8437); the old replay called it damaged.
        capture = BENCH / "20261211-imgR-enable-n1"
        report = evidence.replay_capture(capture)
        self.assertEqual((report.verdict, report.errors, report.failed, report.uncertain), ("complete", [], [], []))
        self.assertTrue({"other_work_failed", "other_work_unclaimed"} <= warnings(report))
        data = (capture / "rx.bin").read_bytes()
        meta = json.loads((capture / "request.json").read_text(encoding="utf-8"))
        rows = data.decode("utf-8").splitlines()
        # A node the record names is a participant: as a move's observer, node 3's failure and unclaimed
        # requests judge the record again.
        plan = next(i for i, row in enumerate(rows) if row.startswith("TRIAL_PLAN "))
        observed = list(rows)
        observed[plan] += " obs=3"
        report = evidence.replay_bytes(join(observed), meta)
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("unmatched_request", codes(report))
        # The record's own node stays strict: its last request without its terminal is damage.
        last = max(i for i, row in enumerate(rows) if row.startswith("RESULT ") and row.endswith(" node=1"))
        cut = [row.replace("terminals=59", "terminals=58") for i, row in enumerate(rows) if i != last]
        report = evidence.replay_bytes(join(cut), meta)
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("unmatched_request", codes(report))

    def test_address_mismatch_between_terminal_and_step(self):
        rows = lines()
        rows[4] = rows[4].replace("object=6041:00", "object=6040:00")
        report = replay(join(rows))
        self.assertTrue({"wrong_object_for_step", "wrong_request_object"} <= codes(report))

    def test_subindex_mismatch_on_the_wire(self):
        rows = lines()
        position = next(i for i, row in enumerate(rows) if "data=437d600100000080" in row)
        rows[position] = rows[position].replace("437d600100000080", "437d600200000080")
        self.assertIn("stale_reply", codes(replay(join(rows))))

    def test_step_sequence(self):
        rows = lines()
        rows[4], rows[5] = rows[5], rows[4]
        self.assertIn("step_sequence", codes(replay(join(rows))))

    def test_terminal_width_and_bytes_are_checked_against_the_wire(self):
        rows = lines()
        rows[4] = rows[4].replace("size=2", "size=4")
        self.assertIn("terminal_width_differs_from_wire", codes(replay(join(rows))))
        rows = lines()
        rows[4] = rows[4].replace("data=37800000", "data=37810000")
        self.assertIn("terminal_bytes_differ_from_wire", codes(replay(join(rows))))
        rows = lines()
        rows[4] = rows[4].replace("data=37800000", "data=37800001")
        self.assertIn("bytes_beyond_actual_width", codes(replay(join(rows))))

    def test_header_and_end_disagreement(self):
        rows = lines()
        rows[-1] = rows[-1].replace("traffic=90", "traffic=91")
        self.assertIn("end_differs_from_header", codes(replay(join(rows))))


class StaleFrames(unittest.TestCase):
    def test_reply_of_an_earlier_step_in_this_window(self):
        terminal, frames = first_step_ok()
        second = result(2, "603f:00", size=2, data="00000000", admitted=2000, completed=2500)
        data = record(0, [terminal, second], frames + [
            request(2000, "403f600000000000"), reply(2100, "4f01100000000000", 2000),
            report_frame(2500), reply(2500, "4b3f600000000000", 2000)])
        report = replay(data)
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("stale_reply", codes(report))

    def test_reply_received_before_its_request_was_processed(self):
        terminal, frames = first_step_ok()
        frames[2] = frame(evidence.RX, 1500, 0x581, "4f01100000000000", bounds=(100, 200))
        report = replay(record(0, [terminal], frames))
        self.assertIn("stale_reply", codes(report))

    def test_reply_with_no_request_at_all(self):
        terminal, frames = first_step_ok()
        data = record(0, [terminal], [reply(900, "4f01100000000000", 800)] + frames)
        self.assertIn("stale_reply", codes(replay(data)))

    def test_second_reply_for_one_request(self):
        terminal, frames = first_step_ok()
        data = record(0, [terminal], frames + [reply(1500, "4f01100000000000", 1000)])
        self.assertIn("duplicate_reply", codes(replay(data)))

    def test_request_no_terminal_claims(self):
        terminal, frames = first_step_ok()
        data = record(0, [terminal], frames + [request(1700, "403f600000000000")])
        self.assertIn("unmatched_request", codes(replay(data)))

    def test_impossible_receive_bounds_and_time_reversal(self):
        terminal, frames = first_step_ok()
        frames[2] = frame(evidence.RX, 1500, 0x581, "4f01100000000000", bounds=(1400, 1300))
        self.assertIn("receive_bounds_invalid", codes(replay(record(0, [terminal], frames))))
        terminal, frames = first_step_ok()
        frames[1] = report_frame(900)
        self.assertIn("traffic_time_reversed", codes(replay(record(0, [terminal], frames))))


class FailedEvidence(unittest.TestCase):
    """Consistent failures stay separate from success and from damaged output."""

    def failing(self, failure, terminal, traffic):
        ok, frames = first_step_ok()
        return replay(record(failure, [ok, terminal], frames + traffic))

    def test_server_abort(self):
        report = self.failing(3, result(2, "603f:00", outcome=1, ack=0, uncertain=1, abort="06020000",
                                        size=0, data="00000000", admitted=2000, completed=2500),
                              [request(2000, "403f600000000000"), report_frame(2500),
                               reply(2500, "803f600000000206", 2000)])
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertEqual(report.failure_name, "SERVICE")
        self.assertEqual(report.failed[0]["outcome_name"], "SERVER_ABORT")
        self.assertEqual(report.failed[0]["abort"], "06020000")
        self.assertEqual(report.raw_uploads_successful, 1)
        self.assertEqual(report.typed_successes, 0)

    def test_abort_that_differs_from_the_wire(self):
        report = self.failing(3, result(2, "603f:00", outcome=1, ack=0, uncertain=1, abort="06090011",
                                        size=0, data="00000000", admitted=2000, completed=2500),
                              [request(2000, "403f600000000000"), report_frame(2500),
                               reply(2500, "803f600000000206", 2000)])
        self.assertIn("abort_differs_from_wire", codes(report))

    def test_timeout_keeps_uncertainty(self):
        report = self.failing(3, result(2, "603f:00", outcome=3, ack=0, uncertain=1, size=0,
                                        data="00000000", admitted=2000, completed=252000),
                              [request(2000, "403f600000000000"), report_frame(2500)])
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertEqual(report.failed[0]["outcome_name"], "TIMEOUT")
        self.assertEqual([item["step"] for item in report.uncertain], [2])

    def test_drive_reboot_during_a_transfer(self):
        boot = frame(evidence.RX, 2400, 0x701, "0000000000000000", dlc=1, bounds=(2300, 2350))
        report = self.failing(3, result(2, "603f:00", outcome=6, ack=0, uncertain=1, size=0,
                                        data="00000000", admitted=2000, completed=2500),
                              [request(2000, "403f600000000000"), report_frame(2100), boot])
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertEqual(report.failed[0]["outcome_name"], "REBOOT")
        log = evidence.Transitions()
        log.observe(report)
        boots = [e for e in log.entries if e["signal"] == "wire_state"]
        self.assertEqual((boots[0]["node"], boots[0]["to"], boots[0]["time_us"]), (1, "0x00", 2400))
        self.assertEqual(boots[0]["receive_bounds_us"], [2300, 2350])

    def test_controller_reset_during_a_record(self):
        rows = lines()[:20] + ["ESP-ROM:esp32s2-rc4-20191025", "rst:0xc (RTC_SW_CPU_RST),boot:0xa",
                               "S2_BENCH ready; UART115200; CAN disabled; p=ping c=start s=stats"]
        report = replay(join(rows))
        self.assertEqual(report.verdict, "incomplete")
        self.assertIn("target_boot_in_capture", warnings(report))
        log = evidence.Transitions()
        log.observe(report)
        self.assertTrue([e for e in log.entries if e["signal"] == "boot"])

    def test_uncertain_submission_with_no_final_report(self):
        report = self.failing(3, result(2, "6060:00", outcome=9, ack=0, uncertain=1, size=0,
                                        data="00000000", admitted=2000, completed=2500),
                              [request(2000, "4060600000000000")])
        self.assertEqual(report.verdict, "inconsistent")  # Step two of the inventory is 603f.
        self.assertIn("wrong_object_for_step", codes(report))
        report = self.failing(3, result(2, "603f:00", outcome=9, ack=0, uncertain=1, size=0,
                                        data="00000000", admitted=2000, completed=2500),
                              [request(2000, "403f600000000000")])
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertEqual(report.failed[0]["outcome_name"], "TRANSPORT_ERROR")
        self.assertIn("tx_report_not_copied", warnings(report))

    def test_failure_before_any_frame_left(self):
        ok, frames = first_step_ok()
        data = record(2, [ok, result(2, "603f:00", outcome=9, ack=0, possible=0, size=0, data="00000000",
                                     admitted=2000, completed=2100)], frames)
        report = replay(data)
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertEqual(report.uncertain, [])

    def test_incoherent_terminals(self):
        ok, frames = first_step_ok()
        cases = (result(1, "1001:00", size=1, data="00000000", uncertain=1, admitted=1000, completed=1500),
                 result(1, "1001:00", size=1, data="00000000", ack=0, admitted=1000, completed=1500))
        for terminal in cases:
            self.assertIn("terminal_incoherent", codes(replay(record(0, [terminal], frames))))
        publishing = result(1, "1001:00", outcome=3, ack=0, uncertain=1, size=1, data="05000000",
                            admitted=1000, completed=1500)
        self.assertIn("terminal_incoherent", codes(replay(record(3, [publishing], frames))))

    def test_header_cannot_hide_a_failed_terminal(self):
        ok, frames = first_step_ok()
        failed = result(2, "603f:00", outcome=3, ack=0, uncertain=1, size=0, data="00000000",
                        admitted=2000, completed=2500)
        report = replay(record(0, [ok, failed], frames + [request(2000, "403f600000000000"),
                                                          report_frame(2500)]))
        self.assertIn("failure_differs_from_terminal", codes(report))

    def test_no_result_may_follow_the_first_failure(self):
        ok, frames = first_step_ok()
        failed = result(2, "603f:00", outcome=3, ack=0, uncertain=1, size=0, data="00000000",
                        admitted=2000, completed=2500)
        later = result(3, "6041:00", admitted=3000, completed=3500)
        report = replay(record(3, [ok, failed, later], frames + [
            request(2000, "403f600000000000"), report_frame(2500), request(3000, "4041600000000000"),
            report_frame(3500), reply(3500, "4b41600037800000", 3000)]))
        self.assertIn("result_after_failure", codes(report))

    def test_short_success_is_not_a_complete_plan(self):
        ok, frames = first_step_ok()
        self.assertIn("plan_size_not_in_inventory", codes(replay(record(0, [ok], frames))))


_HISTORY_FULL = ((0x1001, 0, 1, 0), (0x603F, 0, 2, 0), (0x2100, 0, 2, 1), (0x2101, 0, 2, 0xA580),
                 (0x2102, 0, 2, 0xF008), (0x6041, 0, 2, 0x8037), (0x6061, 0, 1, 0), (0x6064, 0, 4, 0),
                 (0x606C, 0, 4, 0))
HISTORY_META = {"command": "readiness-history", "node": 1, "trial": 5, "line": "TH1,5,K1f3aceee",
                "status": "captured"}


def history_record(count, entries=(), extra=(), failure=0, why="none", summary=None, after=0):
    """A history route record in the firmware's format, with wire frames matching every terminal.
    Values are this test's, not any drive's. extra: 1003 entries read beyond the count. after: 603F
    in the closing read."""
    reads = list(_HISTORY_FULL) + [(0x1003, 0, 1, count)]
    reads += [(0x1003, n + 1, 4, value) for n, value in enumerate(tuple(entries) + tuple(extra))]
    if failure == 0:
        reads += [(0x1001, 0, 1, 0), (0x603F, 0, 2, after)]
    terminals, traffic = [], []
    for step, (index, subindex, width, value) in enumerate(reads, 1):
        mux = "%02x%02x%02x" % (index & 0xFF, index >> 8, subindex)
        data = value.to_bytes(4, "little").hex()
        sent = 1000 * step
        terminals.append(result(step, "%04x:%02x" % (index, subindex), size=width, data=data, admitted=sent,
                                completed=sent + 500))
        traffic += [frame(evidence.TX, sent, 0x601, "40" + mux + "00000000"), report_frame(sent + 500),
                    reply(sent + 500, "%02x" % (0x43 | (4 - width) << 2) + mux + data, sent)]
    if summary is None:
        summary = "TRIAL_HISTORY count=%d%s" % (count, "".join(" e%d=%08x" % (n + 1, value)
                                                                for n, value in enumerate(entries)))
    summaries = ["TRIAL_PLAN route=history node=1 trial=5 attended=0",
                 "TRIAL_RES stack0=9300 stack1=9100 heap0=60000 heap1=59000 heapMin=58000 largest=40000 gap=1000 "
                 "dropped=0 admission=0 started=10 completed=20 tec0=0 rec0=0 tec1=0 rec1=0",
                 "TRIAL_LAST passed=1 blocks=%s 1001=00 603f=%04x 2100=0001 6041=8037 6061=00 6064=0 606c=0" % (
                     ("01", after) if failure == 0 else ("1d", 0))]
    if summary:
        summaries.append(summary)
    rows = ["TRIAL admitted route=history node=1 trial=5 motion=0 case=0; finite typed route, no retry",
            "TRIAL id=5 node=1 route=history failure=%d why=%s lost=0 terminals=%d traffic=%d tail=0 tailLost=0 "
            "summaries=%d step=%d cycles=0 motion=0 case=0 unsettled=0 gap=1000 lossCancel=0" % (
                failure, why, len(terminals), len(traffic), len(summaries), 3 if failure == 0 else 1)]
    rows += summaries + terminals + traffic
    rows.append("END trial terminals=%d traffic=%d tail=0 tailLost=0 lost=0; r=release" % (
        len(terminals), len(traffic)))
    return join(rows)


class WordSevenEvidence(unittest.TestCase):
    @staticmethod
    def capture(*, possible=False, release_op=43, release_word=0, extra=False, speed=0,
                experiment=False, supplemental_failure=False, acknowledged_seven=True, refused=False,
                host_flags=None, lost_release=False, lost_uncertainty=False, word_seven_status=0x8033):
        terminals, traffic = [], []
        seq = {}
        def transfer(op, index, width, value, download=False, failed=False, sent=True):
            step = seq[op] = seq.get(op, 0) + 1
            at = (len(terminals) + 1) * 1000
            payload = value.to_bytes(4, "little").hex()
            mux = "%02x%02x00" % (index & 255, index >> 8)
            raw = result(step, "%04x:00" % index, outcome=3 if failed else 0, ack=int(not failed),
                         possible=int(sent), uncertain=int(failed and sent), size=0 if failed or download else width,
                         data="00000000" if download or failed else payload, admitted=at, completed=at + 500)
            terminals.append(raw.replace("RESULT ", "RESULT op=%d req=%d dir=%d node=1 " % (op, op, download)))
            if sent:
                form = "2b" if download else "40"
                traffic.extend([request(at, form + mux + (payload if download else "00000000")), report_frame(at + 500)])
                if not failed:
                    answer = "60" if download else "%02x" % (0x43 | (4 - width) << 2)
                    traffic.append(reply(at + 500, answer + mux + ("00000000" if download else payload), at))
        def cycle(op, status, monitor, rpm=0):
            for (index, _, width, _), value in zip(_HISTORY_FULL[2:], (monitor, 0, 0, status, 3, 42, rpm)):
                transfer(op, index, width, value)
        transfer(41, 0x6040, 2, 6, download=True)
        cycle(41, 0x8031, 0x11)
        transfer(41, 0x6040, 2, 7 if acknowledged_seven else 6, download=True)
        cycle(41, word_seven_status, 1, speed)
        switched_on = (word_seven_status & 7) == 3
        attempted = switched_on and not speed
        if attempted:
            transfer(41, 0x6040, 2, 15, download=True, failed=True, sent=possible)
        transfer(42, 0x1001, 1, 0)
        transfer(42, 0x603f, 2, 0, failed=supplemental_failure)
        transfer(42, 0x2500, 2, 1)
        if not refused:
            transfer(release_op, 0x6040, 2, release_word, download=True, failed=lost_release)
            if not lost_release:
                cycle(release_op, 0x8050, 0x11, 1711)
        if extra:
            transfer(release_op, 0x6040, 2, 0, download=True)
        summaries = [
            "TRIAL_PLAN route=velocity node=1 trial=5 attended=1",
            "TRIAL_VELOCITY own=1 state=3 phase=3 outcome=5 first=5 int=1 setup=1 exec=%d completion=0 "
            "stop=0 sexec=0 uncertain=1 effects=1 needs=1 fenced=1 running=0 cycles=2 polls=0 "
            "op=41 sop=0 rpm=60 code=1 detail=1" % (3 if possible else 0),
            "TRIAL_VELOCITY_TIME started=1 due=300000 deadline=600000 stopAt=0 serviced=17100 smask=7 cmask=%d" % (7 if attempted else 3),
            "TRIAL_GUARD state=4 enableOp=41 releaseOp=43 code=0 detail=0 releaseOutcome=1 "
            "releaseExec=1 uncertain=0 experiments=%d switchedOn=%d" % (2 if experiment else 0, switched_on),
        ]
        if lost_release:
            summaries[-1] = ("TRIAL_GUARD state=4 enableOp=41 releaseOp=43 code=1 detail=2 releaseOutcome=12 "
                             "releaseExec=3 uncertain=%d experiments=0 switchedOn=1" % (not lost_uncertainty))
        if refused:
            summaries[-1] = ("TRIAL_GUARD state=2 enableOp=41 releaseOp=0 code=1 detail=3 releaseOutcome=0 "
                             "releaseExec=0 uncertain=0 experiments=0 switchedOn=1")
        rows = ["TRIAL id=5 node=1 route=velocity failure=3 why=velocity lost=0 terminals=%d traffic=%d "
                "tail=0 tailLost=0 summaries=%d step=3 cycles=2 motion=1 case=0 unsettled=0 gap=1000" %
                (len(terminals), len(traffic), len(summaries))]
        rows += summaries + terminals + traffic
        rows.append("END trial terminals=%d traffic=%d tail=0 tailLost=0 lost=0; r=release" %
                    (len(terminals), len(traffic)))
        meta = {}
        if host_flags is not None:
            import zlib
            fields = ["1", "5", "1"] + ["0"] * 19 + ([str(host_flags)] if host_flags else [])
            body = "TV" + ",".join(fields)
            meta["line"] = "%s,K%08x" % (body, zlib.crc32(body.encode("ascii")))
        return evidence.replay_bytes(join(rows), meta)

    def test_separate_release_after_proved_unsent_word_fifteen(self):
        report = self.capture()
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertEqual(len(report.failed), 1)  # The release does not promote the failed enable.

    def test_no_other_work_or_possible_final_enable_is_excused(self):
        for changes in ({"possible": True}, {"release_op": 45}, {"release_word": 6}, {"extra": True},
                        {"acknowledged_seven": False}, {"supplemental_failure": True}, {"speed": 171}):
            with self.subTest(changes=changes):
                self.assertIn("guard_evidence", codes(self.capture(**changes)))

    def test_lost_release_remains_a_separate_uncertain_failure(self):
        report = self.capture(lost_release=True)
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertEqual([r["possible"] for r in report.failed], [False, True])
        self.assertIn("guard_evidence", codes(self.capture(lost_release=True, lost_uncertainty=True)))

    def test_word_zero_with_reported_speed_requires_experiment(self):
        report = self.capture(speed=171, experiment=True, host_flags=2)
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertIn("request_byte_mismatch", codes(self.capture(speed=171, experiment=True, host_flags=0)))
        refused = self.capture(speed=171, refused=True)
        self.assertEqual(refused.verdict, "failed-evidence", refused.errors)

    def test_matched_release_word_precedes_experiment(self):
        options = dict(word_seven_status=0x8010, experiment=True, host_flags=2)
        report = self.capture(release_word=0x0080, **options)
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertIn("guard_evidence", codes(self.capture(release_word=0, **options)))


class TrialHistory(unittest.TestCase):
    """The history route: a plan as long as its own 1003:00 says, and a summary that is its terminals."""

    def test_complete_records_for_each_count(self):
        for count in range(5):
            entries = [0x1234, 0xFF007531, 0x0BADF00D, 0x80000001][:count]
            report = evidence.replay_bytes(history_record(count, entries, after=0x7531), HISTORY_META)
            self.assertEqual(report.verdict, "complete", (count, report.errors))
            self.assertTrue(report.inventory_checked)
            self.assertEqual(report.terminals, 12 + count)
            self.assertEqual((report.unknown, report.unknown_fields, report.malformed), ([], [], []))
            summary = [r for r in report.records if r.kind == "TRIAL_HISTORY"][0]
            self.assertEqual(summary.values, dict({"count": count},
                                                  **{"e%d" % (n + 1): v for n, v in enumerate(entries)}))

    def test_an_entry_past_the_count_is_off_plan(self):
        report = evidence.replay_bytes(history_record(1, [0x1234], extra=[0x5678]), HISTORY_META)
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("wrong_object_for_step", codes(report))
        self.assertIn("history_differs_from_terminals", codes(report))

    def test_summary_must_be_the_record_terminals(self):
        changed = "TRIAL_HISTORY count=2 e1=00001234 e2=ff007532"
        report = evidence.replay_bytes(history_record(2, [0x1234, 0xFF007531], summary=changed), HISTORY_META)
        self.assertEqual(report.verdict, "inconsistent")
        self.assertEqual(codes(report), {"history_differs_from_terminals"})
        for line in ("TRIAL_HISTORY count=2 e1=00001234", "TRIAL_HISTORY count=1 e2=00001234",
                     "TRIAL_HISTORY count=5 e1=1 e2=2 e3=3 e4=4"):
            report = evidence.replay_bytes(history_record(2, [0x1234, 0xFF007531], summary=line), HISTORY_META)
            self.assertIn("history_count_mismatch", codes(report), line)
            self.assertEqual(report.verdict, "inconsistent", line)

    def test_count_above_four_is_failed_evidence(self):
        # The typed read refuses a count above four after 1003:00: no entry, no summary, nothing after.
        report = evidence.replay_bytes(history_record(5, failure=3, why="read", summary=""), HISTORY_META)
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertEqual((report.failure_name, report.terminals), ("SERVICE", 10))
        self.assertNotIn("TRIAL_HISTORY", report.kinds)

    def test_record_pinned_to_its_request(self):
        data = history_record(1, [0x1234])
        report = evidence.replay_bytes(data, dict(HISTORY_META, command="readiness-actions"))
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("wrong_procedure", codes(report))
        self.assertIn("wrong_node", codes(evidence.replay_bytes(data, dict(HISTORY_META, node=2))))
        self.assertEqual(evidence.TRIAL_ROUTES["readiness-history"], "history")


class ClearMethod(unittest.TestCase):
    """clear-alarm from protocol 10 names one method throughout: request.json, the plan, the context, its kept
    writes and its download terminals. The lines are the firmware's formats; the values are this test's."""
    PLAN = "TRIAL_PLAN route=clear-alarm node=1 trial=5323 attended=1 deadline=3000 interval=500"
    CLEAR = ("TRIAL_CLEAR own=%d kind=1 state=2 outcome=1 exec=1 completion=1 uncertain=0 effects=1 one=0 "
             "coords=0 final=1 observations=1 op=14 blocked=0")
    STEP = "TRIAL_CLEAR_STEP slot=%d present=1 object=%s value=%04x outcome=0 ack=1 possible=1 uncertain=0"
    RESULT = ("RESULT op=14 req=14 oreq=56 step=%d object=%s dir=1 outcome=0 ack=1 possible=1 uncertain=0 "
              "abort=00000000 cleanup=0 size=0 data=00000000 admitted=15455976 completed=15458976 ne=1 reason=0 "
              "st=3f node=1")
    OBJECT = (("2301:00", 1), ("2301:00", 0))
    CONTROL = (("6040:00", 0x80), ("6040:00", 0))

    def problems(self, plan, context, writes, meta, own=1, terminals=True):
        lines = [self.PLAN + ("" if plan is None else " method=%d" % plan),
                 self.CLEAR % own + ("" if context is None else " method=%d" % context)]
        lines += [self.STEP % (slot, name, value) for slot, (name, value) in enumerate(writes)]
        if terminals:
            lines += [self.RESULT % (slot + 1, name) for slot, (name, _) in enumerate(writes)]
        records = [evidence.parse_line(number, text) for number, text in enumerate(lines, 1)]
        self.assertTrue(all(r.status == "parsed" for r in records), [r.raw for r in records if r.status != "parsed"])
        report = evidence.Report(path="clear")
        evidence._check_clear_method(report, records, meta)
        return codes(report)

    def test_one_method_throughout(self):
        self.assertEqual(self.problems(1, 0, self.OBJECT, {"clear_method": "2301"}), set())
        self.assertEqual(self.problems(2, 1, self.CONTROL, {"clear_method": "controlword"}), set())
        # A transcript replay carries no request.json method: the record still agrees with itself.
        self.assertEqual(self.problems(2, 1, self.CONTROL, {}), set())

    def test_any_disagreement_is_named(self):
        self.assertEqual(self.problems(2, 1, self.CONTROL, {"clear_method": "2301"}), {"clear_method_differs"})
        self.assertEqual(self.problems(3, 2, self.CONTROL, {}), {"clear_method_differs"})
        self.assertEqual(self.problems(2, 0, self.CONTROL, {}), {"clear_method_differs"})
        self.assertEqual(self.problems(2, 1, self.OBJECT, {}), {"clear_write_differs"})
        self.assertEqual(self.problems(1, 0, (("2301:00", 1), ("2301:00", 1)), {}), {"clear_write_differs"})
        self.assertEqual(self.problems(1, 0, (("6040:00", 0x80), ("6040:00", 0)), {}), {"clear_write_differs"})
        # A download of another object among the terminals, whatever the context says.
        self.assertEqual(self.problems(2, 1, self.OBJECT, {}, own=0), {"clear_write_differs"})

    def test_earlier_records_and_foreign_contexts(self):
        # Protocol 9 records name no method and are not judged; a request that names one needs the plan's.
        self.assertEqual(self.problems(None, None, self.OBJECT, {}), set())
        self.assertEqual(self.problems(None, None, self.OBJECT, {"clear_method": "2301"}), {"clear_method_missing"})
        # own=0: the context and its kept steps are an earlier clear's, and this request wrote nothing.
        self.assertEqual(self.problems(2, 0, self.OBJECT, {}, own=0, terminals=False), set())


class ControlwordRecord(unittest.TestCase):
    """controlword (protocol 11): TRIAL_CONTROLWORD repeats its record's own evidence, the plan's reviewed word, the
    one 6040 request, its terminal, the cycle lines and the mark. The lines are the firmware's formats (BenchRoute.cpp);
    the values are this test's, never a drive's."""
    PLAN = "TRIAL_PLAN route=controlword node=1 trial=40 attended=1 word=%04x cycles=%d interval=500"
    SUMMARY = ("TRIAL_CONTROLWORD word=%04x tx=%s written=1 outcome=0 ack=1 uncertain=0 abort=00000000 cycles=%d "
               "marked=%d enabled=%d moving=%d alert=%d")
    CYCLE = ("TRIAL_CONTROLWORD_CYCLE which=%d us=%d blocks=1c 2100=0011 6041=%04x 6061=03 6064=6761 606c=%d "
             "enabled=%d moving=%d")
    RESULT = ("RESULT op=14 req=14 oreq=56 step=1 object=6040:00 dir=1 outcome=0 ack=1 possible=1 uncertain=0 "
              "abort=00000000 cleanup=0 size=0 data=00000000 admitted=15455976 completed=15458976 ne=1 reason=0 "
              "st=3f node=1")

    def problems(self, word=6, cycles=((0x8011, 0), (0x8011, 0)), marked=0, enabled=0, moving=0, alert=None,
                 tx=None, wire=1, plan=None, marks=None):
        request = "2b406000" + (word & 0xFFFF).to_bytes(2, "little").hex() + "0000"
        lines = [self.PLAN % (word if plan is None else plan, len(cycles)),
                 self.SUMMARY % (word, tx or request, len(cycles), marked, enabled, moving,
                                 int(bool(marked)) if alert is None else alert)]
        for which, (status, velocity) in enumerate(cycles, 1):
            bits = marks[which - 1] if marks else (int(bool(status & 6)), int(bool(velocity)))
            lines.append(self.CYCLE % ((which, 1000 * which, status, velocity) + bits))
        lines.append(self.RESULT)
        lines += [frame(evidence.TX, 15455976, 0x601, request)] * wire
        records = [evidence.parse_line(number, text) for number, text in enumerate(lines, 1)]
        self.assertTrue(all(r.status == "parsed" and not r.extra for r in records),
                        [(r.raw, r.reason, r.extra) for r in records if r.status != "parsed" or r.extra])
        report = evidence.Report(path="controlword")
        evidence._check_controlword(report, records[1], records)
        return codes(report)

    def test_reviewed_words_and_marks_agree(self):
        self.assertEqual(evidence.CONTROLWORDS, frozenset((0x0000, 0x0006, 0x000B, 0x0080)))
        self.assertEqual(evidence.TRIAL_ROUTES["controlword"], "controlword")
        for word in sorted(evidence.CONTROLWORDS):
            self.assertEqual(self.problems(word), set(), word)
        # The first marked read ends the record: a cycle that reports switched on or enabled, one with 606C, and the
        # final read after every cycle (cycles + 1, with no cycle line of its own).
        self.assertEqual(self.problems(0x80, ((0x8037, 0),), marked=1, enabled=1), set())
        self.assertEqual(self.problems(0x0B, ((0x8011, 0), (0x8010, -30)), marked=2, moving=1), set())
        self.assertEqual(self.problems(6, ((0x8011, 0), (0x8011, 0)), marked=3, moving=1), set())
        # Low bits 001 (ready to switch on) is no mark.
        self.assertEqual(self.problems(6, ((0x8031, 0),)), set())

    def test_any_disagreement_is_named(self):
        differs = {"controlword_differs_from_record"}
        self.assertEqual(self.problems(6, tx="2b4060000f000000"), differs)  # Another request in the summary.
        self.assertEqual(self.problems(6, plan=0x0B), differs)               # Another word in the plan.
        for word in (0x0007, 0x000F, 0x001F, 0x010F, 0x0001):                # Never a reviewed word.
            self.assertEqual(self.problems(word), differs, word)
        self.assertEqual(self.problems(6, wire=2), differs)                  # A second 6040 request.
        self.assertEqual(self.problems(0x80, ((0x8037, 0),), marked=1, enabled=1, alert=0), differs)
        self.assertEqual(self.problems(0x80, ((0x8037, 0),)), differs)       # An enabled cycle left unmarked.
        self.assertEqual(self.problems(6, ((0x8011, 0), (0x8037, 0))), differs)
        self.assertEqual(self.problems(0x80, ((0x8037, 0), (0x8037, 0)), marked=1, enabled=1), differs)  # Not ended.
        self.assertEqual(self.problems(6, ((0x8011, 0),), marks=((1, 0),)), differs)  # Marks against the values.
        self.assertEqual(self.problems(6, ((0x8011, 0),), marked=2, enabled=0, moving=0), differs)

    def test_inventory_follows_the_record_cycles(self):
        def results(objects):
            return [mock.Mock(values={"object": list(item[:2])}) for item in objects]
        full, image = evidence._FULL, evidence._IMAGE
        word = ((0x6040, 0, 2),)
        for cycles in (1, 3, 10):
            rows, sizes = evidence._trial_controlword(results(full + word + image * cycles + full))
            self.assertEqual((rows, sizes), (full + word + image * cycles + full, (19 + 7 * cycles,)))
        # Marked at its first cycle: a prefix of the plan, which a failed record may be.
        rows, _ = evidence._trial_controlword(results(full + word + image))
        self.assertEqual(rows[:17], full + word + image)
        # No cycle: no successful plan size.
        self.assertEqual(evidence._trial_controlword(results(full + word))[1], ())


class ReverseProbeRecord(unittest.TestCase):
    """Protocol 12 (prompt 59 item 4): a velocity record names its reverse probe in TRIAL_PLAN (reverse) and
    TRIAL_VELOCITY_EVIDENCE (reverseProbe, beside reverse, the qualification, always 0), and its signed rate in
    TRIAL_VELOCITY and its samples. The lines are BenchRoute's format with this test's numbers, never a drive's."""
    PLAN = ("TRIAL_PLAN route=velocity node=1 trial=2 attended=1 rpm=6 up=200 down=200 dur=12000 interval=5000 "
            "deadline=15500 kind=1 probe=0 reverse=1")
    EVIDENCE = ("TRIAL_VELOCITY_EVIDENCE record=351 layout=2 gate=2 start=0 stop=0 kind=1 max=6 reverse=0 "
                "modeChange=0 dt=00040192 hw=0012 sw=0034 vid=00000300 pc=00008605 rev=00010001 mc=0086 fc=0123 "
                "probe=0 reverseProbe=1")
    RUN = ("TRIAL_VELOCITY own=1 state=3 phase=5 outcome=12 first=12 int=0 setup=1 exec=1 completion=1 stop=1 "
           "sexec=1 uncertain=0 effects=1 needs=0 fenced=0 running=0 cycles=3 polls=0 op=9 sop=10 rpm=-6 code=1 "
           "detail=4")
    SAMPLE = ("TRIAL_VELOCITY_SAMPLE which=4 present=1 cycle=3 status=4037 monitor=0004 mode=03 position=0 "
              "velocity=-6 lo=10 hi=20")

    def parsed(self, text):
        record = evidence.parse_line(1, text)
        self.assertEqual((record.status, record.extra), ("parsed", {}), (text, record.reason))
        return record.values

    def test_reverse_fields_parse_with_their_signs(self):
        plan = self.parsed(self.PLAN)
        self.assertEqual((plan["route"], plan["rpm"], plan["probe"], plan["reverse"]), ("velocity", 6, 0, 1))
        record = self.parsed(self.EVIDENCE)
        self.assertEqual((record["reverse"], record["reverseProbe"], record["probe"], record["max"]), (0, 1, 0, 6))
        self.assertEqual(self.parsed(self.RUN)["rpm"], -6)
        self.assertEqual(self.parsed(self.SAMPLE)["velocity"], -6)

    def test_earlier_records_have_no_reverse_field(self):
        # Protocol 9 to 11 records end in probe=; nothing about them changes.
        plan = self.parsed(self.PLAN.replace(" reverse=1", ""))
        self.assertNotIn("reverse", plan)
        record = self.parsed(self.EVIDENCE.replace(" reverseProbe=1", ""))
        self.assertNotIn("reverseProbe", record)
        self.assertEqual(record["reverse"], 0)

    def test_a_reverse_field_is_a_flag(self):
        for text in (self.PLAN.replace(" reverse=1", " reverse=2"), self.PLAN.replace(" reverse=1", " reverse=-1"),
                     self.EVIDENCE.replace(" reverseProbe=1", " reverseProbe=2"),
                     self.EVIDENCE + " reverseProbe=0"):
            self.assertEqual(evidence.parse_line(1, text).status, "malformed", text)


class PairedArmingRecord(unittest.TestCase):
    """Protocol 16: a paired arming's first node's check, then the other node's reads with their own node=."""

    PAIR = "TRIAL_PAIR_CHECK node=1 passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8037 6061=01 6064=0 606c=0"
    CHECK = "TRIAL_CHECK passed=1 blocks=1d 1001=00 603f=0000 2100=0001 6041=8037 6061=01 6064=-5 606c=0 node=2"
    LAST = "TRIAL_LAST passed=1 blocks=1d 1001=00 603f=0000 2100=0011 6041=8037 6061=01 6064=-5 606c=0 node=2"

    def parsed(self, text):
        record = evidence.parse_line(1, text)
        self.assertEqual((record.status, record.extra), ("parsed", {}), (text, record.reason))
        return record

    def test_both_nodes_reads_parse_as_summaries_with_their_node(self):
        records = [self.parsed(text) for text in (self.PAIR, self.CHECK, self.LAST)]
        self.assertEqual([r.role for r in records], ["summary"] * 3)
        self.assertEqual([r.values["node"] for r in records], [1, 2, 2])
        self.assertEqual(records[1].values["6064"], -5)
        # The other node's TRIAL_LAST signals file under node 2, the pair check's under node 1.
        self.assertTrue(records[0].row.per_node and records[2].row.per_node)

    def test_single_node_reads_keep_their_grammar(self):
        self.assertNotIn("node", self.parsed(self.CHECK.replace(" node=2", "")).values)
        self.assertEqual(evidence.parse_line(1, self.PAIR.replace("node=1 ", "")).status, "malformed")


class LoopRecord(unittest.TestCase):
    """Protocol 13 (backlog S21): a loop record's TRIAL_CONTROL_GROUP lines hold 2500 and 2501 raw in decimal, and
    TRIAL_LOOP the 2500 download's terminal. The lines are BenchRoute's format with this test's numbers, never a
    drive's."""
    PLAN = "TRIAL_PLAN route=loop node=1 trial=2 attended=1 value=1"
    GROUP = "TRIAL_CONTROL_GROUP which=0 present=1 2500=2 2501=4000"
    LOOP = "TRIAL_LOOP requested=1 written=1 outcome=0 ack=1 uncertain=0 abort=06090030"

    def parsed(self, text):
        record = evidence.parse_line(1, text)
        self.assertEqual((record.status, record.extra), ("parsed", {}), (text, record.reason))
        return record

    def test_lines_parse_as_their_own_rows(self):
        self.assertEqual(self.parsed(self.PLAN).values["value"], 1)
        group = self.parsed(self.GROUP)
        # Not TRIAL_CONTROL, whose head is a prefix of the name but not of the line.
        self.assertEqual((group.kind, group.values), ("TRIAL_CONTROL_GROUP",
                                                      {"which": 0, "present": 1, "2500": 2, "2501": 4000}))
        loop = self.parsed(self.LOOP)
        self.assertEqual((loop.kind, loop.values["requested"], loop.values["abort"]), ("TRIAL_LOOP", 1, 0x06090030))
        # Outcome 255 while no terminal settled; an undocumented stored 2500 word stays raw.
        self.assertEqual(self.parsed(self.LOOP.replace("outcome=0", "outcome=255")).values["outcome"], 255)
        self.assertEqual(self.parsed(self.GROUP.replace("2500=2", "2500=65535")).values["2500"], 65535)

    def test_malformed_lines_are_named(self):
        for text in (self.GROUP.replace("present=1", "present=2"), self.GROUP.replace("2501=4000", "2501=0fa0"),
                     self.GROUP.replace(" 2501=4000", ""), self.LOOP.replace("written=1", "written=2"),
                     self.LOOP.replace("abort=06090030", "abort=x")):
            self.assertEqual(evidence.parse_line(1, text).status, "malformed", text)

    def test_route_is_a_slot_step_trial(self):
        self.assertEqual(evidence.TRIAL_ROUTES["loop"], "loop")
        self.assertIn("loop", evidence.SLOT_STEP_ROUTES)
        self.assertEqual(evidence.EXPECTED["loop"].family, "TRIAL")


class TraceLoss(unittest.TestCase):
    def test_trace_saturation_is_failed_evidence(self):
        ok, frames = first_step_ok()
        report = replay(record(5, [ok], frames, lost=1))
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertEqual(report.failure_name, "EVIDENCE_LOSS")
        self.assertTrue(report.trace_lost)
        self.assertIn("trace_saturated", warnings(report))

    def test_reported_success_with_lost_trace_is_contradictory(self):
        ok, frames = first_step_ok()
        report = replay(record(0, [ok], frames, lost=1))
        self.assertIn("failure_differs_from_terminal", codes(report))

    def test_lost_trace_cannot_be_accused_by_traffic_matching(self):
        # The request frame is missing from the copied traffic. With lost=1 the record said so itself.
        ok, frames = first_step_ok()
        report = replay(record(5, [ok], frames[1:], lost=1))
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertIn("success_without_request", warnings(report))
        self.assertEqual(codes(report), set())
        self.assertEqual(replay(record(5, [ok], frames[1:])).verdict, "inconsistent")
        self.assertEqual(replay(record(0, [ok], frames[1:], lost=1)).verdict, "inconsistent")

    def test_tail_overflow_is_visible(self):
        rows = lines()
        rows[1] = rows[1].replace("tailLost=0", "tailLost=1")
        rows[-1] = rows[-1].replace("tailLost=0", "tailLost=1")
        report = replay(join(rows))
        self.assertTrue(report.tail_lost)
        self.assertIn("tail_saturated", warnings(report))

    def test_end_may_extend_but_not_reduce_the_tail(self):
        rows = lines()
        rows[1] = rows[1].replace("tail=0", "tail=2")
        self.assertIn("count_short", codes(replay(join(rows))))


class Grammar(unittest.TestCase):
    def test_trial_node_counters_preserve_rebound_ids(self):
        prefix = ("TRIAL_NODES gap=20 n1rx=3 n1unmatched=1 n2rx=5 n2unmatched=0 "
                  "dropped0=0 dropped1=0 unmatched0=0 unmatched1=1 lost0=0 lost1=0")
        for suffix, nodes in (("", (None, None)), (" n1=7 n2=41", (7, 41))):
            row = evidence.parse_line(1, prefix + suffix)
            self.assertEqual((row.status, row.extra), ("parsed", {}))
            self.assertEqual((row.values.get("n1"), row.values.get("n2")), nodes)
            self.assertEqual((row.values["n1rx"], row.values["n2rx"]), (3, 5))

    def test_unknown_kind_is_preserved_and_counted(self):
        rows = lines()
        rows.insert(3, "TWAI_ISR depth=3 lost=0")
        report = replay(join(rows))
        self.assertEqual(report.kinds["UNKNOWN"], 1)
        self.assertEqual(report.unknown, [{"line": 4, "raw": "TWAI_ISR depth=3 lost=0"}])
        self.assertEqual(report.verdict, "complete", "a new diagnostic line must not fail old checks")

    def test_unknown_field_on_a_known_kind_is_preserved(self):
        rows = lines()
        rows[1] = rows[1] + " queueHigh=3"
        report = replay(join(rows))
        self.assertEqual(report.unknown_fields, [{"line": 2, "fields": {"queueHigh": "3"}}])
        self.assertEqual(report.verdict, "complete")

    def test_a_new_kind_needs_one_row(self):
        row = evidence.Row("QUEUE", "QUEUE ", "response", "high:u p:u", "p", (("health", "high"),))
        rows = lines()
        rows.insert(3, "QUEUE high=4 p=11")
        with mock.patch.object(evidence, "GRAMMAR", evidence.GRAMMAR + (row,)):
            report = evidence.replay_bytes(join(rows), {})
        self.assertEqual((report.kinds["QUEUE"], report.kinds["UNKNOWN"]), (1, 0))
        log = evidence.Transitions()
        log.observe(report)
        entry = [e for e in log.entries if e["signal"] == "high"][0]
        self.assertEqual((entry["to"], entry["time_us"]), (4, 11))

    def test_epochs_are_checked_only_where_emitted(self):
        rows = lines()
        rows = [r + " epoch=3" if r.startswith("TRAFFIC") else r for r in rows]
        report = replay(join(rows))
        self.assertEqual(report.epochs, [3])
        self.assertEqual(report.verdict, "complete")
        position = next(i for i, r in enumerate(rows) if r.startswith("TRAFFIC k=1")) + 30
        rows[position] = rows[position].replace("epoch=3", "epoch=4")
        report = replay(join(rows))
        self.assertIn("epoch_changed", codes(report))

    def test_reply_forms(self):
        self.assertEqual(evidence.sdo_reply(bytes.fromhex("4f01100000000000")), ("upload", 1))
        self.assertEqual(evidence.sdo_reply(bytes.fromhex("4b01100000000000")), ("upload", 2))
        self.assertEqual(evidence.sdo_reply(bytes.fromhex("4701100000000000")), ("upload", 3))
        self.assertEqual(evidence.sdo_reply(bytes.fromhex("4301100000000000")), ("upload", 4))
        self.assertEqual(evidence.sdo_reply(bytes.fromhex("4201100000000000")), ("upload_unsized", 4))
        self.assertEqual(evidence.sdo_reply(bytes.fromhex("4101100004000000")), ("upload_segmented", None))
        self.assertEqual(evidence.sdo_reply(bytes.fromhex("6001100000000000")), ("download_ack", 0))
        self.assertEqual(evidence.sdo_reply(bytes.fromhex("8001100000000206")), ("abort", None))


class TransitionLog(unittest.TestCase):
    def session(self, *names):
        return evidence.replay_session([BENCH / name for name in names])

    def test_retained_session_in_order(self):
        reports, entries, problems = self.session(
            "20261102-final-ping", "20261102-final-start", "20261102-final-node1",
            "20261102-final-release1", "20261102-final-node2", "20261102-final-stats")
        self.assertEqual(problems, [])
        self.assertEqual([e["seq"] for e in entries], list(range(1, len(entries) + 1)))
        status = [e for e in entries if e["signal"] == "statusword_6041"]
        self.assertEqual([(e["node"], e["to"], e["from"], e["time_us"]) for e in status],
                         [(1, "0x8037", None, 195982974), (2, "0x8037", None, 208348974)])
        self.assertIn("RESULT step=3 object=6041:00", status[0]["raw"])
        running = [(e["from"], e["to"]) for e in entries if e["signal"] == "running"]
        self.assertEqual(running, [(None, 0), (0, 1)], "controller started between ping and stats")
        self.assertEqual([e["to"] for e in entries if e["signal"] == "silent"], [1])

    def test_retained_drive_power_cycle_boundary(self):
        _, entries, _ = self.session("20261102-nmt-pdo-boot-watch")
        wire = [(e["node"], e["from"], e["to"], e["time_us"]) for e in entries if e["signal"] == "wire_state"]
        self.assertIn((1, "0x7f", "0x00", 509803962), wire)
        self.assertIn((2, None, "0x00", 509793962), wire)
        epoch = [(e["node"], e["from"], e["to"]) for e in entries if e["signal"] == "epoch"]
        self.assertEqual(epoch, [(1, None, 1), (2, None, 1), (1, 1, 2), (2, 1, 2)])
        producer = [(e["node"], e["to"]) for e in entries if e["signal"] == "producerKnown"]
        self.assertIn((1, 0), producer)

    def test_unchanged_values_add_nothing_and_changes_keep_raw_values(self):
        log = evidence.Transitions()
        rows = lines()
        log.observe(replay(join(rows)))
        count = len(log.entries)
        log.observe(replay(join(rows)))
        self.assertEqual(len(log.entries), count)
        changed = join([r.replace("data=37800000", "data=37020000") for r in rows])
        changed = changed.replace(b"data=4b41600037800000", b"data=4b41600037020000")
        log.observe(replay(changed))
        entry = log.entries[-1]
        self.assertEqual((entry["signal"], entry["from"], entry["to"]), ("statusword_6041", "0x8037", "0x0237"))
        self.assertIn("data=37020000", entry["raw"])

    def test_failure_controller_and_recovery_records_are_transitions(self):
        ok, frames = first_step_ok()
        failed = result(2, "603f:00", outcome=3, ack=0, uncertain=1, size=0, data="00000000",
                        admitted=2000, completed=2500)
        tail = [frame(evidence.CONTROLLER, 2600, 0, "0" * 16, label="TAIL", extra=" ctrl=BUS_OFF"),
                frame(evidence.RECOVERY, 2700, 0, "0" * 16, label="TAIL", extra=" rec=RETIRED"),
                frame(evidence.TX_REPORT, 2800, 0, "0" * 16, ok=0, label="TAIL")]
        report = replay(record(3, [ok, failed], frames + [request(2000, "403f600000000000")], tail=tail))
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        log = evidence.Transitions()
        log.observe(report)
        found = {(e["category"], e["signal"], e["to"]) for e in log.entries}
        self.assertTrue({("controller", "controller_state", "BUS_OFF"), ("controller", "recovery", "RETIRED"),
                         ("controller", "tx_report_ok", 0), ("health", "sdo_outcome", 3),
                         ("health", "effect_uncertain", 1), ("health", "failure", 3)} <= found)

    def test_move_and_its_stop_keep_separate_results(self):
        """A move record with its planned stop: each result has its own signal, never one key."""
        sample = ("TRIAL_MOVE_SAMPLE which=%d present=1 cycle=1 status=9037 monitor=0004 mode=01 feedback=1 "
                  "position=3 velocity=1 lo=10 hi=20")
        rows = ["TRIAL admitted route=move node=1 trial=7 motion=2 case=1; finite typed route, no retry",
                "TRIAL id=7 node=1 route=move failure=0 why=none lost=0 terminals=0 traffic=0 tail=0 tailLost=0 "
                "summaries=12 step=3 cycles=1 motion=2 case=1 unsettled=0 gap=1000 lossCancel=0",
                "TRIAL_PLAN route=move node=1 trial=7 attended=1 sp=0 target=16 rpm=1 up=1000 down=1000 "
                "deadline=10000 interval=1000 kind=1 after=1 sd=2000 be=0 si=500",
                "TRIAL_RES stack0=9300 stack1=9100 heap0=60000 heap1=59000 heapMin=58000 largest=40000 gap=1000 "
                "dropped=0 admission=0 started=10 completed=20",
                "TRIAL_EVIDENCE record=19 as=1 am=1000 av=1000 cs=1 cm=8000 cv=8000 rule=1 dt=00040192 hw=0012 "
                "sw=0034 vid=00000300 pc=00008605 rev=00010001 mc=0086 fc=0123",
                "TRIAL_MOVE own=1 state=3 phase=2 phases=07 outcome=4 int=2 setup=1 exec=1 completion=0 rearm=0 "
                "uncertain=1 readUnc=0 effects=1 cycles=1 op=9 target=16 mask=f ev=f trigger=1 rearmed=0 "
                "fenced=1 code=0 detail=0"]
        rows += [sample % which for which in range(5)]
        rows += ["TRIAL_STOP kind=1 path=1 final=4 own=1 state=2 outcome=1 exec=1 completion=1 uncertain=0 "
                 "effects=1 pred=001f documented=1 basis=1 observations=1 op=10",
                 "TRIAL_BEST_EFFORT which=0 own=0 state=0 outcome=0 exec=0 admitted=0 effects=0 op=0",
                 "TRIAL_BEST_EFFORT which=1 own=0 state=0 outcome=0 exec=0 admitted=0 effects=0 op=0",
                 "END trial terminals=0 traffic=0 tail=0 tailLost=0 lost=0; r=release"]
        report = evidence.replay_bytes(join(rows), {"command": "move", "node": 1, "trial": 7,
                                                    "line": "TG1,7", "status": "captured"})
        self.assertEqual(report.verdict, "complete", report.errors)
        self.assertEqual(report.unknown_fields, [])
        log = evidence.Transitions()
        log.observe(report)
        found = {(e["signal"], e["node"], e["from"], e["to"]) for e in log.entries if e["category"] == "health"}
        self.assertTrue({("moveOutcome", 1, None, 4), ("moveUncertain", 1, None, 1), ("moveFenced", 1, None, 1),
                         ("moveCompletion", 1, None, 0), ("stopOutcome", 1, None, 1),
                         ("stopPath", 1, None, 1)} <= found, found)
        self.assertFalse([e for e in log.entries if e["signal"] in ("outcome", "uncertain", "path", "fenced")])

    def two_node_move(self, gap=False):
        """A move record of node 1 that node 2 observed: each node's terminal, frames and TX report, the
        reports attributed by their TX channel. Interleaved in time, as the two channels run."""
        def terminal(node, step, admitted, completed):
            return result(step, "6041:00", admitted=admitted, completed=completed) + " op=7 ne=1 node=%d" % node

        def tx(node, time, txr):
            return frame(evidence.TX, time, 0x600 + node, "4041600000000000",
                         extra=" txk=0 txr=%d txf=1 txc=%d" % (txr, node - 1))

        def done(node, time, txr):
            return frame(evidence.TX_REPORT, time, 0, "0" * 16, extra=" txk=0 txr=%d txf=1 txc=%d" % (txr, node - 1))

        def answer(node, time, sent):
            return frame(evidence.RX, time, 0x580 + node, "4b41600037800000", bounds=(sent + 10, sent + 20))
        terminals = [terminal(1, 1, 1000, 1500), terminal(2, 3 if gap else 1, 1100, 1600)]
        traffic = [tx(1, 1000, 5), tx(2, 1100, 9), done(1, 1400, 5), done(2, 1450, 9), answer(1, 1500, 1000),
                   answer(2, 1600, 1100)]
        rows = ["TRIAL admitted route=move node=1 trial=7 motion=1 case=1; finite typed route, no retry",
                "TRIAL id=7 node=1 route=move failure=0 why=none lost=0 terminals=2 traffic=6 tail=0 tailLost=0 "
                "summaries=2 step=4 cycles=1 motion=1 case=1 unsettled=0 gap=1000 lossCancel=0",
                "TRIAL_PLAN route=move node=1 trial=7 attended=1 obs=2",
                "TRIAL_RES stack0=9300 stack1=9100 heap0=60000 heap1=59000 heapMin=58000 largest=40000 gap=1000 "
                "dropped=0 admission=0 started=10 completed=20"] + terminals + traffic
        rows.append("END trial terminals=2 traffic=6 tail=0 tailLost=0 lost=0; r=release")
        return join(rows), {"command": "move", "node": 1, "trial": 7, "line": "TG1,7", "status": "captured"}

    def test_two_node_record_matches_each_node_to_its_own_frames(self):
        data, meta = self.two_node_move()
        report = evidence.replay_bytes(data, meta)
        self.assertEqual(report.verdict, "complete", report.errors)
        # Without the node fields a node 2 request would accuse the node 1 record.
        flat = data.replace(b" node=2", b" node=1")
        self.assertEqual(evidence.replay_bytes(flat, meta).verdict, "inconsistent")
        # A report naming the other channel leaves node 2's request without one.
        swapped = data.replace(b"txr=9 txf=1 txc=1", b"txr=9 txf=1 txc=0")
        self.assertIn("duplicate_tx_report", codes(evidence.replay_bytes(swapped, meta)))
        # Steps still run 1..N per operation and node on a move: a gap is a missing line there.
        data, meta = self.two_node_move(gap=True)
        self.assertIn("step_sequence", codes(evidence.replay_bytes(data, meta)))

    def test_slot_numbered_steps_only_for_the_routes_that_use_them(self):
        def rows(route, steps):
            terminals = [result(step, "2202:00", admitted=1000 * n, completed=1000 * n + 500, possible=0) + " op=3"
                         for n, step in enumerate(steps, 1)]
            return join(["TRIAL admitted route=%s node=1 trial=4 motion=0 case=1; finite typed route, no retry" % route,
                         "TRIAL id=4 node=1 route=%s failure=0 why=none lost=0 terminals=%d traffic=0 tail=0 "
                         "tailLost=0 summaries=2 step=3 cycles=0 motion=0 case=1 unsettled=0 gap=1000" % (route, len(steps)),
                         "TRIAL_PLAN route=%s node=1 trial=4 attended=1 code=1" % route,
                         "TRIAL_RES stack0=9300 stack1=9100 heap0=60000 heap1=59000 heapMin=58000 largest=40000 "
                         "gap=1000 dropped=0 admission=0 started=10 completed=20"] + terminals +
                        ["END trial terminals=%d traffic=0 tail=0 tailLost=0 lost=0; r=release" % len(steps)])
        meta = {"command": "settings-2202", "node": 1, "trial": 4, "line": "TD1,4", "status": "captured"}
        # The write at its field's slot and the readback from slot 10, as the library numbers them.
        self.assertNotIn("step_sequence", codes(evidence.replay_bytes(rows("settings-2202", [1, 10, 11]), meta)))
        # Gaps only: a repeated or falling step is still damaged output.
        self.assertIn("duplicate_result", codes(evidence.replay_bytes(rows("settings-2202", [1, 10, 10]), meta)))
        self.assertIn("step_sequence", codes(evidence.replay_bytes(rows("settings-2202", [10, 1]), meta)))
        mover = dict(meta, command="released-quick", line="TQ1,4")
        self.assertIn("step_sequence", codes(evidence.replay_bytes(rows("released-quick", [1, 10, 11]), mover)))

    def test_routes_of_2026_11_04_parse_whole_and_older_records_still_fit(self):
        """released-quick, word67, relative, the rearm's predecessor and a relative move's base and witness."""
        res = ("TRIAL_RES stack0=9300 stack1=9100 heap0=60000 heap1=59000 heapMin=58000 largest=40000 gap=1000 "
               "dropped=0 admission=0 started=10 completed=20")
        snapshot = "passed=1 blocks=1d 1001=00 603f=0000 2100=0014 6041=8050 6061=01 6064=1187 606c=0"
        rows = ["TRIAL admitted route=released-quick node=2 trial=9 motion=1 case=1; finite typed route, no retry",
                "TRIAL id=9 node=2 route=released-quick failure=0 why=none lost=0 terminals=0 traffic=0 tail=0 "
                "tailLost=0 summaries=6 step=4 cycles=1 motion=1 case=1 unsettled=0 gap=1000 lossCancel=0",
                "TRIAL_PLAN route=released-quick node=2 trial=9 attended=1 cycles=1 interval=100", res,
                "TRIAL_FIRST " + snapshot, "TRIAL_CHECK " + snapshot, "TRIAL_LAST " + snapshot,
                "TRIAL_CONTROL prior=1 pword=000b pop=7 pus=1040000 latest=1 word=000b latestop=9",
                "END trial terminals=0 traffic=0 tail=0 tailLost=0 lost=0; r=release"]
        report = evidence.replay_bytes(join(rows), {"command": "released-quick", "node": 2, "trial": 9,
                                                    "line": "TQ2,9,1,1,100", "status": "captured"})
        self.assertEqual(report.verdict, "complete", report.errors)
        self.assertEqual((report.unknown, report.unknown_fields), ([], []))
        log = evidence.Transitions()
        log.observe(report)
        found = {(e["signal"], e["node"], e["to"]) for e in log.entries}
        self.assertTrue({("latest", 2, 1), ("word", 2, 11), ("2100", 2, 0x14)} <= found, found)
        for line in ("TRIAL_PLAN route=word67 node=1 trial=5 attended=1 c6=2 cycles=3 interval=100",
                     "TRIAL_PLAN route=rearm node=1 trial=6 attended=1 pred=2 cycles=3 interval=100",
                     "TRIAL_PLAN route=move node=1 trial=7 attended=1 sp=16 target=8 rpm=1 up=1000 down=1000 "
                     "deadline=10000 interval=1000 kind=0 after=0 sd=0 be=0 si=0 rel=2 base=-1187",
                     "TRIAL_REARM pword=010f predop=29 predus=1889000 latest=1 word=000f latestop=31",
                     "TRIAL_BASE read=1 target=-16 known=1 prev=32 prevTrial=5 prevRelative=0 basis=2 witness=-1187",
                     "TRIAL_EVIDENCE record=19 as=1 am=1000 av=1000 cs=1 cm=8000 cv=8000 rule=1 dt=00040192 hw=0012 "
                     "sw=0034 vid=00000300 pc=00008605 rev=00010001 mc=0086 fc=0123 rb=2",
                     # The 2026-11-03 forms, without pword, pred, rel or rb.
                     "TRIAL_REARM predop=13 predus=2162000 latest=1 word=000f latestop=19",
                     "TRIAL_PLAN route=rearm node=2 trial=11 attended=1 cycles=3 interval=100",
                     "TRIAL_EVIDENCE record=19 as=1 am=1000 av=1000 cs=1 cm=8000 cv=8000 rule=1 dt=00040192 "
                     "hw=0012 sw=0034 vid=00000300 pc=00008605 rev=00010001 mc=0086 fc=0123"):
            record = evidence.parse_line(1, line)
            self.assertEqual((record.status, record.extra), ("parsed", {}), line)
        self.assertEqual(evidence.parse_line(1, "TRIAL_BASE read=1 target=-16 known=1 prev=32 prevTrial=5 "
                                                "prevRelative=0 basis=2 witness=-1187").values["witness"], -1187)
        self.assertEqual(evidence.parse_line(1, "TRIAL_BASE read=1 target=-16").status, "malformed")
        self.assertEqual({evidence.TRIAL_ROUTES[c] for c in ("released-quick", "word67", "relative")},
                         {"released-quick", "word67", "relative"})

    def test_route_controller_counters_are_parsed_and_older_records_still_fit(self):
        res = ("TRIAL_RES stack0=8700 stack1=8492 heap0=73640 heap1=73640 heapMin=73640 largest=49152 gap=5000 "
               "dropped=0 admission=0 started=10 completed=20")
        records, _ = evidence.parse_bytes((res + " tec0=0 rec0=0 tec1=3 rec1=1\n").encode())
        self.assertEqual(records[0].status, "parsed", records[0].reason)
        self.assertEqual([records[0].values[k] for k in ("tec0", "rec0", "tec1", "rec1")], [0, 0, 3, 1])
        # The 2026-11-03 attended records predate the counters.
        records, _ = evidence.parse_bytes((res + "\n").encode())
        self.assertEqual(records[0].status, "parsed", records[0].reason)
        self.assertNotIn("tec1", records[0].values)

    def test_boot_marks_following_observations(self):
        boot = join(["rst:0xc (RTC_SW_CPU_RST),boot:0xa (SPI_FAST_FLASH_BOOT)",
                     "S2_BENCH ready; UART115200; CAN disabled; p=ping c=start s=stats"])
        stats = b"STATS running=1 inhibited=0 rx=1 tx=1 dropped=0 errors=0 flags=00000000 stackFree=9\n"
        log = evidence.Transitions()
        log.observe(evidence.replay_bytes(stats, {}))
        log.observe(evidence.replay_bytes(boot, {}))
        log.observe(evidence.replay_bytes(stats, {}))
        last = log.entries[-1]
        self.assertTrue(last["first_observation"] and last["after_boot"])
        self.assertIsNone(last["from"], "a value from before the boot is not this boot's predecessor")

    def test_session_flags_a_repeated_operation_and_mixed_fixtures(self):
        _, _, problems = self.session("20261102-final-node1", "20261102-s2-final-node1")
        self.assertEqual(problems[0]["code"], "operation_repeated_without_observed_boot")
        with tempfile.TemporaryDirectory() as temporary:
            other = Path(temporary) / "other"
            other.mkdir()
            (other / "rx.bin").write_bytes(b"STATS running=0 inhibited=0 rx=0 tx=0 dropped=0 errors=0 "
                                           b"flags=00000000 stackFree=1\n")
            (other / "request.json").write_text(json.dumps(
                {"command": "stats", "serial": "OTHER", "status": "captured"}), encoding="utf-8")
            _, _, problems = evidence.replay_session([NODE1, other])
        self.assertEqual(problems[0]["code"], "mixed_fixture_serials")


class Image(unittest.TestCase):
    def test_application_baud_matches_only_when_both_records_agree(self):
        image = dict(self.build, console_baud=2000000)
        self.assertIn("baud", evidence.check_image(self.report, image)[0])
        pong = next(row for row in self.report.records if row.kind == "PONG")
        pong.values["baud"] = 921600
        self.assertIn("baud", evidence.check_image(self.report, image)[0])
        pong.values["baud"] = 2000000
        self.assertEqual(evidence.check_image(self.report, image), [])

    def setUp(self):
        self.build = json.loads((BENCH / "20261102T173312Z-s2-upload/build.json").read_text(encoding="utf-8"))
        self.report = evidence.replay_capture(BENCH / "20261102-final-ping")

    def test_retained_ping_matches_its_upload_record(self):
        self.assertEqual(evidence.check_image(self.report, self.build), [])

    def test_other_image_or_base_is_rejected(self):
        changed = json.loads(json.dumps(self.build))
        changed["image_sha256"]["motorcontrol_can_s2_bench.elf"] = "0" * 64
        self.assertIn("elf", evidence.check_image(self.report, changed)[0])
        changed = dict(self.build, base_commit="1" * 40)
        self.assertIn("base", evidence.check_image(self.report, changed)[0])
        self.assertIn("target", evidence.check_image(self.report, dict(self.build, target="esp32s3"))[0])
        self.assertIn("sdk", evidence.check_image(self.report, dict(self.build, sdk_version="5.4"))[0])

    def sdk_report(self, label):
        pong = next(r for r in self.report.records if r.kind == "PONG")
        return replay((pong.raw.replace("sdk=" + pong.values["sdk"], "sdk=" + label) + "\n").encode(), "ping")

    def test_sdk_prefix_is_symmetric_and_preserves_the_complete_label(self):
        for reported, expected in (("5.5.5", "5.5.5"), ("v5.5.5", "5.5.5"),
                                   ("5.5.5", "v5.5.5"), ("v5.5.5", "v5.5.5"),
                                   ("v5.5.5-dirty", "v5.5.5-dirty"),
                                   ("v5.5.5-dirty", "5.5.5-dirty"),
                                   ("5.5.5-dirty", "v5.5.5-dirty"),
                                   ("v5.5.5-1-g123abc-dirty", "5.5.5-1-g123abc-dirty")):
            with self.subTest(reported=reported, expected=expected):
                self.assertEqual(evidence.check_image(self.sdk_report(reported),
                                                     dict(self.build, sdk_version=expected)), [])

    def test_sdk_dirty_revision_and_extra_prefix_mismatches_are_rejected(self):
        for reported, expected in (("v5.5.5-dirty", "5.5.5"),
                                   ("v5.5.5", "5.5.5-dirty"),
                                   ("v5.5.5-1-g123abc", "v5.5.5-1-g456def"),
                                   ("v5.5.5-1-g123abc-dirty", "v5.5.5-1-g123abc"),
                                   ("vv5.5.5", "5.5.5")):
            with self.subTest(reported=reported, expected=expected):
                problems = evidence.check_image(self.sdk_report(reported),
                                                 dict(self.build, sdk_version=expected))
                self.assertEqual(len(problems), 1)
                self.assertTrue(problems[0].startswith("sdk:"))

    def test_sdk_prefix_normalization_does_not_apply_to_other_identity_fields(self):
        for name, value in (("base_commit", self.build["base_commit"]), ("target", "esp32s2")):
            with self.subTest(name=name):
                self.assertTrue(evidence.check_image(self.report,
                                                    dict(self.build, **{name: "v" + value})))

    def test_missing_or_repeated_pong_is_not_a_match(self):
        self.assertTrue(evidence.check_image(replay(b"", "ping"), self.build))
        pong = (BENCH / "20261102-final-ping/rx.bin").read_bytes()
        self.assertTrue(evidence.check_image(replay(pong + pong, "ping"), self.build))


class SoakFinalEvidence(unittest.TestCase):
    """Mutate an actual firmware final summary, preserving continuous line numbers."""

    def setUp(self):
        self.capture = BENCH / "20261106-p5-c-regression-2/trial-01"
        raw = (self.capture / "rx.bin").read_bytes().decode("utf-8").splitlines()
        begin = next(line for line in raw if line.startswith("SOAK_BEGIN "))
        final = max(i for i, line in enumerate(raw) if line.startswith("SOAK_SUM "))
        self.rows = [begin] + raw[final:]

    def replay_rows(self, rows=None):
        numbered = []
        n = 0
        for line in self.rows if rows is None else rows:
            if re.search(r"\bn=\d+", line):
                line = re.sub(r"\bn=\d+", "n=%d" % n, line)
                line = re.sub(r"\blines=\d+", "lines=%d" % n, line)
                n += 1
            numbered.append(line)
        return replay(join(numbered), "soak")

    def test_actual_final_summary_is_complete(self):
        self.assertEqual(self.replay_rows().verdict, "complete")

    def test_trace_belongs_to_one_announced_bounded_dump(self):
        anomaly = "SOAK_ANOM n=1 t=400 id=1 kind=unmatched node=0 dump=1 a=123 b=1"
        trace = ("SOAK_T n=2 a=1 i=905 k=0 p=390 id=123 ext=0 rtr=0 dlc=2 data=0000000000000000 "
                 "ok=0 ex=0 bounds=1 dlo=400 dhi=100 ce=1 st=0 tr=0 tf=0")
        end = "SOAK_TEND n=3 t=50400 a=1 abandoned=0 held=50000 unprinted=0"
        for expected, body in (
                ("soak_dump_unannounced", [trace]),
                ("soak_dump_unannounced", [anomaly, trace.replace("a=1", "a=2"), end]),
                ("soak_dump_unannounced", [anomaly, end, trace]),
                ("soak_dump_unannounced", [anomaly, end, end]),
                ("soak_dump_index", [anomaly, trace, trace, end]),
                ("soak_dump_index", [anomaly, trace, trace.replace("905", "904"), end]),
                ("soak_dump_index", [anomaly, trace, trace.replace("905", "1075"), end]),
                ("soak_dump_loss", [anomaly, trace, trace.replace("905", "907"), end]),
                ("soak_dump_loss", [anomaly, trace, end.replace("unprinted=0", "unprinted=1")])):
            with self.subTest(body=body):
                report = self.replay_rows(self.rows[:1] + body + self.rows[1:])
                self.assertIn(expected, codes(report))
                self.assertNotIn("soak_line_gap", codes(report))

        report = self.replay_rows(self.rows[:-1] + [anomaly, trace, end, self.rows[-1]])
        self.assertIn("soak_final_summary_missing", codes(report))

    def test_begin_and_end_without_final_measurements_are_incomplete(self):
        report = self.replay_rows([self.rows[0], self.rows[-1]])
        self.assertEqual(report.verdict, "incomplete")
        self.assertIn("soak_final_summary_missing", codes(report))

    def test_each_missing_final_record_is_incomplete_even_without_a_numbering_gap(self):
        for missing in range(1, len(self.rows) - 1):
            with self.subTest(record=self.rows[missing].split()[0], position=missing):
                report = self.replay_rows(self.rows[:missing] + self.rows[missing + 1:])
                self.assertEqual(report.verdict, "incomplete")
                self.assertIn("soak_final_summary_missing", codes(report))
                self.assertNotIn("soak_line_gap", codes(report))

    def test_an_earlier_complete_summary_cannot_supply_a_missing_final_node(self):
        rows = self.rows[:1] + self.rows[1:-1] + [line for line in self.rows[1:]
                                                if not line.startswith("SOAK_NODE ") or "node=2 " not in line]
        report = self.replay_rows(rows)
        self.assertEqual(report.verdict, "incomplete")
        self.assertIn("soak_final_summary_missing", codes(report))

    def test_a_periodic_summary_before_duration_cannot_be_the_final_summary(self):
        self.rows[1] = re.sub(r"\bup=\d+", "up=1", self.rows[1])
        report = self.replay_rows()
        self.assertEqual(report.verdict, "incomplete")
        self.assertIn("soak_final_summary_missing", codes(report))
        self.assertNotIn("soak_line_gap", codes(report))

    def test_a_duration_end_before_its_bound_is_inconsistent(self):
        self.rows[-1] = re.sub(r"\bup=\d+", "up=1", self.rows[-1])
        report = self.replay_rows()
        self.assertEqual(report.verdict, "inconsistent")
        self.assertIn("soak_duration_short", codes(report))

    def test_unsettled_end_is_retained_failure_not_success_or_contradiction(self):
        self.rows[-1] = self.rows[-1].replace("settled=1", "settled=0")
        report = self.replay_rows()
        self.assertEqual(report.verdict, "failed-evidence")
        self.assertEqual(report.errors, [])
        self.assertIn("soak_not_settled", {item.get("reason") for item in report.failed})

    def test_internal_end_is_retained_failure_even_if_its_anomaly_was_not_emitted(self):
        self.rows[-1] = self.rows[-1].replace("reason=duration", "reason=internal")
        report = self.replay_rows()
        self.assertEqual(report.verdict, "failed-evidence")
        self.assertEqual(report.errors, [])

    def test_final_node_failure_survives_absent_transition_records(self):
        for old, new in (("opsFail=0", "opsFail=1"), ("refused=0", "refused=1"), ("stopped=0", "stopped=1")):
            with self.subTest(field=old):
                rows = [line.replace(old, new) if line.startswith("SOAK_NODE ") else line for line in self.rows]
                if old == "opsFail=0":
                    # A failed operation replaces a successful one; adding a failure
                    # on top of the full success count would contradict the totals.
                    rows = [re.sub(r"\bopsOk=(\d+)", lambda m: "opsOk=%d" % (int(m[1]) - 1), line)
                            if line.startswith("SOAK_NODE ") else line for line in rows]
                    rows = [re.sub(r"\bread=0,(\d+),0,", lambda m: "read=0,%d,1," % (int(m[1]) - 1), line)
                            if line.startswith("SOAK_OUT ") else line for line in rows]
                report = self.replay_rows(rows)
                self.assertEqual(report.verdict, "failed-evidence")
                self.assertEqual(report.errors, [])

    def test_explicit_stop_can_end_before_the_planned_duration(self):
        self.rows[0] = re.sub(r"\bdur=\d+", "dur=172800", self.rows[0])
        self.rows[-1] = self.rows[-1].replace("reason=duration", "reason=stopped")
        self.assertEqual(self.replay_rows().verdict, "complete")

    def test_duration_shorter_than_first_tick_may_legitimately_have_no_reads(self):
        # Capture completeness does not establish that a campaign exercised work.
        self.rows[0] = re.sub(r"\bdur=\d+", "dur=1", self.rows[0])
        self.rows[0] = re.sub(r"\binterval=\d+", "interval=60000", self.rows[0])
        for i, line in enumerate(self.rows):
            if line.startswith("SOAK_NODE "):
                for field in ("ops", "opsOk", "steps", "stepsOk", "min", "mean", "max", "retireMax"):
                    line = re.sub(r"\b%s=\d+" % field, field + "=0", line)
            elif line.startswith("SOAK_HIST "):
                line = re.sub(r"\bb=[\d,]+", "b=0,0,0,0,0,0,0,0", line)
            elif line.startswith("SOAK_OUT "):
                for field in ("sdo", "reason", "read"):
                    line = re.sub(r"\b" + field + r"=([\d,]+)",
                                  lambda match: field + "=" + ",".join("0" for _ in match.group(1).split(",")), line)
            self.rows[i] = line
        self.assertEqual(self.replay_rows().verdict, "complete")

    def test_summary_before_an_observed_stop_cannot_supply_its_final_measurements(self):
        self.rows[-1] = self.rows[-1].replace("reason=duration", "reason=stopped")
        self.rows.insert(-1, "SOAK_STOPPING; a started read settles first")
        report = self.replay_rows()
        self.assertEqual(report.verdict, "incomplete")
        self.assertIn("soak_final_summary_missing", codes(report))

    def test_final_summary_after_the_observed_stop_is_accepted(self):
        self.rows[-1] = self.rows[-1].replace("reason=duration", "reason=stopped")
        self.rows.insert(1, "SOAK_STOPPING; a started read settles first")
        self.assertEqual(self.replay_rows().verdict, "complete")

    def test_begin_line_format_time_is_not_the_trial_start_time(self):
        end = evidence.parse_line(1, self.rows[-1]).values
        self.rows[0] = re.sub(r"\bt=\d+", "t=%d" % (end["t"] - 1), self.rows[0])
        self.assertEqual(self.replay_rows().verdict, "complete")

    def test_final_summary_trial_must_match_end(self):
        self.rows[1] = re.sub(r"\btrial=\d+", "trial=1", self.rows[1])
        self.assertIn("soak_wrong_trial", codes(self.replay_rows()))

    def test_final_vectors_require_the_actual_uint32_shape(self):
        for kind, name in (("SOAK_HIST", "b"), ("SOAK_OUT", "sdo"),
                           ("SOAK_OUT", "reason"), ("SOAK_OUT", "read")):
            for value in ("oops", "-1", "0,1", "4294967296", "9" * 5000):
                with self.subTest(kind=kind, field=name, value=value[:20]):
                    rows = [re.sub(r"\b" + name + r"=\S+", name + "=" + value, line)
                            if line.startswith(kind + " ") else line for line in self.rows]
                    report = self.replay_rows(rows)
                    self.assertIn("soak_summary_counters", codes(report))

    def test_malformed_periodic_vectors_cannot_be_hidden_by_a_clean_final_summary(self):
        for kind, name, value in (("SOAK_HIST", "b", "oops"), ("SOAK_OUT", "sdo", "0,1"),
                                  ("SOAK_OUT", "reason", "-1"), ("SOAK_OUT", "read", "oops"),
                                  ("SOAK_ABORT", "a0", "oops"), ("SOAK_ABORT", "a1", "0:1"),
                                  ("SOAK_ABORT", "a2", "00000000:-1"),
                                  ("SOAK_ABORT", "a3", "00000000:4294967296"),
                                  ("SOAK_ABORT", "other", "4294967296")):
            with self.subTest(kind=kind, field=name):
                periodic = self.rows[1:-1]
                index = next(i for i, line in enumerate(periodic) if line.startswith(kind + " "))
                token = name + "=" + value
                periodic[index] = re.sub(r"\b" + name + r"=\S+", token, periodic[index])
                report = self.replay_rows(self.rows[:1] + periodic + self.rows[1:])
                self.assertEqual(report.verdict, "inconsistent")
                self.assertIn("soak_summary_counters", codes(report))
                self.assertTrue(any(token in record.raw for record in report.records))

    def test_periodic_rows_validate_shape_without_cross_row_arithmetic(self):
        periodic = [re.sub(r"\bb=\S+", "b=0,0,0,0,0,0,0,0", line)
                    if line.startswith("SOAK_HIST ") else line for line in self.rows[1:-1]]
        report = self.replay_rows(self.rows[:1] + periodic + self.rows[1:])
        self.assertEqual(report.verdict, "complete", report.errors)

    def test_final_shape_error_is_not_duplicated_by_terminal_validation(self):
        rows = self.rows[:]
        index = next(i for i, line in enumerate(rows) if line.startswith("SOAK_HIST "))
        rows[index] = re.sub(r"\bb=\S+", "b=oops", rows[index])
        report = self.replay_rows(rows)
        errors = [item for item in report.errors if item["code"] == "soak_summary_counters"]
        self.assertEqual(len(errors), 1)
        self.assertEqual(report.soak["note_counts"]["soak_summary_counters"], 1)

    def test_final_step_and_histogram_totals_must_agree(self):
        for old, new in ((r"stepsOk=\d+", "stepsOk=999999"), (r"steps=\d+", "steps=999999"),
                         (r"min=\d+", "min=999999")):
            rows = [re.sub(r"\b" + old, new, line) if line.startswith("SOAK_NODE ") else line
                    for line in self.rows]
            self.assertIn("soak_summary_counters", codes(self.replay_rows(rows)))

    def test_final_console_totals_keep_unprinted_loss_and_anomalies_failed(self):
        for name in ("anomalies", "evFull", "evLimit", "trLost", "dumpAb"):
            with self.subTest(field=name):
                rows = [line.replace(name + "=0", name + "=1") if line.startswith("SOAK_CON ") else line
                        for line in self.rows]
                report = self.replay_rows(rows)
                self.assertEqual(report.verdict, "failed-evidence", report.errors)
                self.assertIn("soak_diagnostic_loss_or_anomaly", {item.get("reason") for item in report.failed})

    def test_final_abort_counters_require_the_printed_shape_and_bounds(self):
        for name in ("a0", "a1", "a2", "a3"):
            for value in ("oops", "00000000:-1", "00000000:4294967296", "100000000:1", "0:1"):
                with self.subTest(field=name, value=value):
                    rows = [re.sub(r"\b" + name + r"=\S+", name + "=" + value, line)
                            if line.startswith("SOAK_ABORT ") else line for line in self.rows]
                    self.assertIn("soak_summary_counters", codes(self.replay_rows(rows)))
        rows = [line.replace("other=0", "other=4294967296") if line.startswith("SOAK_ABORT ") else line
                for line in self.rows]
        self.assertIn("soak_summary_counters", codes(self.replay_rows(rows)))

    def test_reported_aborts_are_failed_evidence_even_without_an_anomaly_line(self):
        rows = [line.replace("a0=00000000:0", "a0=00000000:1") if line.startswith("SOAK_ABORT ") else line
                for line in self.rows]
        self.assertEqual(self.replay_rows(rows).verdict, "failed-evidence")
        rows = [line.replace("a0=00000000:1", "a0=00000000:999999") for line in rows]
        self.assertIn("soak_summary_counters", codes(self.replay_rows(rows)))

    def test_late_settlement_during_final_output_is_failure_without_false_contradiction(self):
        rows = [re.sub(r"\bopsOk=(\d+)", lambda m: "opsOk=%d" % (int(m[1]) - 1), line)
                if line.startswith("SOAK_NODE ") else line for line in self.rows]
        report = self.replay_rows(rows)
        self.assertEqual(report.verdict, "failed-evidence", report.errors)
        self.assertNotIn("soak_summary_counters", codes(report))

    def test_saturated_final_counters_remain_consistent(self):
        rows = []
        for line in self.rows:
            if line.startswith("SOAK_NODE "):
                for name in ("ops", "opsOk", "steps", "stepsOk"):
                    line = re.sub(r"\b" + name + r"=\d+", name + "=4294967295", line)
            elif line.startswith("SOAK_HIST "):
                line = re.sub(r"\bb=\S+", "b=4294967295,4294967295,0,0,0,0,0,0", line)
            elif line.startswith("SOAK_OUT "):
                for name, count, slot in (("sdo", 12, 0), ("reason", 8, 0), ("read", 9, 1)):
                    vector = ["0"] * count
                    vector[slot] = "4294967295"
                    line = re.sub(r"\b" + name + r"=\S+", name + "=" + ",".join(vector), line)
            rows.append(line)
        self.assertEqual(self.replay_rows(rows).verdict, "complete")

    def test_retained_clean_anomalous_and_lost_byte_captures_keep_their_verdicts(self):
        for name, expected in (("20261106-p5-c-regression-2", "complete"),
                               ("20261106-p5-c-regression-1", "failed-evidence"),
                               ("20261106-p5-a-reads200ms", "failed-evidence"),
                               ("20261106-p5-b-reads20ms", "incomplete")):
            with self.subTest(capture=name):
                report = evidence.replay_capture(BENCH / name / "trial-01")
                self.assertEqual(report.verdict, expected, report.errors)
                self.assertNotIn("raw_hash_mismatch", codes(report))


class SoakRequestEvidence(unittest.TestCase):
    """A complete record must still describe the request actually captured."""

    def setUp(self):
        capture = BENCH / "20261115-p48/04-A-baseline/trial-01"
        self.data = (capture / "rx.bin").read_bytes()
        self.meta = json.loads((capture / "request.json").read_text(encoding="utf-8"))

    def test_retained_request_matches_admitted_plan(self):
        report = evidence.replay_bytes(self.data, self.meta)
        self.assertEqual(report.verdict, "complete", report.errors)

    def test_each_supplied_plan_field_must_match_the_admitted_plan(self):
        for name, value in (("duration_s", 172800), ("interval_ms", 20), ("summary_s", 1),
                            ("reads", "state"), ("reads", "identity"), ("reads", "monitors")):
            with self.subTest(field=name, value=value):
                meta = dict(self.meta, **{name: value})
                report = evidence.replay_bytes(self.data, meta)
                self.assertEqual(report.verdict, "inconsistent")
                self.assertIn("request_byte_mismatch", codes(report))

    def test_wire_request_must_match_even_without_descriptive_plan_metadata(self):
        meta = {"command": "soak", "tx_hex": self.meta["tx_hex"]}
        self.assertEqual(evidence.replay_bytes(self.data, meta).verdict, "complete")
        fields = bytes.fromhex(meta["tx_hex"])[1:].strip().split(b",")
        for index, value in enumerate((b"1", b"1", b"20", b"1", b"0")):
            with self.subTest(field=index):
                changed = fields[:]
                changed[index] = value
                meta["tx_hex"] = (b"S" + b",".join(changed) + b"\n").hex()
                self.assertIn("request_byte_mismatch", codes(evidence.replay_bytes(self.data, meta)))

    def test_malformed_supplied_requests_are_inconsistent(self):
        huge_number = (b"S" + b"9" * 5000 + b",599,200,10,3\n").hex()
        for value in (None, "not hex", "00", "53", "53312c312c32302c312c340a", huge_number):
            with self.subTest(tx_hex=value):
                report = evidence.replay_bytes(self.data, dict(self.meta, tx_hex=value))
                self.assertEqual(report.verdict, "inconsistent")
                self.assertIn("request_byte_mismatch", codes(report))
        report = evidence.replay_bytes(self.data, dict(self.meta, reads="unknown"))
        self.assertIn("request_byte_mismatch", codes(report))

    def test_numeric_plan_metadata_requires_exact_integer_types(self):
        for name in ("trial", "duration_s", "interval_ms", "summary_s"):
            for value in (float(self.meta[name]), True, str(self.meta[name]), None):
                with self.subTest(field=name, value=value):
                    meta = dict(self.meta, **{name: value})
                    report = evidence.replay_bytes(self.data, meta)
                    self.assertIn("request_byte_mismatch", codes(report))

    def test_recorded_image_base_must_match_begin(self):
        meta = dict(self.meta, image=dict(self.meta["image"], base="another image"))
        self.assertIn("request_byte_mismatch", codes(evidence.replay_bytes(self.data, meta)))

    def test_older_capture_without_optional_request_facts_remains_usable(self):
        report = evidence.replay_bytes(self.data, {"command": "soak"})
        self.assertEqual(report.verdict, "complete", report.errors)

    def test_all_prompt48_campaigns_keep_their_original_verdicts(self):
        for name, expected in (("04-A-baseline/trial-01", "complete"),
                               ("05-B-console/trial-01", "complete"),
                               ("06-C-readload/trial-01", "incomplete"),
                               ("06-C2-reproduction/trial-01", "complete"),
                               ("07-D-host-pause", "complete")):
            with self.subTest(capture=name):
                report = evidence.replay_capture(BENCH / "20261115-p48" / name)
                self.assertEqual(report.verdict, expected, report.errors)


class CommandLine(unittest.TestCase):
    def test_retained_nodes_pass_with_exact_counts(self):
        with mock.patch("builtins.print"):
            status = evidence.main([str(NODE1), str(NODE2), "--expect-terminals", "30",
                                    "--expect-traffic", "90", "--require-complete"])
        self.assertEqual(status, 0)

    def test_wrong_expected_count_fails(self):
        with mock.patch("builtins.print"):
            self.assertEqual(evidence.main([str(NODE1), "--expect-terminals", "26"]), 1)

    def test_failed_evidence_fails_only_when_completion_is_required(self):
        capture = str(BENCH / "20261102-s2-identity1-fixed")
        with mock.patch("builtins.print"):
            self.assertEqual(evidence.main([capture]), 0)
            self.assertEqual(evidence.main([capture, "--require-complete"]), 1)

    def test_reports_are_new_files_and_never_overwrite(self):
        with tempfile.TemporaryDirectory() as temporary:
            report, log = Path(temporary) / "report.json", Path(temporary) / "transitions.jsonl"
            with mock.patch("builtins.print"):
                self.assertEqual(evidence.main([str(NODE1), "--report", str(report),
                                                "--transitions", str(log)]), 0)
            self.assertEqual(json.loads(report.read_text(encoding="utf-8"))["captures"][0]["terminals"], 30)
            first = json.loads(log.read_text(encoding="utf-8").splitlines()[0])
            self.assertEqual(first["seq"], 1)
            with mock.patch("sys.stderr"), self.assertRaises(SystemExit):
                evidence.main([str(NODE1), "--report", str(report)])

    def test_p52_change_plan_correlation_and_raw_fields(self):
        import s2_bench
        cases = [
            ("mode-probe", "Tm1,52001,1,2,2,100",
             "TRIAL_PLAN route=mode-probe node=1 trial=52001 attended=1 mode=2 cycles=2 interval=100\n"),
            ("position-change", "Tp1,52002,1,-10,10000,30,500,500,1,2,60,0,5000,8,500,2,1500,1500,500",
             "TRIAL_PLAN route=position-change node=1 trial=52002 attended=1 sp=-10 target=10000 rpm=30 up=500 down=500 case=1 after=2 value=60 replacement=0 duration=5000 cycles=8 interval=500 stop=2 sd=1500 be=1500 si=500\n"
             "TRIAL_CHANGE possible=1 started=1 writes=1 due=5000000 end=6500000\n"),
            ("velocity-change", "Tv1,52003,1,30,500,500,12000,5000,23000,2,52003,2,262546,12,32,4096,1,0,1024,512,0,0,60,6000",
             "TRIAL_PLAN route=velocity-change node=1 trial=52003 attended=1 rpm=30 up=500 down=500 dur=12000 interval=5000 deadline=23000 kind=2 probe=0 reverse=0\n"
             "TRIAL_VELOCITY_EVIDENCE record=52003 layout=2 gate=2 start=0 stop=0 kind=2 max=60 reverse=0 modeChange=0 dt=00040192 hw=000c sw=0020 vid=00001000 pc=00000001 rev=00000000 mc=0400 fc=0200 probe=0 reverseProbe=0\n"
             "TRIAL_VELOCITY_CHANGE rpm=60 after=6000 attempted=1 admitted=1 present=1 terminal=1 exec=1 possible=1 uncertain=0 failure=0\n")]
        for command, body, raw in cases:
            records, tail = evidence.parse_bytes(raw.encode("ascii"))
            self.assertFalse(tail)
            self.assertTrue(all(r.status == "parsed" and not r.extra for r in records))
            meta = {"command": command, "line": s2_bench.sign_line(body)}
            report = evidence.Report(path="<p52-test>")
            evidence._check_change_request(report, records, meta)
            self.assertEqual(report.errors, [])
            # Same transaction identity with a different exact plan must not be accepted.
            forged = dict(meta, line=s2_bench.sign_line(body.replace(",520", ",620", 1)))
            report = evidence.Report(path="<p52-test>")
            evidence._check_change_request(report, records, forged)
            self.assertIn("change_plan_differs", {row["code"] for row in report.errors})
            report = evidence.Report(path="<p52-test>")
            evidence._check_change_request(report, records, dict(meta, line=meta["line"][:-1] + "x"))
            self.assertIn("request_byte_mismatch", {row["code"] for row in report.errors})
            report = evidence.Report(path="<p52-test>")
            evidence._check_change_request(report, records, {"command": command})
            self.assertIn("request_byte_mismatch", {row["code"] for row in report.errors})
            numeric = [int(value) for value in body[2:].split(",")]
            report = evidence.Report(path="<p52-test>")
            evidence._check_change_request(report, records, dict(meta, fields=[0] + numeric[1:]))
            self.assertIn("request_byte_mismatch", {row["code"] for row in report.errors})
            duplicate = records + [next(r for r in records if r.kind == "TRIAL_PLAN")]
            report = evidence.Report(path="<p52-test>")
            evidence._check_change_request(report, duplicate, meta)
            self.assertIn("change_plan_missing", {row["code"] for row in report.errors})
            if command == "velocity-change":
                # Every retained identity/evidence field and both probe flags are request-correlated.
                for index in range(10, 22):
                    changed = list(numeric)
                    changed[index] = changed[index] + 1 if index < 20 else 1 - changed[index]
                    forged_line = "Tv" + ",".join(str(value) for value in changed)
                    report = evidence.Report(path="<p52-test>")
                    evidence._check_change_request(report, records, dict(meta, line=s2_bench.sign_line(forged_line)))
                    self.assertIn("change_plan_differs", {row["code"] for row in report.errors}, index)
                duplicate = records + [next(r for r in records if r.kind == "TRIAL_VELOCITY_CHANGE")]
                report = evidence.Report(path="<p52-test>")
                evidence._check_change_request(report, duplicate, meta)
                self.assertIn("change_plan_differs", {row["code"] for row in report.errors})
                absent = [r for r in records if r.kind != "TRIAL_VELOCITY_EVIDENCE"]
                report = evidence.Report(path="<p52-test>")
                evidence._check_change_request(report, absent, meta)
                self.assertIn("change_plan_differs", {row["code"] for row in report.errors})

    def test_replay_opens_no_serial_port(self):
        with mock.patch.dict(sys.modules, {"serial": None}):
            self.assertEqual(evidence.replay_capture(NODE1).verdict, "complete")


class Prompt54DiagnosticsTests(unittest.TestCase):
    @staticmethod
    def nmt_success_records():
        # The actual native transcript's success record, reduced to this check's
        # inputs. Other replay checks independently validate each SDO wire window.
        raw = [
            "TRIAL id=54002 node=1 route=velocity-nmt failure=0 why=none lost=0 terminals=14 traffic=6 tail=0 tailLost=0 summaries=6 step=3 cycles=5 motion=2 case=1 unsettled=0 gap=1000 lossCancel=0",
            "TRIAL_NMT offered=1 phase=8 failure=0 start=6163000 stopEnd=7663000 preopEnd=9163000 resume=11163000 due=14094000 end=25094000",
            "TRIAL_VELOCITY_TIME started=1094000 due=14094000 deadline=25094000 stopAt=14094000 serviced=20000000 smask=7 cmask=7",
            "TRIAL_NMT_STEP which=0 attempted=1 terminal=1 outcome=0 possible=1 confirmed=1 request=108004 deadline=7663000 completed=6166000 observed=6166600",
            "TRIAL_NMT_STEP which=1 attempted=1 terminal=1 outcome=0 possible=1 confirmed=1 request=108005 deadline=9163000 completed=6169000 observed=6169600",
            "TRIAL_NMT_SAMPLE which=0 present=1 cycle=4 status=c057 monitor=0005 mode=03 position=0 velocity=6 lo=6150000 hi=6163000",
            "TRIAL_NMT_SAMPLE which=1 present=1 cycle=5 status=c057 monitor=0005 mode=03 position=0 velocity=6 lo=11164000 hi=11177000",
            "TRAFFIC k=1 p=6165000 id=0 ext=0 rtr=0 dlc=2 data=0201000000000000 ok=1 exact=0 t=0 bounds=0 lo=0 hi=0 epoch=1 txk=1 txr=1 txf=0 txc=0",
            "TRAFFIC k=2 p=6166000 id=0 ext=0 rtr=0 dlc=0 data=0000000000000000 ok=1 exact=0 t=0 bounds=0 lo=0 hi=0 epoch=1 txk=1 txr=1 txf=0 txc=0",
            "TRAFFIC k=0 p=6167000 id=701 ext=0 rtr=0 dlc=1 data=0400000000000000 ok=1 exact=0 t=0 bounds=1 lo=6166600 hi=6166900 epoch=1",
            "TRAFFIC k=1 p=6168000 id=0 ext=0 rtr=0 dlc=2 data=8001000000000000 ok=1 exact=0 t=0 bounds=0 lo=0 hi=0 epoch=1 txk=1 txr=2 txf=0 txc=0",
            "TRAFFIC k=2 p=6169000 id=0 ext=0 rtr=0 dlc=0 data=0000000000000000 ok=1 exact=0 t=0 bounds=0 lo=0 hi=0 epoch=1 txk=1 txr=2 txf=0 txc=0",
            "TRAFFIC k=0 p=6170000 id=701 ext=0 rtr=0 dlc=1 data=7f00000000000000 ok=1 exact=0 t=0 bounds=1 lo=6169600 hi=6169900 epoch=1",
        ]
        fields = ((0x2100, 2, "05000000"), (0x2101, 2, "80a50000"), (0x2102, 2, "08f00000"),
                  (0x6041, 2, "57c00000"), (0x6061, 1, "03000000"),
                  (0x6064, 4, "00000000"), (0x606c, 4, "06000000"))
        for origin in (6150000, 11164000):
            for i, (index, size, data) in enumerate(fields):
                raw.append("RESULT op=9 req=9 oreq=%d step=%d object=%04x:00 dir=0 outcome=0 ack=1 possible=1 uncertain=0 abort=00000000 cleanup=0 size=%d data=%s admitted=%d completed=%d ne=1 reason=0 st=3f node=1" %
                           (i + 1, i + 1, index, size, data, origin + i * 2000, origin + i * 2000 + 1000))
        records, tail = evidence.parse_bytes(join(raw))
        assert tail is None and all(r.status == "parsed" for r in records)
        return records

    def test_nmt_success_requires_its_stages_fresh_sample_and_matching_traffic(self):
        records = self.nmt_success_records()
        report = evidence.Report(path="<native-NMT-success>")
        evidence._check_nmt_velocity(report, records)
        self.assertFalse(report.errors)
        mutations = (
            (1, "phase", 7), (3, "request", 7), (3, "observed", 999999999),
            (3, "confirmed", False), (3, "terminal", False),
            (6, "present", False), (6, "lo", 1), (6, "cycle", 4), (6, "velocity", 42),
            (7, "ext", True), (7, "rtr", True), (7, "p", 7663000),
            (7, "ok", False),
            (8, "txk", 0), (8, "txr", 2), (8, "epoch", 2), (8, "ok", False),
            (9, "lo", 6166599), (9, "hi", 7663000), (9, "p", 7663000),
            (9, "epoch", 2),
            (11, "p", 6169001), (12, "data", "0400000000000000"),
            (13, "size", 1), (13, "ne", 2), (14, "op", 99), (14, "step", 99),
        )
        for index, key, value in mutations:
            with self.subTest(line=index, field=key, value=value):
                changed = self.nmt_success_records()
                changed[index].values[key] = value
                report = evidence.Report(path="<mutated-NMT-success>")
                evidence._check_nmt_velocity(report, changed)
                self.assertTrue(report.errors)
        changed = self.nmt_success_records()
        changed[6].values = dict.fromkeys(changed[6].values, 0)
        changed[6].values["which"] = 1
        report = evidence.Report(path="<absent-post-PREOP-sample>")
        evidence._check_nmt_velocity(report, changed)
        self.assertTrue(report.errors)
        # Source loss limits correlation without inventing successful raw evidence.
        for remove in (7, 8, 9, 10, 11, 12, 13):
            changed = self.nmt_success_records()
            del changed[remove]
            report = evidence.Report(path="<missing-NMT-traffic>")
            evidence._check_nmt_velocity(report, changed)
            self.assertTrue(report.errors, remove)
            changed[0].values["lost"] = True
            report = evidence.Report(path="<reported-NMT-traffic-loss>")
            evidence._check_nmt_velocity(report, changed)
            self.assertFalse(report.errors, remove)
            self.assertTrue(report.warnings, remove)

    def test_nmt_report_with_same_request_number_cannot_acknowledge_sdo(self):
        tx = evidence.Record(1, "SDO", values=dict(k=evidence.TX, id=0x602, data="4041600000000000", txk=0, txr=1, txf=0, txc=0, epoch=1))
        nmt = evidence.Record(2, "NMT", values=dict(k=evidence.TX_REPORT, id=0, txk=1, txr=1, txf=0, txc=0, epoch=1))
        sdo = evidence.Record(3, "SDO report", values=dict(k=evidence.TX_REPORT, id=0, txk=0, txr=1, txf=0, txc=0, epoch=1))
        report = evidence.Report(path="<P54>")
        self.assertNotEqual(evidence._tx_identity(nmt), evidence._tx_identity(sdo))
        windows = evidence._windows(report, [tx, nmt, sdo], 2)
        self.assertEqual(windows[0]["report"], [sdo])
        self.assertFalse(report.errors)

    def test_compact_rx_requires_current_origin_and_preserves_raw_bytes(self):
        import binascii
        body = "PC 1,701,a,2,44,05"
        frame = body + ",%04x" % binascii.crc_hqx(body.encode("ascii"), 0xffff)
        begin = "PDOW_BEGIN n=0 t=100 seconds=1 ring=32 ids=16 compact=1 origin=100"
        rows, tail = evidence.parse_bytes(join([begin, frame]))
        self.assertIsNone(tail)
        self.assertEqual(rows[1].status, "parsed")
        self.assertEqual((rows[1].values["lo"], rows[1].values["hi"]), (108, 110))
        self.assertEqual(rows[1].raw, frame)
        self.assertEqual(evidence.parse_line(1, frame).status, "malformed")
        self.assertEqual(evidence.parse_bytes(join([begin, frame[:-1] + "z"]))[0][1].status, "malformed")
        missing = begin.replace(" origin=100", "")
        self.assertTrue(all(r.status == "malformed" for r in evidence.parse_bytes(join([missing, frame]))[0]))
        boot = "PDOW_END n=2 t=200 reason=deadline frames=1 printed=1 unprinted=0 tapDropped=0 untimed=0 sdo=0 idOverflow=0"
        self.assertEqual(evidence.parse_bytes(join([begin, frame, boot, frame]))[0][-1].status, "malformed")

    def test_nmt_unprepared_refusal_has_no_bounds_work_or_samples(self):
        raw = [
            "TRIAL_NMT offered=1 phase=8 failure=1 start=0 stopEnd=0 preopEnd=0 resume=0 due=0 end=0",
            "TRIAL_VELOCITY_TIME started=1 due=13000001 deadline=24000001 stopAt=13000001 serviced=23000001 smask=7 cmask=7",
        ]
        for i in range(2):
            raw.append("TRIAL_NMT_STEP which=%d attempted=0 terminal=0 outcome=5 possible=0 confirmed=0 request=0 deadline=0 completed=0 observed=0" % i)
        for i in range(2):
            raw.append("TRIAL_NMT_SAMPLE which=%d present=0 cycle=0 status=0000 monitor=0000 mode=00 position=0 velocity=0 lo=0 hi=0" % i)
        records, _ = evidence.parse_bytes(join(raw))
        report = evidence.Report(path="<P54-unprepared>")
        evidence._check_nmt_velocity(report, records)
        self.assertFalse(report.errors)
        # Every nonzero invented bound or piece of work/sample evidence contradicts atomic refusal.
        for number, row in enumerate(records):
            if row.kind == "TRIAL_VELOCITY_TIME":
                continue
            fields = (("start", "stopEnd", "preopEnd", "resume", "due", "end") if number == 0
                      else tuple(key for key in row.values if key != "which"))
            for field in fields:
                changed, _ = evidence.parse_bytes(join(raw))
                changed[number].values[field] = 1
                report = evidence.Report(path="<P54-unprepared-forged>")
                evidence._check_nmt_velocity(report, changed)
                self.assertIn("nmt_experiment_record", codes(report), (row.kind, field))

        # Even a complete internally consistent timeline cannot invent successful preparation
        # while the atomically captured before-sample is absent.
        records[0].values.update(start=100, stopEnd=1500100, preopEnd=3000100,
                                 resume=5000000, due=13000001, end=24000001)
        report = evidence.Report(path="<P54-unprepared-forged-bounds>")
        evidence._check_nmt_velocity(report, records)
        self.assertIn("nmt_experiment_record", codes(report))

    def test_nmt_window_cannot_extend_the_original_velocity_deadline(self):
        raw = [
            "TRIAL_NMT offered=1 phase=8 failure=0 start=100 stopEnd=1500100 preopEnd=3000100 resume=4000000 due=6000000 end=9000000",
            "TRIAL_VELOCITY_TIME started=1 due=6000000 deadline=9000000 stopAt=6000000 serviced=8000000 smask=0 cmask=0",
        ]
        for i in range(2):
            raw.append("TRIAL_NMT_STEP which=%d attempted=1 terminal=1 outcome=0 possible=1 confirmed=1 request=%d deadline=%d completed=%d observed=%d" %
                       (i, 108000 + i, 1500100 + 1500000 * i, 200 + 1500000 * i, 1000 + 1500000 * i))
        for i in range(2):
            raw.append("TRIAL_NMT_SAMPLE which=%d present=1 cycle=%d status=4037 monitor=0004 mode=03 position=4 velocity=10 lo=%d hi=%d" %
                       (i, i + 1, 3500000 if i else 10, 3500010 if i else 20))
        records, _ = evidence.parse_bytes(join(raw))
        report = evidence.Report(path="<P54>")
        evidence._check_nmt_velocity(report, records)
        self.assertFalse(report.errors)
        records[0].values["end"] += 1
        evidence._check_nmt_velocity(report, records)
        self.assertIn("nmt_experiment_record", codes(report))


class SoakRepairTail(unittest.TestCase):
    """Prompt 55's S line tail (response_us, nodes, marker_ms) is checked against SOAK_BEGIN, not skipped."""

    def setUp(self):
        self.capture = BENCH / "20261118T200253Z-p55a-shorttimeout/trial-01"
        self.data = (self.capture / "rx.bin").read_bytes()
        self.meta = json.loads((self.capture / "request.json").read_text(encoding="utf-8"))

    def mismatches(self, tx_hex):
        meta = dict(self.meta, tx_hex=tx_hex)
        report = evidence.replay_bytes(self.data, meta, str(self.capture))
        return [issue for issue in report.errors if issue["code"] == "request_byte_mismatch"]

    def test_retained_tail_matches_its_admission(self):
        self.assertEqual(self.mismatches(self.meta["tx_hex"]), [])

    def test_a_differing_tail_value_is_refused(self):
        request = bytes.fromhex(self.meta["tx_hex"])
        self.assertTrue(request.endswith(b",1000,1,250\n"))
        for changed in (b",1000,1,100\n", b",2000,1,250\n", b",1000,3,250\n"):
            wrong = request[:-len(b",1000,1,250\n")] + changed
            self.assertTrue(self.mismatches(wrong.hex()), changed)

    def test_a_default_response_is_not_compared(self):
        request = bytes.fromhex(self.meta["tx_hex"])
        default = request[:-len(b",1000,1,250\n")] + b",0,1,250\n"
        self.assertEqual(self.mismatches(default.hex()), [])

    def test_per_binding_timeout_record(self):
        begin = ("SOAK_BEGIN n=0 t=50 trial=1 dur=4 interval=20 summary=3 monitors=0 identity=0 "
                 "opDeadline=2000000 queue=0 resp=0 stack=9000 heap=90000 heapMin=89000 nodes=3 "
                 "resp1Us=2000 resp2Us=50000 resp3Us=0 base=deadbeef")
        for data, valid in ((begin, True), (begin.replace("resp=0", "resp=50000"), False),
                            (begin.replace("resp2Us=50000 ", ""), False),
                            (begin.replace("resp3Us=0", "resp3Us=100000"), False)):
            checker = evidence.SoakChecker(1)
            checker.feed(evidence.parse_line(1, data))
            self.assertEqual(not checker.errors, valid)


class LinkLines(unittest.TestCase):
    """Prompt 55's `L` lines (examples/s2_bench/LinkWatch.cpp) as test/link_watch_test.cpp prints them."""

    def parsed(self, text):
        record = evidence.parse_line(1, text)
        self.assertEqual((record.status, record.extra), ("parsed", {}), text)
        return record

    def test_every_link_line_parses_exactly(self):
        interface = self.parsed("LINK interface lifetime=100000 noListener=1 expiredPending=1 txExpired=1 markers=0 "
                                "reuseStopped=0 recoveries=0 inhibited=1 t=1104000 state=offline "
                                "offlineSince=1104000 receiveLost=0")
        self.assertEqual((interface.kind, interface.values["state"], interface.values["offlineSince"]),
                         ("LINK", "offline", 1104000))
        node = self.parsed("LINK node=1 reuse=marker unresolved=1 stopped=0 pending=0 accepted=0 responded=1 "
                           "lastResponse=24000 heartbeat=0 lastHeartbeat=0 bootUps=0 noResponse=0 answered=1 errors=0 "
                           "misses=0 notObserved=1")
        self.assertEqual((node.kind, node.values["answered"], node.values["notObserved"]), ("LINK_NODE", 1, True))
        bus = self.parsed("LINK bus read=1 t=2000 known=1 state=warning tec=100 rec=3 busErrors=7 arbLost=2 prev=1 "
                          "prevT=1000 dBusErrors=4 dArbLost=1 deltas=1 prevState=passive dTec=-30 dRec=0")
        self.assertEqual((bus.kind, bus.values["dTec"], bus.values["prevState"], bus.values["t"]),
                         ("LINK_BUS", -30, "passive", 2000))
        self.assertEqual(self.parsed("LINK bus read=0").kind, "LINK_BUS_UNREAD")
        counters = self.parsed("LINK counters busOff=1 recoveriesStarted=2 recoveries=1 recoveriesFailed=1 "
                               "rxOverflows=0 abortsSent=3 abortsReceived=4 resyncs=2")
        self.assertEqual((counters.kind, counters.values["recoveriesFailed"]), ("LINK_COUNTERS", 1))
        # The lines of an image before these fields still parse.
        self.assertEqual(self.parsed("LINK interface lifetime=100000 noListener=0 expiredPending=0 txExpired=0 "
                                     "markers=0 reuseStopped=0 recoveries=0 inhibited=0 t=1").kind, "LINK")
        for kind in ("LINK_BUS", "LINK_BUS_UNREAD", "LINK_COUNTERS"):
            self.assertIn(kind, evidence.EXPECTED["link"].responses)

    def test_every_link_format_field_is_in_the_grammar(self):
        text = (ROOT / "examples/s2_bench/LinkWatch.cpp").read_text(encoding="utf-8")
        heads = {"LINK interface": ("LINK",), "LINK node=": ("LINK_NODE", "LINK_NODE_UNCONFIGURED"),
                 "LINK bus": ("LINK_BUS", "LINK_BUS_UNREAD"), "LINK counters": ("LINK_COUNTERS",)}
        found = set()
        for head, body in re.findall(r'"(LINK (?:interface|node=|bus|counters))((?:[^"]|"\s*")*?)\\n"', text):
            found.add(head)
            fields = set(re.findall(r"(\w+)=%", re.sub(r'"\s*"', "", head + body)))
            names = set()
            for row in evidence.GRAMMAR:
                if row.kind in heads[head]:
                    names |= set(evidence._compile(row.fields))
            self.assertLessEqual(fields, names, head)
        self.assertEqual(found, set(heads))


class MixedLines(unittest.TestCase):
    """Prompt 63 item 6's `f` lines (examples/s2_bench/MixedFrames.cpp) as test/mixed_frames_test.cpp prints them."""

    def parsed(self, text, kind):
        record = evidence.parse_line(1, text)
        self.assertEqual((record.status, record.extra, record.kind), ("parsed", {}, kind), text)
        return record

    def test_every_mixed_line_parses_exactly(self):
        begin = self.parsed("MIXED begin frames=5 plan=shared ranges=3 review=20261205 reviewed=24 windowUs=200000 "
                            "deadlineUs=100000 t=1003000; each frame sent once, no retry", "MIXED_BEGIN")
        self.assertEqual((begin.values["review"], begin.values["ranges"]), (0x20261205, 3))
        self.parsed("MIXED counters at=before t=1003000 rx=0 tx=0 txRej=0 dropped=0 rxLost=0 unmatched=0 busOff=0 "
                    "txExpired=0 reuseStopped=0 abortsReceived=0 resyncs=0", "MIXED_COUNTERS")
        bus = self.parsed("MIXED bus at=after read=1 t=2015000 known=1 state=passive tec=128 rec=3 busErrors=9 "
                          "arbLost=0", "MIXED_BUS")
        self.assertEqual((bus.values["state"], bus.values["tec"]), ("passive", 128))
        self.parsed("MIXED bus at=before read=0", "MIXED_BUS_UNREAD")
        node = self.parsed("MIXED node=1 at=after configured=1 nmt=5 nmtSeen=1 heartbeat=1 lastHeartbeat=1006000 "
                           "bootUps=0 emcy=1 sessions=0 unresolved=1 stopped=0", "MIXED_NODE")
        self.assertEqual((node.values["nmt"], node.values["unresolved"]), (5, True))
        self.parsed("MIXED node=2 at=before configured=0", "MIXED_NODE_UNCONFIGURED")
        frame = self.parsed("MIXED frame=0 id=18040601 ext=1 dlc=8 data=4000100000000000 admission=accepted "
                            "admitted=1004000 outcome=local-tx terminal=1006000 handed=1 enqueued=1 handoff=1005000 "
                            "retired=1 retiredAt=1006000 unsent=0 report=1 transmitted=1 earliest=1005000 "
                            "latest=1006000 sdk=sent serial=1 released=1", "MIXED_FRAME")
        self.assertEqual((frame.values["id"], frame.values["ext"], frame.values["outcome"]),
                         (0x18040601, True, "local-tx"))
        for admission in ("skipped", "inhibited", "no-listener"):
            unsent = self.parsed("MIXED frame=1 id=680 ext=0 dlc=8 data=4000100000000000 admission=" + admission,
                                 "MIXED_FRAME_UNSENT")
            self.assertEqual(unsent.values["admission"], admission)
        self.parsed("MIXED window frame=0 from=1003000 end=1206000 sdo1=1 sdo2=0 emcy1=1 emcy2=0 boot=0 heartbeats=1 "
                    "raw=1 other=1", "MIXED_WINDOW")
        rx = self.parsed("MIXED rx frame=0 why=sdo1 id=581 ext=0 rtr=0 dlc=8 data=4300100000000000 exact=0 t=0 "
                         "bounds=1 lo=1005600 hi=1005900 epoch=1", "MIXED_RX")
        self.assertEqual((rx.values["id"], rx.values["why"]), (0x581, "sdo1"))
        # A remote or empty frame has no data field.
        self.assertNotIn("data", self.parsed("MIXED rx frame=3 why=plan id=6df ext=0 rtr=1 dlc=0 exact=1 t=7 "
                                             "bounds=0 lo=0 hi=0 epoch=2", "MIXED_RX").values)
        end = self.parsed("MIXED end verdict=observed frames=5 sent=5 transmitted=5 released=5 deactivated=1 "
                          "replies=2 emcy=1 bootUps=0 raw=1 seen=4 seenLost=0 ringDropped=0 controller=0 stale=0 "
                          "otherTx=0 quiet=0 t=2015000; observation only, no qualification", "MIXED_END")
        self.assertEqual((end.values["verdict"], end.values["quiet"]), ("observed", False))
        self.parsed("MIXED released t=2320000; raw domain deactivated, CANopen configuration unlocked",
                    "MIXED_RELEASED")
        claimed = evidence.parse_line(1, "MIXED refused reason=claimed id=681; nothing sent")
        self.assertEqual((claimed.role, claimed.values), ("refused", {"reason": "claimed", "id": 0x681}))
        memory = evidence.parse_line(1, "MIXED refused reason=memory; nothing sent")
        self.assertEqual((memory.role, memory.values), ("refused", {"reason": "memory"}))
        self.assertEqual(evidence.parse_line(1, "MIXED_ACTIVE refused; only p, s and L until MIXED end, no work").role,
                         "refused")
        for row in evidence.GRAMMAR:
            if row.kind.startswith("MIXED_"):
                self.assertIn(row.kind, evidence.EXPECTED["mixed-frames"].responses)

    def test_a_mixed_capture_answers_only_its_request(self):
        lines = ("MIXED begin frames=5 plan=shared ranges=3 review=20261205 reviewed=24 windowUs=200000 "
                 "deadlineUs=100000 t=1; each frame sent once, no retry",
                 "MIXED frame=0 id=18040601 ext=1 dlc=8 data=4000100000000000 admission=inhibited")
        self.assertEqual(codes(replay(join(lines), "mixed-frames")), set())
        self.assertIn("wrong_response", codes(replay(join(lines + ("LINK bus read=0",)), "mixed-frames")))
        self.assertIn("wrong_response", codes(replay(join(lines), "link")))
        refused = replay(join(("MIXED refused reason=owner; nothing sent",)), "mixed-frames")
        self.assertEqual((codes(refused), warnings(refused)), (set(), {"refused"}))
        self.assertIn("missing_response", codes(replay(join(("UNKNOWN command; no action",)), "mixed-frames")))

    def test_every_mixed_format_field_is_in_the_grammar(self):
        text = (ROOT / "examples/s2_bench/MixedFrames.cpp").read_text(encoding="utf-8")
        heads = {"MIXED begin": ("MIXED_BEGIN",), "MIXED counters": ("MIXED_COUNTERS",),
                 "MIXED bus": ("MIXED_BUS", "MIXED_BUS_UNREAD"), "MIXED node=": ("MIXED_NODE", "MIXED_NODE_UNCONFIGURED"),
                 "MIXED frame=": ("MIXED_FRAME", "MIXED_FRAME_UNSENT"), "MIXED window": ("MIXED_WINDOW",),
                 "MIXED rx": ("MIXED_RX",), "MIXED end": ("MIXED_END",), "MIXED released": ("MIXED_RELEASED",)}
        found = set()
        pattern = r'"(MIXED (?:begin|counters|bus|node=|frame=|window|rx|end|released))((?:[^"]|"\s*")*?)\\n"'
        for head, body in re.findall(pattern, text):
            found.add(head)
            fields = set(re.findall(r"(\w+)=%", re.sub(r'"\s*"', "", head + body)))
            names = set()
            for row in evidence.GRAMMAR:
                if row.kind in heads[head]:
                    names |= set(evidence._compile(row.fields))
            self.assertLessEqual(fields, names, head)
        self.assertEqual(found, set(heads))
        # The rx line's optional data field is formatted on its own.
        self.assertIn('" data=%s"', text)
        main = (ROOT / "examples/s2_bench/main/main.cpp").read_text(encoding="utf-8")
        for refusal in re.findall(r'"(MIXED(?: |_ACTIVE )refused[^"]*)\\n"', main):
            self.assertEqual(evidence.parse_line(1, refusal.replace("%s", "owner").replace("%lx", "681")).role,
                             "refused", refusal)


# Backlog S68: seven retained s2_pdo.py session directories (for example 20261116-p51-preflight) hold a K
# (COMM) record whose END line prints no tail, traffic or loss counts; the checker raised KeyError 'tail'.
COMM_RECORD = join((
    "COMM admitted node=1 groups=1 uploads=1; typed reads only, no write; no retry",
    "COMM id=1 node=1 failure=0 groups=1 published=1 group=1 outcome=1 uncertain=0 status=0 detail=0 "
    "terminals=1 grants=1 admission=0 gap=3999",
    "RESULT op=1 req=1 oreq=2 step=1 object=1005:00 dir=0 outcome=0 ack=1 possible=1 uncertain=0 "
    "abort=00000000 cleanup=0 size=4 data=80000000 admitted=77394990 completed=77397991 ne=1 reason=0 st=3f",
    "END comm terminals=1 groups=1; typed uploads only, nothing written; r=release",
    "COMM record released; channel uncertainty unchanged"))


class UnsupportedFormat(unittest.TestCase):
    def session(self, temporary, request=None):
        directory = Path(temporary) / "pdo-session"
        directory.mkdir()
        (directory / "session.json").write_text(json.dumps({"command": "pdo-session", "started_utc": "fixture"}),
                                                encoding="utf-8")
        (directory / "plan.json").write_text('{"steps": [{"send": "K1"}, {"send": "r"}]}', encoding="utf-8")
        (directory / "rx.bin").write_bytes(COMM_RECORD)
        if request is not None:
            (directory / "request.json").write_text(json.dumps(request), encoding="utf-8")
        return directory

    def test_pdo_session_directory_is_named_unsupported_not_raised(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = self.session(temporary)
            report = evidence.replay_capture(directory, manifest=directory / "absent.json")
            self.assertEqual(report.verdict, "unsupported")
            self.assertEqual(warnings(report), {"unsupported_format"})
            self.assertIn("s2_pdo.py analyze", report.warnings[0]["detail"])
            self.assertEqual((report.errors, report.command, report.kinds["END"]), ([], "pdo-session", 1))
            with mock.patch("builtins.print") as printed:
                self.assertEqual(evidence.main([str(directory)]), 1)
            self.assertIn(": unsupported ", printed.call_args_list[0].args[0])

    def test_end_line_without_tail_counts_is_checked_not_raised(self):
        report = evidence.replay_bytes(COMM_RECORD)
        self.assertNotIn("end_differs_from_header", codes(report))
        report = evidence.replay_bytes(COMM_RECORD.replace(b"END comm terminals=1", b"END comm terminals=2"))
        self.assertIn("end_differs_from_header", codes(report))

    def test_a_request_json_keeps_the_bench_capture_checks(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = self.session(temporary, {"command": "ping", "status": "captured"})
            report = evidence.replay_capture(directory, manifest=directory / "absent.json")
            self.assertNotEqual(report.verdict, "unsupported")
            self.assertNotIn("unsupported_format", warnings(report))


if __name__ == "__main__":
    unittest.main()
