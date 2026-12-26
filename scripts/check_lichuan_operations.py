#!/usr/bin/env python3
"""Reconcile public operations with the single reviewed object ledger.

This is a source/registration consistency check, not a test runner or a device
qualification. CTest executes the cited behavioral tests. The small C++ scanner
understands this repository's free-function declarations; it is not a C++ parser.
It ignores comments/strings when checking calls and follows real function bodies
for indirectly exercised helpers. A descriptor never counts as a typed operation.
"""

import argparse
import ast
from collections import Counter, defaultdict
from contextlib import redirect_stderr
from functools import lru_cache
import io
import json
from pathlib import Path
import re
import sys
import types

from check_lichuan_ledger import ROOT, generation_disposition, validate_ledger


MAP_PATH = "docs/reference/lichuan_operations.json"
LEDGER_PATH = "docs/reference/lichuan_objects.json"
CALL = re.compile(r"\b([A-Za-z_]\w*)\s*\(")
FUNCTION = re.compile(
    r"^[ \t]*(?:(?:inline|constexpr|static|explicit)\s+)*"
    r"(?:[\w:<>]+[ \t*&]+)+(?P<name>[A-Za-z_]\w*)\s*"
    r"\((?P<args>[^;{}]*?)\)\s*(?:const\s*)?(?:noexcept\s*)?(?P<end>[;{])", re.M)
CLI_FUNCTION = re.compile(FUNCTION.pattern.replace(
    "(?P<name>", r"(?P<owner>(?:[A-Za-z_]\w*::)*)(?P<name>"), re.M)
NON_CALLS = {"if", "while", "for", "switch", "sizeof", "alignof", "static_cast",
             "reinterpret_cast", "const_cast", "dynamic_cast", "decltype"}


def strip_comments(text):
    """Preserve quoted text while removing comments, including disabled claims."""
    pattern = r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|//[^\n]*|/\*[\s\S]*?\*/'
    return re.sub(pattern, lambda m: " " if m[0].startswith(("//", "/*")) else m[0], text)


def code_only(text):
    text = strip_comments(text)
    code = re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', '""', text)
    # A test invocation behind a literal false guard is not exercised. Limit
    # this rule to a single statement or a flat block, leaving any else intact.
    code = re.sub(r"\bif\s*(?:constexpr\s*)?\(\s*(?:false|0)\s*\)\s*(?:\{[^{}]*\}|[^;{}]+;)",
                  " ", code)
    if not re.search(r"^[ \t]*#[ \t]*(?:if|elif)\b[ \t]*(?:[01]|\([ \t]*[01][ \t]*\))[ \t]*$", code, re.M):
        return code
    # Ignore literally disabled branches, including nested directives. Keep
    # both possibilities for conditions that depend on the build environment.
    lines, branches = [], []
    active = True
    for line in code.splitlines(keepends=True):
        directive = re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line)
        if not directive:
            if active:
                lines.append(line)
            continue
        kind, condition = directive[1], directive[2].strip()
        if condition.startswith("(") and condition.endswith(")"):
            condition = condition[1:-1].strip()
        if kind in ("if", "ifdef", "ifndef"):
            branches.append((active, condition == "1"))
            active = active and condition != "0"
        elif branches and kind == "endif":
            active, _ = branches.pop()
        elif branches:
            parent, taken = branches[-1]
            active = parent and not taken and condition != "0"
            branches[-1] = parent, taken or condition == "1"
    return "".join(lines)


def free_function_code(text):
    """Mask balanced class/struct bodies without depending on indentation."""
    code = code_only(text)
    masked = list(code)
    for match in re.finditer(r"\b(?:class|struct)\s+\w+[^;{}]*\{", code):
        depth, cursor = 1, match.end()
        while cursor < len(code) and depth:
            depth += (code[cursor] == "{") - (code[cursor] == "}")
            cursor += 1
        if depth == 0:
            masked[match.start():cursor] = ["\n" if char == "\n" else " "
                                          for char in code[match.start():cursor]]
    return "".join(masked)


@lru_cache(maxsize=128)
def public_functions(text):
    """Map ordinary namespace free-function names to overload counts."""
    return Counter(m["name"] for m in FUNCTION.finditer(free_function_code(text))
                   if m["name"] not in NON_CALLS and not m[0].lstrip().startswith("return "))


@lru_cache(maxsize=128)
def bodies(text, qualified=False):
    code = code_only(text)
    found = []
    for match in (CLI_FUNCTION if qualified else FUNCTION).finditer(code):
        if match["end"] != "{" or match["name"] in NON_CALLS:
            continue
        start, depth, cursor = match.end(), 1, match.end()
        while cursor < len(code) and depth:
            depth += (code[cursor] == "{") - (code[cursor] == "}")
            cursor += 1
        if depth == 0:
            owner = match["owner"] if qualified else ""
            found.append((owner + match["name"], code[start:cursor - 1]))
    return found


