#!/usr/bin/env python3
"""Soak runner against a fake board and clock: no port, no pyserial, no hardware."""

from datetime import datetime, timedelta, timezone
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import s2_bench  # noqa: E402
import s2_evidence as evidence  # noqa: E402
import s2_soak as soak  # noqa: E402


ROOT = soak.ROOT
LOCAL = timezone(timedelta(hours=1))
ALLOWED = re.compile(rb"^(p|c|X|\n|S\d+,\d+,\d+,\d+,\d+\n)$")
PONG = ("PONG target=esp32s2 base=%s elf=%s sdk=v5.5.5 running=1 active=%d silent=0 pinsReady=1 soak=%d t=5\n")


class Clock:
    """Advances only when the runner reads or sleeps, so a night passes in milliseconds."""

    def __init__(self):
        self.seconds = 0.0
        self.start = datetime(2026, 11, 3, 22, 0, 0, tzinfo=LOCAL)

    def wall(self):
        return self.start + timedelta(seconds=self.seconds)

    def utc(self):
        return self.wall().astimezone(timezone.utc).isoformat()

    def monotonic(self):
        return self.seconds

    def sleep(self, seconds):
        self.seconds += seconds


class Item:
    def __init__(self, device="COM15", serial="94A990398B40", vid=0x303A, pid=0x1002):
        self.device, self.serial_number, self.vid, self.pid = device, serial, vid, pid


def soak_lines(trial, start=1):
    """A short healthy soak body with continuous line numbers, in firmware format."""
    out = [
        "SOAK_TR n=%d t=100 node=1 sig=6041 from=0 to=8037 first=1 ne=1 ce=1" % start,
        "SOAK_TR n=%d t=200 node=2 sig=6041 from=0 to=8037 first=1 ne=1 ce=1" % (start + 1),
        ("SOAK_SUM n=%d t=300 trial=%d up=300 rx=8 tx=8 txRej=0 rxDrop=0 rxLost=0 unmatched=0 qRej=0 "
         "resFull=0 timeouts=0 cancelled=0 busOff=0 recov=0 twaiErr=0 twaiFlags=0 twaiDrop=0") % (start + 2, trial),
        ("SOAK_NODE n=%d t=300 node=1 ops=2 opsOk=2 opsFail=0 refused=0 steps=8 stepsOk=8 min=2000 mean=2500 "
         "max=3000 retireMax=1000 earlyReply=0 hb=0 hbGapMax=0 stopped=0") % (start + 3),
        ("SOAK_ABORT n=%d t=300 node=2 a0=00000000:0 a1=00000000:0 a2=00000000:0 a3=00000000:0 other=0" %
         (start + 4)),
    ]
    return out


def begin(trial, duration, interval=200, summary=60, reads=3):
    return ("SOAK_BEGIN n=0 t=50 trial=%d dur=%d interval=%d summary=%d monitors=%d identity=%d opDeadline=2000000 "
            "queue=250000 resp=250000 stack=9000 heap=90000 heapMin=89000 base=%s" %
            (trial, duration, interval, summary, bool(reads & 1), bool(reads & 2), "a" * 40))


def final_summary(trial, start, up):
    """The eleven records Soak::finishPhases requests after its final read."""
    fields = [
        ("SOAK_SUM", "trial=%d up=%d rx=16 tx=16 txRej=0 rxDrop=0 rxLost=0 unmatched=0 qRej=0 "
         "resFull=0 timeouts=0 cancelled=0 busOff=0 recov=0 twaiErr=0 twaiFlags=0 twaiDrop=0" % (trial, up)),
        ("SOAK_GAP", "gapMax=1000 gapWin=1000 ownerGap=1000 qHw=1 actHw=1 retHw=1 trHw=4 "
         "trOver=0 netDrop=0 stack=9000 heap=90000 heapMin=89000"),
        ("SOAK_CON", "lines=%d blocked=0 conRej=0 conHw=100 evFull=0 evLimit=0 evHw=2 anomalies=0 "
         "dumps=0 dumpSkip=0 dumpAb=0 trLost=0 dumpUs=0 defDump=0 defBusy=0 defTx=0 defInh=0 slips=0 "
         "sdkDefer=0" % (start + 2)),
    ]
    for node in (1, 2):
        fields.extend([
            ("SOAK_NODE", "node=%d ops=2 opsOk=2 opsFail=0 refused=0 steps=8 stepsOk=8 min=2000 mean=2500 "
             "max=3000 retireMax=1000 earlyReply=0 hb=0 hbGapMax=0 stopped=0" % node),
            ("SOAK_HIST", "node=%d b=0,8,0,0,0,0,0,0" % node),
            ("SOAK_OUT", "node=%d sdo=8,0,0,0,0,0,0,0,0,0,0,0 reason=8,0,0,0,0,0,0,0 "
             "read=0,2,0,0,0,0,0,0,0" % node),
            ("SOAK_ABORT", "node=%d a0=00000000:0 a1=00000000:0 a2=00000000:0 a3=00000000:0 other=0" % node),
        ])
    return ["%s n=%d t=%d %s" % (kind, start + i, up + 50, values)
            for i, (kind, values) in enumerate(fields)]


def end(trial, number, reason="duration", up=60_000_000):
    return "SOAK_END n=%d t=%d trial=%d reason=%s up=%d lines=%d settled=1" % (
        number, up + 50, trial, reason, up, number)


class Board:
    """The firmware's console, as far as the runner can see it. One object survives port reopens."""

    def __init__(self, clock):
        self.clock = clock
        self.active = False
        self.soaking = False
        self.writes = []
        self.queue = bytearray()
        self.trials = []
        self.fail_at = None       # (bytes served) raises a port error once.
        self.reset_after = {}     # trial ordinal -> extra bytes that end in a reboot.
        self.body = soak_lines    # Lines after SOAK_BEGIN.
        self.finish = True        # Say SOAK_END at the requested duration.
        self.drop_end = False     # Lose only the final line, after producing its summaries.
        self.end_at = None
        self.trial = None
        self.began_at = 0.0
        self.refuse = None
        self.block_write = None
        self.can_refuse = False
        self.served = 0
        self.reads = 0
        self.prefix = b""
        self.answer_ping = True
        self.resets = 0
        self.sent_bytes = bytearray()

    def serve(self, data):
        self.queue.extend(data)

    def text(self, line):
        self.serve((line + "\n").encode("utf-8"))

    def command(self, data):
        self.writes.append(bytes(data))
        if self.block_write and data.startswith(self.block_write):
            raise OSError("write timeout")
        if data == b"p":
            if self.answer_ping:
                self.serve((PONG % ("a" * 40, "b" * 64, self.active, self.soaking)).encode("ascii"))
        elif data == b"c":
            if self.can_refuse:
                self.text("CAN start refused or failed; no automatic retry")
            else:
                self.active = True
                self.text("CAN ready bitrate=1000000 TX17 RX16 S18; no request")
        elif data == b"X":
            self.text("SOAK_STOPPING; a started read settles first")
            if self.soaking:
                self.soaking = False
                self.emit_end("stopped")
        elif data.startswith(b"S"):
            if self.refuse:
                self.text("SOAK_REFUSED reason=%s; no work" % self.refuse)
                return
            trial, duration, interval, summary, reads = [int(x) for x in data[1:].strip().split(b",")]
            self.trial = trial
            self.trials.append(trial)
            self.soaking = True
            self.end_at = self.clock.seconds + duration
            self.began_at = self.clock.seconds
            self.text(begin(trial, duration, interval, summary, reads))
            for line in self.body(trial):
                self.text(line)
            extra = self.reset_after.get(len(self.trials))
            if extra is not None:
                self.serve(extra)
                self.soaking = False
                self.active = False
                self.resets += 1

    def tick(self):
        if self.soaking and self.finish and self.clock.seconds >= self.end_at:
            self.soaking = False
            self.emit_end("duration")

    def emit_end(self, reason):
        # A capture mutation may remove or duplicate a line; that does not change
        # the firmware's numbering of the following final summary.
        number = 1 + max((int(re.search(r"\bn=(\d+)", row).group(1))
                          for row in self.body(self.trial)), default=0)
        up = round((self.clock.seconds - self.began_at) * 1_000_000)
        for line in final_summary(self.trial, number, up):
            self.text(line)
        if not self.drop_end:
            self.text(end(self.trial, number + 11, reason, up))


