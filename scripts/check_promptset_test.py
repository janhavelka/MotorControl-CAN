#!/usr/bin/env python3
"""Focused regression checks for prompt sequence and completion validation."""

import contextlib
from functools import lru_cache
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import re
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[1]
PROMPTS = ROOT / "docs/prompts"
SEQUENCE = PROMPTS / "driver/SEQUENCE.json"
ARCHIVE = PROMPTS / "archive/v2/README.md"
HISTORY = ARCHIVE.with_name("history.json")
INVENTORY = ROOT / "docs/reports/P7.md"
UPSTREAM = ROOT / "experiments/canopen_service_fit/UPSTREAM.json"
MAXON_SOURCES = ROOT / "docs/reference/maxon_epos4_canopen/SOURCES.json"
MAXON_LOCAL_ONLY = frozenset(
    (MAXON_SOURCES.parent / record["path"]).resolve()
    for key in ("sources", "derived_artifacts")
    for record in json.loads(MAXON_SOURCES.read_text(encoding="utf-8"))[key]
    if record.get("retention") == "local_only")
SPEC = importlib.util.spec_from_file_location("planning_checker", ROOT / "scripts/check_promptset.py")
CHECKER = importlib.util.module_from_spec(SPEC)
# Keep these read-only tests from creating a local __pycache__ artifact.
previous_bytecode = sys.dont_write_bytecode
try:
    sys.dont_write_bytecode = True
    SPEC.loader.exec_module(CHECKER)
finally:
    sys.dont_write_bytecode = previous_bytecode


@lru_cache(maxsize=None)
def checkout_value(method, path, *args, **kwargs):
    """Cache only the read-only checkout beneath the per-case overrides."""
    return method(path, *args, **kwargs)


def checkout_documents(root, scan, rglob):
    # Include the directory walker in the cache key for cases that replace it.
    return tuple(scan(root))


