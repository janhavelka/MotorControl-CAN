#!/usr/bin/env python3
"""Offline checks for driver packages, historical verdicts and retained sources."""

import argparse
from collections import Counter
import configparser
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from urllib.parse import unquote


# Translate the ledger's historical owners without changing their provenance.
# Some v2 prompts covered several driver packages. Only those splits need keys.
DRIVER_LEAD = {
    13: "P3", 17: "P4", 18: "P4", 19: "P7", 20: "P2", 21: "P6", 22: "P6",
    30: "P1", 31: "P1", 32: "P5", 33: "P2", 35: "P2", 36: "P6", 37: "P7",
    38: "P3", 39: "P3", 47: "P7",
}
SPLIT_LEAD = {
    "0x2100": "P1", "0x6041": "P1", "0x6060": "P1", "0x6061": "P1",
    "mode_selection": "P1", "status_interpretation": "P1", "motion_monitor": "P1",
    "0x6064": "P2", "0x606C": "P2", "0x1005": "P4",
    "0x1001": "P5", "0x1003": "P5", "0x1014": "P5", "0x603F": "P5",
    "error_codes": "P5", "led_alarm_and_reset_class": "P5",
    "0x2101": "P6", "0x2102": "P6", "0x2202": "P6", "0x607D": "P6", "0x60FD": "P6",
    "digital_input_observation": "P6", "digital_output_observation": "P6",
    "software_limit_enable": "P6", "electrical_input_output_contract": "P6",
    "output_terminal_labels_57": "P7",
}


def allocation_errors(body, ledger):
    """Check P7 against the validated ledger, including every child of each index."""
    inventory = body.partition("### Inventory ")[2].partition("\n## ")[0]
    errors = []
    expected = Counter()
    children = {}
    for obj in ledger["objects"]:
        key = obj["key"]
        children[key] = [entry["key"] for entry in obj["entries"]]
        for entry in obj["entries"]:
            lead = SPLIT_LEAD.get(key, DRIVER_LEAD.get(entry["owner_prompt"]))
            expected[lead, entry["key"]] += 1
    for item in ledger["manual_only"]:
        key = item["key"]
        lead = SPLIT_LEAD.get(key, DRIVER_LEAD.get(item["owner_prompt"]))
        expected[lead, key] += 1

    manual = {}
    lists = re.findall(r"^- (P\d+) — (.*(?:\n  .*)*)", inventory, re.M)
    if len(lists) != len(re.findall(r"^[-*+] ", inventory, re.M)):
        errors.append("P7: malformed manual list")
    for lead, items in lists:
        if lead in manual or not re.fullmatch(r"`\w+`(?:,\s+`\w+`)*\.", items):
            errors.append("P7: invalid manual allocation for " + lead)
        manual[lead] = re.findall(r"`(\w+)`", items)

    actual = Counter()
    rows = re.findall(r"^\| (P\d+|Total) \| (.*?) \| (\d+) \| (\d+) \| (\d+) \|$", inventory, re.M)
    if (Counter(row[0] for row in rows) != Counter([*set(DRIVER_LEAD.values()), "Total"])
            or len(rows) != len(re.findall(r"^\|\s*(?:P\d+|Total)\b", inventory, re.M))):
        errors.append("P7: expected one inventory row per lead and one total")
    for lead, indexes, n, entries, items in rows:
        if lead == "Total":
            counts = len(children), sum(map(len, children.values())), len(ledger["manual_only"])
        else:
            expanded = []
            for value in indexes.split(","):
                match = re.fullmatch(r"([0-9A-F]{4})(?:[–-]([0-9A-F]{4}))?", value.strip())
                if not match or (match[2] and match[2] < match[1]):
                    errors.append("P7: invalid index range " + value)
                    continue
                expanded.extend("0x{:04X}".format(i) for i in
                                range(int(match[1], 16), int(match[2] or match[1], 16) + 1))
            names = manual.pop(lead, [])
            keys = [key for index in expanded for key in children.get(index, [])]
            if set(expanded) - children.keys():
                errors.append("P7: unknown index in " + lead)
            actual.update((lead, key) for key in keys + names)
            counts = len(expanded), len(keys), len(names)
        if tuple(map(str, counts)) != (n, entries, items):
            errors.append("P7: inventory counts differ for " + lead)
    if manual:
        errors.append("P7: unassigned manual lists " + str(sorted(manual)))
    if actual != expected:
        errors.append("P7: allocation differs from ledger and reviewed leads, missing {}, extra {}".format(
            list((expected - actual).elements())[:5], list((actual - expected).elements())[:5]))
    return errors


def evidence_blocks(text):
    """Keep Markdown headings intact while ignoring code blocks and comments."""
    # Links in example report templates are not evidence for the current package.
    fence = r"^ {0,3}(?P<fence>`{3,}|~{3,})[^\n]*\n.*?(?:^ {0,3}(?P=fence)[ \t]*$|\Z)"
    prose = re.sub(fence + r"|<!--.*?-->", "", text, flags=re.M | re.S)
    return re.sub(r"^(?: {4}|\t).*", "", prose, flags=re.M)


def evidence_prose(text):
    """Ignore example markup when checking evidence and the P1 host pass."""
    prose = evidence_blocks(text)
    # A Markdown code span can contain shorter runs of literal backticks.
    prose = re.sub(r"(?<!`)(`+)(?!`).*?(?<!`)\1(?!`)", "", prose)
    return prose


def evidence_links(source, text, directory):
    """Resolve local evidence files relative to the document that cites them."""
    prose = evidence_prose(text)
    for target in re.findall(r"\[[^\]\n]*\]\(([^)\n]+)\)", prose):
        name, _, fragment = unquote(target.strip().strip("<>")).partition("#")
        if not name or re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", name):
            continue
        path = (source.parent / name).resolve()
        if directory in path.parents and path.is_file():
            yield path, fragment


def driver_queue_errors(driver, item, state, evidence):
    """Preserve P1’s accepted host handoff without losing its physical cases."""
    key = item.get("legacy_id", "")
    archived = item.get("archived", False)
    if item.get("kind") != "physical":
        return [key + ": driver qualification requires kind physical"]
    if item.get("depends_on"):
        return [key + ": driver packages must remain independent"]
    if key != "P1":
        return [] if archived is False else [key + ": only P1 has an archived host pass"]
    if archived is not True:
        return [key + ": preserve the archived P1 handoff"]
    reports = driver.parent.parent / "reports"
    report = reports / "P1.md"
    links = evidence_links(driver / "PROGRESS.md", evidence, reports)
    if (state not in {"Partial", "Blocked", "COMPLETE"} or
            not re.search(r"(?:^| )Host pass recorded\.(?: |$)", evidence_prose(evidence)) or
            not any(path == report for path, _ in links) or
            not re.match(r"# P1 \S[^\n]*\n\s*\S", report.read_text(encoding="utf-8"))):
        return ["P1: archiving requires the host pass and linked P1 report in driver progress"]
    return []