@lru_cache(maxsize=128)
def _source_call_graph(text):
    """Analyze exact file contents so a changed declaration or call always gets rescanned."""
    graph = defaultdict(set)
    assertions = set()
    for name, body in bodies(text):
        graph[name].update(set(CALL.findall(body)) - NON_CALLS)
        # Existing action tests deliberately invoke each named scenario
        # through this simple diagnostic macro. Only its real invocations
        # in a reachable function count, not the macro definition.
        graph[name].update(re.findall(r"\bRUN\(\s*(\w+)\s*\)", body))
        if re.search(r"\b(?:CHECK|assert|REQUIRE|EXPECT_[A-Z_]+)\s*\(", body):
            assertions.add(name)
        elif re.search(r"\breturn\s+[1-9][0-9]*\s*;", body) and "if" in body:
            assertions.add(name)  # Installed consumer exits nonzero on failure.
        elif re.search(r"\breturn\b[\s\S]*?\?\s*0\s*:\s*1\s*;", body):
            assertions.add(name)
    # Constant-expression tests execute at compile time. Follow the actual
    # initialized value into a static assertion instead of accepting a
    # commented function name or an unused namespace-scope expression.
    code = code_only(text)
    for variable, expression in re.findall(r"\bconstexpr\s+[^;=]+?\b(\w+)\s*=\s*([^;]+);", code):
        if re.search(r"\bstatic_assert\s*\([^;]*\b" + re.escape(variable) + r"\b", code):
            graph["main"].update(CALL.findall(expression))
    return graph, assertions


def call_graph(texts):
    graph = defaultdict(set)
    assertions = set()
    for text in texts:
        source_graph, source_assertions = _source_call_graph(text)
        for name, calls in source_graph.items():
            graph[name].update(calls)
        assertions.update(source_assertions)
    return graph, assertions


def reachable(graph, starts):
    seen, pending = set(), list(starts)
    while pending:
        name = pending.pop()
        if name not in seen:
            seen.add(name)
            pending.extend(set(graph.get(name, ())) - seen)
    return seen


def command_inventory(text):
    """Read the existing initializer, retaining its actual gate field."""
    start = text.index("const ConsoleCommand commands[] = {")
    end = text.index("bool equal(", start)
    # Braces in grammar/prose literals are data. Find actual initializer rows by
    # depth outside quoted strings; the outer array initializer is depth one.
    rows, depth, row_start, quoted, escaped = [], 0, None, False, False
    source = strip_comments(text[start:end])
    for cursor, char in enumerate(source):
        if char == '"' and not escaped:
            quoted = not quoted
        if not quoted:
            if char == "{":
                depth += 1
                if depth == 2:
                    row_start = cursor + 1
            elif char == "}":
                if depth == 2 and row_start is not None:
                    rows.append(source[row_start:cursor])
                    row_start = None
                depth -= 1
        escaped = char == "\\" and not escaped
    result = {}
    # All command fields are string literals/enums/nullptr; concatenate adjacent
    # literals before splitting comma fields so commas inside prose stay quoted.
    for row in rows:
        fields, field, quoted, escaped = [], "", False, False
        for char in row:
            if char == '"' and not escaped:
                quoted = not quoted
            if char == "," and not quoted:
                fields.append(field)
                field = ""
            else:
                field += char
            escaped = char == "\\" and not escaped
        fields.append(field)
        if len(fields) != 9:
            continue
        words = re.findall(r'"((?:\\.|[^"\\])*)"', fields[0])
        if words:
            result["".join(words)] = {"working": fields[7].strip() == "nullptr",
                                      "api": "".join(re.findall(r'"((?:\\.|[^"\\])*)"', fields[2])),
                                      "grammar": fields[1]}
    return result


def cli_reaches_entry(texts, dispatch, entry):
    """Follow one named application bridge, restricted to its declared files.

    Qualified definitions are needed only here. Native test reachability keeps
    its existing namespace-free convention; this is not a C++ type resolver.
    """
    functions = defaultdict(list)
    for text in texts:
        for name, body in bodies(text, qualified=True):
            functions[name].append(body)
    if dispatch not in functions:
        return False
    pending, seen = [dispatch], set()
    while pending:
        name = pending.pop()
        if name in seen:
            continue
        seen.add(name)
        calls = {call for body in functions[name] for call in CALL.findall(body)} - NON_CALLS
        # Inspect outgoing calls: a getter bridge sharing its native name does
        # not count merely because it is the selected dispatch function.
        if entry in calls:
            return True
        pending.extend(candidate for candidate in functions
                       if candidate.rsplit("::", 1)[-1] in calls and candidate not in seen)
    return False


def binding_family(binding):
    return binding.get("family") if isinstance(binding, dict) else binding


