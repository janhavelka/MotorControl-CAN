# SPDX-License-Identifier: MIT
"""Offline campaign tests. Even the admitted CLI is run with in-memory instruments."""
from contextlib import redirect_stdout, redirect_stderr
from copy import deepcopy
import io
import json
from pathlib import Path
import sys
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import hil
import hil_campaign as campaign
import hil_instruments as devices
import hil_rehearsal as simulation
from hil_observations import wire
from hil_plan import DRIVER, PROCEDURES, encoded, digest
import s2_bench as s2
from s2_bench_test import Board, Clock, Item
import s2_evidence
import s2_pdo_test as pdo_test


class CampaignTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cases = json.loads((DRIVER / "SEQUENCE.json").read_bytes())["cases"]
        cls.plan = simulation.candidate(cls.cases, "a" * 40)
        cls.host = {key: ("", "COMPLETE") for key in hil.HOST_STEPS}

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.run = self.root / "records"
        self.fake = simulation.Fake(self.plan, self.run)
        self.enterContext(patch.object(s2, "RealBackend", side_effect=AssertionError("device access")))

    def cli(self, *args, progress=None):
        out = io.StringIO()
        with patch.object(hil, "check_plan", return_value=({"passed": True}, self.cases, progress or self.host)), \
                patch.object(campaign, "git", return_value="a" * 40), redirect_stdout(out):
            rc = hil.main(list(map(str, args)))
        return rc, json.loads(out.getvalue())

    def test_command_replay_and_damage(self):
        with patch.dict(sys.modules, {"serial": None}):
            code, result = self.cli("--rehearse", "--out", self.run)
            self.assertEqual(code, 0, result)
            self.assertEqual(result["kind"], campaign.FAKE)
            self.assertFalse(result["hardware_qualified"])
            self.assertEqual(self.cli("--replay", self.run), (0, result))
        summary, original = campaign.document(self.run / "summary.json")
        self.assertEqual({row["trial"] for row in summary["procedures"]},
                         {t["id"] for case in self.cases for t in case["trials"]})
        for row, p in zip(summary["procedures"], PROCEDURES, strict=True):
            self.assertEqual(row["verdict"], "excluded" if p.exclusion else "observed")
            self.assertEqual([s["action"] for s in row["steps"]], list(p.actions))
            self.assertEqual(row["report"], "docs/reports/" + p.package + ".md")
            for entry in row["steps"]:
                if entry["action"] == "s2:cancel":
                    self.assertTrue(entry["evidence"]["parent_uncertain"])
                if entry["action"] == "pair:fast":
                    self.assertEqual(entry["evidence"]["parent_uncertain"], {"1": True, "2": True})
        self.assertEqual(self.cli("--rehearse", "--out", self.run)[0], 1)
        self.assertEqual(campaign.document(self.run / "summary.json")[1], original)
        for relative in ("001-baseline/native.json", "001-baseline/intent.json", "001-baseline/after.json",
                         "review.json", "plan.json"):
            path = self.run / relative
            raw = path.read_bytes()
            path.write_bytes(raw[:-1])
            self.assertEqual(self.cli("--replay", self.run)[0], 1, relative)
            path.write_bytes(raw)
        summary["kind"] = campaign.LIVE
        (self.run / "summary.json").write_bytes(encoded(summary))
        self.assertEqual(self.cli("--replay", self.run)[0], 1)

    def test_no_live_admission(self):
        frozen, review = self.root / "freeze", self.root / "review"
        fingerprint = campaign.save(frozen, self.plan)
        pin = campaign.save(review, dict(candidate_sha256=fingerprint, stage="19", independent_review="18",
                                         reviewer="review", approved=True, verified_revision="a" * 40))
        args = ["--attended", frozen, "--out", self.run, "--review", review, "--pin", pin]
        host = dict(self.host)
        host["19"] = ("", "Pending")
        self.assertEqual(self.cli(*args, progress=host)[0], 2)
        self.assertEqual(self.cli(*args[:-1], "0" * 64)[0], 1)
        self.assertEqual(self.cli(*args)[0], 1)
        frozen.write_bytes(frozen.read_bytes() + b" ")
        self.assertEqual(self.cli(*args)[0], 1)
        self.assertFalse(self.run.exists())
        with self.assertRaises(ValueError):
            campaign.validate(self.plan, self.cases, campaign.LIVE, self.run)
        with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            hil.main(["--attend", str(frozen)])

    def test_review_and_order(self):
        for mutation in ("plan", "witness", "effect", "job", "budget", "restore", "approval", "cycle", "motion"):
            plan = deepcopy(self.plan)
            jobs = {j["name"]: j for j in plan["jobs"]}
            if mutation == "plan":
                plan["plan_sha256"] = "0" * 64
            if mutation == "witness":
                del plan["fixture"]["instruments"]["shaft2"]
            if mutation == "effect":
                jobs["seven"]["steps"][0]["writes"].append([1, 0x6040, 0, 2, 15])
            if mutation == "job":
                jobs["common"].pop("exclude")
            if mutation == "budget":
                plan["fixture"]["save_budget"] = 1
            if mutation == "restore":
                jobs["two-saves"]["restore"] = {}
            if mutation == "approval":
                jobs["baseline"]["steps"][1]["approval"] = jobs["baseline"]["steps"][0]["approval"]
            if mutation == "cycle":
                plan["jobs"].reverse()
            if mutation == "motion":
                jobs["stop-proof"] = dict(name="stop-proof", exclude="unavailable")
                plan["jobs"] = list(jobs.values())
            with self.subTest(mutation=mutation), self.assertRaises((ValueError, KeyError)):
                campaign.execute(plan, self.cases, self.run, self.fake, {})
            self.assertEqual(self.fake.sent, [])
            self.assertFalse(self.run.exists())

    def test_attendance_gate_and_disconnect(self):
        # A temporary handoff exercises admission through the first attempted instrument check.
        # The only backend is a disconnected in-memory double. Never create a positive live record.
        plan = deepcopy(self.plan)
        plan.update(kind=campaign.LIVE, session="test-one")
        for job in plan["jobs"][1:]:
            if "exclude" not in job:
                reason = "outside this fixture"
                name = job["name"]
                job.clear()
                job.update(name=name, exclude=reason)
        f = plan["fixture"]
        f.update(operator="operator", fixture_id="station")
        f["instruments"] = {name: "test-" + name for name in f["instruments"]}
        for name in ("s2", "installed"):
            f[name]["install_record"] = "test-install-" + name
            f[name]["port"] = s2.FIXTURE["port"] if name == "s2" else "double"
            for key in ("elf", "binary"):
                raw = (name + key).encode()
                (self.root / (name + "." + key)).write_bytes(raw)
                f[name][key] = digest(raw)
        (self.root / "backup.json").write_bytes(b"{}")
        f["backup_sha256"] = digest(b"{}")
        (self.root / "ledger.jsonl").write_bytes(b"")
        frozen, review = self.root / "freeze", self.root / "review"
        fingerprint = campaign.save(frozen, plan)
        pin = campaign.save(review, dict(candidate_sha256=fingerprint, stage="19", independent_review="18",
                                         reviewer="review", approved=True, verified_revision="a" * 40,
                                         ledger_sha256=digest(b""), expires=int(time.time()) + 600))
        args = ["--attended", frozen, "--review", review, "--pin", pin, "--out"]
        attempts = []

        def disconnected(*_):
            attempts.append("open")
            raise ConnectionError

        def invoke(out):
            output = io.StringIO()
            output.isatty = lambda: True
            with redirect_stdout(output):
                return hil.main(list(map(str, args + [out])))

        self.enterContext(patch.object(hil, "check_plan", return_value=({"passed": True}, self.cases, self.host)))
        self.enterContext(patch.object(campaign, "git", side_effect=lambda command, *_:
                                       {"rev-parse": "a" * 40, "branch": "main", "status": ""}[command]))
        self.enterContext(patch.object(Path, "home", return_value=self.root))
        self.enterContext(patch.dict(sys.modules, {"serial": SimpleNamespace(VERSION="3.5")}))
        self.enterContext(patch.object(sys.stdin, "isatty", return_value=True))
        backend = SimpleNamespace(comports=lambda: [Item()], open=disconnected)
        self.enterContext(patch.object(s2, "RealBackend", return_value=backend))
        self.enterContext(patch.object(campaign.Station, "hold", simulation.Fake(plan, self.run).hold))
        with patch("builtins.input", return_value="no"):
            self.assertEqual(invoke(self.run), 1)
            self.assertFalse(attempts)
        with patch("builtins.input", return_value="yes"):
            self.assertEqual(invoke(self.run), 1)
            self.assertEqual(attempts, ["open"])
            self.assertEqual(campaign.document(self.run / "summary.json")[0]["error"], "ConnectionError")
            self.assertEqual(invoke(self.root / "resume"), 1)
            # A different document hash must not reopen an interrupted session.
            frozen.write_bytes(frozen.read_bytes() + b"\n")
            amended = dict(json.loads(review.read_bytes()), candidate_sha256=digest(frozen.read_bytes()))
            review.write_bytes(encoded(amended))
            args[5] = digest(review.read_bytes())
            self.assertEqual(invoke(self.root / "amended"), 1)
            self.assertEqual(attempts, ["open"])

    def test_physical_readings_and_cleanup(self):
        f = self.plan["fixture"]
        for p, job in zip(PROCEDURES, self.plan["jobs"]):
            for step in job.get("steps", []):
                request = dict(board="s2", phase="before")
                before = self.fake.hold(request, step, self.root)
                request = dict(board="s2", phase="after")
                data = self.fake.hold(request, step, self.root)
                key = step["action"].split(":")[1]
                if key in campaign.MOTION:
                    before["stop_proved"] = False
                    with self.assertRaises(ValueError):
                        campaign.check_start(key, before, step, f)
                if step["ranges"]:
                    data["observed"].pop(next(iter(step["ranges"])))
                elif step["writes"]:
                    data["frames"] = [[0, 0, 0x701, "7f"]]
                    data["count"] = 1
                else:
                    data["settings"]["scale"] = -1
                with self.subTest(step=step["approval"]), self.assertRaises(ValueError):
                    campaign.check_readings(p, step["action"], step, f, data, before["state"])

    def test_every_hold(self):
        # Replay every predecessor within this procedure. The clear needs the
        # actual incident, and a partial procedure must keep its uncertainty.
        procedures = campaign.validate(self.plan, self.cases, campaign.FAKE, self.run)
        hits = 0
        with patch.object(Path, "mkdir", lambda *_a, **_kw: None), patch.object(campaign, "save", lambda *_: "hash"), \
                patch.object(campaign, "artifacts", lambda *_: {}):
            for p, job in zip(procedures, self.plan["jobs"]):
                for index, step in enumerate(job.get("steps", [])):
                    plan = dict(self.plan, jobs=[dict(job, steps=job["steps"] + [step])])
                    for phase in ("before", "after"):
                        self.fake = simulation.Fake(plan, self.run)
                        calls = []

                        def stop(request, *args):
                            if phase == request["phase"] and request["approval"] == step["approval"]:
                                raise KeyboardInterrupt
                            return simulation.Fake.hold(self.fake, request, *args)

                        def dispatch(action, *args):
                            calls.append(action)
                            return simulation.Fake.execute(self.fake, action, *args)

                        self.fake.hold = stop
                        self.fake.execute = dispatch
                        with patch.object(campaign, "validate", return_value=[p]):
                            result = campaign.execute(plan, self.cases, self.run, self.fake, {})
                        self.assertEqual(result["error"], "KeyboardInterrupt", (step["approval"], phase))
                        self.assertEqual(result["status"], "inhibited")
                        self.assertEqual(result["uncertain"], index > 0 or phase == "after")
                        self.assertEqual(calls, list(p.actions[:index + int(phase == "after")]))
                        hits += 1
        self.assertEqual(hits, 2 * sum(len(p.actions) for p in PROCEDURES))

    def test_no_traffic_before_fresh_approval(self):
        for field in ("operator", "approved", "present", "ready", "exclusive", "cutoff_ready", "fixture", "elf",
                      "instruments", "request", "time_ms", "state", "settings"):
            def change(*args):
                return dict(simulation.Fake.hold(self.fake, *args), **{field: 0})
            self.fake.hold = change
            result = campaign.execute(self.plan, self.cases, self.root / field, self.fake, {})
            self.assertEqual((result["status"], result["uncertain"], self.fake.sent), ("inhibited", False, []))

    def test_unsafe_results_stop_at_first_action(self):
        for problem in ("disconnect", "truncated", "lost", "missing", "unknown", "cleanup", "foreign", "boot"):
            run = self.root / problem
            fake = simulation.Fake(self.plan, run)

            def damage(request, *args):
                data = simulation.Fake.hold(fake, request, *args)
                if request["phase"] == "after":
                    if problem == "disconnect":
                        raise ConnectionError
                    if problem == "truncated":
                        data["complete"] = False
                    if problem == "lost":
                        data["dropped"] = 1
                    if problem == "missing":
                        data["count"] += 1
                    if problem == "unknown":
                        data["state"][0]["pending"] = True
                    if problem == "cleanup":
                        data["restored"] = False
                    if problem in ("foreign", "boot"):
                        data["frames"] = [[0, 0, 0, "8100"] if problem == "foreign" else [0, 0, 0x701, "00"]]
                        data["count"] = 1
                return data

            fake.hold = damage
            result = campaign.execute(self.plan, self.cases, run, fake, {})
            self.assertEqual(result["status"], "inhibited", problem)
            self.assertEqual(result["cleanup"], "unverified")
            self.assertEqual(fake.sent, ["s2:start"])
            if problem == "cleanup":
                self.assertTrue(result["uncertain"])
            self.assertEqual(self.cli("--replay", run)[0], 1)

    def test_scoped_budget_and_refusals(self):
        # All observations are rehearsed. A single physical admission must
        # select only a reviewed subset within the existing campaign caps.
        ledger = s2.Campaign(self.root / "ledger", False, True)
        for p, job in zip(PROCEDURES, self.plan["jobs"], strict=True):
            with self.subTest(p=p.name):
                if p.exclusion:
                    plan = deepcopy(self.plan)
                    plan["jobs"][PROCEDURES.index(p)] = dict(name=p.name, steps=[])
                    with self.assertRaises(ValueError):
                        campaign.validate(plan, self.cases, campaign.FAKE, self.run)
                else:
                    campaign.check_budget(dict(self.plan, jobs=[job]), ledger)
        self.assertEqual(ledger.entries, [])
        self.assertFalse(ledger.path.exists())

    def test_return_save_on_confirmed_route(self):
        f = self.plan["fixture"]
        job = next(j for j in self.plan["jobs"] if j["name"] == "saved-address")
        step = next(s for s in job["steps"] if s["action"] == "s2:save-return")
        self.assertEqual(step["before"]["stored"], f["stored"])
        self.assertEqual(step["before"]["route"], f["spare"])
        _, args, fields = devices.route("save-return", f, 37, self.run, self.root)
        self.assertEqual((args.command, fields[0], args.persistence_specimen),
                         ("save", f["spare"], f["drives"][0]["label"]))
        with self.assertRaises(ValueError):
            campaign.check_effects("save-return", [[1, 0x2300, 0, 2, 2]], f)
        record = self.fake.hold(dict(board="s2", phase="after"), step, self.root)
        self.assertEqual([frame[2] for frame in record["frames"]], [0x605, 0x585] * 20)
        with self.assertRaises(ValueError):
            wire(record, f, "save")
        with self.assertRaises(ValueError):
            wire(record, f, "start")
        ledger = s2.Campaign(self.root / "ledger", False, True)
        ledger.entries.append(dict(event="send", persistence_specimen=args.persistence_specimen))
        with self.assertRaisesRegex(ValueError, "save budget"):
            campaign.check_budget(dict(self.plan, jobs=[job], fixture=dict(f, save_budget=2)), ledger)

    def test_dependency_budgets(self):
        ledger = s2.Campaign(self.root / "ledger", False, True)
        for goal in PROCEDURES:
            if goal.exclusion:
                continue
            with self.subTest(goal=goal.name):
                selected = {goal.name}
                for p in reversed(PROCEDURES):
                    if p.name in selected:
                        selected.update(p.needs)
                plan = deepcopy(self.plan)
                f = plan["fixture"]
                number = 0
                for p, job in zip(PROCEDURES, plan["jobs"], strict=True):
                    if p.exclusion:
                        continue
                    if p.name not in selected:
                        job.clear()
                        job.update(name=p.name, exclude="outside subset")
                    elif goal.name == "pair" and p.name in ("quick", "absolute"):
                        values = {k: v[0] for s in job["steps"] for k, v in s["ranges"].items()}
                        prior = dict(kind="independent-observation", reviewer="reviewer", scope=p.name,
                                     procedure=p.name, package=p.package, fixture_id=f["fixture_id"],
                                     drives=f["drives"], settings=f["baseline"], restored=True, uncertain=False,
                                     fixture_sha256=digest(encoded(f)))
                        observation = dict(prior, observations=values)
                        sha = digest(encoded(observation))
                        job.clear()
                        job.update(name=p.name, retained=dict(prior, sha256=sha))
                        campaign.check_retained(job, observation, sha, f)
                        outside = deepcopy(observation)
                        name = "brake_um" if p.name == "quick" else "travel_um"
                        outside["observations"][name] = f["travel_um"] + 1
                        sha = digest(encoded(outside))
                        bad = dict(job, retained=dict(job["retained"], sha256=sha))
                        with self.assertRaisesRegex(ValueError, "retained"):
                            campaign.check_retained(bad, outside, sha, f)
                    else:
                        for step in job["steps"]:
                            number += 1
                            step["approval"] = f"{p.name}/{number}/{step['action']}"
                campaign.validate(plan, self.cases, campaign.FAKE, self.run)
                campaign.check_budget(plan, ledger)
        self.assertEqual(ledger.entries, [])
        self.assertFalse(ledger.path.exists())

    def test_witness_disagreement(self):
        for name, action, field in (("quick", "s2:quick", "speed_mrpm"),
                                    ("pair", "pair:fast", "wire_skew_us"),
                                    ("absolute", "s2:absolute", "endpoint"),
                                    ("relative", "s2:relative", "shaft_mdeg"),
                                    ("counter", "s2:counter-zero", "coordinate_before"),
                                    ("cadence", "hold:cadence", "heartbeat_us")):
            p = next(p for p in PROCEDURES if p.name == name)
            job = self.plan["jobs"][PROCEDURES.index(p)]
            step = deepcopy(next(s for s in job["steps"] if s["action"] == action))
            before = self.fake.hold(dict(board="s2", phase="before"), step, self.root)["state"]
            data = self.fake.hold(dict(board="s2", phase="after"), step, self.root)
            data["observed"][field] = 0
            step["ranges"][field] = [0, 10000000]
            with self.subTest(field=field), self.assertRaises(ValueError):
                campaign.settle(p, step, self.plan["fixture"], data, before, {})
        step = self.plan["jobs"][0]["steps"][1]
        data = self.fake.hold(dict(board="s2", phase="after"), step, self.root)
        with self.assertRaisesRegex(ValueError, "tap"):
            campaign.settle(PROCEDURES[0], step, self.plan["fixture"], data, data["state"], {"sdo": "bad"})

    def test_wire_disagreements(self):
        # A plausible frame with the right length and a complete capture can still be wrong.
        f = self.plan["fixture"]
        for action, addr, prefix, changed in (
                ("hold:timer", 0x181, "", "50800102000000"),
                ("console:shutdown10", 0x181, "", "31800102000000"),
                ("console:shutdown10", 0x581, "4f616000", "4f61600003000000"),
                ("s2:enable", 0x581, "4b002000", "4b002000ff000000"),
                ("s2:save", 0x581, "4b012000", "4b012000aa000000"),
                ("s2:quick", 0x581, "4b012200", "4b01220010000000"),
                ("s2:counter-zero", 0x581, "43646000", "4364600000000000"),
                ("s2:clear-alarm", 0x581, "4b416000", "4b41600050800000"),
                ("console:set", 0x581, "4b032200", "4b03220005000000"),
                ("console:receiver", f["new_id"], "", "1f00"),
                ("console:operational", 0x701, "", "7f"),
                ("console:preop", 0x701, "", "05"),
                ("pdo:E1,100", 0x581, "4b001805", "4b00180564000000"),
                ("console:change-id", 0x581, "43031401", "4303140103050000"),
                ("s2:di1", 0x581, "4b002402", "4b00240202000000"),
                ("installed:both", 0x582, "4b416000", "4b41600031800000")):
            p, step = next((p, s) for p, job in zip(PROCEDURES, self.plan["jobs"])
                           for s in job.get("steps", []) if s["action"] == action)
            before = self.fake.hold(dict(board="s2", phase="before"), step, self.root)["state"]
            data = self.fake.hold(dict(board="s2", phase="after"), step, self.root)
            campaign.check_readings(p, action, step, f, data, before)
            row = next(r for r in data["frames"] if r[2] == addr and r[3].startswith(prefix))
            self.assertNotEqual(row[3], changed)
            row[3] = changed
            with self.subTest(action=action), self.assertRaises(ValueError):
                campaign.check_readings(p, action, step, f, data, before)

    def test_acquisition_windows(self):
        # Preserve frame pairings, values, loss counters and the declared effects.
        # Moving the evidence across the action must still invalidate the result.
        f = self.plan["fixture"]
        for action in ("console:shutdown10", "console:change-id", "s2:absolute", "s2:relative",
                       "pdo:E1,100", "console:parameters", "hold:incident", "s2:cancel"):
            p, step = next((p, deepcopy(s)) for p, job in zip(PROCEDURES, self.plan["jobs"])
                           for s in job.get("steps", []) if s["action"] == action)
            before = self.fake.hold(dict(board="s2", phase="before"), step, self.root)["state"]
            data = self.fake.hold(dict(board="s2", phase="after"), step, self.root)
            frames = data["frames"]
            if action == "hold:incident":
                frames[0][3] = "3412000000000000"
                data["observed"]["emcy"] = 0x1234
                step["ranges"]["emcy"] = [1, 65535]
            elif action == "console:parameters":
                frames.extend([[0, 0, 0x601, "4001100000000000"], [0, 0, 0x581, "4f01100000000000"]])
            elif action == "console:shutdown10":
                frames[:] = frames[-4:-2] + frames[:-4] + frames[-2:]
            elif action == "console:change-id":
                start = next(i for i, row in enumerate(frames) if row[3].startswith("23031401"))
                frames[:] = frames[:start] + frames[-10:] + frames[start:-10]
            elif action.startswith("pdo:"):
                frames[:] = frames[:18] + frames[20:] + frames[18:20]
            elif action == "s2:cancel":
                row = next(r for r in frames if r[3] == "4b41600033800000")
                row[3] = "4b41600037800000"
            else:
                frames[:] = frames[-4:] + frames[:-4]
            for i, frame in enumerate(frames):
                frame[:2] = [i, i * (10000 if action == "console:shutdown10" else 100)]
            data["count"] = len(frames)
            with self.subTest(action=action), self.assertRaises(ValueError):
                campaign.check_readings(p, action, step, f, data, before)

    def test_local_nmt_confirmation_still_needs_independent_state(self):
        # ProbeConsole copies transmissionPossible into uncertain for confirmed NMT.
        # Only the following state heartbeat can provide the remote observation.
        terminal = dict(operation_id=11, ok=True, outcome="TRANSMITTED", uncertain=True, command="nmt")
        for line in ("@17 nmt start addressed", "@18 nmt preop addressed"):
            devices.check_terminal(line, terminal, [11])
            for change in (dict(uncertain=False), dict(outcome="TIMEOUT"), dict(ok=False),
                           dict(command="rpdo"), dict(operation_id=12)):
                with self.assertRaises(ValueError):
                    devices.check_terminal(line, dict(terminal, **change), [11])
        for line in ("@17 rpdo send 4 0006", "@17 nmt start broadcast", "@17 node-setting confirm before 500"):
            with self.assertRaises(ValueError):
                devices.check_terminal(line, terminal, [11])
        for action in ("console:operational", "console:preop"):
            p, step = next((p, s) for p, job in zip(PROCEDURES, self.plan["jobs"])
                           for s in job.get("steps", []) if s["action"] == action)
            data = self.fake.hold(dict(board="s2", phase="after"), step, self.root)
            data["frames"].pop()
            data["count"] -= 1
            with self.assertRaisesRegex(ValueError, "heartbeat"):
                campaign.check_readings(p, action, step, self.plan["fixture"], data, data["state"])

    def test_stale_ff05_cannot_authorize_clear(self):
        f = self.plan["fixture"]
        p = next(p for p in PROCEDURES if p.name == "natural")
        event, clear = self.plan["jobs"][PROCEDURES.index(p)]["steps"]
        incident = self.fake.hold(dict(board="s2", phase="after"), event, self.root)
        before = self.fake.hold(dict(board="s2", phase="before"), clear, self.root)
        campaign.check_start("clear-alarm", before, clear, f, incident)
        for flashes in (0, 1, 2, 3, 4, 6):
            step = dict(event, ranges=dict(event["ranges"], led=[flashes, flashes]))
            data = dict(incident, observed=dict(incident["observed"], led=flashes))
            with self.assertRaisesRegex(ValueError, "incident"):
                campaign.check_readings(p, step["action"], step, f, data, before["state"])
        for change in (dict(natural=False), dict(position_deviation_confirmed=False), dict(fault_review="")):
            with self.assertRaisesRegex(ValueError, "incident"):
                campaign.check_readings(p, event["action"], event, f, dict(incident, **change), before["state"])
        moved = deepcopy(before["state"])
        moved[0]["position"] += 11
        for change in (dict(reset_permitted=False), dict(clear_method="other"), dict(state=moved),
                       dict(fault_review="different")):
            with self.assertRaisesRegex(ValueError, "incident"):
                campaign.check_start("clear-alarm", dict(before, **change), clear, f, incident)
        with self.assertRaisesRegex(ValueError, "incident"):
            campaign.check_start("clear-alarm", before, clear, f)

    def test_change_stop_separates_moving_feedback_from_final_status(self):
        f = self.plan["fixture"]
        p = next(p for p in PROCEDURES if p.name == "replacement")
        step = self.plan["jobs"][PROCEDURES.index(p)]["steps"][-1]
        before = self.fake.hold(dict(board="s2", phase="before"), step, self.root)["state"]
        data = self.fake.hold(dict(board="s2", phase="after"), step, self.root)
        changed = deepcopy(data)
        changed["observed"]["endpoint"] += 1
        wider = dict(step, ranges=dict(step["ranges"], endpoint=[0, 1000]))
        with self.assertRaisesRegex(ValueError, "trajectory"):
            campaign.check_readings(p, step["action"], wider, f, changed, before)
        frames = data["frames"]
        # A nonzero 606C after the stop contradicts the stationary witness.
        velocity = next(row for row in frames if row[3].startswith("436c6000"))
        velocity[3] = "436c600005000000"
        with self.assertRaisesRegex(ValueError, "velocity"):
            campaign.check_readings(p, step["action"], step, f, data, before)
        stop = next(i for i, row in enumerate(frames) if row[3] == "2b4060000b000000")

        def place_before_stop(n):
            samples = frames[-n:]
            del frames[-n:]
            frames[stop:stop] = samples
            for i, row in enumerate(frames):
                row[:2] = [i, 100*i]

        # The native formatter can finish with just monitors and status.
        place_before_stop(4)
        campaign.check_readings(p, step["action"], step, f, data, before)
        # A current mode must still be observed after the stop.
        place_before_stop(2)
        with self.assertRaisesRegex(ValueError, "post-stop"):
            campaign.check_readings(p, step["action"], step, f, data, before)

    def test_retained_evidence_binding(self):
        f = self.plan["fixture"]
        p = next(p for p in PROCEDURES if p.name == "maps")
        prior = dict(kind="independent-observation", reviewer="reviewer", scope="two baselines",
                     procedure=p.name, package=p.package, fixture_id=f["fixture_id"], drives=f["drives"],
                     fixture_sha256=digest(encoded(f)), settings=f["baseline"], restored=True, uncertain=False)
        observation = dict(prior, observations=dict(peer_ids=3, mapping_words=190))
        sha = digest(encoded(observation))
        job = dict(name=p.name, retained=dict(prior, sha256=sha))
        campaign.retained(job, p, f)
        campaign.check_retained(job, observation, sha, f)
        with self.assertRaisesRegex(ValueError, "independent evidence"):
            campaign.retained(job, p, dict(f, operator="someone else"))
        for change in (dict(observations=dict(peer_ids=3)), dict(synthetic=True), dict(uncertain=True)):
            altered = dict(observation, **change)
            sha = digest(encoded(altered))
            job["retained"]["sha256"] = sha
            with self.assertRaisesRegex(ValueError, "retained observations"):
                campaign.check_retained(job, altered, sha, f)

    def test_station_console_and_pdo(self):
        f = deepcopy(self.plan["fixture"])
        f["s2"]["port"] = Item().device
        station = devices.Instruments.__new__(devices.Instruments)
        station.f, station.request, station.clock = f, 0, Clock()
        station.held = None
        board = pdo_test.Board()
        board.queue.clear()
        station.backend = pdo_test.Backend(board)

        def ping(active):
            return (f"PONG target=esp32s2 elf={f['s2']['elf']} running={active} active={active} "
                    f"soak=0 trial=0 motion=0 pdo=8 watch=0 capture=0 routes={s2.ROUTE_PROTOCOL} "
                    f"controlled=1,2 records=- baud={s2.BAUD}\n").encode()

        def write(data):
            board.writes.append(data)
            board.queue.extend(board.replies[data])
            return len(data)

        board.write = write
        board.replies = {b"p": ping(0), b"c": b"CAN ready bitrate=1000000\n",
                         b"o": b"CONSOLE open bitrate=1000000\n",
                         b"@1 host 0\n": encoded(dict(schema=devices.console.SCHEMA, type="reply",
                                                       id=1, ok=True, result="selected")) + b"\n"}
        station.execute("s2:start", 1, self.root)
        self.assertEqual(board.writes, [b"p", b"c", b"o", b"@1 host 0\n"])
        board.replies = {b"p": ping(1), b"x": b"SESSIONS closed 1\n",
                         b"K1\n": pdo_test.comm_reply(), b"r": b"COMM record released\n"}
        self.run.mkdir()
        result = station.execute("pdo:K1", 2, self.run)
        self.assertEqual([s["sent"] for s in result["steps"]], ["K1", "r"])
        board.replies[b"p"] = ping(1) + ping(1)
        bad = self.root / "ambiguous"
        bad.mkdir()
        with self.assertRaisesRegex(ValueError, "image or session"):
            station.execute("pdo:K1", 3, bad)
        self.assertEqual(board.writes[-2:], [b"r", b"p"])

    def test_restore_baseline_survives_disarm(self):
        board = pdo_test.Board()
        board.queue.clear()
        with patch.object(s2, "RealBackend", return_value=pdo_test.Backend(board)):
            station = devices.Instruments(self.plan["fixture"], self.root, None)

        def write(data):
            board.writes.append(data)
            board.queue.extend(f"DISARM freed node1=freed node2=none console={status} free=1\n".encode())
            return len(data)

        board.write = write
        for status in ("closed", "kept:runtime", "closed console=kept:baseline"):
            path = self.root / str(len(board.writes))
            path.mkdir()
            with self.assertRaisesRegex(ValueError, "restore baseline"):
                station.console(board, path, ["u", "nodes rebind 1 5"], key="requested")
        status = "kept:baseline"
        station.console(board, self.root, ["u"], key="requested")
        self.assertTrue(station.console_open)
        self.assertEqual(board.writes, [b"u"] * 4)

    def test_stationary_commissioning(self):
        f = self.plan["fixture"]
        for action in ("set", "requested", "shutdown-map", "change-id", "return-id"):
            recipe = devices.commands(action, f, 17, -34)
            node = f["spare"] if action == "requested" else 1
            first = recipe.index(f"TX{node},17,1,-34")
            self.assertEqual(recipe[first+1:first+3], ["r", f"useaddr {node}"])
            self.assertEqual(devices.console.frame(recipe[first])[1], ("route", True))
        recipe = devices.commands("requested", f, 18, 0)
        self.assertEqual(recipe[:2], ["u", "nodes rebind 1 5"])
        self.assertEqual(recipe[-2:], ["read identity 1000", "node-setting confirm requested 800"])

    def test_commissioning_result_lifetime(self):
        board = pdo_test.Board()
        board.queue.clear()
        wrong = False

        def write(data):
            board.writes.append(data)
            identity, command = data[1:].decode().split(" ", 1)
            idx = int(identity)
            row = dict(schema=devices.console.SCHEMA, id=idx, ok=True)
            if command.startswith("release "):
                board.queue.extend(encoded(dict(row, type="reply", result="released")) + b"\n")
            else:
                board.queue.extend(encoded(dict(row, type="reply", result="accepted", operation_id=idx+100)) + b"\n")
                board.queue.extend(encoded(dict(row, type="terminal", uncertain=False,
                                                operation_id=idx+100+wrong)) + b"\n")
            return len(data)

        board.write = write
        f = self.plan["fixture"]
        for keep, consume in (("set", "before"), ("change-id", "receiver"), ("shutdown-map", "shutdown10")):
            board.writes.clear()
            with patch.object(s2, "RealBackend", return_value=pdo_test.Backend(board)):
                station = devices.Instruments(f, self.root, None)
            station.procedure = "address"

            def submit(key, name):
                directory = self.root / (keep + name)
                directory.mkdir()
                lines = devices.commands(key, f, 1, 0)
                return station.console(board, directory, [lines[-1]], key=key)

            with self.assertRaisesRegex(ValueError, "missing retained"):
                submit(consume, "missing")
            self.assertFalse(board.writes)
            self.assertEqual(submit(keep, "keep")["held"], (consume, 101))
            self.assertEqual(len(board.writes), 1)
            self.assertIsNone(submit(consume, "use")["held"])
            self.assertEqual(board.writes[2:], [b"@3 release 101\n", b"@4 release 102\n"])
        wrong = True
        with self.assertRaisesRegex(ValueError, "mismatched console"):
            submit(keep, "crossed")
        self.assertIsNone(station.held)

    def test_pair_dump_requires_all_results(self):
        from paired_motion_test import PairedTests
        client, port, _, record, error = PairedTests().run_fixture(self.root)
        self.assertIsNone(error)
        before = len(port.writes)
        with self.assertRaisesRegex(ValueError, "missing paired"):
            devices.release_pair(client, dict(paired_axes={}))
        self.assertEqual(len(port.writes), before)
        devices.release_pair(client, record)
        self.assertEqual([line.split()[1:] for line in port.writes[before:]],
                         [[b"release", str(i).encode()] for i in range(1, 5)])
        self.assertFalse(client.operations)
        for axis in record["paired_axes"].values():
            self.assertTrue(axis["move"]["uncertain"])
            self.assertFalse(axis["stop"]["uncertain"])

    def test_lost_save_never_repeated(self):
        def lose(request, step, directory):
            data = simulation.Fake.hold(self.fake, request, step, directory)
            if step["action"] == "s2:save" and request["phase"] == "after":
                self.assertEqual(data["frames"][-3][3], "6000230000000000")
                del data["frames"][-3:]
                data["count"] -= 3
            return data
        self.fake.hold = lose
        result = campaign.execute(self.plan, self.cases, self.run, self.fake, {})
        self.assertTrue(result["uncertain"])
        self.assertIn("unconfirmed", result["error"])
        self.assertEqual(self.fake.sent[-1], "s2:save")
        self.assertEqual(self.fake.sent.count("s2:save"), 1)

    def test_route_guards(self):
        f = self.plan["fixture"]
        for di in range(3):
            with patch.object(s2, "input_baseline", return_value=(f["baseline"]["io"], f["s2"]["elf"])):
                _, args, fields = devices.route("di%d" % di, f, 123, self.run, self.root, self.root)
                self.assertEqual(fields[:6], [1, 123, 1, di, 2, 1])
                self.assertEqual(s2_evidence.input_trial_candidate(fields[6:], di, 2, 1)[1], 1 << di)
        for di, value in ((3, 1), (0, 0), (1, 2)):
            with self.assertRaises(ValueError):
                s2_evidence.input_trial_candidate(f["baseline"]["io"], di, 2, value)
        argv, args, fields = devices.route("cancel", f, 123, self.run, self.root)
        self.assertEqual(fields[-1], 6)
        for flag in ("--word-seven-release-experiment", "--attended", "--released"):
            with self.assertRaises(SystemExit), redirect_stderr(io.StringIO()):
                s2.arguments([x for x in argv if x != flag])
        board = Board()
        self.assertEqual(s2.run_trial(args, fields, board, Clock(), {})[1], "frozen_image_mismatch")
        self.assertEqual(board.writes, [b"p"])
        self.assertEqual(devices.console.frame(devices.arm_pair(f, 224))[1], ("route", True))
        ledger = s2.Campaign(self.root / "ledger", False, True)
        with self.assertRaises(s2.Refused):
            campaign.check_budget(self.plan, ledger)
        self.assertEqual(ledger.entries, [])
        self.assertFalse(ledger.path.exists())

    def test_installed_reply(self):
        adapter = devices.Instruments.__new__(devices.Instruments)
        adapter.f = self.plan["fixture"]
        adapter.installed_request = 0

        class Port:
            pending = b""
            writes = []

            @property
            def in_waiting(self):
                return len(self.pending)

            def write(self, data):
                self.writes.append(data)
                n = len(self.writes)
                self.pending = f"axis {n} request {n} mode 1 outcome 1 execution 1\n".encode()
                return len(data)

            def read(self, size):
                data, self.pending = self.pending[:size], self.pending[size:]
                return data

        port = Port()
        adapter.installed(port, "both", self.root)
        self.assertEqual(port.writes, [b"mode 1\n", b"mode 2\n"])
        self.run.mkdir()
        with self.assertRaises(ValueError):
            adapter.installed(port, "peer", self.run)

    def test_tap_refuses_forbidden_traffic(self):
        for idx in ("3412", "0123", "0223", "5d60"):
            with self.assertRaises(ValueError):
                wire(dict(frames=[[0, 0, 0x601, "40" + idx + "0000000000"],
                                  [1, 1, 0x581, "4b" + idx + "0000000000"]],
                          count=2, dropped=0, complete=True), self.plan["fixture"], "fast")
        for can_id, raw in ((0x80, ""), (0x501, "1f00"), (0x581, "6040600000000000"),
                            (0x601, "2b4060000f000000"), (0, "0100"), (0x181, "00"), (0x811, "00")):
            with self.assertRaises(ValueError):
                wire(dict(frames=[[0, 0, can_id, raw]], count=1, dropped=0, complete=True), self.plan["fixture"], "fast")


if __name__ == "__main__":
    unittest.main()