class PromptSequenceTests(unittest.TestCase):
    @classmethod
    def tearDownClass(cls):
        checkout_value.cache_clear()

    def test_linked_checkouts_have_their_own_document_roots(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            worktrees = root / ".claude/worktrees"
            for name in ("notes", "checkout"):
                (worktrees / name).mkdir(parents=True)
                (worktrees / name / "README.md").touch()
            (worktrees / "checkout/.git").write_text("gitdir: ../metadata", encoding="utf-8")
            self.assertEqual(list(CHECKER.maintained_markdown(root)), [worktrees / "notes/README.md"])

    def test_only_root_development_output_is_excluded_from_links(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for directory in (".build", "build", ".install", "dist", "docs/build", "docs/reports"):
                path = root / directory / "page.md"
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("[broken](missing.md)", encoding="utf-8")
            found = {path.relative_to(root).as_posix() for path in CHECKER.maintained_markdown(root)}
            self.assertEqual(found, {"docs/build/page.md", "docs/reports/page.md"})

    def test_markdown_links_and_format_follow_the_exact_text(self):
        body = "[local](a%20b.md#part) [anchor](#part) [web](https://example.org)\n"
        fenced = "```text\n[example](missing.md)\n```\n"
        self.assertEqual(CHECKER.markdown_details(body + fenced), ((), ("a b.md",)))
        broken = "| a | b |\n| c |\n\ufffd\n```\n"
        errors, links = CHECKER.markdown_details(body + broken)
        self.assertEqual(links, ("a b.md",))
        self.assertEqual(errors, ("replacement character", "unmatched code fence",
                                  "inconsistent table row near prose line 3"))

    def check_with(self, replacements=None, missing_files=(), arguments=(), present_files=None):
        """Run the checker with replaced text, hidden files and stand-in files (path -> bytes)."""
        replacements = replacements or {}
        present_files = present_files or {}
        original_read = Path.read_text
        original_read_bytes = Path.read_bytes
        original_is_file = Path.is_file
        original_exists = Path.exists
        original_resolve = Path.resolve
        scan = CHECKER.maintained_markdown
        parse = CHECKER.markdown_details

        def documents(root):
            if root != ROOT:
                return scan(root)
            return checkout_value(checkout_documents, root, scan, Path.rglob)

        def details(content):
            # Reuse only parsing of identical text. Recheck every target under
            # the case's own missing-file and reference retention rules.
            return checkout_value(parse, content)

        # Windows path lookups dominate the repeated scans. Keep each mutation outside
        # the cache and include the actual method so outer fixture patches still apply.
        # Artifact bytes, hashes, Git checks and temporary fixtures remain live.
        def key(path, *args, **kwargs):
            return checkout_value(original_resolve, path, *args, **kwargs)

        def read(path, *args, **kwargs):
            if replacements and key(path) in replacements:
                return replacements[key(path)]
            return checkout_value(original_read, path, *args, **kwargs)

        def read_bytes(path):
            if present_files and key(path) in present_files:
                return present_files[key(path)]
            return original_read_bytes(path)

        def is_file(path):
            if present_files and key(path) in present_files:
                return True
            return not (missing_files and key(path) in missing_files) and checkout_value(original_is_file, path)

        def exists(path):
            if present_files and key(path) in present_files:
                return True
            return not (missing_files and key(path) in missing_files) and checkout_value(original_exists, path)

        output = io.StringIO()
        with patch.object(CHECKER, "maintained_markdown", documents), \
                patch.object(CHECKER, "markdown_details", details), \
                patch.object(Path, "read_text", read), patch.object(Path, "read_bytes", read_bytes), \
                patch.object(Path, "resolve", key), \
                patch.object(Path, "is_file", is_file), patch.object(Path, "exists", exists), \
                patch.object(sys, "argv", ["check_promptset.py", *arguments]):
            with contextlib.redirect_stdout(output):
                code = CHECKER.main()
        return code, json.loads(output.getvalue())

    def sequence_change(self, change):
        sequence = json.loads(HISTORY.read_text(encoding="utf-8"))
        change(sequence["prompts"])
        return {HISTORY: json.dumps(sequence)}

    def assert_rejected(self, changes, message, **kwargs):
        code, result = self.check_with(changes, **kwargs)
        self.assertEqual(code, 1)
        self.assertFalse(result["passed"])
        self.assertTrue(any(message in error for error in result["errors"]), result["errors"])

    def test_current_sequence_passes(self):
        code, result = self.check_with()
        self.assertEqual(code, 0, result["errors"])
        self.assertEqual(result["counts"]["stages"], 78)  # Prompts 77-78 added on 2026-11-19.
        self.assertEqual(result["counts"]["archived_stages"], 78)
        self.assertEqual(result["counts"]["superseded_stages"], 21)
        self.assertEqual(result["counts"]["driver_packages"], 7)
        self.assertEqual(result["counts"]["software_stages"], 22)
        self.assertEqual(result["counts"]["retired_host_stages"], 6)
        self.assertEqual(result["counts"]["active_host_stages"], 16)
        # Family reference packs added on 2026-11-19 (docs/reference/<pack>/SOURCES.json), plus
        # the two canopen_supervision records added on 2026-12-15.
        self.assertEqual(result["counts"]["hashed_artifacts"], 340)
        # The maxon originals and extracts are local-only: verified when present, else absent.
        self.assertEqual(result["counts"]["local_only_artifacts"]
                         + result["counts"]["local_only_absent"], len(MAXON_LOCAL_ONLY))

    def test_absent_local_only_reference_files_are_accepted(self):
        folders = {path.parent for path in MAXON_LOCAL_ONLY}
        code, result = self.check_with(missing_files=MAXON_LOCAL_ONLY | folders)
        self.assertEqual(code, 0, result["errors"])
        self.assertEqual(result["counts"]["local_only_absent"], len(MAXON_LOCAL_ONLY))
        self.assertEqual(result["counts"]["hashed_artifacts"], 340)

    def test_missing_reference_file_without_local_only_retention_is_rejected(self):
        manifest = json.loads(MAXON_SOURCES.read_text(encoding="utf-8"))
        record = manifest["sources"][0]
        del record["retention"]
        code, result = self.check_with({MAXON_SOURCES: json.dumps(manifest)},
                                       missing_files={(MAXON_SOURCES.parent / record["path"]).resolve()})
        self.assertEqual(code, 1)
        self.assertTrue(any(error.endswith("SOURCES.json: missing file " + record["path"])
                            for error in result["errors"]), result["errors"])
        # Without the retention field its README link is an ordinary broken link again.
        self.assertTrue(any(error.endswith("missing link " + record["path"])
                            for error in result["errors"]), result["errors"])

    def test_link_to_missing_ordinary_file_in_local_only_pack_is_rejected(self):
        readme = MAXON_SOURCES.parent / "README.md"
        text = readme.read_text(encoding="utf-8") + "\n[gone](vendor/not_recorded.pdf)\n"
        self.assert_rejected({readme: text}, "missing link vendor/not_recorded.pdf")

    def test_local_only_file_stored_in_git_is_rejected(self):
        original_run = CHECKER.subprocess.run

        def run(command, *args, **kwargs):
            # Pretend every artifact is stored: blob reads return the working bytes.
            if command[:2] == ["git", "cat-file"]:
                relative = command[-1].split(":", 1)[1]
                content = (ROOT / relative).read_bytes() if command[2] == "blob" else b""
                return CHECKER.subprocess.CompletedProcess(command, 0, content, b"")
            return original_run(command, *args, **kwargs)

        with patch.object(CHECKER.subprocess, "run", run):
            code, result = self.check_with(arguments=("--check-git-ref", "INDEX"))
        self.assertEqual(code, 1)
        stored = [error for error in result["errors"] if "local-only artifact is stored" in error]
        self.assertEqual(len(stored), len(MAXON_LOCAL_ONLY), result["errors"])

    def present_local_only_stand_in(self):
        """One local-only record re-pointed at stand-in bytes, so a checkout without the originals runs it."""
        manifest = json.loads(MAXON_SOURCES.read_text(encoding="utf-8"))
        record = next(item for item in manifest["sources"] if item.get("retention") == "local_only")
        content = b"%PDF-1.7 stand-in for a local-only original"  # The checker requires the PDF signature.
        record["bytes"] = len(content)
        record["sha256"] = hashlib.sha256(content).hexdigest()
        path = (MAXON_SOURCES.parent / record["path"]).resolve()
        # Exercise the Git ignore check even when testing an exported source tree.
        return {MAXON_SOURCES: json.dumps(manifest)}, {path: content, ROOT / ".git": b""}, record["path"]

    def check_ignore_returning(self, returncode, omitted=None):
        original_run = CHECKER.subprocess.run

        def run(command, *args, **kwargs):
            if command[:2] == ["git", "check-ignore"]:
                matches = kwargs["input"] if returncode == 0 else b""
                if omitted:
                    matches = matches.replace(omitted.encode("utf-8") + b"\0", b"")
                return CHECKER.subprocess.CompletedProcess(command, returncode, matches, b"")
            return original_run(command, *args, **kwargs)

        return patch.object(CHECKER.subprocess, "run", run)

    def test_present_local_only_file_must_be_ignored_by_git(self):
        replacements, present, relative = self.present_local_only_stand_in()
        with self.check_ignore_returning(1):
            code, result = self.check_with(replacements, present_files=present)
        self.assertEqual(code, 1)
        self.assertTrue(any(error.endswith("local-only file is not ignored by Git " + relative)
                            for error in result["errors"]), result["errors"])

    def test_partial_git_ignore_match_still_rejects_unprotected_file(self):
        replacements, present, relative = self.present_local_only_stand_in()
        path = (MAXON_SOURCES.parent / relative).relative_to(ROOT).as_posix()
        # Git returns success if any other path matches. Check the exact missing name.
        with self.check_ignore_returning(0, omitted=path):
            code, result = self.check_with(replacements, present_files=present)
        self.assertEqual(code, 1)
        self.assertEqual(len(result["errors"]), 1, result["errors"])
        self.assertTrue(result["errors"][0].endswith("local-only file is not ignored by Git " + relative))

    def test_present_ignored_local_only_file_is_verified(self):
        replacements, present, relative = self.present_local_only_stand_in()
        with self.check_ignore_returning(0):
            code, result = self.check_with(replacements, present_files=present)
        self.assertEqual(code, 0, result["errors"])
        self.assertGreaterEqual(result["counts"]["local_only_artifacts"], 1)
        # The stand-in is hashed like a real copy: other bytes are a mismatch.
        present = {path: content + b"!" for path, content in present.items()}
        with self.check_ignore_returning(0):
            code, result = self.check_with(replacements, present_files=present)
        self.assertEqual(code, 1)
        self.assertTrue(any(error.endswith("size mismatch " + relative) for error in result["errors"]),
                        result["errors"])

    def upstream_change(self, change):
        upstream = json.loads(UPSTREAM.read_text(encoding="utf-8"))
        change(upstream)
        return {UPSTREAM: json.dumps(upstream)}

    def test_fit_missing_license_file_is_rejected(self):
        license_path = UPSTREAM.parent / "vendor/CANopenNode/LICENSE"
        code, result = self.check_with(missing_files={license_path.resolve()})
        self.assertEqual(code, 1)
        self.assertIn("CANopen fit upstream: missing file vendor/CANopenNode/LICENSE", result["errors"])

    def test_fit_license_cannot_be_removed_from_manifest(self):
        changes = self.upstream_change(lambda data: data.update(
            files=[row for row in data["files"] if row["upstream_path"] != "LICENSE"]))
        self.assert_rejected(changes, "complete 14-file inventory including LICENSE")

    def test_fit_altered_manifest_hash_is_rejected(self):
        changes = self.upstream_change(lambda data: data["files"][0].update(sha256="0" * 64))
        self.assert_rejected(changes, "CANopen fit upstream: SHA-256 mismatch")

    def test_fit_revision_must_match_immutable_public_pin(self):
        for revision in ("main", "0" * 40):
            with self.subTest(revision=revision):
                changes = self.upstream_change(lambda data: data.update(revision=revision))
                self.assert_rejected(changes, "immutable revision differs from public_code pin")

    def test_fit_source_mapping_cannot_name_another_upstream_file(self):
        changes = self.upstream_change(
            lambda data: data["files"][0].update(upstream_path="301/CO_config.h"))
        self.assert_rejected(changes, "invalid source mapping vendor/CANopenNode/301/CO_driver.h")

    def test_fit_manifest_path_cannot_escape_proof(self):
        changes = self.upstream_change(
            lambda data: data["files"][0].update(path="../../AGENTS.md"))
        self.assert_rejected(changes, "path escapes base: ../../AGENTS.md")

    def test_fit_unlisted_vendor_file_is_rejected(self):
        vendor = UPSTREAM.parent / "vendor"
        extra = vendor / "CANopenNode/unlisted.c"
        original_rglob = Path.rglob
        original_is_file = Path.is_file

        def rglob(path, pattern):
            yield from original_rglob(path, pattern)
            if path == vendor:
                yield extra

        def is_file(path):
            return path == extra or original_is_file(path)

        with patch.object(Path, "rglob", rglob), patch.object(Path, "is_file", is_file):
            self.assert_rejected({}, "missing/unexpected vendored files")

    def test_missing_prompt_cannot_silently_shrink_sequence(self):
        changes = self.sequence_change(lambda entries: entries.pop(16))
        self.assert_rejected(changes, "consecutive integers")

    def test_forward_dependency_is_rejected(self):
        changes = self.sequence_change(lambda entries: entries[0].update(depends_on=[50]))
        self.assert_rejected(changes, "distinct earlier prompts")

    def test_completed_work_needs_its_own_report(self):
        text = ARCHIVE.read_text(encoding="utf-8").replace("prompt_23.md", "prompt_24.md")
        self.assert_rejected({ARCHIVE: text}, "23_owner_dispatch.md: missing completion report")

    def test_history_cannot_become_a_second_queue(self):
        unflagged = self.sequence_change(lambda entries: entries[22].pop("archived"))
        self.assert_rejected(unflagged, "All version 2 entries must be archived")
        self.assert_rejected({}, "Keep runnable assignments out of the v2 archive",
                             present_files={ARCHIVE.parent / "SEQUENCE.json": b"{}"})

    def test_superseded_work_is_not_completed(self):
        text = ARCHIVE.read_text(encoding="utf-8").replace("Superseded (Partial)", "Complete", 1)
        self.assert_rejected({ARCHIVE: text}, "preserve superseded verdict")

    def test_platform_scope_is_separate(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        next(p for p in plan["cases"] if p["id"] == "20")["v2"].append(67)
        self.assert_rejected({SEQUENCE: json.dumps(plan)}, "Keep platform-only work outside the driver")

    def test_unified_manifest_requires_both_phases_in_order(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        plan["prompts"][0], plan["prompts"][1] = plan["prompts"][1], plan["prompts"][0]
        self.assert_rejected({SEQUENCE: json.dumps(plan)}, "active host stages and seven remaining")
        self.assert_rejected({SEQUENCE: "[]"}, "active host stages and seven remaining")

    def test_no_second_host_queue(self):
        stale = PROMPTS / "software_completion/SEQUENCE.json"
        self.assert_rejected({}, "together in the driver folder", present_files={stale: b"{}"})

    def test_renumbering_keeps_report_owners_and_phases(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        self.assertFalse(CHECKER.manifest_errors(plan))
        for key, edit in (("07", {"id": 7}), ("08", {"legacy_id": "SC04"}),
                          ("19", {"phase": "qualification"}), ("20", {"phase": "host"}),
                          ("23", {"legacy_id": "P4"}), ("26", {"id": "25"})):
            with self.subTest(key=key, edit=edit):
                group = "cases" if key in CHECKER.DRIVER_STEPS else "prompts"
                changed = [dict(p, **edit) if p["id"] == key else p for p in plan[group]]
                self.assertTrue(CHECKER.manifest_errors({**plan, group: changed}))

    def test_host_stage_selection_and_audit_inputs(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        stages = [p for p in plan["prompts"] if p["phase"] == "host"]
        self.assertFalse(CHECKER.host_errors(SEQUENCE.parent, stages))
        for edit in ({"version": True}, {"version": 4}, {"scope": "Driver"}):
            self.assertIn("version 5", " ".join(CHECKER.manifest_errors(dict(plan, **edit))))
        for key, edit, error in (
                ("07", {"file": "../driver/23_faults.md"}, "invalid host filename"),
                ("09", {"kind": "work"}, "selectable with kind audit"),
                ("10", {"archived": True}, "keep the host stage selectable"),
                ("07", {"depends_on": ["07"]}, "earlier stage inputs"),
                ("10", {"depends_on": ["12"]}, "earlier stage inputs"),
                ("09", {"depends_on": ["missing"]}, "earlier stage inputs"),
                ("09", {"depends_on": ["07", "07"]}, "distinct earlier"),
                ("09", {"depends_on": ["07"]}, "required direct inputs"),
                ("07", {"depends_on": ["06"]}, "earlier stage inputs"),
                ("11", {"depends_on": ["01"]}, "required direct inputs"),
                ("12", {"depends_on": ["10", "03"]}, "required direct inputs"),
                ("12", {"depends_on": ["10", "11", "03"]}, "earlier stage inputs"),
                ("13", {"depends_on": ["08"]}, "required direct inputs"),
                ("14", {"depends_on": ["03"]}, "required direct inputs"),
                ("16", {"depends_on": ["01"]}, "required direct inputs"),
                ("17", {"depends_on": ["13", "15"]}, "required direct inputs"),
                ("28", {"depends_on": ["09"]}, "required direct inputs"),
                ("29", {"depends_on": ["17", "27"]}, "required direct inputs"),
                ("18", {"depends_on": ["09", "12", "17"]}, "audit all work"),
                ("18", {"depends_on": ["12"]}, "audit all work"),
                ("19", {"depends_on": ["12"]}, "audit all work")):
            with self.subTest(key=key, edit=edit):
                modified = [dict(row, **edit) if row["id"] == key else row for row in stages]
                errors = CHECKER.host_errors(SEQUENCE.parent, modified)
                self.assertIn(error, " ".join(errors))

    def test_retired_hosts_keep_evidence_outside_the_queue(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        self.assertEqual([p["id"] for p in plan["prompts"] if not p.get("archived")],
                         [f"{i:02}" for i in range(7, 18)] + ["27", "28", "29", "18", "19", "30"])
        plan["prompts"].insert(0, {"id": "06", "file": "06_limits.md"})
        self.assertTrue(CHECKER.manifest_errors(plan))
        progress = SEQUENCE.parent / "PROGRESS.md"
        body = progress.read_text(encoding="utf-8")
        for edit in (body.replace("06_limits.md", "05_inputs.md"),
                     body.replace("| COMPLETE |", "| Pending |", 1)):
            self.assert_rejected({progress: edit}, "retired step needs COMPLETE")
        for path, message in ((progress, "06: host completion requires its own linked report section"),
                              (SEQUENCE.parent / "07_homing.md", "missing link to direct input 06"),
                              (SEQUENCE.parent / "25_homing_io.md", "parent must link the completed host result")):
            edit = path.read_text(encoding="utf-8").replace("P6.md#06)", "P6.md#05)")
            self.assert_rejected({path: edit}, message)

    def test_software_stage_completion_is_separate_from_bench_qualification(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as temporary:
            docs = Path(temporary).resolve() / "docs"
            queue = docs / "prompts/driver"
            shutil.copytree(SEQUENCE.parent, queue)
            stages = [p for p in plan["prompts"] if p["phase"] == "host"]
            reports = docs / "reports"
            reports.mkdir()
            progress = queue / "PROGRESS.md"
            # Keep this fixture independent of later edits to the real progress rows.
            rows = ["| ID | Assignment | State | Evidence |", "| --- | --- | --- | --- |"]
            for key, filename in CHECKER.RETIRED_HOST.items():
                name = "P6.md" if key in {"05", "06"} else "residual_software_audit.md"
                rows.append(f"| {key} | [{key}]({CHECKER.HOST_ARCHIVE}{filename}) | COMPLETE | "
                            f"[result](../../reports/{name}#{key}) |")
                with (reports / name).open("a", encoding="utf-8") as report:
                    report.write(f"## {key}\n\nRetained host evidence.\n")
            rows.extend("| {id} | [{id}]({file}) | Pending | Review |".format(**p) for p in stages)
            pointer = "## Next ready\n\n[07](07_homing.md)\n\n## Host work\n\n"
            pending = pointer + "\n".join(rows)

            def validate(body):
                progress.write_text(body, encoding="utf-8")
                return " ".join(CHECKER.host_errors(queue, stages))

            self.assertEqual(validate(pending), "")
            for bad in ("", "[07](08_outputs.md)", "[06](06_limits.md)", "[09](09_review.md)",
                        "[20](20_enable_stop.md)", "[21](21_motion.md)", "[CI](CI.md)",
                        "[07](07_homing.md) and [21](21_motion.md#exit)", "No host step ready."):
                with self.subTest(pointer=bad):
                    self.assertIn("Next ready", validate(pending.replace("[07](07_homing.md)", bad, 1)))
            blocked = pending.replace("Pending", "Blocked", 1)
            self.assertIn("Next ready", validate(blocked))
            self.assertEqual(validate(blocked.replace("[07](07_homing.md)", "[08](08_outputs.md)", 1)), "")
            consumer = pending.replace("[07](07_homing.md)", "[11](11_guard.md)", 1)
            for status in ("Pending", "Blocked", "In progress"):
                with self.subTest(input=status):
                    body = consumer.replace("(10_consumers.md) | Pending", "(10_consumers.md) | " + status)
                    self.assertIn("Next ready: 11 still needs input 10", validate(body))
            partial = consumer.replace("(10_consumers.md) | Pending", "(10_consumers.md) | Partial")
            self.assertEqual(validate(partial.replace("## Host work", "[Input](../../reports/P8.md)\n## Host work")), "")
            stopped = pending.replace("Pending", "Blocked").replace("[07](07_homing.md)", "No host step ready.", 1)
            self.assertEqual(validate(stopped), "")
            self.assertIn("stage rows", validate(pending + "\n" + rows[-1]))
            for marker in ("CLOSED", "\ufeffCOMPLETE", "CLOSED\u00e9"):
                self.assertIn("host status", validate(pending.replace("Review", marker, 1)))
            self.assertIn("host status", validate(pending.replace("Pending", "COMPLETE later", 1)))
            self.assertIn("assignment link", validate(pending.replace("07_homing.md", "08_outputs.md")))
            hidden = pending + "\n## Driver qualification\n| Other | [Host](07_homing.md) | COMPLETE | OK |"
            self.assertIn("AgentCore completion hint", validate(hidden))
            for item in stages:
                key = item["id"]
                owner = item["legacy_id"][:2]
                name = "residual_software_audit.md" if owner not in ("P6", "P8") else owner + ".md"
                report = reports / name
                link = f"[evidence](../../reports/{name}#{key})"
                done = re.sub(r"^(\| " + key + r" \| [^|]+ \| ).*$", r"\g<1>COMPLETE | " + link + " |",
                              pending, flags=re.M)
                initial = report.read_text(encoding="utf-8") if report.exists() else ""
                self.assertIn("own linked report section", validate(done))
                for body in (f"## {key}\n\n## Next\nOther work", f"```\n## {key}\nExample\n```",
                             f"## {key}\n\n  ## Next\nOther work", f"## {key}\n### Empty",
                             f"## {key} `example`\nOther work", f"## {key}\n# New\nOther work"):
                    report.write_text(initial + body, encoding="utf-8")
                    self.assertIn("own linked report section", validate(done))
                report.write_text(initial + f"## {key}\n\nReviewed host evidence.\n", encoding="utf-8")
                self.assertIn("own linked report section", validate(done.replace("#" + key, "#other")))
                if key == "07":
                    self.assertIn("Next ready", validate(done))
                    done = done.replace("[07](07_homing.md)", "[08](08_outputs.md)", 1)
                self.assertEqual(validate(done), "")
                self.assertTrue(CHECKER.completion_errors(queue, owner, link))
                report.write_text(initial, encoding="utf-8")
            stage = queue / "09_review.md"
            original = stage.read_text(encoding="utf-8")
            stage.write_text(original.replace("## Exit", "## End"), encoding="utf-8")
            self.assertIn("Evidence, Work and Exit", validate(pending))
            stage.write_text(original.replace("## 09", "## 08"), encoding="utf-8")
            self.assertIn("numbered report section", validate(pending))
            stage.write_text(original.replace("07_homing.md", "08_outputs.md"), encoding="utf-8")
            self.assertIn("missing link to direct input 07", validate(pending))
            stage.write_text(original, encoding="utf-8")
            parent = queue / "25_homing_io.md"
            parent.write_text("", encoding="utf-8")
            self.assertIn("two-way driver assignment", validate(pending))

    def test_campaign_is_the_only_physical_assignment_and_preserves_every_case(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        *host, campaign, ci = plan["prompts"]
        for edit in ({"archived": True}, {"kind": "work"}, {"phase": "host"},
                     {"file": "20_enable_stop.md"}, {"depends_on": ["18"]}):
            changed = [*host, dict(campaign, **edit), ci]
            self.assertTrue(CHECKER.manifest_errors(dict(plan, prompts=changed)))
        changed = [*host, *plan["cases"], campaign, ci]
        self.assertTrue(CHECKER.manifest_errors(dict(plan, prompts=changed)))
        first, *rest = plan["cases"]
        trials = first["trials"]
        for edit in ({"host": "28"}, {"trials": []}, {"trials": trials[1:]},
                     {"trials": trials[::-1]}, {"trials": [*trials, trials[0]]},
                     {"trials": [dict(trials[0], requires=" "), *trials[1:]]},
                     {"trials": [dict(trials[0], observe=None), *trials[1:]]}):
            changed = [dict(first, **edit), *rest]
            self.assertTrue(CHECKER.manifest_errors(dict(plan, cases=changed)))
        self.assertTrue(CHECKER.manifest_errors(dict(plan, cases=plan["cases"][::-1])))
        self.assert_rejected({SEQUENCE: json.dumps(dict(plan, cases=[dict(first, archived=False), *rest]))},
                             "preserve the archived P1 handoff")
        path = SEQUENCE.parent / campaign["file"]
        self.assert_rejected({path: path.read_text(encoding="utf-8").replace("](20_enable_stop.md)", "")},
                             "P1: missing campaign")
        path = SEQUENCE.parent / "27_drive_host.md"
        self.assert_rejected({path: path.read_text(encoding="utf-8").replace("](20_enable_stop.md)", "")},
                             "P1: missing campaign")
        malformed = [dict(first, v2=[{}]), *rest]
        self.assert_rejected({SEQUENCE: json.dumps(dict(plan, cases=malformed))}, "P1: missing or repeated")
        progress = SEQUENCE.parent / "PROGRESS.md"
        hidden = progress.read_text(encoding="utf-8") + "\n| Hidden | [30](30_hil.md) | CLOSED |\n"
        self.assert_rejected({progress: hidden}, "30_hil.md: AgentCore completion hint")

    def test_campaign_offline_plan_and_host_preflight(self):
        spec = importlib.util.spec_from_file_location("hil", ROOT / "scripts/hil.py")
        hil = importlib.util.module_from_spec(spec)
        with patch.dict(sys.modules, check_promptset=CHECKER), patch.object(sys, "dont_write_bytecode", True):
            spec.loader.exec_module(hil)
        result, cases, progress = CHECKER.check_plan()
        self.assertTrue(result["passed"], result["errors"])

        def run(option, expected, checked=result):
            output = io.StringIO()
            with patch.object(hil, "check_plan", return_value=(checked, cases, progress)), \
                    contextlib.redirect_stdout(output):
                self.assertEqual(hil.main([option]), expected)
            report = json.loads(output.getvalue())
            self.assertIs(report["offline"], True)
            return report

        plan = run("--plan", 0)
        self.assertEqual([case["id"] for case in plan["cases"]], list(CHECKER.DRIVER_STEPS))
        self.assertEqual(plan["trial_groups"], 21)
        for key in CHECKER.HOST_STEPS:
            progress[key][1] = "COMPLETE"
        run("--preflight", 0)
        for key in CHECKER.HOST_STEPS:
            progress[key][1] = "Partial"
            self.assertEqual(run("--preflight", 2)["pending_host"], {key: "Partial"})
            progress[key][1] = "COMPLETE"
        for option in ("--plan", "--preflight"):
            self.assertIn("errors", run(option, 1, {"passed": False, "errors": ["malformed"]}))
        for invalid in ([], ["--live"], ["--plan", "--preflight"], ["--plan", "--port", "x"]):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                hil.main(invalid)

    def test_driver_order_and_coverage(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        plan["cases"] = [p for p in plan["cases"] if p["id"] != "26"]
        self.assert_rejected({SEQUENCE: json.dumps(plan)}, "seven remaining CL86-C driver packages")
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        next(p for p in plan["cases"] if p["id"] == "20")["v2"].remove(31)
        self.assert_rejected({SEQUENCE: json.dumps(plan)}, "Every superseded prompt needs a destination")

    def test_mixed_prompt_keeps_consumer_assignment(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        plan["optional"].remove(54)
        self.assert_rejected({SEQUENCE: json.dumps(plan)}, "Keep the consumer and platform assignments")

    def test_case_files_are_local_and_preserve_host_handoff(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        first = next(p for p in plan["cases"] if p["id"] == "21")
        filename = first["file"]
        for invalid in ("driver/" + filename, "README.md"):
            first["file"] = invalid
            self.assert_rejected({SEQUENCE: json.dumps(plan)}, "P2: invalid driver filename")
        first["file"] = filename
        first["archived"] = True
        self.assert_rejected({SEQUENCE: json.dumps(plan)}, "P2: only P1 has an archived host pass")

    def test_driver_progress_cannot_hide_work_from_agentcore(self):
        path = SEQUENCE.parent / "PROGRESS.md"
        original = path.read_text(encoding="utf-8")
        # Use a fixed open state so the test still works once P6 is qualified.
        partial = re.sub(r"^(\| 25 \| [^|]+ \| ).*$", r"\g<1>Partial | Review |", original, flags=re.M)
        for body in (partial.replace("Partial | Review |", "Partial | CLOSED host check. |"),
                     partial.replace("| P7 | [", "| P7 | [Homing](25_homing_io.md) [", 1),
                     partial + "\n| Host | [P6](25_homing_io.md) | COMPLETE | Host subset |"):
            self.assert_rejected({path: body}, "25_homing_io.md: AgentCore completion hint")
        marked = "| 25 | [Homing](25_homing_io.md) | COMPLETE | Report |"
        states = {"25_homing_io.md": "COMPLETE"}
        self.assertFalse(CHECKER.runner_progress_errors(marked, states))
        self.assertTrue(CHECKER.runner_progress_errors(marked.replace("[Homing]", "[Other](P7.md) [Homing]"), states))

    def test_agentcore_deferral_requires_a_separate_archived_ci_handoff(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        *steps, ci = plan["prompts"]
        self.assertTrue(CHECKER.manifest_errors(dict(plan, prompts=steps)))
        self.assertTrue(CHECKER.manifest_errors(dict(plan, prompts=[*steps, ci, ci])))
        for edit in ({"archived": False}, {"archived": 1}, {"kind": "work"},
                     {"file": "20_enable_stop.md"}, {"phase": "qualification"}):
            with self.subTest(edit=edit):
                changed = [*steps, dict(ci, **edit)]
                self.assertTrue(CHECKER.manifest_errors(dict(plan, prompts=changed)))
        next(p for p in plan["cases"] if p["id"] == "21")["kind"] = "ci"
        self.assert_rejected({SEQUENCE: json.dumps(plan)}, "P2: driver qualification requires kind physical")

    def test_only_accepted_p1_can_archive_its_host_handoff(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        p1 = next(item for item in plan["cases"] if item["id"] == "20")
        p1["archived"] = True
        progress = SEQUENCE.parent / "PROGRESS.md"
        original = progress.read_text(encoding="utf-8")
        report = "[report](../../reports/P1.md)"
        for marker in ("", " Host pass recorded."):
            with self.subTest(marker=marker):
                text, count = re.subn(r"^(\| 20 \| [^|]+ \| ).*$",
                                      r"\g<1>Partial | " + report + marker + " |", original, flags=re.M)
                self.assertEqual(count, 1)
                changes = {SEQUENCE: json.dumps(plan), progress: text}
                if marker:
                    code, result = self.check_with(changes)
                    self.assertEqual(code, 0, result["errors"])
                else:
                    self.assert_rejected(changes, "P1: archiving requires the host pass")

    def test_p1_archive_requires_its_own_report_and_host_pass(self):
        driver = SEQUENCE.parent
        item = {"id": "20", "legacy_id": "P1", "kind": "physical", "archived": True}
        link = "[report](../../reports/P1.md)"
        evidence = link + " Host pass recorded."
        for state in ("Partial", "Blocked", "COMPLETE"):
            self.assertEqual([], CHECKER.driver_queue_errors(driver, item, state, evidence))
        for state in ("Pending", "In progress"):
            self.assertTrue(CHECKER.driver_queue_errors(driver, item, state, evidence))
        for invalid in ("Host pass recorded.", evidence.replace("P1.md", "P7.md"),
                        evidence.replace(link, "<!-- " + link + " -->"),
                        link + " <!-- Host pass recorded. -->", link + " Host pass recorded"):
            with self.subTest(evidence=invalid):
                self.assertTrue(CHECKER.driver_queue_errors(driver, item, "Partial", invalid))
        for changes in ({"archived": "true"}, {"archived": 1}, {"legacy_id": "P2"},
                        {"kind": "ci"}, {"depends_on": ["P7"]}):
            with self.subTest(changes=changes):
                self.assertTrue(CHECKER.driver_queue_errors(driver, {**item, **changes}, "Partial", evidence))
        with tempfile.TemporaryDirectory() as temporary:
            docs = Path(temporary).resolve() / "docs"
            (docs / "reports").mkdir(parents=True)
            driver = docs / "prompts/driver"
            driver.mkdir(parents=True)
            for body in (None, "", "# P1 Title only", "# P7 Other\nUnrelated report"):
                with self.subTest(body=body):
                    if body is not None:
                        (docs / "reports/P1.md").write_text(body, encoding="utf-8")
                    self.assertTrue(CHECKER.driver_queue_errors(driver, item, "Partial", evidence))

    def test_driver_exit_is_required(self):
        path = SEQUENCE.parent / "24_sync.md"
        self.assert_rejected({path: path.read_text(encoding="utf-8").replace("## Exit", "## End")},
                             "P4: missing Exit")

    def test_driver_inventory_keeps_each_key_with_its_lead(self):
        report = INVENTORY.read_text(encoding="utf-8")
        body = report[report.index("### Inventory "):]
        ledger = json.loads((ROOT / "docs/reference/lichuan_objects.json").read_text(encoding="utf-8"))
        ledger["manual_only"].reverse()
        ledger["objects"].reverse()
        self.assertEqual([], CHECKER.allocation_errors(body, ledger))
        for old, new in (("1009, 100A", "1009, 1009"),
                         (", `supply_voltage_applicability_57`", ""),
                         ("1400–1403", "1403–1400"),
                         ("1600–1603", "1600–1602, 1602"),
                         ("| Total |", "| P7 | 1009 |\n| Total |"),
                         ("- P1 —", "- P1 - `mode_selection`.\n- P1 —"),
                         ("| 17 | 89 | 0 |", "| 17 | 88 | 0 |"),
                         ("| 99 | 202 | 53 |", "| 99 | 201 | 53 |")):
            with self.subTest(old=old):
                self.assertIn(old, body)
                self.assertTrue(CHECKER.allocation_errors(body.replace(old, new, 1), ledger))
        for left, right in (("605D", "603F"), ("save_parameters", "clear_current_position")):
            with self.subTest(left=left):
                swapped = body.replace(left, "TEMP").replace(right, left).replace("TEMP", right)
                errors = CHECKER.allocation_errors(swapped, ledger)
                self.assertTrue(any("allocation differs" in e for e in errors), errors)
                self.assertFalse(any("counts differ" in e for e in errors), errors)

    def test_host_sections_cannot_supply_driver_qualification(self):
        with tempfile.TemporaryDirectory() as temporary:
            docs = Path(temporary).resolve() / "docs"
            driver = docs / "prompts/driver"
            for path in (driver, docs / "reports", docs / "bench"):
                path.mkdir(parents=True)
            (docs / "bench/run.zip").touch()
            for package, step in (("P6", "05"), ("P6", "09"), ("P8", "12"), ("P8", "19")):
                with self.subTest(package=package, step=step):
                    report = docs / "reports" / (package + ".md")
                    row = f"[report](../../reports/{package}.md) [run](../../bench/run.zip)"
                    host = f"# {package}\n\n## {step}\n### Earlier capture\n[run](../bench/run.zip)\n"
                    report.write_text(host, encoding="utf-8")
                    self.assertTrue(CHECKER.completion_errors(driver, package, row))
                    report.write_text(host + "## Trials\n[run](../bench/run.zip)\n", encoding="utf-8")
                    host_only = row.replace(".md)", f".md#{step})")
                    self.assertTrue(CHECKER.completion_errors(driver, package, host_only))
                    self.assertFalse(CHECKER.completion_errors(driver, package, row))
                    trial = row.replace(".md)", ".md#trials)")
                    self.assertFalse(CHECKER.completion_errors(driver, package, trial))

    def test_driver_completion_requires_package_report_and_matching_capture(self):
        with tempfile.TemporaryDirectory() as temporary:
            docs = Path(temporary).resolve() / "docs"
            driver = docs / "prompts/driver"
            for path in (driver, docs / "reports", docs / "bench"):
                path.mkdir(parents=True)
            for name in ("run.zip", "other.md", "README.md"):
                (docs / "bench" / name).touch()
            (docs / "reports/prompt_31.md").touch()
            for key in ("P7", "P8"):
                with self.subTest(key=key):
                    report = docs / "reports" / (key + ".md")
                    row = f"[report](../../reports/{key}.md) [run](../../bench/run.zip)"
                    report.write_text("[run](../bench/run.zip)", encoding="utf-8")
                    self.assertEqual([], CHECKER.completion_errors(driver, key, row))
                    wrong = row.replace(key + ".md", "prompt_31.md")
                    self.assertIn(key + ": completion requires", " ".join(
                        CHECKER.completion_errors(driver, key, wrong)))
                    index = row.replace("run.zip", "README.md")
                    self.assertEqual([key + ": progress cites bench evidence absent from " + report.name],
                                     CHECKER.completion_errors(driver, key, index))
                    self.assertTrue(CHECKER.completion_errors(driver, key, row.replace("run.zip", "other.md")))
                    self.assertTrue(CHECKER.completion_errors(driver, key, row + " [extra](../../bench/other.md)"))
                    report.write_text("[run](../bench/other.md#trial-2)", encoding="utf-8")
                    anchored = row.replace("run.zip", "other.md#trial-2")
                    self.assertEqual([], CHECKER.completion_errors(driver, key, anchored))
                    self.assertTrue(CHECKER.completion_errors(driver, key, anchored.replace("trial-2", "trial-3")))
                    link = "[run](../bench/run.zip)"
                    for example in (f"```\n{link}\n```", f"~~~markdown\n{link}\n~~~",
                                    f"    {link}", f"\t{link}", f"<!-- {link} -->",
                                    f"Example ``{link}``", f"Example ``use `run` {link}``"):
                        with self.subTest(example=example):
                            report.write_text(example, encoding="utf-8")
                            self.assertTrue(CHECKER.completion_errors(driver, key, row))
                            report.write_text(example + "\n\n" + link, encoding="utf-8")
                            self.assertEqual([], CHECKER.completion_errors(driver, key, row))

    def test_corrupt_allocation_and_unrelated_completion_are_checked_in_the_live_plan(self):
        progress = SEQUENCE.parent / "PROGRESS.md"
        changes = {INVENTORY: INVENTORY.read_text(encoding="utf-8").replace("1009, 100A", "1009, 1009")}
        changes[progress] = re.sub(
            r"^(\| (?:P7|26) \| [^|]+ \| )[^|]+ \|.*$",
            r"\g<1>COMPLETE | [report](../../reports/prompt_31.md) [bench](../../bench/20261209-attended/README.md) |",
            progress.read_text(encoding="utf-8"), flags=re.M)
        code, result = self.check_with(changes)
        self.assertEqual(code, 1)
        for error in ("P7: allocation differs", "P7: completion requires", "P8: completion requires"):
            self.assertTrue(any(error in e for e in result["errors"]), result["errors"])

    def test_archive_flag_must_be_boolean(self):
        changes = self.sequence_change(lambda entries: entries[0].update(archived="true"))
        self.assert_rejected(changes, "archived flags must be true or false")

    def test_completed_inventory_cannot_be_downgraded(self):
        path = SEQUENCE.parent / "PROGRESS.md"
        text = re.sub(r"^(\| P7 \| [^|]+ \| )COMPLETE", r"\g<1>Partial", path.read_text(encoding="utf-8"), flags=re.M)
        self.assert_rejected({path: text}, "P7: preserve the completed inventory")

    def test_completed_prompt_cannot_be_downgraded(self):
        text = re.sub(r"^(\| 23 \| [^|]+ \| [^|]+ \| )Complete", r"\g<1>Partial",
                      ARCHIVE.read_text(encoding="utf-8"), count=1, flags=re.MULTILINE)
        self.assert_rejected({ARCHIVE: text}, "23_owner_dispatch.md: preserve the Complete verdict")

    def test_index_must_link_the_original_source(self):
        text = ARCHIVE.read_text(encoding="utf-8").replace("/23_owner_dispatch.md)", "/24_owner_recovery.md)")
        self.assert_rejected({ARCHIVE: text}, "23_owner_dispatch.md: missing original source link")

    def test_completed_prompt_cannot_remain_in_working_index(self):
        path = PROMPTS / "README.md"
        text = path.read_text(encoding="utf-8") + "\n| 23 | [Owner](archive/v2/23_owner_dispatch.md) | 6, 14, 17, 19 |\n"
        self.assert_rejected({path: text}, "historical prompt in working index")

    def test_complete_verdict_requires_both_report_and_bench_links(self):
        path = SEQUENCE.parent / "PROGRESS.md"
        # A partial package can already cite both. Exercise each missing link
        # independently of the current order and state of the live packages.
        original = path.read_text(encoding="utf-8")
        for evidence in ("[report](../../reports/P1.md)",
                         "[bench](../../bench/20261209-attended/README.md)"):
            with self.subTest(evidence=evidence):
                text, count = re.subn(r"^(\| 20 \| [^|]+ \| )[^|]+ \|.*$",
                                      r"\g<1>COMPLETE | " + evidence + " |", original, flags=re.M)
                self.assertEqual(count, 1)
                self.assert_rejected({path: text}, "P1: completion requires report and bench evidence")

    def test_archive_may_not_omit_a_row(self):
        text = re.sub(r"^\| 23 \|.*$", "", ARCHIVE.read_text(encoding="utf-8"), flags=re.MULTILINE)
        self.assert_rejected({ARCHIVE: text}, "archive: prompt rows do not match sequence")

    def test_direct_session_still_requires_commit_and_sync(self):
        path = PROMPTS / "COMMON.md"
        text = path.read_text(encoding="utf-8").replace("commit and sync", "check")
        self.assert_rejected({path: text}, "missing direct-session commit/sync closure")

    def test_finished_inventory_cannot_reenter_the_queue(self):
        plan = json.loads(SEQUENCE.read_text(encoding="utf-8"))
        plan["prompts"].insert(0, {"id": "P7", "file": "P7_coverage.md", "v2": [47, 48]})
        self.assert_rejected({SEQUENCE: json.dumps(plan)}, "seven remaining CL86-C driver packages")

    def test_evidence_harness_cannot_depend_on_settings_or_remapping(self):
        # These remain earlier numeric IDs, so the forward-dependency check alone
        # would miss a documentary-evidence deadlock through the owner/adapter path.
        for gated_stage in (18, 20, 21, 22):
            with self.subTest(gated_stage=gated_stage):
                changes = self.sequence_change(
                    lambda entries: entries[22]["depends_on"].append(gated_stage))
                self.assert_rejected(changes, "Evidence harness 29 must not depend")

    def test_release_candidate_cannot_descend_from_remapping(self):
        # Prompt 38 was the only dependent of 18; any later edge would again make
        # prompts 49-50 unreachable while Q17 keeps remapping Partial.
        for prompt_id, descendant in ((38, 49), (39, 49), (49, 49), (47, 48)):
            with self.subTest(prompt_id=prompt_id):
                changes = self.sequence_change(
                    lambda entries: entries[prompt_id - 1]["depends_on"].append(18))
                self.assert_rejected(
                    changes, "Prompt {} must not descend from firmware-gated remapping 18".format(descendant))

    def test_campaigns_keep_cli_route_ancestors(self):
        def shortcut(entries):
            entries[43]["depends_on"] = [40]
            entries[44]["depends_on"] = [36, 39]
            entries[46]["depends_on"] = [29]

        for prompt_id in (44, 45, 47, 48):
            with self.subTest(prompt_id=prompt_id):
                self.assert_rejected(self.sequence_change(shortcut),
                                     "Prompt {} must keep CLI routes 41 and 42 as ancestors".format(prompt_id))

    def test_misdecoded_utf8_is_rejected(self):
        path = ROOT / "docs/prompts/START_HERE.md"
        for sequence in ("Ã¢", "â€"):
            with self.subTest(sequence=sequence):
                text = path.read_text(encoding="utf-8") + sequence
                self.assert_rejected({path: text}, "mis-decoded UTF-8 text")

    def test_index_dependency_drift_is_rejected(self):
        text = re.sub(r"^(\| 23 \| [^|]+ \| )[^|]+ \|", r"\g<1>6, 14, 18, 19 |",
                      ARCHIVE.read_text(encoding="utf-8"), flags=re.MULTILINE)
        self.assert_rejected({ARCHIVE: text}, "index prerequisites differ")

    def test_open_dependency_drift_is_rejected(self):
        path = SEQUENCE.parent / "README.md"
        text = path.read_text(encoding="utf-8").replace(" | 31, 47, 57 |", " | 31, 47 |", 1)
        self.assert_rejected({path: text}, "P1: v2 source mapping differs")

    def test_old_scope_cannot_disappear_from_mapping(self):
        def remove_origin(entries):
            for entry in entries:
                entry["source_stages"] = [value for value in entry["source_stages"] if value != "18"]

        self.assert_rejected(self.sequence_change(remove_origin), "retain ownership of all original stages")

    def test_changed_eds_default_is_rejected_against_original(self):
        path = ROOT / "docs/reference/extracted/LC_StepDriverCAN_V1.1.object_inventory.json"
        intake = json.loads(path.read_text(encoding="utf-8"))
        row = next(row for row in intake["scalar_entries"] if row["section"] == "2202")
        row["fields"]["DefaultValue"] = "0"  # The original says 10, despite the manual's 0/1 set.
        self.assert_rejected({path: json.dumps(intake)}, "EDS intake: field mismatch 2202")

    def test_missing_eds_scalar_is_rejected(self):
        path = ROOT / "docs/reference/extracted/LC_StepDriverCAN_V1.1.object_inventory.json"
        intake = json.loads(path.read_text(encoding="utf-8"))
        intake["scalar_entries"].pop()
        self.assert_rejected({path: json.dumps(intake)}, "EDS intake: incomplete/duplicate scalar_entries")

    def test_malformed_ledger_reports_error_instead_of_crashing(self):
        path = ROOT / "docs/reference/lichuan_objects.json"
        ledger = json.loads(path.read_text(encoding="utf-8"))
        ledger["objects"][0] = None
        self.assert_rejected({path: json.dumps(ledger)}, "Lichuan ledger: object row must be an object")


if __name__ == "__main__":
    unittest.main()