# Independent review of the public calls required by each registered test.
# The ledger validator already checks which objects belong to each read or
# setting group. Keep device facts and implementation verdicts in that ledger.
DRIVER_READ = ("DriverSettings", {"driver_settings": "prepareDriverRead getDriver"})
READ_PREPARATIONS = ("prepareIdentity", "prepareState", "prepareConfig")
POSITION_MODES = {"move_absolute": "prepareMoveAbsolute", "move_relative": "prepareMoveRelative"}
CONSOLE_VARIANTS = {"Reads": ("read", READ_PREPARATIONS), "Position": ("move", POSITION_MODES.values())}
STOP = ("Actions", {"stop_action": "prepareStop"})
RESET = ("Actions", {"alarm_clear": "prepareClearAlarm"})
HOME = ("Homing", {"homing": "prepareHome"})
REVIEWED_BINDINGS = {
    "read": {
        "19": ("Reads", {"reads": " ".join(READ_PREPARATIONS) + " getIdentity getStateBlock getConfig"}),
        "20": DRIVER_READ,
        "21": ("IoSettings", {"io_settings": "DriverSettings.prepareDriverRead getIo"}),
        "22": ("Tuning", {"tuning": "prepareControlRead prepareTuningRead getControl getTuning"}),
        "31": DRIVER_READ, "32": DRIVER_READ, "33": DRIVER_READ, "35": DRIVER_READ, "36": DRIVER_READ, "39": DRIVER_READ,
        "38": ("Communication", {"communication": "prepareCommunicationRead getCommunication"}),
    },
    "setting": {
        "20": ("Settings", {"settings_owner":
                            "prepareDriverSettings prepareSoftLimitSettings prepareSubdivisionSettings getDriver"}),
        "21": ("Settings", {"settings_write": "prepareIoSettings getIo"}),
        "22": ("Tuning", {"tuning": "prepareControlSettings getControl"}),
        "38": ("Communication", {"heartbeat_communication": "prepareCommunication getCommunication"}),
    },
    "manual": {
        "mode_selection": ("Actions", {"mode_select": "prepareModeSelect"}),
        "enable_transition": ("Actions", {"enable_action": "prepareEnable"}),
        "position_parameters": ("Position", {"position_parameters": "preparePositionParameters", **POSITION_MODES}),
        "position_trigger": ("Position", {"move_absolute": "nextMove advanceMove"}),
        "position_update_policy": ("Position", POSITION_MODES),
        "position_coordinate_mode": ("Position", POSITION_MODES),
        "position_transition_examples": ("Position", {"move_absolute": "prepareMoveAbsolute nextMove advanceMove"}),
        "normal_stop": STOP, "emergency_stop": STOP,
        "velocity_parameters": ("Velocity", {"velocity": "prepareVelocity"}),
        "velocity_start_order": ("Velocity", {"velocity": "prepareVelocity nextVelocity advanceVelocity"}),
        "homing_parameters": HOME,
        "homing_negative_limit_17": HOME, "homing_positive_limit_18": HOME,
        "homing_positive_origin_24": HOME, "homing_negative_origin_29": HOME,
        "homing_trigger_and_interrupt": ("Homing", {"homing": "beginHomeTrigger noteHomeWithdrawal advanceHomeStop"}),
        "homing_status": ("Homing", {"homing": "advanceHome getHomeReference"}),
        "clear_current_position": ("Actions", {"counter_clear": "prepareSetDevicePosition"}),
        "save_parameters": ("Persistence", {"persistence": "prepareSave verifyPersistence"}),
        "restore_factory_parameters": ("Persistence", {"persistence": "prepareFactoryRestore verifyPersistence"}),
        "fault_reset_controlword": RESET, "fault_reset_vendor_object": RESET,
    },
}

# Require the asserted scenario and its public selector for shared preparations.
SCENARIOS = {
    ("read", "19"): ("allRowsAndRealOwner", []),
    ("read", "20"): ("realOwnerGroups", ["DriverGroup::DRIVER", "DriverGroup::SOFT_LIMITS",
                                         "DriverGroup::MOTION_PARAMETERS"]),
    ("read", "21"): ("realOwnerGroups", []),
    ("read", "22"): ("literalReadsAndOwnedEvidence", []),
    ("read", "31"): ("haltOptionRead", ["DriverGroup::HALT_OPTION"]),
    ("read", "32"): ("actionWordReads", ["DriverGroup::ALARM_RESET", "DriverGroup::POSITION_CLEAR"]),
    ("read", "33"): ("positionTargetRead", ["DriverGroup::POSITION_TARGET"]),
    ("read", "35"): ("velocityTargetRead", ["DriverGroup::VELOCITY_TARGET"]),
    ("read", "36"): ("homingRead", ["DriverGroup::HOMING"]),
    ("read", "38"): ("allRowsThroughOwner", []),
    ("read", "39"): ("persistenceRead", ["DriverGroup::PERSISTENCE"]),
    ("setting", "21"): ("successfulTransactions", []),
    ("setting", "22"): ("loopCandidatesAndRealWrite", []),
    ("setting", "38"): ("exactWriteAndExplicitConfirmation", []),
    ("manual", "mode_selection"): ("settlesOnModeReport", []),
    ("manual", "velocity_parameters"): ("enableWindowThenRunning", []),
    ("manual", "velocity_start_order"): ("enableWindowThenRunning", []),
    ("manual", "homing_parameters"): ("methodsAndReference", []),
    ("manual", "homing_status"): ("methodsAndReference", []),
    ("manual", "save_parameters"): ("commandsAndKnowledge", []),
    ("manual", "restore_factory_parameters"): ("commandsAndKnowledge", []),
    ("manual", "normal_stop"): ("exactCommandsAndObservedReport", ["StopKind::HALT"]),
    ("manual", "emergency_stop"): ("exactCommandsAndObservedReport", ["StopKind::QUICK_STOP"]),
    ("manual", "fault_reset_controlword"): ("defaultIsControlword", ["AlarmClearMethod::CONTROLWORD_BIT7"]),
    ("manual", "fault_reset_vendor_object"): ("defaultIsControlword", ["AlarmClearMethod::OBJECT_2301"]),
    ("manual", "homing_negative_limit_17"): ("methodsAndReference", ["HomingMethod::NEGATIVE_LIMIT"]),
    ("manual", "homing_positive_limit_18"): ("methodsAndReference", ["HomingMethod::POSITIVE_LIMIT"]),
    ("manual", "homing_positive_origin_24"): ("methodsAndReference", ["HomingMethod::POSITIVE_ORIGIN"]),
    ("manual", "homing_negative_origin_29"): ("methodsAndReference", ["HomingMethod::NEGATIVE_ORIGIN"]),
}


