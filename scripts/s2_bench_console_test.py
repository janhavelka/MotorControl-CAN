#!/usr/bin/env python3
"""s2_bench_console.py against a fake board and clock: framing, step answers, refusals; no port, no pyserial."""

import io
from pathlib import Path
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parent))
import s2_bench_console as tool  # noqa: E402
import s2_uart_trial as uart

HEAD = '{"schema":"motorcontrolcan.console/1","protocol":3,"profile":"lichuan_c","type":"%s","id":%d,"command":"%s"'


def record(kind, ident, command, body):
    return (HEAD % (kind, ident, command) + body + "}\n").encode("ascii")


class Port:
    """Answers each complete step with scripted bytes, as the bench image would print them."""

    def __init__(self, answers):
        self.answers, self.queue, self.sent, self.closed = answers, b"", [], False
        self.partial = b""

    def write(self, data):
        self.sent.append(data)
        self.partial += data
        # A single bench byte or a whole line is one step.
        if len(data) == 1 and data != b"\n":
            key, self.partial = data, b""
        elif self.partial.endswith(b"\n"):
            key, self.partial = self.partial, b""
        else:
            return len(data)
        self.queue += self.answers.get(key, b"")
        return len(data)

    def read(self, size):
        data, self.queue = self.queue[:size], self.queue[size:]
        return data

    @property
    def in_waiting(self):
        return len(self.queue)

    def close(self):
        self.closed = True


class Item:
    def __init__(self, device, serial, vid=0x303A, pid=0x1002):
        self.device, self.serial_number, self.vid, self.pid = device, serial, vid, pid


class Backend:
    def __init__(self, port, serial="94A990398B40"):
        self.port, self.serial, self.opened = port, serial, None

    def comports(self):
        return [Item("COM15", self.serial)]

    def open(self, device, baud):
        self.opened = device
        return self.port


class Clock:
    def __init__(self):
        self.now = 0.0

    def __call__(self):
        self.now += 0.01
        return self.now


ARM = "TY1,7,1,0,100,19,1,4096,4096,1,32768,32768,1,262546,18,52,768,34309,65537,134,291,1,0,2000,3000,100"