class FakePort:
    def __init__(self, board):
        self.board = board
        self.closed = False
        self.dtr = self.rts = False

    @property
    def in_waiting(self):
        return len(self.board.queue)

    def read(self, size):
        board = self.board
        board.clock.seconds += 0.05
        board.tick()
        board.reads += 1
        if board.fail_at is not None and board.served >= board.fail_at:
            board.fail_at = None
            raise OSError("port vanished")
        size = min(size, len(board.queue))
        if board.fail_at is not None:
            size = min(size, board.fail_at - board.served)
        chunk = bytes(board.queue[:size])
        del board.queue[:size]
        board.served += size
        board.sent_bytes.extend(chunk)
        return chunk

    def write(self, data):
        self.board.command(data)
        return len(data)

    def close(self):
        self.closed = True


class Backend:
    def __init__(self, board, ports=None):
        self.board = board
        self.ports = [Item()] if ports is None else ports
        self.opened = []
        self.enumerations = 0
        self.vanish_for = 0

    def comports(self):
        self.enumerations += 1
        if self.vanish_for > 0:
            self.vanish_for -= 1
            return []
        return self.ports

    def open(self, device, baud):
        self.opened.append(device)
        return FakePort(self.board)


class Forbidden:
    """Any use of the port layer fails the test."""

    def comports(self):
        raise AssertionError("dry run enumerated")

    def open(self, device, baud):
        raise AssertionError("dry run opened " + device)