def scenario_selectors(text, scenario):
    source = "\n".join(body for name, body in bodies(text) if name == scenario)
    if scenario == "realOwnerGroups" and "groups[g]" in source:
        # This test iterates the namespace-scope groups array.
        source += " ".join(re.findall(r"\bDriverGroup\s+groups\[\]\s*=\s*\{([^}]*)\}", code_only(text)))
    return set(re.findall(r"\b\w+::[A-Z][A-Z_0-9]*\b", source))


def matches_binding(binding, role, family, entries, selectors):
    if not isinstance(binding, dict) or binding.get("family") != family or binding.get("role") != role:
        return False
    for field, expected in (("entries", entries), ("selectors", selectors)):
        values = binding.get(field, [])
        if (not isinstance(values, list) or not all(isinstance(value, str) for value in values)
                or Counter(values) != Counter(expected)):
            return False
    return True


def reviewed_binding_errors(bindings, ledger, tests):
    """Check exact claim identities independently of family-wide reachability."""
    errors = []
    workflows = {}
    for facet, claims in REVIEWED_BINDINGS.items():
        group = bindings[facet]
        if facet != "manual" and set(group) != set(claims):
            errors.append(f"{facet}: binding inventory differs from reviewed groups")
        for key, (family, cases) in claims.items():
            label = f"{facet}[{key}]"
            scenario, selectors = SCENARIOS.get((facet, key), (None, []))
            expected = set()
            for case, calls in cases.items():
                live, asserted, text = tests.get((family, case), (set(), set(), ""))
                for name in calls.split():
                    expected.add(name if "." in name else family + "." + name)
                    if name.split(".")[-1] not in live:
                        errors.append(f"{label}: {case} missing call to {name}")
                if scenario:
                    graph, _ = _source_call_graph(text)
                    exercised = reachable(graph, {scenario})
                    if (scenario not in asserted or
                            not scenario_selectors(text, scenario).issuperset(selectors) or
                            any(name.split(".")[-1] not in exercised for name in calls.split())):
                        errors.append(f"{label}: missing asserted scenario, call or selector in {case}.{scenario}")
            role = "workflow" if facet == "manual" else facet
            if not matches_binding(group.get(key), role, family, expected, selectors):
                errors.append(f"{label}: expected {sorted(expected)} and selectors {selectors}")
            if facet == "manual":
                workflows[key] = expected

    # Each setting in group 20 has its own preparation and readback case.
    # A refusal test or another successful setting cannot stand in for it.
    _, asserted, text = tests.get(("Settings", "settings_owner"), (set(), set(), ""))
    graph, _ = _source_call_graph(text)
    for scenario, prepare in (("positionParametersEndToEnd", "prepareDriverSettings"),
                              ("measuredCountWidthSoftLimits", "prepareSoftLimitSettings"),
                              ("subdivisionEndToEnd", "prepareSubdivisionSettings")):
        if scenario not in asserted or not {prepare, "getDriver"} <= reachable(graph, {scenario}):
            errors.append(f"setting[20]: missing asserted scenario or readback in settings_owner.{scenario}")

    # Generic group tests use synthetic widths. Preserve the two measured
    # dialect replays as independent evidence in the registered reads test.
    _, asserted, text = tests.get(("Reads", "reads"), (set(), set(), ""))
    graph, _ = _source_call_graph(text)
    for scenario, getters in (("identityWidthVariants", {"getIdentity", "checkIdentity"}),
                              ("countWidthVariants", {"getDriver", "getIo"})):
        if scenario not in asserted or not getters <= graph.get(scenario, set()):
            errors.append(f"reads: missing asserted replay or getter in {scenario}")

    # A direct call in a refusal case does not cover quantization or either
    # owner's successful staging, trigger frame and subsequent cycles.
    _, asserted, text = tests.get(("Position", "position_parameters"), (set(), set(), ""))
    graph, _ = _source_call_graph(text)
    arithmetic = "nativeRangesAndQuantization"
    if arithmetic not in asserted or "preparePositionParameters" not in reachable(graph, {arithmetic}):
        errors.append("manual[position_parameters]: missing asserted position arithmetic")
    for case, request in (("move_absolute", "request"), ("move_relative", "relative")):
        _, asserted, text = tests.get(("Position", case), (set(), set(), ""))
        graph, _ = _source_call_graph(text)
        if "golden" not in asserted or not {request, "downloadAt", "frameIs", "cycleAt"} <= graph.get("golden", set()):
            errors.append(f"manual[position_parameters]: missing owner staging checks in {case}.golden")

    # The v2 operation index groups actual manual workflow claims by owner.
    # A group's union is never evidence for a particular EDS entry.
    operations = defaultdict(set)
    for row in ledger["manual_only"]:
        coverage = row.get("operation_coverage")
        if not isinstance(coverage, dict) or not coverage.get("implemented"):
            continue
        key = row["key"]
        if key not in workflows:
            errors.append(key + ": no reviewed workflow test")
            continue
        operations[str(row["owner_prompt"])].update(workflows[key])
    if set(bindings["operation"]) != set(operations):
        errors.append("operation binding owners differ from implemented workflows")
    for owner, expected in operations.items():
        family = binding_family(bindings["operation"].get(owner))
        if (any(name.split(".")[0] != family for name in expected)
                or not matches_binding(bindings["operation"].get(owner), "workflow", family, expected, [])):
            errors.append(f"operation[{owner}]: entries differ from the owner's workflow calls")
    return errors