def completion_errors(driver, key, evidence):
    """A reviewer still has to check that the cited trials support the claim."""
    docs = driver.parent.parent
    progress = driver / "PROGRESS.md"
    report = docs / "reports" / (key + ".md")
    bench = docs / "bench"
    files = set(evidence_links(progress, evidence, bench))
    # P6 and P8 share reports with their host steps. An old capture cited
    # only in a host review cannot establish the package's physical result.
    host = {step for step, (prior, _) in HOST_STEPS.items() if prior[:2] == key}
    reports = {path for path, fragment in evidence_links(progress, evidence, docs / "reports")
               if fragment not in host}
    if not files or report not in reports:
        return [key + ": completion requires report and bench evidence for this package (" + report.name + ")"]
    body = report.read_text(encoding="utf-8")
    if host:
        heading = re.compile(r"^ {0,3}##[ \t]+(?:" + "|".join(sorted(host)) + r")[ \t]*$", re.M)
        sections = re.split(r"(?=^ {0,3}#{1,2}[ \t]+)", evidence_blocks(body), flags=re.M)
        body = "\n".join(section for section in sections if not heading.match(section))
    cited = set(evidence_links(report, body, bench))
    if not files <= cited:
        return [key + ": progress cites bench evidence absent from " + report.name]
    return []


def maintained_markdown(root):
    """Scan this checkout's documents, excluding build output and linked Git worktrees."""
    for entry in sorted(root.iterdir()):
        if entry.name in {".git", ".build", "build", ".install", "dist"}:
            continue
        if entry.name == ".claude" and entry.is_dir():
            # Each linked checkout has its own references, link roots and prompt sequence.
            for directory, children, files in os.walk(entry):
                folder = Path(directory)
                if folder == entry / "worktrees":
                    children[:] = [name for name in children if not (folder / name / ".git").is_file()]
                yield from (folder / name for name in sorted(files) if name.endswith(".md"))
        elif entry.is_dir():
            yield from sorted(entry.rglob("*.md"))
        elif entry.suffix == ".md":
            yield entry


def markdown_details(content):
    """Parse one document independently of its path and the current link targets."""
    problems = []
    if "\ufffd" in content:
        problems.append("replacement character")
    # UTF-8 punctuation decoded through a legacy code page starts with these pairs.
    for mojibake in ("\u00c3\u00a2", "\u00e2\u20ac"):
        if mojibake in content:
            problems.append("mis-decoded UTF-8 text")
    if len(re.findall(r"^```", content, flags=re.MULTILINE)) % 2:
        problems.append("unmatched code fence")
    # Ignore example text inside fenced code blocks when checking links.
    prose = re.sub(r"^```[^\n]*\n.*?^```[^\n]*$", "", content, flags=re.MULTILINE | re.DOTALL)
    table_columns = None
    for line_number, line in enumerate(prose.splitlines(), 1):
        if not line.startswith("|"):
            table_columns = None
            continue
        columns = len(re.findall(r"(?<!\\)\|", line))
        if table_columns is None:
            table_columns = columns
        elif columns != table_columns:
            problems.append(f"inconsistent table row near prose line {line_number}")
    links = []
    for target in re.findall(r"\[[^\]\n]*\]\(([^)\n]+)\)", prose):
        target = target.strip().strip("<>")
        if re.match(r"^[a-zA-Z][a-zA-Z0-9+.-]*:", target) or target.startswith("#"):
            continue
        target = unquote(target.split("#", 1)[0])
        if target:
            links.append(target)
    return tuple(problems), tuple(links)


def ignored_paths(root, paths):
    """Ask Git once per manifest. A successful exit can mean only one path matched."""
    data = b"".join(path.encode("utf-8") + b"\0" for path in paths)
    result = subprocess.run(["git", "check-ignore", "--stdin", "-z"], cwd=root,
                            input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            timeout=10, check=False)
    if result.returncode not in (0, 1):
        raise OSError(result.stderr.decode("utf-8", errors="replace"))
    return set(result.stdout.decode("utf-8").split("\0")) if result.returncode == 0 else set()


# A partial run needs each direct input even when another route to SC08 exists.
# Keep package and report identities stable across the change to numbered steps.
HOST_STEPS = {
    # Step: (previous ID, direct inputs)
    "01": ("SC01", ()), "02": ("SC02", ("01",)), "03": ("SC03", ("01",)), "04": ("SC04", ("01",)),
    "05": ("P6a", ("01",)), "06": ("P6b", ("05", "03")), "07": ("P6c", ("06",)), "08": ("P6d", ("01",)),
    "09": ("P6e", ("05", "06", "07", "08")),
    "10": ("P8a", ("01",)), "11": ("P8a1", ("10",)), "12": ("P8b", ("10", "11", "03")),
    "13": ("SC05", ("03",)), "14": ("SC05a", ("13",)),
    "15": ("SC06", ("01",)), "16": ("SC06a", ("15",)),
    "17": ("SC07", ("13", "14", "15", "16")),
    "27": ("H1", ("01", "03", "04")),
    "28": ("H2", ("09", "12")),
    "29": ("H3", ("17", "27", "28")),
    "18": ("SC08", ("02", "04", "09", "12", "17", "29")),
    "19": ("P8c", ("10", "12", "09", "18")),
}
DRIVER_STEPS = {"20": "P1", "21": "P2", "22": "P3", "23": "P5", "24": "P4", "25": "P6", "26": "P8"}
CASE_TRIALS = {
    "20": ("27", ("enable", "release", "stop")),
    "21": ("27", ("travel", "velocity", "change")),
    "22": ("27", ("route", "retention", "heartbeat")),
    "23": ("27", ("fault", "counter", "loss")),
    "24": ("28", ("maps", "sync", "group-stop")),
    "25": ("28", ("inputs", "home", "limits", "outputs")),
    "26": ("28", ("consumer", "interruption")),
}
RETIRED_HOST = {
    "01": "01_claims.md", "02": "02_startup.md", "03": "03_recovery.md",
    "04": "04_stop.md", "05": "05_inputs.md", "06": "06_limits.md",
}
HOST_ARCHIVE = ("https://github.com/janhavelka/MotorControl-CAN/blob/"
                "ea106f5926852d7e0948adefe745e20366788833/docs/prompts/driver/")
ACTIVE_HOST = tuple(key for key in HOST_STEPS if key not in RETIRED_HOST)


def runner_progress_errors(text, states):
    """Compare AgentCore's completion hints with the states of the assignments it can load."""
    # sets.js marked() reads every pipe row, including unrelated tables.
    # Its first plain .md link wins, and any cell can mark that file done.
    marked = set()
    for line in text.replace("\ufeff", " ").split("\n"):
        if not line.lstrip().startswith("|"):
            continue
        link = re.search(r"\]\(([^)\s]+\.md)\)", line)
        if link and any(re.match(r"^(?:COMPLETE|CLOSED)\b", cell.strip(), re.ASCII) for cell in line.split("|")):
            marked.add(link[1].split("/")[-1])
    return [name + ": AgentCore completion hint disagrees with progress"
            for name, state in states.items() if (name in marked) != (state == "COMPLETE")]