class Tests(unittest.TestCase):
    def test_addressed_dump_and_release_require_matching_node_and_trial(self):
        body = "T!d37,900"
        release = "T!r37,900"
        wire = lambda text: (tool.sign_line(text) + "\n").encode()
        pong = b"PONG routes=21 baud=2000000 trial=1 records=37:900,2:900 controlled=2,37\n"
        answers = {b"p": pong, wire(body): b"DUMP trial node=37 trial=900\nEND trial node=2 trial=900; r=release\n",
                   wire(release): b"RELEASED trial node=37 trial=900\n"}
        code, port, _, _ = self.run_tool([body, release], answers, args=["--baud", "2000000"])
        self.assertEqual((code, port.sent), (1, [b"p", wire(body)]))
        answers[wire(body)] += b"END trial node=37 trial=900; r=release\n"
        code, port, _, _ = self.run_tool([body, release], answers, args=["--baud", "2000000"])
        self.assertEqual((code, port.sent), (0, [b"p", wire(body), b"p", wire(release)]))
        for response in (pong.replace(b"21 ", b"20 "), pong.replace(b"2000000", b"921600")):
            code, port, _, _ = self.run_tool([release], {b"p": response}, args=["--baud", "2000000"])
            self.assertEqual((code, port.sent), (2, [b"p"]))

    def test_restart_at_release_ping_preserves_capture_and_stops_before_release(self):
        release = "T!r1,7"
        pong = b"PONG routes=21 baud=2000000 records=1:7 controlled=1,2\n"
        boot = b"MCU reset reason=panic raw=4\n"
        # Split the marker at byte 256 both before and after the matching response.
        split = b"!" * 192 + b"\n" + pong
        self.assertEqual(len(split), 248)
        for reply in (boot + pong, pong + boot, b"!" * 248 + boot + pong, split + boot,
                      pong + boot[:8], pong.replace(b"routes=21", b"routes=20") + boot,
                      pong + b"entry 0x40023450\n", pong + b"SMOKE passive\n",
                      pong + b"MotorControl-CAN: console\n"):
            with self.subTest(reply=reply):
                answers = {b"p": reply, tool.frame(release)[0]: b"RELEASED trial node=1 trial=7\n"}
                code, port, lines, raw = self.run_tool([release, "o"], answers, args=["--baud", "2000000"])
                self.assertEqual((code, port.sent), (1, [b"p"]))
                self.assertIn("restart", lines[-1])
                self.assertEqual(raw, reply)

    def test_addressed_release_rejects_stale_ambiguous_or_premature_evidence(self):
        step = "T!r1,7"
        release = tool.frame(step)[0]
        pong = b"PONG routes=21 baud=2000000 records=1:7 controlled=1,2\n"
        refused = b"TRIAL_REFUSED reason=record node=1 trial=7; no work\n"
        ack = b"RELEASED trial node=1 trial=7\n"
        for reply in (pong.replace(b"1:7", b"1:8"), pong.replace(b"1:7", b"2:7"),
                      pong.replace(b"1:7", b"1:8,1:7"), pong.replace(b"1:7", b"1:8 records=1:7"),
                      pong.replace(b"1:7", b"-"), pong.replace(b"records=", b"trial=0 records="),
                      pong + pong.replace(b"1:7", b"1:8"), pong + b"PON", pong + ack, pong + ack[:8],
                      pong.rjust(256, b"\n") + pong.replace(b"1:7", b"1:8"),
                      ack + pong, pong + refused, b"PONG_REFUSED reason=capacity\n" + pong):
            with self.subTest(reply=reply):
                code, port, _, raw = self.run_tool([step], {b"p": reply, release: refused},
                                                   args=["--baud", "2000000"])
                self.assertEqual((code, port.sent), (2, [b"p"]))
                self.assertEqual(raw, reply)
        for reply in (ack.replace(b"trial=7", b"trial=8 trial=7"), ack.replace(b"node=1", b"node=2 node=1"),
                      refused + b"ESP-ROM:esp32s2\n"):
            with self.subTest(reply=reply):
                code, port, lines, raw = self.run_tool([step, "o"], {b"p": pong, release: reply},
                                                       args=["--baud", "2000000"])
                self.assertEqual(port.sent, [b"p", release])
                self.assertEqual(raw, pong + reply)
                if reply.startswith(refused):
                    self.assertEqual(code, 1)
                    self.assertIn("restart", lines[-1])
                else:
                    self.assertEqual(code, 2)

    def test_addressed_release_rejects_inventory_buffered_before_its_ping(self):
        pong = b"PONG routes=21 baud=2000000 records=1:7 controlled=1,2\n"
        line = b"CONSOLE open bitrate=1000000\n"
        for stale in (pong, b"PON", b"RELEASED trial node=1 trial=7\n"):
            with self.subTest(stale=stale):
                answers = {b"o": line + stale, b"p": pong}
                code, port, _, raw = self.run_tool(["o", "T!r1,7"], answers, args=["--baud", "2000000"])
                self.assertEqual((code, port.sent), (2, [b"o"]))
                self.assertEqual(raw, line + stale)

    def test_restart_in_the_last_reply_fails_the_session_without_repeating_the_release(self):
        step = "T!r1,7"
        release = tool.frame(step)[0]
        pong = b"PONG routes=21 baud=2000000 records=1:7 controlled=1,2\n"
        reply = b"RELEASED trial node=1 trial=7\nS2_BENCH ready\n"
        code, port, lines, raw = self.run_tool([step], {b"p": pong, release: reply}, args=["--baud", "2000000"])
        self.assertEqual((code, port.sent), (1, [b"p", release]))
        self.assertIn("restart", lines[-1])
        self.assertEqual(raw, pong + reply)

    def test_uart_trial_requires_two_long_complete_dumps_and_no_loss(self):
        pong = b"PONG routes=21 baud=3000000 elf=" + b"a" * 64 + b"\n"
        header = (b"TRIAL id=42 node=37 route=readiness-io failure=0 why=none lost=0 terminals=0 traffic=64 "
                  b"tail=0 tailLost=0 summaries=0 step=1 cycles=0 motion=0 case=0 unsettled=0 gap=1000\n")
        frames = [("TRAFFIC kind=0 time=%d id=725 ext=0 rtr=0 dlc=1 data=05 accepted=1 captureKnown=0\n"
                   % n).encode() for n in range(64)]
        end = b"END trial terminals=0 traffic=64 tail=0 tailLost=0 lost=0 node=37 trial=42; r=release\n"
        dump = header + b"".join(frames) + end
        counters = ',"ok":true,"inputDropped":0,"consoleDropped":0,"outputRejected":2'
        before, after = [record("reply", n, "drv", counters) for n in (uart.BEFORE, uart.AFTER)]
        bench_stats = b"STATS benchDiscard=0\n"
        data = bench_stats + before + pong + dump + pong + dump + after.replace(b'outputRejected":2', b'outputRejected":5') + bench_stats
        good = uart.assess(data, 3000000, 37, 42)
        self.assertTrue(good["clean"], good)
        self.assertTrue(uart.assess(data + b"TIMING pa", 3000000, 37, 42)["clean"])
        for flag in ("lost", "tailLost"):
            marker = (flag + "=0").encode()
            lost = (flag + "=1").encode()
            for boundary in (header, end):
                # Both identical dumps report the same source loss. Their row counts still match.
                damaged = data.replace(boundary, boundary.replace(marker, lost))
                report = uart.assess(damaged, 3000000, 37, 42)
                self.assertEqual(report["errors"], ["retained record reports " + flag])
        for bad in (data.replace(frames[3], b""), data.replace(frames[3], b"", 1), data[:-1],
                    data.replace(b'"consoleDropped":0', b'"consoleDropped":1', 1),
                    data.replace(bench_stats, b"STATS benchDiscard=2\n", 1),
                    data.replace(b'node=37 trial=42;', b'node=38 trial=42;')):
            self.assertFalse(uart.assess(bad, 3000000, 37, 42)["clean"])

    def run_tool(self, steps, answers, **extra):
        port = Port(answers)
        lines = []
        with tempfile.TemporaryDirectory() as directory:
            raw = Path(directory) / "rx.bin"
            argv = ["--output", str(raw), "--timeout", "2", "--terminal-timeout", "3"]
            for step in steps:
                argv += ["--send", step]
            code = tool.main(argv + extra.get("args", []), Backend(port, extra.get("serial", "94A990398B40")),
                             Clock(), lines.append)
            transcript = raw.read_bytes() if raw.exists() else b""
        return code, port, lines, transcript

    def test_route_lines_are_signed_as_the_runner_signs_them(self):
        data, answer = tool.frame("TA1,5")
        self.assertEqual(data, ("TA1,5,K%08x\n" % zlib.crc32(b"TA1,5")).encode("ascii"))
        self.assertEqual(answer, ("route", False))
        self.assertEqual(tool.frame(ARM)[1], ("route", True))
        self.assertEqual(tool.frame("@12 read state")[0], b"@12 read state\n")
        self.assertEqual(tool.frame("o"), (b"o", ("byte", "o")))
        for byte in "[]":
            self.assertEqual(tool.frame(byte), (byte.encode(), ("byte", byte)))
        for bad in ("@0 version", "@x version", "TA1,5,K00000000", "q", "", "@1 read\x01", "T" + "1" * 260):
            with self.assertRaises(tool.Failure):
                tool.frame(bad)

    def test_record_length_console_lines_are_paced_under_the_uart_ring(self):
        # A record line is longer than the S2 UART driver's 256-byte receive ring: paced pieces.
        text = "@3 record load " + "x" * (tool.CONSOLE_LINE_BYTES - 15)
        self.assertEqual(len(text), tool.CONSOLE_LINE_BYTES)
        data, answer = tool.frame(text)
        self.assertEqual((data, answer), ((text + "\n").encode("ascii"), ("console", 3)))
        with self.assertRaises(tool.Failure):
            tool.frame(text + "x")
        port, pauses = Port({data: record("reply", 3, "record", ',"ok":true,"status":"OK"')}), []
        session = tool.Session(port, Clock(), io.BytesIO(), [].append, sleep=pauses.append)

        class Args:
            timeout, terminal_timeout, no_terminal = 2.0, 3.0, False
        tool.run_step(session, text, Args)
        self.assertEqual(b"".join(port.sent), data)
        self.assertTrue(all(len(piece) <= tool.PACE_BYTES for piece in port.sent))
        self.assertEqual(pauses, [tool.PACE_GAP_S] * (len(port.sent) - 1))
        # A line that fits the ring still goes out as one write, without a pause.
        short = "@4 " + "y" * 252
        port.sent, pauses[:] = [], []
        port.answers[(short + "\n").encode("ascii")] = record("reply", 4, "y", ',"ok":true,"status":"OK"')
        tool.run_step(session, short, Args)
        self.assertEqual((port.sent, pauses), ([(short + "\n").encode("ascii")], []))

    def test_change_opt_in_is_explicit_signed_and_never_overwrites_a_flag(self):
        self.assertEqual(tool.change_arming(ARM, False), ARM)
        self.assertEqual(tool.change_arming(ARM, True), ARM + ",1")
        self.assertEqual(tool.change_arming(ARM + ",1", True), ARM + ",1")
        self.assertEqual(tool.change_arming(ARM + ",0", False), ARM + ",0")
        velocity = "TB1,9,1,30,500,500,100,7,2,2,262546,18,52,768,34309,65537,134,291,1500,1500,100"
        self.assertEqual(tool.change_arming(velocity, True), velocity + ",1")
        self.assertEqual(tool.change_arming("TX1,9,1,0", True), "TX1,9,1,0")
        for step, allowed in ((ARM + ",1", False), (ARM + ",0", True), (ARM + ",2", True), ("TY1,7", True)):
            with self.subTest(step=step), self.assertRaises(tool.Failure):
                tool.change_arming(step, allowed)
        body = ARM + ",1"
        signed = (tool.sign_line(body) + "\n").encode("ascii")
        answers = {signed: b"TRIAL admitted route=arm-move node=1 trial=7\n"
                           b"CONSOLE armed node=1 trial=7 changes=1 changeRecord=7; experiment\n"}
        code, port, _, transcript = self.run_tool([ARM], answers, args=["--allow-changes"])
        self.assertEqual(code, 0)
        self.assertEqual(port.sent, [signed])
        self.assertIn(b"changes=1 changeRecord=7", transcript)
        code, port, _, _ = self.run_tool([ARM + ",1"], answers)
        self.assertEqual(code, 1)
        self.assertEqual(port.sent, [])
        code, port, _, _ = self.run_tool(["@1 version"], {}, args=["--allow-changes"])
        self.assertEqual(code, 1)
        self.assertEqual(port.sent, [])

    def test_dry_run_opens_nothing(self):
        lines = []
        self.assertEqual(tool.main(["--dry-run", "--send", "o", "--send", "@1 version"], None, Clock(), lines.append), 0)
        self.assertEqual(lines, [repr(b"o"), repr(b"@1 version\n")])

    def test_arming_then_console_move_waits_for_each_answer(self):
        signed = (tool.sign_line(ARM) + "\n").encode("ascii")
        answers = {
            b"o": b"CONSOLE open slot0=node1 slot1=node2 bitrate=1000000; routes configured, nothing sent or selected\n",
            b"@1 host 0\n": record("reply", 1, "host", ',"ok":true,"status":"OK","wire_work":false'),
            signed: b"TRIAL admitted route=arm-move node=1 trial=7 motion=2 case=0; finite typed route, no retry\n"
                    b"TRIAL id=7 node=1 route=arm-move failure=0\n"
                    b"CONSOLE armed node=1 trial=7 route=arm-move relative=1 witness=1 scale=0 origin=0; x\n",
            b"@2 move relative 16 steps native 1 configured\n":
                record("reply", 2, "move", ',"ok":true,"status":"OK","result":"accepted","operation_id":1') +
                b"END trial terminals=27 traffic=60 tail=0 tailLost=0 lost=0; r=release\n" +
                record("value", 2, "move", ',"operation_id":1') +
                record("terminal", 2, "move", ',"ok":true,"status":"OK","outcome":"OBSERVED"'),
        }
        code, port, lines, transcript = self.run_tool(
            ["o", "@1 host 0", ARM, "@2 move relative 16 steps native 1 configured"], answers)
        self.assertEqual(code, 0, lines)
        self.assertEqual(port.sent, [b"o", b"@1 host 0\n", signed, b"@2 move relative 16 steps native 1 configured\n"])
        self.assertTrue(port.closed)
        self.assertIn(b"CONSOLE armed node=1", transcript)
        self.assertTrue(transcript.endswith(b'"outcome":"OBSERVED"}\n'))

    def test_refusals_end_the_run_and_send_nothing_more(self):
        refused = {b"@3 read state\n": record("reply", 3, "read", ',"ok":false,"status":"INVALID_CONFIG","detail":0,'
                                                              '"error":"bench_wire_work_active"')}
        code, port, lines, _ = self.run_tool(["@3 read state", "@4 version"], refused)
        self.assertEqual(code, 2)
        self.assertEqual(port.sent, [b"@3 read state\n"])
        self.assertTrue(lines[-1].startswith("STOPPED: refused"))
        signed = (tool.sign_line(ARM) + "\n").encode("ascii")
        arm_refused = {signed: b"TRIAL admitted route=arm-move node=1 trial=7\n"
                               b"CONSOLE arm refused node=1 trial=7 reason=route; nothing named\n"}
        code, port, _, _ = self.run_tool([ARM, "@5 moveby 16"], arm_refused)
        self.assertEqual((code, len(port.sent)), (2, 1))
        bench = {b"r": b"TRIAL release refused\n"}
        self.assertEqual(self.run_tool(["r", "p"], bench)[0], 2)
        terminal = {b"@6 stop fast\n": record("reply", 6, "stop", ',"ok":true,"result":"accepted","operation_id":3') +
                                      record("terminal", 6, "stop", ',"ok":false,"outcome":"DEADLINE"')}
        self.assertEqual(self.run_tool(["@6 stop fast"], terminal)[0], 2)

    def test_disarm_byte_freed_continues_and_kept_ends_the_run(self):
        freed = {b"u": b"DISARM freed node1=freed node2=none console=closed free=56912 largest=43008 routeWork=9416; "
                       b"nothing sent\n",
                 b"p": b"PONG target=esp32s2\n"}
        code, port, _, _ = self.run_tool(["u", "p"], freed)
        self.assertEqual((code, port.sent), (0, [b"u", b"p"]))
        kept = {b"u": b"DISARM kept node1=axis node2=freed console=kept:axis free=14788 largest=7680 routeWork=9416; "
                      b"nothing sent\n"}
        code, port, lines, _ = self.run_tool(["u", "p"], kept)
        self.assertEqual((code, port.sent), (2, [b"u"]))
        self.assertTrue(lines[-1].startswith("STOPPED: refused"))

    def test_damaged_line_is_echoed_as_ascii_until_the_restart(self):
        # 2026-12-07 run 031: a panic's bytes at another baud reached the echo as U+FFFD, which the
        # Windows cp1252 console could not encode, and the tool died before the next step.
        port = Port({b"s": b"STATS running=1\nCAN_TASK name=Can\x00\xff\xdf}\n"})
        printed = []

        def cp1252(text):
            text.encode("cp1252")
            printed.append(text)
        session = tool.Session(port, Clock(), io.BytesIO(), cp1252)

        class Args:
            timeout, terminal_timeout, no_terminal = 2.0, 3.0, False
        tool.run_step(session, "s", Args)
        port.queue += b"S2_BENCH ready\n"
        with self.assertRaisesRegex(tool.Failure, "restart"):
            session.until(lambda line: True if line.startswith("S2_BENCH") else None, 1.0)
        self.assertTrue(any("\\xff\\xdf" in line for line in printed))
        self.assertTrue(any("S2_BENCH ready" in line for line in printed))
        self.assertTrue(all(line.isascii() for line in printed))

    def test_release_waits_for_the_admitted_records_end(self):
        signed = (tool.sign_line("TX1,501,1,0") + "\n").encode("ascii")
        second = (tool.sign_line("TX1,502,1,0") + "\n").encode("ascii")
        answers = {
            signed: b"TRIAL admitted route=arm-witness node=1 trial=501 motion=0 case=0; x\n"
                    b"CONSOLE armed node=1 trial=501 route=arm-witness relative=0 witness=1 scale=0 origin=0; x\n",
            b"@2 stepsperturn 1600\n": record("reply", 2, "stepsperturn", ',"ok":true,"status":"OK"'),
            # The record's dump ends only after the console's reply here: `r` must wait for it.
            b"r": b"TRIAL record released; sessions and uncertainty retained\n",
            second: b"TRIAL admitted route=arm-witness node=1 trial=502 motion=0 case=0; x\n"
                    b"END trial terminals=4 traffic=8 tail=0 tailLost=0 lost=0; r=release\n"
                    b"CONSOLE armed node=1 trial=502 route=arm-witness relative=0 witness=1 scale=1 origin=0; x\n",
        }
        port = Port(answers)
        port.answers[b"@2 stepsperturn 1600\n"] += b"TRAFFIC k=1\n"
        lines = []
        session = tool.Session(port, Clock(), io.BytesIO(), lines.append)

        class Args:
            timeout, terminal_timeout, no_terminal = 2.0, 3.0, False
        tool.run_step(session, "TX1,501,1,0", Args)
        tool.run_step(session, "@2 stepsperturn 1600", Args)
        self.assertTrue(session.record_open)
        with self.assertRaises(tool.Failure):  # No END: the release is never sent.
            tool.run_step(session, "r", Args)
        self.assertEqual(port.sent, [signed, b"@2 stepsperturn 1600\n"])
        port.queue += b"END trial terminals=4 traffic=8 tail=0 tailLost=0 lost=0; r=release\n"
        tool.run_step(session, "r", Args)
        tool.run_step(session, "TX1,502,1,0", Args)
        self.assertFalse(session.record_open)
        tool.run_step(session, "r", Args)  # Its END was seen already: sent at once.
        self.assertEqual(port.sent, [signed, b"@2 stepsperturn 1600\n", b"r", second, b"r"])

    def test_paired_arming_two_moves_stops_release_then_dump(self):
        pair = "Ta1,8,1,0,100,19,1,4096,4096,1,32768,32768,1,262546,18,52,768,34309,65537,134,291,0,0,2000,3000,100,0"
        signed = (tool.sign_line(pair) + "\n").encode("ascii")
        self.assertEqual(tool.frame(pair)[1], ("route", True))
        self.assertEqual(tool.frame("Te1,9")[1], ("route", True))
        self.assertEqual(tool.frame("wait 4"), (b"", ("wait", 4)))
        self.assertEqual(tool.frame("pause 250"), (b"", ("pause", 250)))
        self.assertEqual(tool.frame("release-all"), (b"", ("release", None)))
        for bad in ("wait 0", "wait x", "pause", "release all"):
            with self.assertRaises(tool.Failure):
                tool.frame(bad)
        admitted = (b"TRIAL admitted route=arm-move-pair node=1 trial=8 motion=2 case=0; finite typed route, no retry\n"
                    b"TRIAL_PAIR id=8 nodes=1,2 route=arm-move-pair failure=0 why=none terminals=36 traffic=70 lost=0; "
                    b"full record retained: d dumps it, r only after that\n"
                    b"CONSOLE armed pair nodes=1,2 trial=8 route=arm-move-pair; prerequisites named for both, "
                    b"nothing sent\n")
        ok = ',"ok":true,"status":"OK"'

        def accepted(ident, command, operation):
            return record("reply", ident, command, ok + ',"result":"accepted","operation_id":%d' % operation)
        answers = {
            signed: admitted,
            b"@1 useaddr 1\n": record("reply", 1, "useaddr", ok),
            b"@2 move absolute 800 steps native 30 configured\n": accepted(2, "move", 1),
            b"@3 useaddr 2\n": record("reply", 3, "useaddr", ok),
            b"@4 move absolute 1600 steps native 30 configured\n": accepted(4, "move", 2),
            b"@5 stop 2 normal\n": accepted(5, "stop", 3) + record("terminal", 4, "move", ',"ok":false') +
                                   record("terminal", 5, "stop", ',"ok":true'),
            b"@6 stop all fast\n": accepted(6, "stop", 4) + record("terminal", 2, "move", ',"ok":false') +
                                   record("terminal", 6, "stop", ',"ok":true'),
            b"@7 release 1\n": record("reply", 7, "release", ok),
            b"@8 release 2\n": record("reply", 8, "release", ok),
            b"@9 release 3\n": record("reply", 9, "release", ok),
            b"@10 release 4\n": record("reply", 10, "release", ok),
            b"d": b"TRIAL id=8 node=1 route=arm-move-pair failure=0\nTRIAL_PLAN route=arm-move-pair node=1 pair=2\n"
                  b"END trial terminals=36 traffic=70 tail=0 tailLost=0 lost=0; r=release\n",
            b"r": b"TRIAL record released; sessions and uncertainty retained\n",
        }
        steps = [pair, "@1 useaddr 1", "@2 move absolute 800 steps native 30 configured", "@3 useaddr 2",
                 "@4 move absolute 1600 steps native 30 configured", "pause 100", "@5 stop 2 normal",
                 "@6 stop all fast", "wait 2", "wait 4", "release-all", "d", "r"]
        code, port, lines, transcript = self.run_tool(steps, answers, args=["--no-terminal"])
        self.assertEqual(code, 0, lines)
        self.assertEqual(port.sent, [signed, b"@1 useaddr 1\n", b"@2 move absolute 800 steps native 30 configured\n",
                                     b"@3 useaddr 2\n", b"@4 move absolute 1600 steps native 30 configured\n",
                                     b"@5 stop 2 normal\n", b"@6 stop all fast\n", b"@7 release 1\n", b"@8 release 2\n",
                                     b"@9 release 3\n", b"@10 release 4\n", b"d", b"r"])
        self.assertIn(b"TRIAL_PAIR id=8", transcript)
        # Before `d`, `r` is sent at once and the firmware's refusal ends the run; so does `d`'s own refusal.
        early = {signed: admitted, b"r": b"TRIAL release refused reason=undumped; d first\n"}
        code, port, _, _ = self.run_tool([pair, "r"], early)
        self.assertEqual((code, port.sent), (2, [signed, b"r"]))
        held = {signed: admitted, b"d": b"DUMP refused reason=console; release the console's results first\n"}
        code, port, _, _ = self.run_tool([pair, "d"], held)
        self.assertEqual((code, port.sent), (2, [signed, b"d"]))
        refused = {signed: admitted.replace(b"CONSOLE armed pair nodes=1,2 trial=8 route=arm-move-pair; prerequisites "
                                            b"named for both, nothing sent",
                                            b"CONSOLE arm refused node=2 trial=8 reason=prerequisites; pair: this "
                                            b"trial armed neither node")}
        code, port, _, _ = self.run_tool([pair, "@1 useaddr 1"], refused)
        self.assertEqual((code, port.sent), (2, [signed]))

    def test_other_lines_and_other_ids_do_not_answer_a_step(self):
        answers = {b"@7 version\n": b"TRAFFIC k=1 p=2 id=581\n" + record("reply", 70, "version", ',"ok":true') +
                                    b'{"schema":"other"}\n' + record("reply", 7, "version", ',"ok":true')}
        self.assertEqual(self.run_tool(["@7 version"], answers)[0], 0)
        self.assertEqual(self.run_tool(["@8 version"], {})[0], 1) # Nothing answers: a timeout.
        self.assertEqual(self.run_tool(["@9 version"], {}, serial="0000")[0], 1) # Not the fixture.


if __name__ == "__main__":
    unittest.main()