def binding_errors(binding, role, families, label):
    """Validate API references, without copying any object or firmware facts."""
    if not isinstance(binding, dict) or binding.get("role") != role:
        return [label + ": descriptor/codec is not a typed " + role +
                " implementation; binding requires explicit public entry evidence"]
    errors = []
    refs = binding.get("entries", [])
    if not isinstance(refs, list) or not refs:
        return [label + ": typed " + role + " binding has no public entries"]
    names = []
    for reference in refs:
        owner, separator, name = reference.partition(".") if isinstance(reference, str) else ("", "", "")
        family = families.get(owner)
        if not separator or not family or name not in family["functions"]:
            errors.append(label + ": binding references an absent public entry " + str(reference))
        else:
            names.append(name)
    selected = families.get(binding.get("family"))
    if not selected:
        errors.append(label + ": binding has no public family")
    elif not any(reference.startswith(binding["family"] + ".") for reference in refs
                 if isinstance(reference, str)):
        errors.append(label + ": public entries do not belong to the selected family")
    if role in ("read", "setting") and (not any(n.startswith("prepare") for n in names) or
                                        not any(n.startswith("get") for n in names)):
        errors.append(label + ": descriptor/codec is not a typed " + role + " implementation")
    if role == "workflow" and selected:
        functions = selected["functions"]
        if not all(any(n.startswith(phase) for n in functions) for phase in ("prepare", "next", "advance")):
            errors.append(label + ": descriptor/codec is not a typed workflow implementation")
    return errors


def cmake_source(text):
    """Remove line/bracket comments while preserving quoted command arguments."""
    token = r'"(?:\\.|[^"\\])*"|#\[(?P<equals>=*)\[[\s\S]*?\](?P=equals)\]|#[^\n]*'
    return re.sub(token, lambda match: " " if match[0].startswith("#") else match[0], text)


def registered_tests(root):
    cmake = cmake_source((root / "test/CMakeLists.txt").read_text(encoding="utf-8"))
    # Registration and source consumption must both exist. The actual CTest JSON
    # commands are independently checked by check_repository.py.
    targets = {name: set(re.findall(r"[\w/]+\.cpp", arguments))
               for name, arguments in re.findall(r"^[ \t]*add_executable\((\w+)\s+([^)]*)\)", cmake, re.M)}
    tests = dict(re.findall(r"^[ \t]*add_test\(NAME\s+(\w+)\s+COMMAND\s+(\w+)\s*\)", cmake, re.M))
    return {name: targets.get(target, set()) for name, target in tests.items()}


def coverage_fields(row, field):
    """Keep reconciling other claims after validation reports a malformed facet."""
    value = row.get(field)
    return value if isinstance(value, dict) else {}


def operation_facet_errors(row):
    """Keep conditional software workflow coverage separate from full semantics."""
    errors, key = [], str(row.get("key"))
    coverage = row.get("operation_coverage")
    if coverage is not None:
        fields = {"documented", "implemented", "host_tested", "hardware_qualified"}
        if not isinstance(coverage, dict) or set(coverage) != fields or any(
                type(coverage.get(field)) is not bool for field in fields):
            errors.append(key + ": operation_coverage must contain four boolean evidence fields")
        else:
            if coverage["implemented"] and not coverage["documented"]:
                errors.append(key + ": workflow implementation requires documentation")
            if coverage["host_tested"] and not coverage["implemented"]:
                errors.append(key + ": workflow host testing requires implementation")
            if coverage["hardware_qualified"] and not coverage["host_tested"]:
                errors.append(key + ": workflow hardware qualification requires host testing")
            if coverage["implemented"] and (not isinstance(row.get("operation_scope"), str) or
                                             not row["operation_scope"].strip()):
                errors.append(key + ": conditional workflow requires explicit operation_scope")
            if coverage["implemented"] and not coverage["host_tested"]:
                errors.append(key + ": claimed workflow needs completed behavioral tests")
            if coverage["hardware_qualified"] and not row.get("operation_qualification_evidence"):
                errors.append(key + ": workflow hardware qualification lacks retained device evidence")
            if coverage["hardware_qualified"]:
                errors.append(key + ": workflow hardware qualification is not admitted by the current evidence schema; "
                              "prompts 47/48 must establish retained qualification evidence before promotion")
    if coverage_fields(row, "coverage").get("implemented") and row.get("review", {}).get("gate_ids"):
        errors.append(key + ": unresolved semantic gates cannot be silently promoted by operation coverage")
    return errors