def next_ready_errors(host, rows, targets):
    """Check the operator's handoff independently of AgentCore's first open file."""
    parts = re.split(r"^## Next ready[ \t]*$", evidence_prose(host), flags=re.M)
    if len(parts) != 2:
        return ["Expected one Next ready section in driver progress"]
    section = parts[1].partition("\n## ")[0]
    links = re.findall(r"\[([^\]\n]+)\]\(((?:\d{2}_[a-z0-9_]+|CI)\.md)(?:#[^)]*)?\)", section)
    states = {key: state for key, _, state, _ in rows}
    open_steps = [key for key in ACTIVE_HOST if states[key] in {"Pending", "In progress", "Partial"}]
    if "No host step ready." in section:
        if links or any(all(states[d] == "COMPLETE" for d in HOST_STEPS[k][1]) for k in open_steps):
            return ["Next ready: remove the stop when an independent host step is available"]
        return []
    if len(links) != 1:
        return ["Next ready: link one host assignment by number and filename"]
    label, filename = links[0]
    key = label.split(" ", 1)[0]
    if key not in open_steps or targets[key] != filename:
        return ["Next ready: expected a matching, open host step"]
    # The reviewer checks which verified part of a partial result suffices.
    return [f"Next ready: {key} still needs input {dep}" for dep in HOST_STEPS[key][1]
            if states[dep] not in {"COMPLETE", "Partial"}]


def has_stage_evidence(text, key):
    """Require the linked heading itself and prose before the next peer heading."""
    parts = re.split(r"^## " + key + r"[ \t]*$", evidence_blocks(text), flags=re.M)
    if len(parts) != 2:
        return False
    body = re.split(r"^ {0,3}#{1,2}(?:[ \t]|$)", parts[1], maxsplit=1, flags=re.M)[0]
    return any(line.strip() and not line.lstrip().startswith("#")
               for line in evidence_prose(body).splitlines())


def manifest_errors(plan):
    """Check both phases and the separate AgentCore CI handoff."""
    if not isinstance(plan, dict):
        plan = {}
    items, cases = plan.get("prompts"), plan.get("cases")
    for group, ids in ((items, [*ACTIVE_HOST, "30", "CI"]), (cases, list(DRIVER_STEPS))):
        if (not isinstance(group, list) or not all(isinstance(item, dict) for item in group)
                or [item.get("id") for item in group] != ids):
            return ["Expected active host stages and seven remaining CL86-C driver packages "
                    "under one campaign followed by the CI handoff"]
    if type(plan.get("version")) is not int or plan["version"] != 5 or plan.get("scope") != "CL86-C":
        return ["Expected version 5 and CL86-C scope"]
    campaign = items[-2]
    if (campaign.get("phase") != "qualification" or campaign.get("kind") != "physical"
            or campaign.get("archived", False) is not False or campaign.get("depends_on") != ["19"]
            or campaign.get("file") != "30_hil.md"):
        return ["30: keep one physical campaign after the frozen candidate"]
    ci = items[-1]
    if (ci.get("kind") != "ci" or ci.get("archived") is not True
            or ci.get("file") != "CI.md" or ci.get("phase") != "verification"):
        return ["Keep CI.md archived with kind ci during the remote CI deferral"]
    errors = []
    for item in items[:-2] + cases:
        step = item["id"]
        if step in HOST_STEPS:
            phase, key = "host", HOST_STEPS[step][0]
        else:
            phase, key = "qualification", DRIVER_STEPS[step]
            host, names = CASE_TRIALS[step]
            trials = item.get("trials")
            if (item.get("host") != host or not isinstance(trials, list)
                    or not all(isinstance(t, dict) for t in trials)
                    or [t.get("id") for t in trials] != [f"{key}-{name}" for name in names]
                    or any(not isinstance(t.get(field), str) or not t[field].strip()
                           for t in trials for field in ("observe", "requires"))):
                errors.append(f"{step}: incomplete trial coverage or wrong host owner")
        if item.get("phase") != phase or item.get("legacy_id") != key:
            errors.append(f"{step}: expected {phase} step for {key}")
    return errors