class Base(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.clock = Clock()
        self.board = Board(self.clock)
        self.backend = Backend(self.board)
        self.out = self.root / "run"

    def run_soak(self, *extra, duration="600"):
        argv = ["--duration-s", duration, "--output", str(self.out), "--reenumerate-s", "5"] + list(extra)
        code = soak.main(argv, self.backend, self.clock)
        for data in self.board.writes:
            self.assertRegex(data, ALLOWED)
        return code

    def run_json(self):
        return json.loads((self.out / "run.json").read_text(encoding="utf-8"))

    def events(self):
        rows = (self.out / "events.jsonl").read_text(encoding="utf-8").splitlines()
        return [json.loads(row) for row in rows]

    def names(self):
        return [row["event"] for row in self.events()]


class NormalRun(Base):
    def test_full_night_shape(self):
        code = self.run_soak(duration="100")
        self.assertEqual(code, 0)
        self.assertEqual(self.backend.opened, ["COM15"])
        self.assertEqual(self.board.writes[0], b"p")
        self.assertEqual(self.board.writes[1], b"c")
        self.assertTrue(self.board.writes[2].startswith(b"S"))
        self.assertEqual(len(self.board.writes), 3)
        trial = self.out / "trial-01"
        data = (trial / "rx.bin").read_bytes()
        self.assertEqual(data, bytes(self.board.sent_bytes))
        # The side file accounts for every byte, in order, at the time it arrived.
        rows = (trial / "rx.times.csv").read_text(encoding="utf-8").splitlines()[1:]
        offset = 0
        for row in rows:
            start, count = [int(x) for x in row.split(",")[:2]]
            self.assertEqual(start, offset)
            offset += count
        self.assertEqual(offset, len(data))
        self.assertIn("sig=6041", (self.out / "transitions.txt").read_text(encoding="utf-8"))
        summary = (self.out / "summary.txt").read_text(encoding="utf-8")
        self.assertIn("SOAK_SUM", summary)
        self.assertIn("DIGEST", summary)
        meta = json.loads((trial / "request.json").read_text(encoding="utf-8"))
        self.assertEqual((meta["status"], meta["reset"], meta["retry"], meta["command"]),
                         ("captured", False, False, "soak"))
        result = self.run_json()
        self.assertEqual(result["status"], "captured")
        self.assertEqual(result["trials"][0]["verdict"], "complete", result["trials"][0]["errors"])
        request = json.loads((self.out / "run_request.json").read_text(encoding="utf-8"))
        self.assertEqual(request["objects"]["read_disposition"], "accepted_not_qualified")
        self.assertNotIn("603F:00", request["objects"]["state"])

    def test_duration_comes_from_the_wall_clock_end(self):
        self.assertEqual(self.run_soak("--interval-ms", "250", "--summary-s", "30", "--reads", "monitors",
                                      duration="1800"), 0)
        trial, duration, interval, summary, reads = [
            int(x) for x in self.board.writes[2][1:].strip().split(b",")]
        self.assertEqual((interval, summary, reads), (250, 30, 1))
        self.assertLessEqual(duration, 1800)
        self.assertGreater(duration, 1790)
        self.assertEqual(trial, int(self.clock.start.timestamp()))

    def test_until_is_the_next_occurrence(self):
        now = datetime(2026, 11, 3, 22, 0, tzinfo=LOCAL)
        self.assertEqual(soak.parse_until("09:00", now), datetime(2026, 11, 4, 9, 0, tzinfo=LOCAL))
        self.assertEqual(soak.parse_until("23:15", now), datetime(2026, 11, 3, 23, 15, tzinfo=LOCAL))
        self.assertEqual(soak.parse_until("22:00", now), datetime(2026, 11, 4, 22, 0, tzinfo=LOCAL))
        for bad in ("9", "25:00", "09:60", "nine"):
            with self.assertRaises(soak.SoakError):
                soak.parse_until(bad, now)

    def test_already_started_controller_is_not_started_again(self):
        self.board.active = True
        self.assertEqual(self.run_soak(), 0)
        self.assertNotIn(b"c", self.board.writes)

    def test_bench_entry_still_lists_its_commands(self):
        self.assertEqual(s2_bench.COMMANDS["ping"], b"p")
        self.assertEqual(s2_bench.COMMANDS["soak-stop"], b"X")
        for name in s2_bench.COMMANDS:
            self.assertIn(name, evidence.EXPECTED)


class DryRun(Base):
    def test_host_timing_options_require_finite_nonnegative_values_before_port_access(self):
        for option in ("--reenumerate-s", "--keepalive-s"):
            for value in ("nan", "inf", "-inf", "-1"):
                with self.subTest(option=option, value=value):
                    with self.assertRaises(SystemExit):
                        soak.main(["--duration-s", "1", option + "=" + value, "--dry-run"],
                                  Forbidden(), self.clock)

    def test_touches_no_port_and_creates_nothing(self):
        code = soak.main(["--until", "09:00", "--dry-run", "--output", str(self.out)], Forbidden(), self.clock)
        self.assertEqual(code, 0)
        self.assertFalse(self.out.exists())
        self.assertEqual(self.clock.seconds, 0.0)

    def test_repair_tail_is_sent_only_when_asked_and_checked_first(self):
        # Prompt 55: the S line's optional (response_us, nodes, marker_ms) tail, parseSoakCommand's order.
        self.assertEqual(soak.soak_line(5, 60, 20, 1, 0), b"S5,60,20,1,0\n")
        self.assertEqual(soak.soak_line(5, 60, 20, 1, 0, (1000, 1, 100)), b"S5,60,20,1,0,1000,1,100\n")
        args = soak.arguments(["--duration-s", "60", "--response-us", "1000", "--nodes", "1", "--marker-ms", "100"])
        self.assertEqual(soak.repair_tail(args), (1000, 1, 100))
        self.assertIsNone(soak.repair_tail(soak.arguments(["--duration-s", "60"])))
        self.assertEqual(soak.repair_tail(soak.arguments(["--duration-s", "60", "--nodes", "2"])), (0, 2, 0))
        # Bench item (c): mask bit 4 adds the absent node 3 beside node 1 or 2, never alone.
        self.assertEqual(soak.repair_tail(soak.arguments(["--duration-s", "60", "--nodes", "7", "--marker-ms", "100"])),
                         (0, 7, 100))
        for bad in (["--response-us", "99"], ["--response-us", "250001"], ["--nodes", "4"], ["--nodes", "8"],
                    ["--marker-ms", "1001"]):
            with self.subTest(bad=bad), self.assertRaises(SystemExit):
                soak.main(["--duration-s", "1", "--dry-run"] + bad, Forbidden(), self.clock)

    def test_absent_node_line_parses(self):
        # The final summary line test/soak_test.cpp's three-channel absent-node case prints.
        record = evidence.parse_line(1, "SOAK_ABSENT n=164 t=7092000 node=3 probes=1 answered=0 timeouts=1 other=0 "
                                        "refused=0 explicit=1 held=4 unresolved=1 noResponse=3 responded=0 "
                                        "heartbeat=0 bootUps=0")
        self.assertEqual((record.status, record.extra), ("parsed", {}))
        self.assertEqual((record.values["node"], record.values["timeouts"], record.values["unresolved"],
                          record.values["noResponse"]), (3, 1, True, 3))
        self.assertIn("SOAK_ABSENT", soak.SUMMARY_KINDS)

    def test_duration_above_the_firmware_limit_is_refused(self):
        self.clock.start = datetime(2026, 11, 3, 8, 59, tzinfo=LOCAL)
        with self.assertRaises(SystemExit):
            soak.main(["--duration-s", "172801", "--dry-run"], Forbidden(), self.clock)


class Identity(Base):
    def refused(self, ports, *extra):
        self.backend.ports = ports
        code = soak.main(["--duration-s", "60", "--output", str(self.out)] + list(extra), self.backend, self.clock)
        self.assertEqual(code, 2)
        self.assertEqual(self.backend.opened, [])
        self.assertFalse(self.out.exists())

    def test_absent(self):
        self.refused([])

    def test_other_serial(self):
        self.refused([Item(serial="00000000")])

    def test_other_vid_pid(self):
        self.refused([Item(vid=0x1234)])

    def test_unrecorded_serial_argument(self):
        self.refused([Item(serial="00000000")], "--serial", "00000000")

    def test_two_devices_on_one_name(self):
        self.refused([Item(), Item()])

    def test_other_port_present_is_never_opened(self):
        self.backend.ports = [Item(device="COM99", serial="X"), Item()]
        self.assertEqual(self.run_soak(), 0)
        self.assertEqual(self.backend.opened, ["COM15"])


class Interruptions(Base):
    def test_port_wait_cannot_exceed_remaining_campaign_time(self):
        original = self.backend.comports
        calls = []

        def disappear():
            calls.append(1)
            return original() if len(calls) == 1 else []

        self.backend.comports = disappear
        self.assertEqual(self.run_soak("--reenumerate-s", "120", duration="1"), 1)
        self.assertEqual(self.clock.seconds, 1)
        self.assertEqual(self.backend.opened, [])
        self.assertEqual(self.board.writes, [])

    def test_late_port_does_not_admit_an_expired_trial(self):
        original = self.backend.comports
        calls = []

        def late():
            calls.append(1)
            return [] if len(calls) == 2 else original()

        self.backend.comports = late
        self.assertEqual(self.run_soak(duration="1"), 1)
        self.assertEqual(self.clock.seconds, 1)
        self.assertEqual(self.backend.opened, [])
        self.assertIn("time_is_up", self.names())

    def test_ping_wait_consumes_the_same_campaign_budget(self):
        original = self.board.command

        def slow_ping(data):
            if data == b"p":
                self.clock.seconds += 1
            original(data)

        self.board.command = slow_ping
        self.assertEqual(self.run_soak(duration="1"), 1)
        self.assertFalse(any(data.startswith(b"S") for data in self.board.writes))
        self.assertEqual(self.run_json()["reason"], "no_time_left")

    def test_backward_wall_clock_correction_does_not_extend_the_campaign(self):
        original = self.board.command

        def corrected(data):
            if data.startswith(b"S"):
                self.clock.start -= timedelta(days=1)
            original(data)

        self.board.command = corrected
        self.board.finish = False
        self.assertEqual(self.run_soak("--summary-s", "5", duration="10"), 0)
        self.assertLess(self.clock.seconds, 42)
        self.assertEqual(self.board.writes.count(b"X"), 1)
        self.assertEqual(len(self.board.trials), 1)

    def test_reset_mid_run_keeps_evidence_and_starts_a_new_trial(self):
        self.board.reset_after = {1: b"ESP-ROM:esp32s2-rc4-20191025\nrst:0x3 (RTC_SW_SYS_RST)\nS2_BENCH ready; x\n"}
        code = self.run_soak()
        self.assertEqual(code, 1)  # The first trial stays incomplete, whatever the second does.
        first = (self.out / "trial-01" / "rx.bin").read_bytes()
        self.assertIn(b"rst:0x3", first)
        self.assertIn(b"SOAK_TR", first)
        self.assertTrue((self.out / "trial-02" / "rx.bin").is_file())
        self.assertIn("board_reset", self.names())
        self.assertEqual(len(self.board.trials), 2)
        self.assertEqual(self.board.trials[1], self.board.trials[0] + 1)  # A new identity.
        # CAN was restarted explicitly for the new trial; the runner itself reset nothing.
        self.assertEqual(self.board.writes.count(b"c"), 2)
        rows = self.run_json()["trials"]
        self.assertEqual(rows[0]["verdict"], "incomplete")
        self.assertEqual(rows[1]["verdict"], "complete")
        meta = json.loads((self.out / "trial-01" / "request.json").read_text(encoding="utf-8"))
        self.assertEqual((meta["status"], meta["reason"]), ("failed", "board_reset"))

    def assert_missing_end(self):
        self.assertNotIn("board_reset", self.names())
        self.assertIn("idle_before_end", self.names())
        self.assertEqual(self.board.trials, [self.run_json()["trials"][0]["trial"]])
        self.assertEqual(self.run_json()["reason"], "missing_end")
        self.assertEqual(self.run_json()["trials"][0]["verdict"], "incomplete")
        raw = (self.out / "trial-01" / "rx.bin").read_bytes()
        self.assertEqual(raw, self.board.sent_bytes)
        self.assertIn(b"soak=0", raw)
        self.assertNotIn(b"SOAK_END", raw)
        writes = self.board.writes
        self.assertEqual(writes[:2], [b"p", b"c"])
        self.assertTrue(writes[2].startswith(b"S"))
        self.assertEqual(writes[3:].count(b"X"), 1)
        self.assertEqual(writes[3:].count(b"p"), self.names().count("silence"))
        self.assertTrue(all(w in (b"p", b"X") for w in writes[3:]))
        return raw

    def test_lost_boot_text_does_not_authorize_restart(self):
        self.board.reset_after = {1: b""}
        self.assertEqual(self.run_soak("--summary-s", "5", duration="100"), 1)
        self.assertEqual(self.board.resets, 1)
        self.assert_missing_end()

    def test_drop_only_end_on_same_boot(self):
        self.board.drop_end = True
        self.assertEqual(self.run_soak("--summary-s", "5", duration="60"), 1)
        self.assertEqual(self.board.resets, 0)
        self.assertIn(b"SOAK_SUM", self.assert_missing_end())

    def test_foreign_end_does_not_finish_the_current_capture(self):
        command = self.board.command
        injected = []

        def ping(data):
            command(data)
            if data == b"p" and self.board.soaking and not injected:
                injected.append(self.board.trial - 1)
                self.board.text(end(injected[0], 200, "duration", 1000000))

        self.board.command = ping
        self.assertEqual(self.run_soak("--summary-s", "5", duration="60"), 1)
        raw = (self.out / "trial-01" / "rx.bin").read_bytes()
        self.assertEqual(raw, self.board.sent_bytes)
        self.assertEqual(raw.count(b"SOAK_END"), 2)
        self.assertEqual(self.run_json()["reason"], "end:duration")
        self.assertEqual(self.run_json()["trials"][0]["verdict"], "inconsistent")
        self.assertEqual(len(self.board.trials), 1)
        self.assertEqual(self.board.writes[3:], [b"p"] * self.names().count("silence"))

    def test_foreign_begin_does_not_start_capture_or_reset_recovery(self):
        command = self.board.command

        def delayed(data):
            if data.startswith(b"S"):
                self.board.writes.append(data)
                trial = int(data[1:].split(b",")[0])
                self.board.text(begin(trial - 1, 60))
                self.board.serve(b"S2_BENCH ready; x\n")
            else:
                command(data)

        self.board.command = delayed
        self.assertEqual(self.run_soak(duration="60"), 1)
        self.assertEqual(self.run_json()["reason"], "no_begin")
        self.assertNotIn("board_reset", self.names())
        self.assertEqual(self.board.writes[:2], [b"p", b"c"])
        self.assertEqual(len(self.board.writes), 3)
        raw = (self.out / "trial-01" / "rx.bin").read_bytes()
        self.assertEqual(raw, self.board.sent_bytes)
        self.assertIn(b"SOAK_BEGIN", raw)

    def early_idle(self):
        command = self.board.command
        early = []

        def idle_ping(data):
            if data == b"p" and self.board.trials:
                early.append(self.clock.seconds < self.board.end_at)
                self.board.writes.append(data)
                self.board.serve((PONG % ("a" * 40, "b" * 64, True, False)).encode("ascii"))
            else:
                command(data)

        self.board.command = idle_ping
        return early

    def test_early_idle_then_delayed_end_preserves_one_trial(self):
        early = self.early_idle()
        self.assertEqual(self.run_soak("--summary-s", "5", duration="60"), 0)
        self.assertTrue(early[0])
        events = self.events()
        idle = next(row for row in events if row["event"] == "idle_before_end")
        self.assertEqual(idle["trial"], self.board.trials[0])
        self.assertEqual(len(self.board.trials), 1)
        self.assertNotIn("board_reset", self.names())
        self.assertEqual(self.run_json()["reason"], "end:duration")
        writes = self.board.writes
        self.assertEqual(writes[:2], [b"p", b"c"])
        self.assertTrue(writes[2].startswith(b"S"))
        self.assertEqual(writes[3:], [b"p"] * self.names().count("silence"))
        raw = (self.out / "trial-01" / "rx.bin").read_bytes()
        self.assertEqual(raw, self.board.sent_bytes)
        self.assertIn(b"SOAK_END", raw)

    def test_trial_count_is_bounded(self):
        reset = b"rst:0x3 (RTC_SW_SYS_RST)\nS2_BENCH ready; x\n"
        self.board.reset_after = {1: reset, 2: reset, 3: reset, 4: reset}
        self.assertEqual(self.run_soak("--max-trials", "2"), 1)
        self.assertEqual(len(self.board.trials), 2)
        self.assertIn("trials_exhausted", self.names())
        self.assertFalse((self.out / "trial-03").exists())

    def test_port_loss_under_a_soak_that_kept_running(self):
        self.board.fail_at = 600  # Inside the first trial's body.
        self.backend.vanish_for = 0
        code = self.run_soak()
        self.assertEqual(code, 1)
        self.assertIn("port_lost", self.names())
        self.assertIn("soak_still_running", self.names())
        # The old soak is stopped by command, not continued under a new name, then a new one begins.
        self.assertEqual(self.board.writes.count(b"X"), 1)
        self.assertEqual(self.board.writes.count(b"c"), 1)
        self.assertEqual(len(self.board.trials), 2)
        rows = self.run_json()["trials"]
        self.assertEqual(rows[0]["verdict"], "incomplete")
        self.assertEqual(self.run_json()["status"], "captured")

    def test_port_loss_then_idle_without_prior_end_refuses_another_start(self):
        self.board.fail_at = 600
        open_port = self.backend.open

        def reopen(device, baud):
            if self.board.trials:
                self.board.soaking = False
            return open_port(device, baud)

        self.backend.open = reopen
        self.assertEqual(self.run_soak(), 1)
        self.assertEqual(self.run_json()["reason"], "old_soak_did_not_end")
        self.assertIn("port_lost", self.names())
        self.assertNotIn("board_reset", self.names())
        writes = self.board.writes
        self.assertEqual(writes[:2], [b"p", b"c"])
        self.assertTrue(writes[2].startswith(b"S"))
        self.assertEqual(writes[3:], [b"p"])
        self.assertIn(b"soak=0", (self.out / "trial-02" / "rx.bin").read_bytes())

    def test_port_loss_truncates_a_line_and_keeps_every_byte(self):
        self.board.fail_at = 200  # Inside SOAK_BEGIN's text.
        self.run_soak("--max-trials", "1")
        data = (self.out / "trial-01" / "rx.bin").read_bytes()
        self.assertEqual(len(data), 200)
        self.assertIn("TRUNCATED", (self.out / "transitions.txt").read_text(encoding="utf-8"))
        rows = self.run_json()["trials"]
        self.assertEqual(rows[0]["verdict"], "incomplete")
        self.assertIn("truncated_line", {item["code"] for item in rows[0]["errors"]})

    def test_port_that_does_not_come_back_ends_the_run(self):
        self.board.fail_at = 600
        original = self.backend.comports
        calls = []

        def vanish():
            calls.append(1)
            # The first two are the check before the run and before its first trial.
            return [] if len(calls) > 2 else original()

        self.backend.comports = vanish
        self.assertEqual(self.run_soak(), 1)
        self.assertIn("port_not_back", self.names())
        self.assertEqual(len(self.board.trials), 1)

    def test_no_end_is_recorded_after_one_stop_request(self):
        self.board.finish = False
        board = self.board
        original = board.command

        def deaf(data):
            if data == b"X":
                board.writes.append(bytes(data))
                return
            original(data)

        board.command = deaf
        self.assertEqual(self.run_soak(duration="10"), 1)
        self.assertEqual(self.board.writes.count(b"X"), 1)
        self.assertEqual(self.run_json()["reason"], "no_end_after_stop")

    def test_silence_gets_one_local_ping_per_quiet_spell(self):
        self.board.answer_ping = True
        self.board.finish = True
        self.assertEqual(self.run_soak("--summary-s", "5", duration="60"), 0)
        self.assertIn("silence", self.names())
        pings = self.board.writes.count(b"p")
        self.assertGreater(pings, 1)
        self.assertLess(pings, 8)  # Each reply ends that quiet spell; it is not a poll.


    def test_keepalive_writes_only_newlines_and_counts_them(self):
        self.assertEqual(self.run_soak("--keepalive-s", "1", duration="30"), 0)
        newlines = self.board.writes.count(b"\n")
        self.assertGreater(newlines, 5)
        meta = json.loads((self.out / "trial-01" / "request.json").read_text(encoding="utf-8"))
        self.assertEqual(meta["host_keepalives"], newlines)
        self.assertEqual([w for w in self.board.writes if w != b"\n"][:2], [b"p", b"c"])
        self.assertEqual(self.run_json()["trials"][0]["verdict"], "complete")

    def test_no_keepalive_by_default(self):
        self.assertEqual(self.run_soak(duration="30"), 0)
        self.assertNotIn(b"\n", self.board.writes)


class Output(Base):
    def test_wrong_admitted_plan_fails_without_replaying_the_request(self):
        original = self.board.text

        def changed(line):
            if line.startswith("SOAK_BEGIN "):
                line = line.replace("interval=200", "interval=20")
            original(line)

        self.board.text = changed
        self.assertEqual(self.run_soak(), 1)
        row = self.run_json()["trials"][0]
        self.assertEqual(row["verdict"], "inconsistent")
        self.assertIn("request_byte_mismatch", {item["code"] for item in row["errors"]})
        self.assertEqual(sum(data.startswith(b"S") for data in self.board.writes), 1)

    def test_garbage_is_kept_and_counted(self):
        board = self.board
        original = board.text
        damaged = False

        def text(line):
            nonlocal damaged
            if line.startswith("SOAK_SUM") and not damaged:
                board.serve(b"\xff\xfe\x01garbage\nNOT_A_RECORD field=1\n")
                damaged = True
            original(line)

        board.text = text
        # Damaged output is never called complete, even when no numbered record went missing.
        self.assertEqual(self.run_soak(), 1)
        row = self.run_json()["trials"][0]
        self.assertEqual(row["verdict"], "incomplete")
        self.assertIn("malformed_line", {item["code"] for item in row["errors"]})
        self.assertNotIn("soak_line_gap", {item["code"] for item in row["errors"]})
        data = (self.out / "trial-01" / "rx.bin").read_bytes()
        self.assertIn(b"\xff\xfe\x01garbage", data)
        logged = (self.out / "transitions.txt").read_text(encoding="utf-8")
        self.assertIn("PARSE malformed", logged)
        self.assertIn("PARSE unknown", logged)
        self.assertEqual(self.run_json()["trials"][0]["unknown"], 1)

    def test_lost_line_is_found_by_its_number(self):
        def lossy(trial):
            rows = soak_lines(trial)
            del rows[1]
            return rows

        self.board.body = lossy
        self.board.finish = False
        self.assertEqual(self.run_soak(duration="5"), 1)
        self.assertEqual(self.run_json()["trials"][0]["verdict"], "incomplete")
        logged = (self.out / "transitions.txt").read_text(encoding="utf-8")
        self.assertIn("CHECK soak_line_gap", logged)

    def test_duplicate_line_is_inconsistent(self):
        def doubled(trial):
            rows = soak_lines(trial)
            rows.insert(1, rows[0])
            return rows

        self.board.body = doubled
        self.assertEqual(self.run_soak(), 1)
        row = self.run_json()["trials"][0]
        self.assertEqual(row["verdict"], "inconsistent")
        self.assertIn("soak_line_repeated", {item["code"] for item in row["errors"]})

    def test_host_backpressure_keeps_every_byte_in_bounded_reads(self):
        self.board.prefix = b""
        flood = [("SOAK_TR n=%d t=%d node=1 sig=606c from=%x to=%x first=%d ne=1 ce=1" % (
            i + 1, i, i, i + 1, 0 if i else 1)) for i in range(30000)]

        def body(trial):
            return flood

        self.board.body = body
        self.assertEqual(self.run_soak(duration="3000"), 0)
        data = (self.out / "trial-01" / "rx.bin").read_bytes()
        self.assertEqual(data, bytes(self.board.sent_bytes))
        self.assertGreater(len(data), soak.CHUNK_BYTES * 50)
        for row in (self.out / "trial-01" / "rx.times.csv").read_text(encoding="utf-8").splitlines()[1:]:
            self.assertLessEqual(int(row.split(",")[1]), soak.CHUNK_BYTES)
        meta = json.loads((self.out / "trial-01" / "request.json").read_text(encoding="utf-8"))
        self.assertGreater(meta["host_waiting_high_water"], soak.CHUNK_BYTES)
        # A night of records stays bounded in memory; the file holds them all.

    def test_blocked_command_write_is_never_repeated(self):
        self.board.block_write = b"S"
        self.assertEqual(self.run_soak("--max-trials", "1"), 1)
        self.assertEqual(sum(1 for w in self.board.writes if w.startswith(b"S")), 1)
        self.assertIn("port_lost", self.names())

    def test_refused_soak_ends_the_run_without_asking_again(self):
        self.board.refuse = "busy"
        self.assertEqual(self.run_soak(), 1)
        self.assertEqual(sum(1 for w in self.board.writes if w.startswith(b"S")), 1)
        self.assertEqual(self.run_json()["reason"], "refused:busy")

    def test_can_start_refusal_ends_the_run(self):
        self.board.can_refuse = True
        self.assertEqual(self.run_soak(), 1)
        self.assertEqual(self.run_json()["reason"], "can_start_refused")
        self.assertFalse(any(w.startswith(b"S") for w in self.board.writes))

    def test_silent_board_is_not_started(self):
        self.board.answer_ping = False
        self.assertEqual(self.run_soak(), 1)
        self.assertEqual(self.run_json()["reason"], "no_ping")
        self.assertEqual(self.board.writes, [b"p"])

    def test_anomalies_are_failed_evidence(self):
        def body(trial):
            rows = soak_lines(trial)
            rows.append("SOAK_ANOM n=6 t=400 id=1 kind=terminal node=2 dump=1 a=1 b=0")
            rows.append("SOAK_OP n=7 t=400 node=2 op=1 local=0 step=1 object=6041:00 outcome=3 reason=0 "
                        "stages=1f abort=00000000")
            rows.append("SOAK_NODE_STOP n=8 t=400 node=2 reason=unresolved lastOp=1")
            rows.append("SOAK_T n=9 a=1 i=0 k=1 p=390 id=602 ext=0 rtr=0 dlc=8 data=4041600000000000 ok=1 ex=0 "
                        "bounds=0 dlo=0 dhi=0 ce=1 st=0 tr=1 tf=1")
            rows.append("SOAK_TEND n=10 t=450 a=1 abandoned=0 held=50 unprinted=0")
            return rows

        self.board.body = body
        self.assertEqual(self.run_soak(), 3)
        row = self.run_json()["trials"][0]
        self.assertEqual(row["verdict"], "failed-evidence", row["errors"])
        self.assertEqual(row["soak"]["nodes_stopped"], {"2": "unresolved"})
        self.assertEqual(row["soak"]["anomalies"], {"terminal": 1})

    def test_repeated_failures_keep_host_notes_bounded(self):
        checker = evidence.SoakChecker(5)
        checker.feed(evidence.parse_line(1, begin(5, 60)))
        for number in range(1, 2000):
            checker.feed(evidence.parse_line(number + 1, (
                "SOAK_OP n=%d t=%d node=1 op=%d local=0 step=3 object=2102:00 outcome=1 reason=0 stages=3f "
                "abort=06020000") % (number, number, number)))
        checker.feed(evidence.parse_line(3000, "SOAK_ANOM n=9 t=1 id=1 kind=emcy node=1 dump=0 a=81 b=0"))
        self.assertEqual(len(checker.failed), checker.NOTES_PER_CODE)
        self.assertEqual(checker.code_counts["failed_operation"], 1999)
        self.assertEqual(checker.code_counts["soak_line_repeated"], 1)

    def test_announced_dump_that_never_arrives_is_incomplete(self):
        def body(trial):
            rows = soak_lines(trial)
            rows.append("SOAK_ANOM n=6 t=400 id=1 kind=emcy node=2 dump=1 a=82 b=0")
            return rows

        self.board.body = body
        self.assertEqual(self.run_soak(), 1)
        self.assertIn("soak_dump_missing", {item["code"] for item in self.run_json()["trials"][0]["errors"]})


class FirmwareFormats(unittest.TestCase):
    """The firmware's format strings and the grammar must name the same fields."""

    def grammar_fields(self, name):
        names = set()
        for row in evidence.GRAMMAR:
            if row.head.strip() == name:
                names |= set(evidence._compile(row.fields))
        return names

    def test_every_soak_format_is_in_the_grammar(self):
        text = (ROOT / "examples/s2_bench/Soak.cpp").read_text(encoding="utf-8")
        found = set()
        for name, body in re.findall(r'"(SOAK_[A-Z_]+) ((?:[^"]|"\s*")*?)\\n"', text):
            found.add(name)
            fields = re.findall(r"(\w+)=%", body)
            self.assertTrue(fields, name)
            self.assertLessEqual(set(fields), self.grammar_fields(name), name)
        self.assertTrue({"SOAK_BEGIN", "SOAK_T", "SOAK_SUM", "SOAK_GAP", "SOAK_CON", "SOAK_NODE", "SOAK_HIST",
                         "SOAK_OUT", "SOAK_ABORT", "SOAK_END", "SOAK_TR", "SOAK_ANOM", "SOAK_OP",
                         "SOAK_TEND", "SOAK_NODE_STOP"} <= found, found)

    def test_every_soak_line_fits_its_buffer_at_type_maxima(self):
        # SOAK_CON overflowed the 240-byte line at the end of a 3 h soak after a bus fault (2026-11-03).
        widths = {"llu": 20, "lu": 10, "u": 10, "lx": 8, "x": 8}
        line = int(re.search(r"LINE_BYTES = (\d+)",
                             (ROOT / "examples/s2_bench/Soak.h").read_text(encoding="utf-8")).group(1))
        console = int(re.search(r"OUTPUT_CAPACITY = (\d+)",
                                (ROOT / "examples/common/ProbePlatform.h").read_text(encoding="utf-8")).group(1))
        self.assertLessEqual(line, console)
        text = (ROOT / "examples/s2_bench/Soak.cpp").read_text(encoding="utf-8")
        found = set()
        for name, body in re.findall(r'"(SOAK_[A-Z_]+) ((?:[^"]|"\s*")*?)\\n"', text):
            found.add(name)
            body = re.sub(r'"\s*"', "", body)
            widest = re.sub(r"%(\d*)(ll|l)?([ux])",
                            lambda m: "9" * max(int(m.group(1) or 0), widths[(m.group(2) or "") + m.group(3)]), body)
            self.assertNotIn("%", widest.replace("%s", ""), name)
            # Name, space, body with %s at 64 characters, newline; vsnprintf needs one more.
            self.assertLess(len(name) + 2 + len(widest.replace("%s", "s" * 64)), line, name)
        self.assertIn("SOAK_CON", found)

    def test_every_bench_line_is_in_the_grammar(self):
        text = (ROOT / "examples/s2_bench/main/main.cpp").read_text(encoding="utf-8")
        for name, pattern in (("RESULT", r'"RESULT (.*?)\\n"\s*,'), ("PONG", r'"PONG (.*?)\\n"\s*,'),
                              ("STATS", r'"STATS (.*?)\\n"\s*,')):
            body = re.search(pattern, text, re.S).group(1)
            fields = set(re.findall(r"(\w+)=%", body))
            self.assertTrue(fields, name)
            self.assertLessEqual(fields, self.grammar_fields(name), name)
        frame_fields = set(re.findall(r"(\w+)=%", re.search(r'void trafficLine.*?\n}\n', text, re.S).group(0)))
        self.assertLessEqual(frame_fields, self.grammar_fields("TRAFFIC"))
        self.assertTrue({"epoch", "ctrl", "rec", "txk", "txr", "txf"} <= frame_fields)

    def test_new_record_fields_parse(self):
        record = evidence.parse_line(1, "RESULT op=4 req=4 oreq=17 step=2 object=6041:00 dir=0 outcome=0 ack=1 "
                                        "possible=1 uncertain=0 abort=00000000 cleanup=0 size=2 data=37800000 "
                                        "admitted=10 completed=20 ne=3 reason=0 st=3f")
        self.assertEqual(record.status, "parsed")
        self.assertEqual((record.values["req"], record.values["oreq"], record.values["ne"], record.values["st"]),
                         (4, 17, 3, 0x3f))
        self.assertEqual(record.extra, {})
        for line, expected in (
                ("TRAFFIC k=4 p=9 id=0 ext=0 rtr=0 dlc=0 data=0000000000000000 ok=1 exact=0 t=0 bounds=0 lo=0 "
                 "hi=0 epoch=2 ctrl=2", ("epoch", 2)),
                ("TRAFFIC k=1 p=9 id=601 ext=0 rtr=0 dlc=8 data=4041600000000000 ok=1 exact=0 t=0 bounds=0 lo=0 "
                 "hi=0 epoch=1 txk=0 txr=7 txf=1", ("txr", 7))):
            record = evidence.parse_line(1, line)
            self.assertEqual((record.status, record.extra), ("parsed", {}))
            self.assertEqual(record.values[expected[0]], expected[1])
        stats = evidence.parse_line(1, "STATS running=1 inhibited=0 rx=1 tx=1 dropped=0 errors=0 flags=00000000 "
                                       "stackFree=9 t=55 txRej=0 rxLost=0 unmatched=0 traceOver=0 ownerGap=3 conRej=0")
        self.assertEqual((stats.status, stats.extra, stats.values["t"]), ("parsed", {}, 55))
        self.assertEqual(stats.row.time, "t")

    def test_controller_records_reach_the_transition_log(self):
        data = (b"TRAFFIC k=4 p=9 id=0 ext=0 rtr=0 dlc=0 data=0000000000000000 ok=1 exact=0 t=0 bounds=0 lo=0 hi=0 "
                b"epoch=1 ctrl=2\n")
        report = evidence.replay_bytes(data, {})
        transitions = evidence.Transitions()
        transitions.observe(report)
        self.assertEqual([(e["signal"], e["to"], e["time_us"]) for e in transitions.entries],
                         [("controller_state", "2", 9)])

    def test_node_epoch_change_inside_a_record_is_a_contradiction(self):
        rows = ["MOTION_READINESS admitted: thirty uploads only; no enable/target/stop/save/retry",
                "RAW id=9 node=1 failure=0 lost=0 terminals=2 traffic=0 tail=0 tailLost=0 gap=2000",
                "RESULT step=1 object=1001:00 outcome=0 ack=1 possible=0 uncertain=0 abort=00000000 cleanup=0 size=1 "
                "data=00000000 admitted=1 completed=2 ne=1",
                "RESULT step=2 object=603f:00 outcome=0 ack=1 possible=0 uncertain=0 abort=00000000 cleanup=0 size=2 "
                "data=00000000 admitted=3 completed=4 ne=2",
                "END raw terminals=2 traffic=0 tail=0 tailLost=0 lost=0; r=release"]
        report = evidence.replay_bytes(("\n".join(rows) + "\n").encode(), {"command": "motion-readiness1"})
        self.assertIn("node_epoch_changed", {item["code"] for item in report.errors})
        self.assertEqual(report.node_epochs, [1, 2])

    def test_stale_raw_history_figure_is_gone(self):
        text = (ROOT / "examples/s2_bench/README.md").read_text(encoding="utf-8")
        self.assertNotIn("holds 26 terminals", text)
        header = (ROOT / "examples/s2_bench/RawEvidence.h").read_text(encoding="utf-8")
        count = re.search(r"RAW_EVIDENCE_FIELDS = (\d+)", header).group(1)
        self.assertIn("holds %s terminals" % count, text)


class ShortResponseItem(unittest.TestCase):
    """Prompt 55 item (a): SOAK_LINK's two timeout forms and the runner's per-trial verdict."""

    SPLIT = "replyTimeouts=3 localEnds=0"

    @staticmethod
    def link(timeouts, node=1):
        return ("SOAK_LINK", "node=%d reuse=marker %s aborts=0 markers=3 explicit=0 explicitOk=0 reopened=3 "
                "failed=0 other=0 reuseStopped=0 waits=0 noResponse=0 bootUps=0 responded=1 lastResponse=250 "
                "accepted=1" % (node, timeouts))

    @staticmethod
    def replay(*rows):
        # Line numbers run on from SOAK_BEGIN's n=0, as the firmware numbers them.
        lines = [begin(4, 60)] + ["%s n=%d t=300 %s" % (kind, i + 1, values) for i, (kind, values) in enumerate(rows)]
        return evidence.replay_bytes(("\n".join(lines) + "\n").encode(), {"command": "soak"})

    def summary(self, hist="0,3,0,0,0,0,0,0", reason="3,0,0,0,0,0,0,0", timeouts=SPLIT):
        return self.replay(("SOAK_HIST", "node=1 b=%s" % hist),
                           ("SOAK_OUT", "node=1 sdo=0,0,0,3,0,0,0,0,0,0,0,0 reason=%s read=0,0,0,0,0,0,0,0,0" % reason),
                           self.link(timeouts))

    def test_both_link_forms_parse_exactly(self):
        for timeouts, expected in ((self.SPLIT, {"replyTimeouts": 3, "localEnds": 0}), ("timeouts=3", {"timeouts": 3})):
            record = evidence.parse_line(1, "SOAK_LINK n=1 t=300 " + self.link(timeouts)[1])
            self.assertEqual((record.status, record.extra), ("parsed", {}), timeouts)
            self.assertEqual({key: record.values.get(key) for key in expected}, expected)
            self.assertFalse({"replyTimeouts", "localEnds", "timeouts"} - set(expected) & set(record.values))

    def test_a_link_line_needs_exactly_one_timeout_form(self):
        for timeouts, valid in ((self.SPLIT, True), ("timeouts=3", True), ("timeouts=3 " + self.SPLIT, False),
                                ("replyTimeouts=3", False), ("localEnds=0", False), ("", False)):
            report = self.replay(self.link(timeouts))
            self.assertEqual("soak_link_timeouts" not in {item["code"] for item in report.errors}, valid, timeouts)

    def test_final_counts_carry_the_handoff_and_both_timeout_kinds(self):
        final = self.summary(timeouts="replyTimeouts=2 localEnds=1").soak["final"]
        self.assertEqual(final, {"1": {"handed": 3, "sdo": [0, 0, 0, 3] + [0] * 8, "reason": [3] + [0] * 7,
                                       "timeouts": None, "replyTimeouts": 2, "localEnds": 1}})

    def test_item_a_verdicts(self):
        exercised = soak.short_response_item(self.summary().soak)
        self.assertEqual((exercised["verdict"], exercised["why"], exercised["handed_off"], exercised["local_ends"],
                          exercised["reply_timeouts"]), ("exercised", [], 3, 0, 3))
        for case, report, why in (
                ("queue expiry", self.summary(reason="2,1,0,0,0,0,0,0"), ["local_end"]),
                ("deadline", self.summary(reason="2,0,1,0,0,0,0,0"), ["local_end"]),
                ("local end", self.summary(timeouts="replyTimeouts=2 localEnds=1"), ["local_end"]),
                ("nothing handed off", self.summary(hist="0,0,0,0,0,0,0,0"), ["nothing_handed_off"]),
                ("no summary", self.replay(), ["no_summary", "nothing_handed_off"])):
            item = soak.short_response_item(report.soak)
            self.assertEqual((item["verdict"], item["why"]), ("not_exercised", why), case)
        # An image before 2026-12-05 prints one timeouts= count; the reason vector still decides.
        old = soak.short_response_item(self.summary(timeouts="timeouts=3").soak)
        self.assertEqual((old["verdict"], old["local_ends"], old["reply_timeouts"]), ("exercised", None, None))
        expired = soak.short_response_item(self.summary(reason="2,1,0,0,0,0,0,0", timeouts="timeouts=3").soak)
        self.assertEqual(expired["verdict"], "not_exercised")

    def test_retained_item_a_run_was_exercised(self):
        # The 2026-11-18 run: 2067 reads, all handed to the SDK and all ending in a reply timeout.
        capture = ROOT / "docs/bench/20261118T200253Z-p55a-shorttimeout/trial-01"
        meta = json.loads((capture / "request.json").read_text(encoding="utf-8"))
        report = evidence.replay_bytes((capture / "rx.bin").read_bytes(), meta, str(capture))
        self.assertEqual((report.soak["final"]["1"]["handed"], report.soak["final"]["1"]["timeouts"]), (2067, 2067))
        item = soak.short_response_item(report.soak)
        self.assertEqual((item["verdict"], item["handed_off"], item["queue_expired"], item["local_ends"]),
                         ("exercised", 2067, 0, None))

    def test_runner_records_the_verdict_only_for_a_forced_response(self):
        class Trial:
            identity, directory, offset = 7, Path("missing"), soak.REPLAY_LIMIT_BYTES + 1

        class Run:
            trials = [Trial()]

            class args:
                response_us = 1000

        rows = soak.verdicts(Run)
        self.assertEqual((rows[0]["verdict"], rows[0]["item_a"]["verdict"], rows[0]["item_a"]["why"]),
                         ("not_replayed", "not_exercised", ["no_summary", "nothing_handed_off"]))
        Run.args.response_us = None
        self.assertNotIn("item_a", soak.verdicts(Run)[0])


def check_transcript(path):
    """Every record the firmware really printed must parse with nothing left over."""
    data = Path(path).read_bytes()
    report = evidence.replay_bytes(data, {"command": "soak", "status": "captured", "trial": 9})
    problems = []
    for name in ("unknown", "malformed", "unknown_fields", "errors"):
        if getattr(report, name):
            problems.append("%s: %s" % (name, getattr(report, name)[:5]))
    required = {"SOAK_BEGIN", "SOAK_TR", "SOAK_ANOM", "SOAK_OP", "SOAK_EMCY", "SOAK_BOOT", "SOAK_NODE_STOP",
                "SOAK_T", "SOAK_TEND", "SOAK_SUM", "SOAK_GAP", "SOAK_CON", "SOAK_NODE", "SOAK_HIST", "SOAK_OUT",
                "SOAK_ABORT", "SOAK_END"}
    missing = required - set(report.kinds)
    if missing:
        problems.append("record kinds never printed: %s" % sorted(missing))
    if report.verdict != "failed-evidence" or report.soak.get("end") != "stopped":
        problems.append("verdict %s end %s" % (report.verdict, report.soak.get("end")))
    transitions = evidence.Transitions()
    transitions.observe(report)
    categories = {entry["category"] for entry in transitions.entries}
    if categories != {"health", "nmt", "status", "controller"}:
        problems.append("transition categories %s" % sorted(categories))
    # The transcript is every byte the fake UART accepted, including a blocked spell, so the
    # firmware's own counters must account for it exactly in every window.
    import io
    import s2_console_account
    # The fake UART has no line rate, so the wire-capacity plausibility bound is set out of reach.
    summary = s2_console_account.account(io.BytesIO(data), baud=10 ** 12)
    if summary["compared"] < 2 or summary["balanced"] != summary["windows"] or summary["without_counters"]:
        problems.append("console accounting %s" % {key: summary[key] for key in (
            "soak_con", "without_counters", "compared", "balanced", "reported")})
    problems.extend(check_frozen_dumps(path))
    problems.extend(check_pdo_upload(path))
    return problems


def check_pdo_upload(path):
    data = Path(f"{path}.pdo").read_bytes()
    report = evidence.replay_bytes(data, {"command": "soak", "status": "captured", "trial": 1})
    if report.errors or report.unknown or report.unknown_fields or report.malformed:
        return [f"PDO transcript parse errors {report.errors[:5]}"]
    problems = []
    received = [r.values for r in report.records if r.kind == "SOAK_T" and r.values["k"] == 0]
    samples = [(v["id"], v["dlc"], v["ex"], v["ok"]) for v in received[:5]]
    if samples != [(0x321, 8, 1, 1), (0x321, 8, 0, 0), (0x321, 7, 1, 0), (0x383, 8, 1, 0),
                   (0x581, 8, 0, 1)]:
        problems.append(f"PDO and SDO receive order or disposition {samples}")
    if report.verdict != "failed-evidence" or report.soak["anomalies"] != {"rx": 2, "unmatched": 1}:
        problems.append(f"PDO verdict {report.verdict} anomalies {report.soak['anomalies']}")
    summary = {r.kind: r.values for r in report.records if r.kind in ("SOAK_SUM", "SOAK_GAP", "SOAK_CON")}
    if (summary["SOAK_SUM"]["unmatched"] != 3 or summary["SOAK_SUM"]["rxDrop"] or
            summary["SOAK_GAP"]["netDrop"] or summary["SOAK_GAP"]["trOver"] or summary["SOAK_CON"]["trLost"]):
        problems.append(f"PDO accounting {summary}")
    for row in report.records:
        if row.kind == "SOAK_NODE" and (not row.values["steps"] or row.values["stepsOk"] != row.values["steps"]):
            problems.append(f"PDO workload upload failure {row.raw}")
    return problems


def check_frozen_dumps(path):
    cases = (
        # File suffix, expected indices, total loss, still unprinted at abandonment.
        ("0", list(range(905, 1001)), 0, 0),
        ("70", [905, 906, 907] + list(range(943, 1001)), 35, 0),
        ("128", [905, 906, 907], 93, 0),
        ("202", [905, 906, 907], 93, 0),
        ("0-abandoned", [905, 906, 907, 908], 92, 92),
        ("70-abandoned", [905, 906, 907], 93, 93),
        ("128-abandoned", [905, 906, 907], 93, 93),
        ("202-abandoned", [905, 906, 907], 93, 93),
        ("70-reblocked", [905, 906, 907, 943, 944, 945, 946], 89, 54),
        ("202-stop", [905, 906, 907], 93, 0),
        ("held", [], 96, 0),
    )
    problems = []
    for label, expected, lost, unprinted in cases:
        abandoned = unprinted != 0
        data = Path(f"{path}.dump-{label}").read_bytes()
        report = evidence.replay_bytes(data, {"command": "soak", "status": "captured", "trial": 1})
        records = report.records
        if report.errors or report.unknown_fields or any(record.status != "parsed" for record in records):
            problems.append(f"dump {label} parse errors {report.errors[:5]}")
            continue
        indices = [record.values["i"] for record in records if record.kind == "SOAK_T"]
        ends = [record.values for record in records if record.kind == "SOAK_TEND"]
        pressure = [record.values for record in records if record.kind == "SOAK_CON"]
        if indices != expected:
            problems.append(f"dump {label} indices {indices}")
        if (len(ends) != 1 or ends[0]["a"] != 1 or ends[0]["abandoned"] != abandoned or
                ends[0]["unprinted"] != unprinted or (abandoned and ends[0]["held"] != 5_000_000)):
            problems.append(f"dump {label} end records {ends}")
        if (not pressure or pressure[-1]["trLost"] != lost or pressure[-1]["dumpAb"] != int(abandoned)
                or pressure[-1]["dumps"] != 1):
            problems.append(f"dump {label} loss accounting {pressure[-1:]}")
        if report.soak.get("end") != "stopped" or report.verdict != "failed-evidence":
            problems.append(f"dump {label} verdict {report.verdict} end {report.soak.get('end')}")
        if label == "70":
            # Remove one host line without renumbering. This adds no firmware loss.
            for marker in (b"kind=unmatched ", b" i=943 "):
                damaged = b"".join(line for line in data.splitlines(True) if marker not in line)
                gap = evidence.replay_bytes(damaged, {"command": "soak", "status": "captured", "trial": 1})
                if (gap.verdict != "incomplete" or gap.soak["lost_lines"] != 1 or
                        any(error["code"] == "soak_dump_loss" for error in gap.errors)):
                    problems.append(f"dump {label} host gap {marker} {gap.verdict} {gap.errors[:2]}")
    return problems


def main():
    unittest.main(argv=sys.argv)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