def check(root=ROOT, mapping=None, ledger=None):
    """Return errors and an honest facet inventory; never mutate the repository."""
    root = Path(root)
    mapping = mapping if mapping is not None else json.loads((root / MAP_PATH).read_text(encoding="utf-8"))
    ledger = ledger if ledger is not None else json.loads((root / LEDGER_PATH).read_text(encoding="utf-8"))
    errors = []
    allowed = {"schema_version", "object_ledger", "purpose", "families", "ledger_bindings",
               "python_plans", "python_tests"}
    if set(mapping) - allowed:
        errors.append("operation map contains fields outside API/coverage references")
    if mapping.get("schema_version") != 2 or mapping.get("object_ledger") != LEDGER_PATH:
        errors.append("operation map requires API-evidence schema 2 and the single reviewed object ledger")
    # The ledger verifier retains original EDS accounting and all 53 manual
    # obligations. Removing an unimplemented row cannot improve coverage.
    errors.extend(validate_ledger(ledger, root))
    families = mapping.get("families", [])
    headers = {p.relative_to(root).as_posix() for p in (root / "include/MotorControlCAN").rglob("*.h")}
    expected_headers = {p for p in headers if public_functions((root / p).read_text(encoding="utf-8"))}
    mapped_headers = [f.get("header") for f in families]
    if set(mapped_headers) != expected_headers or len(mapped_headers) != len(set(mapped_headers)):
        errors.append("public header inventory differs: " + str(sorted(expected_headers ^ set(mapped_headers))))
    commands = command_inventory((root / "examples/common/ProbeConsole.cpp").read_text(encoding="utf-8"))
    registered = registered_tests(root)
    family_ids = set()
    test_calls = {}
    for family in families:
        label = str(family.get("id"))
        allowed_family = {"id", "header", "functions", "implementation", "tests", "api_only_reason",
                          "console", "python_scenarios", "console_api_only_reason", "python_api_only_reason"}
        if set(family) - allowed_family:
            errors.append(label + ": operation map cannot duplicate device facts")
        if label in family_ids:
            errors.append(label + ": duplicate family")
        family_ids.add(label)
        header = family.get("header", "")
        if header not in expected_headers:
            errors.append(label + ": unknown public operation header")
            continue
        actual = public_functions((root / header).read_text(encoding="utf-8"))
        if dict(actual) != family.get("functions"):
            errors.append(label + ": public function/overload inventory differs")
        if not family.get("api_only_reason"):
            errors.append(label + ": sequencing/helper API-only rationale missing")
        implementation_texts, test_texts = [], []
        for path in family.get("implementation", []):
            if not path.startswith(("src/", "include/")) or not (root / path).is_file():
                errors.append(label + ": missing production implementation " + path)
            else:
                implementation_texts.append((root / path).read_text(encoding="utf-8"))
        for name, count in actual.items():
            defined = sum(n == name for text in implementation_texts for n, _ in bodies(text))
            if defined < count:
                errors.append(label + ": missing implementation for " + name)
        for test in family.get("tests", []):
            path, name = test.get("path", ""), test.get("ctest")
            if not (root / path).is_file() or path.removeprefix("test/") not in registered.get(name, set()):
                errors.append(label + ": missing registered behavioral test " + path)
                continue
            text = (root / path).read_text(encoding="utf-8")
            graph, assertions = call_graph([text])
            live = reachable(graph, {"main"})
            if not live.intersection(assertions):
                errors.append(label + ": test has no reachable assertions: " + path)
            test_calls[label, name] = live, live.intersection(assertions), text
            test_texts.append(text)
        if not test_texts:
            errors.append(label + ": no behavioral test evidence")
        # Tests may exercise a validator through the preparation that calls it.
        # Only bodies reachable from main count; unused success fixtures do not.
        graph, assertions = call_graph(test_texts + implementation_texts)
        live = reachable(graph, {"main"})
        for name in actual:
            if name not in live:
                errors.append(label + ": public function has no reachable native test call: " + name)
        for route in family.get("console", []):
            command = route.get("command")
            if command not in commands or not commands[command]["working"]:
                errors.append(label + ": CLI route absent or gated: " + str(command))
            entry = route.get("entry")
            if entry not in actual:
                errors.append(label + ": CLI entry is not a typed public function")
            if command in commands and route.get("api") != commands[command]["api"]:
                errors.append(label + ": CLI API expression differs from the selected command")
            paths = route.get("implementation", [])
            bridge = [(root / p).read_text(encoding="utf-8") for p in paths if (root / p).is_file()]
            if (len(bridge) != len(paths) or not paths or
                    not cli_reaches_entry(bridge, route.get("dispatch"), entry)):
                errors.append(label + ": CLI bridge does not call public entry " + str(entry))
            console = route.get("console_dispatch", {})
            console_path = root / console.get("path", "")
            dispatch = route.get("dispatch", "")
            if (not console_path.is_file() or not dispatch or
                    (console.get("function") != dispatch and not cli_reaches_entry(
                        [console_path.read_text(encoding="utf-8")], console.get("function"),
                        dispatch.rsplit("::", 1)[-1]))):
                errors.append(label + ": console dispatch does not call its declared application bridge")
        if not family.get("console") and not family.get("console_api_only_reason"):
            errors.append(label + ": no CLI route or concrete API-only reason")
        # A single working variant cannot cover the remaining read or move paths.
        if label in CONSOLE_VARIANTS:
            command, required = CONSOLE_VARIANTS[label]
            routes = [route.get("entry") for route in family.get("console", [])
                      if route.get("command") == command]
            for entry in required:
                if routes.count(entry) != 1:
                    errors.append(f"{label}: expected one {command} route for {entry}")
        if not family.get("python_scenarios") and not family.get("python_api_only_reason"):
            errors.append(label + ": no Python scenario or concrete API-only reason")
    rows = [e for obj in ledger.get("objects", []) for e in obj.get("entries", [])]
    bindings = mapping.get("ledger_bindings", {})
    groups = {"read", "setting", "operation", "manual"}
    if (not isinstance(bindings, dict) or set(bindings) != groups
            or not all(isinstance(group, dict) for group in bindings.values())):
        return errors + ["expected read, setting, operation and manual binding maps"], {}
    errors.extend(reviewed_binding_errors(bindings, ledger, test_calls))
    family_map = {f["id"]: f for f in families}
    if set(bindings.get("manual", {})) != {r["key"] for r in ledger.get("manual_only", [])}:
        errors.append("manual API/pending inventory differs from the reviewed ledger")
    counts = Counter({facet + "_" + status: 0
                      for facet in ("read", "setting", "operation", "manual_operation")
                      for status in ("implemented", "host_tested", "hardware_qualified")})
    pending, inventory, manual_inventory = [], [], []
    for row in rows:
        key = row["key"]
        errors.extend(operation_facet_errors(row))
        operation = coverage_fields(row, "operation_coverage")
        semantic = coverage_fields(row, "coverage")
        item = {"key": key, "owner_prompt": row["owner_prompt"],
                "descriptor": generation_disposition(row), "facets": {}}
        for facet, owner_field, coverage_field in (("read", "read_owner_prompt", "read_coverage"),
                                                  ("setting", "owner_prompt", "setting_coverage")):
            coverage = coverage_fields(row, coverage_field)
            binding = bindings.get(facet, {}).get(str(row.get(owner_field)))
            family = binding_family(binding)
            item["facets"][facet] = {"implemented": False, **coverage,
                                      "owner_prompt": row.get(owner_field), "family": family}
            if facet == "read" and row.get(owner_field) is not None and not coverage.get("implemented"):
                pending.append({"key": key, "facet": facet, "owner_prompt": row[owner_field],
                                "status": "pending_software",
                                "reason": "Standalone typed read is not implemented; descriptor/action prerequisite is insufficient."})
            if coverage.get("implemented"):
                if family not in family_ids:
                    errors.append(key + ": implemented " + facet + " has no typed public family")
                else:
                    errors.extend(binding_errors(binding, facet, family_map, key))
                counts[facet + "_implemented"] += 1
            if coverage.get("host_tested"):
                counts[facet + "_host_tested"] += 1
            if coverage.get("hardware_qualified"):
                counts[facet + "_hardware_qualified"] += 1
        if (row.get("access_reviewed") in ("RW", "WO") and row.get("role") != "reserved"
                and not item["facets"]["setting"]["implemented"]):
            pending.append({"key": key, "facet": "setting_or_workflow", "owner_prompt": row["owner_prompt"],
                            "status": "blocked" if row.get("review", {}).get("gate_ids") else "pending",
                            "gates": row.get("review", {}).get("gate_ids", []),
                            "reason": row.get("review", {}).get("next_evidence") or
                                      "No general typed setter is claimed; concrete operation-owned writes do not complete it."})
        item["facets"]["semantic"] = semantic
        item["facets"]["operation"] = operation
        if operation.get("implemented"):
            errors.append(key + ": EDS workflow requires its own reviewed binding and test")
            counts["operation_implemented"] += 1
        if operation.get("host_tested"):
            counts["operation_host_tested"] += 1
        if operation.get("hardware_qualified"):
            counts["operation_hardware_qualified"] += 1
        if not semantic.get("implemented") and row.get("role") != "reserved":
            pending.append({"key": key, "facet": "semantic", "owner_prompt": row["owner_prompt"],
                            "status": "blocked" if row.get("review", {}).get("gate_ids") else "pending",
                            "gates": row.get("review", {}).get("gate_ids", []),
                            "reason": row.get("review", {}).get("next_evidence") or row.get("effect")})
        inventory.append(item)
    for row in ledger.get("manual_only", []):
        errors.extend(operation_facet_errors(row))
        operation = coverage_fields(row, "operation_coverage")
        semantic = coverage_fields(row, "coverage")
        binding = bindings.get("manual", {}).get(row["key"])
        family = binding_family(binding)
        if family is not None and family not in family_ids:
            errors.append(row["key"] + ": manual operation family missing")
        if semantic.get("implemented") and family is None:
            errors.append(row["key"] + ": implemented manual obligation has no public family")
        if operation.get("implemented"):
            if family not in family_ids:
                errors.append(row["key"] + ": implemented manual workflow has no public family")
            else:
                errors.extend(binding_errors(binding, "workflow", family_map, row["key"]))
            counts["manual_operation_implemented"] += 1
        elif isinstance(binding, dict) and binding.get("role") == "workflow" and binding.get("entries"):
            errors.append(row["key"] + ": public workflow entry evidence lost its implemented operation facet")
        if operation.get("host_tested"):
            counts["manual_operation_host_tested"] += 1
        if operation.get("hardware_qualified"):
            counts["manual_operation_hardware_qualified"] += 1
        manual_inventory.append({"key": row["key"], "owner_prompt": row["owner_prompt"],
                                 "family": family, "semantic": semantic,
                                 "operation": operation, "operation_scope": row.get("operation_scope")})
        if not semantic.get("implemented"):
            pending.append({"key": row["key"], "facet": "manual", "owner_prompt": row["owner_prompt"],
                            "status": "blocked" if row["review"]["gate_ids"] else "pending",
                            "gates": row["review"]["gate_ids"], "reason": row["review"]["decision"]})
    # Scenario names are derived from Python's actual literal catalogue. The
    # plan tests execute build_scenario and check its commands without serial I/O.
    tree = ast.parse((root / "scripts/bench_scenarios.py").read_text(encoding="utf-8"))
    scenarios = next((ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign)
                      and any(isinstance(t, ast.Name) and t.id == "SCENARIOS" for t in n.targets)), {})
    claimed = {s for f in families for s in f.get("python_scenarios", [])}
    if claimed != set(scenarios):
        errors.append("Python scenario catalogue differs from mapped native families")
    plans = mapping.get("python_plans", {})
    if set(plans) != set(scenarios):
        errors.append("Python scenario offline plan inventory differs")
    module = types.ModuleType("_operations_scenarios")
    module.__file__ = str(root / "scripts/bench_scenarios.py")
    sys.modules[module.__name__] = module
    try:
        exec(compile((root / "scripts/bench_scenarios.py").read_text(encoding="utf-8"),
                     module.__file__, "exec"), module.__dict__)
        for name, arguments in plans.items():
            try:
                with redirect_stderr(io.StringIO()):
                    scenario = module.build_scenario(module.arguments(["--plan-only", "--scenario", name] + arguments))
                for command in scenario.commands:
                    route = commands.get(command.split()[0])
                    if route is None or not route["working"]:
                        errors.append(name + ": Python plan emits an absent/gated CLI command")
                emitted = {command.split()[0] for command in scenario.commands}
                for family in families:
                    if name in family.get("python_scenarios", []) and not emitted.intersection(
                            route["command"] for route in family.get("console", [])):
                        errors.append(family["id"] + ": Python scenario does not exercise a mapped family CLI route: " + name)
                if scenario.plan.get("hardware_qualified") is not False:
                    errors.append(name + ": an offline plan cannot claim hardware qualification")
            except (ValueError, SystemExit, TypeError) as error:
                errors.append(name + ": Python offline plan failed: " + str(error))
    finally:
        del sys.modules[module.__name__]
    for test in mapping.get("python_tests", []):
        name, path = test.get("ctest", ""), test.get("path", "")
        cmake = cmake_source((root / "test/CMakeLists.txt").read_text(encoding="utf-8"))
        if not (root / path).is_file() or not re.search(
                r"^[ \t]*add_test\(NAME\s+" + re.escape(name) + r"\s+COMMAND[^)]*" + re.escape(Path(path).name), cmake, re.M):
            errors.append("Python scenario test is missing/unregistered: " + path)
    if not mapping.get("python_tests"):
        errors.append("Python scenarios require registered offline behavioral tests")
    summary = {"eds_entries": len(rows), "manual_obligations": len(ledger.get("manual_only", [])),
               "public_families": len(families), "public_functions": sum(sum(f.get("functions", {}).values()) for f in families),
               "coverage": dict(counts), "entries": inventory, "manual_entries": manual_inventory, "pending": pending,
               "hardware_qualification_inferred": False}
    return errors, summary


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--json", action="store_true", help="emit every retained pending obligation")
    args = parser.parse_args(argv)
    try:
        errors, summary = check(args.root)
    except (OSError, ValueError, KeyError, TypeError, StopIteration) as error:
        print("Lichuan operations: " + str(error), file=sys.stderr)
        return 1
    for error in errors:
        print(error, file=sys.stderr)
    if args.json:
        print(json.dumps(summary, indent=2))
    elif not errors:
        print("Lichuan operations: {eds_entries} EDS entries, {manual_obligations} manual obligations, "
              "{public_functions} public overloads reconciled; source/hardware gates retained.".format(**summary))
    return int(bool(errors))


if __name__ == "__main__":
    sys.exit(main())