def host_errors(folder, items):
    """Check host prerequisites and evidence independently of package exits."""
    errors = []

    def read(path):
        return path.read_text(encoding="utf-8") if path.is_file() else ""

    progress = folder / "PROGRESS.md"
    # AgentCore reads the first .md link in a table row and any COMPLETE or
    # CLOSED cell. Refuse extra rows, hidden completions and misplaced links.
    # Match the runner's JavaScript trim and ASCII word boundary.
    marked = re.compile(r"(COMPLETE|CLOSED)\b", re.ASCII)
    table = read(progress).replace("\ufeff", " ")
    host = table.partition("\n## Driver qualification\n")[0]
    lines = [line.strip() for line in host.splitlines() if line.lstrip().startswith("|")]
    rows = [[field.strip() for field in line.split("|")[1:-1]] for line in lines[2:]]
    if (len(lines) != len(HOST_STEPS) + 2 or any(line.count("|") != 5 or not line.endswith("|") for line in lines)
            or tuple(row[0] for row in rows) != tuple(HOST_STEPS)
            or any(marked.match(cell.strip()) for line in lines[:2] for cell in line.split("|"))):
        return ["Host stage rows must match manifest order"]

    parents = {"P6": "25_homing_io.md", "P8": "26_handoff.md"}
    assignments = {item["id"]: item for item in items}
    reports = folder.parent.parent / "reports"
    inputs = {}
    targets = {}
    states = {}
    for key, link, state, evidence in rows:
        prior, required = HOST_STEPS[key]
        parent = parents.get(prior[:2])
        report = reports / (prior[:2] + ".md" if parent else "residual_software_audit.md")
        if (state not in {"Pending", "In progress", "Partial", "Blocked", "COMPLETE"} or not evidence
                or marked.match(evidence)):
            errors.append(key + ": invalid host status or missing next action")
        if state == "COMPLETE" and ((report, key) not in set(evidence_links(progress, evidence, reports))
                                    or not has_stage_evidence(read(report), key)):
            errors.append(key + ": host completion requires its own linked report section")

        # Completed inputs are consumed through their reports. Keep their transitive
        # dependencies in the final audit even after the runner stops listing them.
        direct = set(required).intersection(RETIRED_HOST)
        if key in assignments:
            deps = assignments[key].get("depends_on")
            if (not isinstance(deps, list) or
                    any(not isinstance(d, str) or d not in inputs or d in RETIRED_HOST for d in deps)
                    or len(set(deps)) != len(deps)):
                errors.append(key + ": expected distinct earlier stage inputs")
            else:
                direct.update(deps)
        if direct != set(required):
            errors.append(key + ": required direct inputs differ from the stage contract")
        inputs[key] = direct.union(*(inputs[dep] for dep in direct))

        if key in RETIRED_HOST:
            targets[key] = f"../../reports/{report.name}#{key}"
            original = HOST_ARCHIVE + RETIRED_HOST[key]
            if state != "COMPLETE" or not re.fullmatch(r"\[[^]]+\]\(" + re.escape(original) + r"\)", link):
                errors.append(key + ": retired step needs COMPLETE and its pinned original assignment link")
            if parent and f"]({targets[key]})" not in read(folder / parent):
                errors.append(key + ": parent must link the completed host result")
            continue

        item = assignments[key]
        name, title = item.get("file"), item.get("title")
        targets[key] = name
        if not isinstance(name, str) or not re.fullmatch(key + r"_[a-z0-9_]+\.md", name):
            errors.append(key + ": invalid host filename")
            continue
        states[name] = state
        kind = "audit" if key in {"09", "18"} else "work"
        if item.get("archived", False) is not False or item.get("kind") != kind:
            errors.append(key + ": keep the host stage selectable with kind " + kind)
        body = read(folder / name)
        if (not isinstance(title, str) or not title.startswith(key + " ")
                or not body.startswith("# " + title + "\n")
                or not re.fullmatch(r"\[[^]]+\]\(" + re.escape(name) + r"\)", link)
                or "](README.md)" not in body or "](PROGRESS.md)" not in body):
            errors.append(key + ": host title, assignment link or execution instructions differ")
        sections = re.split(r"^## (?:Evidence|Work|Exit)$", body, flags=re.M)
        if (re.findall(r"^## (Evidence|Work|Exit)$", body, re.M) != ["Evidence", "Work", "Exit"]
                or not all(section.strip() for section in sections)):
            errors.append(key + ": require Evidence, Work and Exit in order")
        if "`## " + key + "`" not in sections[-1]:
            errors.append(key + ": exit must name its numbered report section")
        for dep in required:
            if f"]({targets[dep]})" not in body:
                errors.append(key + ": missing link to direct input " + dep)
        if parent:
            package = read(folder / parent)
            if ("](" + parent + ")" not in body
                    or "](" + name + ")" not in package):
                errors.append(key + ": missing two-way driver assignment")
    if set(HOST_STEPS) - {"18", "19"} != inputs.get("18") or "18" not in inputs.get("19", set()):
        errors.append("Host steps: audit all work before the candidate handoff")
    errors.extend(next_ready_errors(host, rows, targets))
    errors.extend(runner_progress_errors(table, states))
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-live-baseline", action="store_true",
                        help="Also compare copied files with the recorded sibling checkout")
    parser.add_argument("--check-git-ref", choices=("HEAD", "INDEX"),
                        help="Also verify artifact bytes stored in Git HEAD or the staged index")
    parser.add_argument("--json-report", type=Path,
                        help="Write this planning-check result as JSON")
    args = parser.parse_args()
    result, _, _ = check_plan(args.check_git_ref, args.check_live_baseline)
    if args.json_report:
        args.json_report.parent.mkdir(parents=True, exist_ok=True)
        args.json_report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(result, indent=2))
    return 0 if result["passed"] else 1


def check_plan(check_git_ref=None, check_live_baseline=False):
    """Validate the checkout and return the case list and progress from that same read."""
    root = Path(__file__).resolve().parents[1]
    errors = []
    counts = {"stages": 0, "requirements": 0, "multidrive_stage_gates": 0,
              "shared_contracts": 0, "archived_stages": 0,
              "reference_packs": 0, "markdown_files": 0, "local_links": 0,
              "hashed_artifacts": 0, "live_baseline_files": 0, "git_artifact_files": 0,
              "ledger_objects": 0, "ledger_entries": 0, "ledger_manual_items": 0,
              "ledger_conflicts": 0, "local_only_artifacts": 0, "local_only_absent": 0}
    original_reference_paths = set()
    # Reference files recorded with retention "local_only": their rights forbid publication, so
    # the manifest keeps their identity while only the maintainer's checkout holds the bytes.
    local_only_paths = set()
    in_git_checkout = (root / ".git").exists()

    def require(condition, message):
        if not condition:
            errors.append(message)

    def read_json(path):
        try:
            return json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError) as exc:
            errors.append("{}: {}".format(path.relative_to(root), exc))
            return {}

    def check_records(base, records, label, within=None):
        # within: an outer directory a record may point into (a reference pack citing a sibling
        # pack's stored original instead of a second copy); by default the record's own base.
        limit = (within or base).resolve()
        seen = set()
        present_local = {}
        for record in records:
            rel = record.get("path", "")
            require(bool(rel) and rel not in seen, label + ": missing/duplicate path " + rel)
            seen.add(rel)
            path = (base / rel).resolve()
            if limit not in path.parents:
                errors.append(label + ": path escapes base: " + rel)
                continue
            relative = path.relative_to(root).as_posix()
            local_only = record.get("retention") == "local_only"
            if local_only:
                local_only_paths.add(path)
                if check_git_ref:
                    prefix = "HEAD:" if check_git_ref == "HEAD" else ":"
                    try:
                        stored = subprocess.run(
                            ["git", "cat-file", "-e", prefix + relative], cwd=root,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            timeout=10, check=False)
                        require(stored.returncode != 0,
                                "Git " + check_git_ref + ": local-only artifact is stored "
                                + relative)
                    except (OSError, subprocess.TimeoutExpired) as exc:
                        errors.append("Git artifact check: " + str(exc))
                if not path.is_file():
                    counts["local_only_absent"] += 1
                    continue
                if in_git_checkout:
                    # A present copy must be ignored, so a directory-wide add cannot publish it.
                    present_local[relative] = rel
            elif not path.is_file():
                errors.append(label + ": missing file " + rel)
                continue
            content = path.read_bytes()
            require(len(content) == record.get("bytes"), label + ": size mismatch " + rel)
            require(hashlib.sha256(content).hexdigest() == record.get("sha256"),
                    label + ": SHA-256 mismatch " + rel)
            counts["local_only_artifacts" if local_only else "hashed_artifacts"] += 1
            if check_git_ref and not local_only:
                prefix = "HEAD:" if check_git_ref == "HEAD" else ":"
                try:
                    stored = subprocess.run(
                        ["git", "cat-file", "blob", prefix + relative], cwd=root,
                        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                        timeout=10, check=False)
                    require(stored.returncode == 0,
                            "Git " + check_git_ref + ": missing artifact " + relative)
                    if stored.returncode == 0:
                        require(hashlib.sha256(stored.stdout).hexdigest() == record.get("sha256"),
                                "Git " + check_git_ref + ": SHA-256 mismatch " + relative)
                        counts["git_artifact_files"] += 1
                except (OSError, subprocess.TimeoutExpired) as exc:
                    errors.append("Git artifact check: " + str(exc))
            if path.suffix.lower() == ".pdf":
                require(content.startswith(b"%PDF-"), label + ": not a PDF " + rel)
            if path.suffix.lower() == ".eds":
                require(b"[FileInfo]" in content and b"[DeviceInfo]" in content,
                        label + ": not an expected EDS " + rel)
        if present_local:
            try:
                ignored = ignored_paths(root, present_local)
                for relative, rel in present_local.items():
                    require(relative in ignored, label + ": local-only file is not ignored by Git " + rel)
            except (OSError, subprocess.TimeoutExpired) as exc:
                errors.append("Git ignore check: " + str(exc))

    refs = root / "docs/reference"
    # The root manifest plus every reference pack's own manifest, including each family pack added
    # since 2026-11-19 (docs/reference/<pack>/SOURCES.json); the four original packs stay required.
    reference_manifests = [refs / "SOURCES.json"] + sorted(refs.glob("*/SOURCES.json"))
    for required_pack in ("multidrive", "other_can", "public_code"):
        require(refs / required_pack / "SOURCES.json" in reference_manifests,
                "Missing reference manifest: " + required_pack)
    for manifest_path in reference_manifests:
        sources = read_json(manifest_path)
        originals = sources.get("sources", [])
        require(bool(originals), "Reference pack has no originals: " + str(manifest_path))
        for source in originals:
            require(bool(source.get("url")) and bool(source.get("retrieved_on")),
                    "Reference lacks provenance: " + source.get("id", "unknown"))
            if source.get("path"):
                original_reference_paths.add((manifest_path.parent / source["path"]).resolve())
        for remote in sources.get("remote_only", []):
            require(not remote.get("path") and not remote.get("sha256")
                    and remote.get("bytes") is None,
                    "Remote-only source must not claim a local file/hash: " + remote.get("id", "unknown"))
        check_records(manifest_path.parent, originals + sources.get("derived_artifacts", [])
                      + sources.get("auxiliary_artifacts", []), str(manifest_path.relative_to(root)),
                      within=refs)
        counts["reference_packs"] += 1

    # The offline proof builds this exact upstream subset. It must retain its
    # license and the same immutable source identity as the research snapshot.
    fit = root / "experiments/canopen_service_fit"
    upstream = read_json(fit / "UPSTREAM.json")
    label = "CANopen fit upstream"
    if not isinstance(upstream, dict):
        errors.append(label + ": manifest must be an object")
        upstream = {}
    required_upstream = {
        "301/CO_driver.h", "301/CO_config.h", "301/CO_SDOclient.c",
        "301/CO_SDOclient.h", "301/CO_SDOserver.h", "301/CO_ODinterface.c",
        "301/CO_ODinterface.h", "301/CO_fifo.c", "301/CO_fifo.h",
        "301/crc16-ccitt.h", "LICENSE",
        "301/CO_NMT_Heartbeat.c", "301/CO_NMT_Heartbeat.h", "301/CO_Emergency.h",
    }
    required_paths = {"vendor/CANopenNode/" + path for path in required_upstream}
    public_sources = read_json(refs / "public_code/SOURCES.json").get("sources", [])
    shared_sources = {source["upstream_path"]: source for source in public_sources
                      if source.get("repository") == "CANopenNode/CANopenNode"}
    shared_revisions = {source.get("revision") for source in shared_sources.values()}
    revision = upstream.get("revision", "")
    require(upstream.get("schema_version") == 1 and
            upstream.get("repository") == "https://github.com/CANopenNode/CANopenNode",
            label + ": invalid repository/schema")
    require(isinstance(revision, str) and re.fullmatch(r"[0-9a-f]{40}", revision) is not None
            and shared_revisions == {revision}, label + ": immutable revision differs from public_code pin")
    require(upstream.get("upstream_head_at_check") == revision and upstream.get("checked_on")
            and upstream.get("acquisition") and upstream.get("license"),
            label + ": missing provenance/license")
    records = upstream.get("files", [])
    if not isinstance(records, list) or any(
            not isinstance(row, dict) or not isinstance(row.get("path"), str)
            or not isinstance(row.get("upstream_path"), str) for row in records):
        errors.append(label + ": files must be an array of objects")
        records = []
    listed_paths = [row.get("path") for row in records]
    require(len(records) == 14 and set(listed_paths) == required_paths,
            label + ": expected complete 14-file inventory including LICENSE")
    for row in records:
        rel = row.get("path", "")
        origin = row.get("upstream_path", "")
        require(origin in required_upstream and rel == "vendor/CANopenNode/" + origin,
                label + ": invalid source mapping " + str(rel))
        if origin in shared_sources:
            source = shared_sources[origin]
            require(all(row.get(key) == source.get(key) for key in ("bytes", "sha256")),
                    label + ": shared source differs from public_code pin " + origin)
    actual_paths = {path.relative_to(fit).as_posix()
                    for path in (fit / "vendor").rglob("*") if path.is_file()}
    require(actual_paths == required_paths, label + ": missing/unexpected vendored files")
    check_records(fit, records, label)
    if check_git_ref:
        relative = "experiments/canopen_service_fit/UPSTREAM.json"
        prefix = "HEAD:" if check_git_ref == "HEAD" else ":"
        try:
            stored = subprocess.run(["git", "cat-file", "blob", prefix + relative], cwd=root,
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                    timeout=10, check=False)
            require(stored.returncode == 0 and stored.stdout == (fit / "UPSTREAM.json").read_bytes(),
                    "Git " + check_git_ref + ": upstream manifest missing/differs " + relative)
            vendor_relative = "experiments/canopen_service_fit/vendor"
            inventory_command = (["git", "ls-tree", "-r", "--name-only", "-z", "HEAD", "--", vendor_relative]
                                 if check_git_ref == "HEAD" else
                                 ["git", "ls-files", "--cached", "-z", "--", vendor_relative])
            inventory = subprocess.run(inventory_command, cwd=root, stdout=subprocess.PIPE,
                                       stderr=subprocess.PIPE, timeout=10, check=False)
            expected_git_paths = {"experiments/canopen_service_fit/" + path for path in required_paths}
            require(inventory.returncode == 0 and
                    set(inventory.stdout.decode("utf-8", errors="replace").split("\0")) - {""} == expected_git_paths,
                    "Git " + check_git_ref + ": missing/unexpected vendored files")
        except (OSError, subprocess.TimeoutExpired) as exc:
            errors.append("Git upstream manifest check: " + str(exc))

    # Verify the research intake against original strings, not its own summary.
    # This checks transcription only; it cannot establish firmware semantics.
    intake = read_json(refs / "extracted/LC_StepDriverCAN_V1.1.object_inventory.json")
    eds_path = refs / "vendor/LC_StepDriverCAN_V1.1.eds"
    require(intake.get("source_path") == eds_path.relative_to(root).as_posix()
            and intake.get("source_sha256") == hashlib.sha256(eds_path.read_bytes()).hexdigest(),
            "EDS intake: source identity mismatch")
    eds_text = eds_path.read_text(encoding="utf-8-sig")
    eds = configparser.ConfigParser(interpolation=None)
    eds.optionxform = str
    eds.read_string(eds_text)
    section_starts = [(match.group(1), number) for number, line in enumerate(eds_text.splitlines(), 1)
                      for match in [re.fullmatch(r"\[([^\]]+)\]", line.strip())] if match]
    spans = {name: (start, section_starts[i + 1][1] - 1 if i + 1 < len(section_starts)
                     else len(eds_text.splitlines()))
             for i, (name, start) in enumerate(section_starts)}
    eds_types = {"0x0003": ("I16", 2), "0x0004": ("I32", 4),
                 "0x0005": ("U8", 1), "0x0006": ("U16", 2), "0x0007": ("U32", 4)}
    expected_headers = {name for name in eds.sections() if re.fullmatch(r"[0-9A-Fa-f]{4}", name)}
    expected_scalars = {name for name in eds.sections() if "DataType" in eds[name]}
    for key, expected in (("object_headers", expected_headers), ("scalar_entries", expected_scalars)):
        rows = intake.get(key, [])
        require(len(rows) == len(expected) and {row.get("section") for row in rows} == expected,
                "EDS intake: incomplete/duplicate " + key)
        for row in rows:
            section = row.get("section", "")
            if section not in expected:
                continue
            fields = dict(eds[section])
            address = re.fullmatch(r"([0-9A-Fa-f]{4})(?:sub([0-9A-Fa-f]+))?", section)
            index = int(address.group(1), 16)
            subindex = int(address.group(2), 16) if address.group(2) else (0 if "DataType" in fields else None)
            require(row.get("fields") == fields, "EDS intake: field mismatch " + section)
            require((row.get("index"), row.get("index_hex"), row.get("subindex"))
                    == (index, "0x{:04X}".format(index), subindex),
                    "EDS intake: address mismatch " + section)
            require((row.get("source_line_start"), row.get("source_line_end")) == spans[section],
                    "EDS intake: source lines mismatch " + section)
            if "DataType" in fields:
                require((row.get("type_name"), row.get("width_bytes")) == eds_types.get(fields["DataType"]),
                        "EDS intake: datatype mismatch " + section)
    for key, section in (("file_info", "FileInfo"), ("device_info", "DeviceInfo")):
        require(intake.get(key) == dict(eds[section]), "EDS intake: metadata mismatch " + key)
    require(intake.get("object_lists") == {key: dict(eds[key]) for key in
            ("MandatoryObjects", "ManufacturerObjects", "OptionalObjects")},
            "EDS intake: object list mismatch")
    scalar_fields = [dict(eds[name]) for name in expected_scalars]
    require(intake.get("counts") == {
        "object_indexes": len(expected_headers),
        "record_headers": sum("DataType" not in eds[name] for name in expected_headers),
        "scalar_entries": len(expected_scalars),
        "scalar_type_counts": dict(Counter(eds_types[row["DataType"]][0] for row in scalar_fields)),
        "scalar_access_counts": dict(Counter(row["AccessType"] for row in scalar_fields)),
        "scalar_pdo_mapping_counts": dict(Counter(row["PDOMapping"] for row in scalar_fields)),
        "scalars_without_default": sum("DefaultValue" not in row for row in scalar_fields)},
        "EDS intake: summary counts mismatch")

    baseline = root / "docs/baseline"
    snapshot = read_json(baseline / "SNAPSHOT.json")
    require(bool(snapshot.get("source_repository", {}).get("head")),
            "Baseline lacks source revision")
    check_records(baseline, snapshot.get("files", []), "baseline")
    expected_snapshot = {record["path"] for record in snapshot.get("files", [])}
    actual_snapshot = {path.relative_to(baseline).as_posix()
                       for path in (baseline / "MotorControl-RS").rglob("*") if path.is_file()}
    require(actual_snapshot == expected_snapshot, "Baseline has unexpected or unlisted files")
    require((baseline / "MotorControl-RS/LICENSE").is_file(), "Copied source lacks license")
    if check_live_baseline:
        source_root = Path(snapshot.get("source_repository", {}).get("local_path", ""))
        for record in snapshot.get("files", []):
            live = source_root / record["source"]
            if not live.is_file():
                errors.append("Live baseline file missing: " + str(live))
                continue
            require(hashlib.sha256(live.read_bytes()).hexdigest() == record["sha256"],
                    "Live source differs from snapshot: " + str(live))
            counts["live_baseline_files"] += 1

    evidence = root / "docs/audit/evidence/motorcontrol_rs_quick"
    evidence_manifest = read_json(evidence / "MANIFEST.json")
    check_records(evidence, evidence_manifest.get("files", []), "RS audit evidence")

    prompts = root / "docs/prompts"
    # V2 preserves all original dependency and source contracts, including the
    # last verdict of each prompt superseded by the CL86-C work packages.
    archive = prompts / "archive/v2"
    sequence = read_json(archive / "history.json")
    entries = sequence.get("prompts", [])
    require(sequence.get("version") == 2, "Expected version 2 history")
    ids = [entry.get("id") for entry in entries]
    require(bool(ids) and ids == list(range(1, len(ids) + 1)),
            "Prompt IDs must be consecutive integers starting at 1")
    names = [entry.get("file", "") for entry in entries]
    require(len(names) == len(set(names)), "Duplicate prompt filename in sequence")
    require(all(isinstance(entry.get("archived", False), bool) for entry in entries),
            "history.json archived flags must be true or false")
    require(all(entry.get("archived") is True for entry in entries),
            "All version 2 entries must be archived")
    counts["stages"] = counts["archived_stages"] = len(entries)
    superseded = {entry["id"]: entry["superseded"] for entry in entries if "superseded" in entry}
    counts["superseded_stages"] = len(superseded)
    require(len(entries) == 78 and Counter(superseded.values()) == {"Partial": 17, "Pending": 4},
            "Preserve 57 completed, 17 partial and 4 pending v2 verdicts")
    require(not (archive / "SEQUENCE.json").exists() and
            not any(re.match(r"^\d+_", path.name) for path in archive.glob("*.md")),
            "Keep runnable assignments out of the v2 archive")
    source_stages = set()

    def table(path, label, expected, columns):
        require(path.is_file(), label + ": missing prompt table " + str(path))
        content = path.read_text(encoding="utf-8") if path.is_file() else ""
        rows = re.findall(r"^\| (P?\d+) \|(.*)$", content, flags=re.MULTILINE)
        require([n for n, _ in rows] == list(map(str, expected)),
                label + ": prompt rows do not match sequence")
        result = {}
        for n, row in rows:
            cells = [cell.strip() for cell in row.split("|")]
            if len(cells) != columns or cells[-1]:
                errors.append(label + ": malformed prompt row " + n)
                continue
            result[n] = cells[:-1]
        return result

    driver = prompts / "driver"
    # AgentCore discovers numbered Markdown even without a manifest. A dated
    # audit in the parent used to look like a second runnable prompt set.
    require(not (prompts / "SEQUENCE.json").exists() and not any(
        re.search(r"(?:^|[ ._-])(?:[A-Za-z]\d+|\d+[A-Za-z]?)(?=[ ._-])", p.name)
        for p in prompts.glob("*.md")), "Only the driver folder should expose the base queue")
    retired = prompts / "software_completion"
    require(not (retired / "SEQUENCE.json").exists() and not any(retired.glob("*.md")),
            "Keep host and qualification steps together in the driver folder")
    active = read_json(driver / "SEQUENCE.json")
    problems = manifest_errors(active)
    errors.extend(problems)
    steps = [] if problems else active["prompts"]
    stages = [item for item in steps if item["phase"] == "host"]
    packages = [] if problems else active["cases"]
    counts["software_stages"] = len(HOST_STEPS)
    counts["active_host_stages"] = len(stages)
    counts["retired_host_stages"] = len(RETIRED_HOST)
    counts["driver_packages"] = len(packages)
    if not problems:
        errors.extend(host_errors(driver, stages))
    for page in ("README.md", "PROGRESS.md"):
        path = prompts / page
        content = path.read_text(encoding="utf-8") if path.is_file() else ""
        require("](archive/v2/README.md)" in content and "](driver/README.md)" in content,
                page + ": link the archive and driver index")
        require(not re.search(r"^\| \d+ \|", content, re.MULTILINE),
                page + ": historical prompt in working index")
    index = table(driver / "README.md", "driver", DRIVER_STEPS.values(), 4)
    progress = table(driver / "PROGRESS.md", "progress", [*HOST_STEPS, *DRIVER_STEPS, "P7"], 4)
    # P7 is closed. Its ledger allocation and supporting captures live in the report.
    _, state, evidence = progress.get("P7", ("", "", ""))
    require(state == "COMPLETE", "P7: preserve the completed inventory")
    errors.extend(completion_errors(driver, "P7", evidence))
    inventory = root / "docs/reports/P7.md"
    coverage = inventory.read_text(encoding="utf-8") if inventory.is_file() else ""
    optional = active.get("optional", []) if isinstance(active, dict) else []
    table(prompts / "optional/README.md", "optional", optional, 3)
    require(optional == [47, 48, 54, 66, 67, 70, 71, 74, 76, 78],
            "Keep the consumer and platform assignments in the optional index")
    driver_docs = {"README.md", "PROGRESS.md"}
    require({path.name for path in driver.glob("*.md")} ==
            driver_docs | {item["file"] for item in steps + packages if isinstance(item.get("file"), str)},
            "Driver Markdown must match SEQUENCE.json plus README.md and PROGRESS.md")
    owned = set()
    # The seven historical verdicts cannot mark the entire campaign complete.
    driver_states = {"30_hil.md": "Pending"}
    campaign = driver / "30_hil.md"
    brief = campaign.read_text(encoding="utf-8") if campaign.is_file() else ""
    if not problems:
        require(brief.startswith("# 30 ") and brief.splitlines()[0][2:] == steps[-2].get("title")
                and all("](" + name + ")" in brief for name in
                        ("README.md", "PROGRESS.md", "19_candidate.md", "29_campaign_host.md"))
                and re.findall(r"^## (Evidence|Work|Exit)$", brief, re.M) == ["Evidence", "Work", "Exit"],
                "30: missing campaign title, inputs or exit")
    hosts = {item["id"]: item.get("file") for item in stages}
    owner_docs = {}
    for key in ("27", "28"):
        filename = hosts.get(key)
        if isinstance(filename, str) and re.fullmatch(key + r"_[a-z0-9_]+\.md", filename):
            path = driver / filename
            if path.is_file():
                owner_docs[key] = path.read_text(encoding="utf-8")
    for item in packages:
        step, key = item["id"], item["legacy_id"]
        name = item.get("file", "")
        sources = item.get("v2", [])
        if (not isinstance(sources, list) or not sources or not all(type(n) is int for n in sources)
                or sources != sorted(set(sources))):
            errors.append(key + ": missing or repeated v2 source")
            continue
        owned.update(sources)
        if not isinstance(name, str) or not re.fullmatch(step + r"_[a-z0-9_]+\.md", name):
            errors.append(key + ": invalid driver filename")
            continue
        work, origin, fixture = index.get(key, ("", "", ""))
        assignment, state, evidence = progress.get(step, ("", "", ""))
        errors.extend(driver_queue_errors(driver, item, state, evidence))
        driver_states[name] = state
        require("](" + name + ")" in work and
                re.fullmatch(r"\[" + key + r" [^]]+\]\(" + re.escape(name) + r"\)", assignment),
                key + ": driver index and progress must link the assigned file")
        require(origin == ", ".join(map(str, sources)), key + ": v2 source mapping differs")
        require(state in {"Pending", "In progress", "Partial", "Blocked", "COMPLETE"} and fixture and evidence,
                key + ": missing status, fixture or evidence")
        if state == "COMPLETE":
            errors.extend(completion_errors(driver, key, evidence))
        path = driver / name
        body = path.read_text(encoding="utf-8") if path.is_file() else ""
        owner = hosts[item["host"]]
        require("](" + name + ")" in brief and "](30_hil.md)" in body
                and f"]({owner})" in body and "](29_campaign_host.md)" in body
                and f"]({name})" in owner_docs.get(item["host"], "")
                and all("`" + trial["id"] + "`" in body for trial in item["trials"]),
                key + ": missing campaign, host or trial link")
        require(body.startswith("# " + step + " " + key + " ") and body.splitlines()[0][2:] == item.get("title")
                and "](../COMMON.md)" in body and
                "](../archive/v2/README.md)" in body, key + ": missing driver title or contract")
        require("](README.md#running-one-package)" in body and "](PROGRESS.md)" in body,
                key + ": missing session instructions or progress link")
        for heading in ("Evidence", "Work", "Exit"):
            require("## " + heading in body.splitlines(), key + ": missing " + heading)
    if (driver / "PROGRESS.md").is_file():
        errors.extend(runner_progress_errors((driver / "PROGRESS.md").read_text(encoding="utf-8"), driver_states))
    require(owned | set(optional) == set(superseded), "Every superseded prompt needs a destination")
    require(set(optional) - owned == {67, 76, 78}, "Keep platform-only work outside the driver")
    history = table(archive / "README.md", "archive", ids, 6)
    original = ("https://github.com/janhavelka/MotorControl-CAN/blob/"
                "dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/v2/")
    for entry in entries:
        name = entry.get("file", "")
        number = entry.get("id")
        require(bool(re.fullmatch(r"[1-9]\d*_[a-z0-9_]+\.md", name))
                and name.split("_", 1)[0] == str(number),
                "Invalid natural-number prompt filename: " + name)
        dependencies = entry.get("depends_on", [])
        expected_dependencies = ", ".join(str(value) for value in dependencies) or "None"
        work, prerequisites, state, _, reports = history.get(str(number), ("",) * 5)
        require(work == "[{}]({}{})".format(entry.get("title"), original, name),
                name + ": missing original source link")
        require(prerequisites == expected_dependencies,
                name + ": index prerequisites differ from sequence")
        require(len(dependencies) == len(set(dependencies))
                and all(isinstance(value, int) and value in ids and value < number
                        for value in dependencies),
                name + ": dependencies must be distinct earlier prompts")
        origins = entry.get("source_stages", [])
        require(bool(origins) and all(value in {"{:02d}".format(n) for n in range(20)}
                                      for value in origins),
                name + ": missing or invalid original-stage ownership")
        source_stages.update(origins)
        if number in superseded:
            require(state == "Superseded (" + superseded[number] + ")",
                    name + ": preserve superseded verdict")
        else:
            require(state == "Complete" or state.startswith("Complete "),
                    name + ": preserve the Complete verdict")
            report = root / "docs/reports" / f"prompt_{number}.md"
            linked = evidence_links(archive / "README.md", reports, report.parent)
            require(any(path == report for path, _ in linked), name + ": missing completion report")
    require(source_stages == {"{:02d}".format(n) for n in range(20)},
            "The split must retain ownership of all original stages 00–19")

    # The harness acquires missing firmware evidence for these settings stages.
    # Requiring them first would deadlock evidence acquisition even in an acyclic graph.
    dependencies_by_id = {entry.get("id"): entry.get("depends_on", []) for entry in entries}

    def ancestors(prompt_id):
        found = set()
        pending = list(dependencies_by_id.get(prompt_id, []))
        while pending:
            dependency = pending.pop()
            if dependency in found:
                continue
            found.add(dependency)
            pending.extend(dependencies_by_id.get(dependency, []))
        return found

    require(not ancestors(29).intersection({18, 20, 21, 22}),
            "Evidence harness 29 must not depend on firmware-gated remapping/settings 18/20-22")
    # A scoped software candidate must stay reachable while Q17 keeps remapping
    # Partial. The same graph repair must not drop the CLI routes campaigns run on.
    for prompt_id in dependencies_by_id:
        require(18 not in ancestors(prompt_id),
                "Prompt {} must not descend from firmware-gated remapping 18".format(prompt_id))
    for prompt_id in (44, 45, 47, 48):
        require({41, 42} <= ancestors(prompt_id),
                "Prompt {} must keep CLI routes 41 and 42 as ancestors".format(prompt_id))
    matrix = (root / "docs/requirements_matrix.md").read_text(encoding="utf-8")
    requirement_ids = set(re.findall(r"\| (R\d\d) \|", matrix))
    counts["requirements"] = len(requirement_ids)
    require(requirement_ids == {"R{:02d}".format(n) for n in range(1, 36)},
            "Expected R01 through R35 with stage/evidence mapping")
    multidrive = (prompts / "MULTIDRIVE.md").read_text(encoding="utf-8")
    drive_stages = re.findall(r"^\| (\d+) \|", multidrive, flags=re.MULTILINE)
    counts["multidrive_stage_gates"] = len(drive_stages)
    require(drive_stages == [str(n) for n in ids],
            "Expected a multi-drive acceptance gate for each numbered prompt")
    require("[MULTIDRIVE.md](MULTIDRIVE.md)" in (prompts / "COMMON.md").read_text(encoding="utf-8"),
            "Common stage contract must incorporate multi-drive requirements")
    require((prompts / "ADD_DRIVE.md").is_file(), "Missing new-drive playbook")
    common = (prompts / "COMMON.md").read_text(encoding="utf-8")
    require("commit and sync" in evidence_prose(common),
            "COMMON: missing direct-session commit/sync closure")
    for name in ("CONVENTIONS.md", "DOCUMENTATION.md", "MAINTAINABILITY.md",
                 "DELEGATION.md", "MULTIDRIVE.md"):
        require((prompts / name).is_file(), "Missing shared contract " + name)
        require("(" + name + ")" in common, "COMMON must incorporate " + name)
        counts["shared_contracts"] += int((prompts / name).is_file())

    # Copied source docs intentionally retain original links to a partial snapshot.
    # Manufacturer HTML/PDF and full extracts are immutable third-party artifacts.
    excluded = baseline / "MotorControl-RS"
    existing_links = set()
    for path in maintained_markdown(root):
        if excluded in path.parents or path.resolve() in original_reference_paths or ".git" in path.parts:
            continue
        try:
            content = path.read_text(encoding="utf-8")
        except UnicodeError as exc:
            errors.append(str(path) + ": " + str(exc))
            continue
        counts["markdown_files"] += 1
        document = str(path.relative_to(root))
        problems, links = markdown_details(content)
        errors.extend(document + ": " + problem for problem in problems)
        for target in links:
            counts["local_links"] += 1
            linked = path.parent / target
            # Keep exact spelling (including case and ..) and scope the cache to this scan.
            if str(linked) in existing_links:
                continue
            if linked.exists():
                existing_links.add(str(linked))
            else:
                # A link to a local-only reference file (or its folder) stays valid in a
                # checkout without the file; every other missing target is an error.
                linked = linked.resolve()
                require(linked in local_only_paths
                        or any(linked in held.parents for held in local_only_paths),
                        "{}: missing link {}".format(document, target))

    # The reviewed intake has its own source and semantic cross-reference checks.
    # Load by path so this checker also works when imported by its regression tests.
    ledger_module = root / "scripts/check_lichuan_ledger.py"
    spec = importlib.util.spec_from_file_location("lichuan_ledger_checker", ledger_module)
    checker = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(checker)
    try:
        ledger = checker.load_json(root / "docs/reference/lichuan_objects.json")
        ledger_errors = checker.validate_ledger(ledger, root)
        errors.extend("Lichuan ledger: " + message for message in ledger_errors)
        if not ledger_errors:
            errors.extend(allocation_errors(coverage, ledger))
        if isinstance(ledger, dict):
            objects = ledger.get("objects")
            if isinstance(objects, list):
                counts["ledger_objects"] = len(objects)
                counts["ledger_entries"] = sum(len(obj["entries"]) for obj in objects
                                               if isinstance(obj, dict) and
                                               isinstance(obj.get("entries"), list))
            for field, key in (("manual_only", "ledger_manual_items"),
                               ("conflicts", "ledger_conflicts")):
                rows = ledger.get(field)
                if isinstance(rows, list):
                    counts[key] = len(rows)
    except (OSError, ValueError, configparser.Error) as exc:
        errors.append("Lichuan ledger: " + str(exc))

    result = {"scope": "Planning package integrity only; no CAN library/HIL validation",
              "passed": not errors, "counts": counts, "errors": errors}
    return result, packages, progress


if __name__ == "__main__":
    sys.exit(main())
