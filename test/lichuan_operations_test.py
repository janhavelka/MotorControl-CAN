#!/usr/bin/env python3
"""Adversarial source/registration/coverage mutations; no serial or motor I/O."""

from copy import deepcopy
from functools import cache
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import check_lichuan_operations as checker


class OperationsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mapping = json.loads((ROOT / checker.MAP_PATH).read_text(encoding="utf-8"))
        cls.ledger = json.loads((ROOT / checker.LEDGER_PATH).read_text(encoding="utf-8"))
        # Share only the unedited source fixture. Each mutation below takes
        # precedence, and the checker still analyzes the resulting text.
        cls.read_source = staticmethod(cache(Path.read_text))
        cls.addClassCleanup(cls.read_source.cache_clear)

    def check(self, mapping=None, ledger=None, edits=None):
        def read(path, *args, **kwargs):
            if edits:
                relative = path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else str(path)
                if relative in edits:
                    return edits[relative]
            return self.read_source(path, *args, **kwargs)

        with patch.object(Path, "read_text", read):
            return checker.check(ROOT, self.mapping if mapping is None else mapping,
                                 self.ledger if ledger is None else ledger)

    def assertRejected(self, fragment, **kwargs):
        errors, _ = self.check(**kwargs)
        self.assertTrue(any(fragment in error for error in errors), errors)

    def family(self, mapping, identity):
        return next(f for f in mapping["families"] if f["id"] == identity)

    def test_complete_current_inventory_keeps_unimplemented_and_unqualified_separate(self):
        errors, summary = self.check()
        self.assertEqual([], errors)
        self.assertEqual(202, summary["eds_entries"])
        self.assertEqual(53, summary["manual_obligations"])
        self.assertEqual(202, len(summary["entries"]))
        self.assertEqual(196, summary["coverage"]["read_implemented"])
        self.assertEqual(15, summary["coverage"]["setting_implemented"])
        self.assertEqual(23, summary["coverage"]["manual_operation_implemented"])
        for facet, tested in (("read", 196), ("setting", 15), ("operation", 0), ("manual_operation", 23)):
            self.assertEqual(tested, summary["coverage"][facet + "_host_tested"])
            self.assertEqual(0, summary["coverage"][facet + "_hardware_qualified"])
        blocked = [p for p in summary["pending"] if p["facet"] == "setting_or_workflow"]
        self.assertEqual(92, len(blocked))
        self.assertTrue(all(p["status"] == "blocked" for p in blocked))
        self.assertFalse(summary["hardware_qualification_inferred"])
        missing = [(p["key"], p["owner_prompt"]) for p in summary["pending"] if p["facet"] == "read"]
        self.assertEqual([], missing)
        for key in ("0x2301:00", "0x2302:00"):
            action = next(row for row in summary["entries"] if row["key"] == key)
            self.assertEqual(action["facets"]["read"], dict(documented=True, implemented=True,
                             host_tested=True, hardware_qualified=False, owner_prompt=32, family="DriverSettings"))
        halt = next(row for row in summary["entries"] if row["key"] == "0x605D:00")
        self.assertEqual(halt["facets"]["read"], dict(documented=True, implemented=True, host_tested=True,
                                                     hardware_qualified=False, owner_prompt=31,
                                                     family="DriverSettings"))
        position = next(row for row in summary["entries"] if row["key"] == "0x607A:00")
        self.assertEqual(position["facets"]["read"], dict(documented=True, implemented=True, host_tested=True,
                                                         hardware_qualified=False, owner_prompt=33,
                                                         family="DriverSettings"))
        for row in summary["entries"]:
            self.assertFalse(row["facets"]["semantic"]["hardware_qualified"])

    def test_implementation_does_not_imply_host_evidence(self):
        ledger = deepcopy(self.ledger)
        rows = {e["key"]: e for obj in ledger["objects"] for e in obj["entries"]}
        rows["0x607A:00"]["read_coverage"]["host_tested"] = False
        rows["0x6081:00"]["setting_coverage"]["host_tested"] = False
        errors, summary = self.check(ledger=ledger)
        self.assertEqual([], errors)
        entries = {item["key"]: item["facets"] for item in summary["entries"]}
        for key, facet, count in (("0x607A:00", "read", 196), ("0x6081:00", "setting", 15)):
            self.assertTrue(entries[key][facet]["implemented"])
            self.assertFalse(entries[key][facet]["host_tested"])
            self.assertEqual(count, summary["coverage"][facet + "_implemented"])
            self.assertEqual(count - 1, summary["coverage"][facet + "_host_tested"])

    def test_malformed_coverage_preserves_unrelated_claims_and_pending_rows(self):
        ledger = deepcopy(self.ledger)
        rows = {e["key"]: e for obj in ledger["objects"] for e in obj["entries"]}
        rows["0x607A:00"]["read_coverage"] = None
        rows["0x6081:00"]["setting_coverage"] = True
        rows["0x1000:00"]["coverage"] = False
        ledger["manual_only"][0]["coverage"] = None
        errors, summary = self.check(ledger=ledger)
        for fragment in ("0x607A:00: read coverage", "0x6081:00: setting coverage",
                         "0x1000:00: coverage fields", ledger["manual_only"][0]["key"] + ": coverage fields"):
            self.assertIn(fragment, "\n".join(errors))
        pending = {(item["key"], item["facet"]) for item in summary["pending"]}
        self.assertIn(("0x607A:00", "read"), pending)
        self.assertIn(("0x6081:00", "setting_or_workflow"), pending)
        self.assertIn(("0x1000:00", "semantic"), pending)
        self.assertIn((ledger["manual_only"][0]["key"], "manual"), pending)
        self.assertEqual(195, summary["coverage"]["read_implemented"])
        self.assertEqual(14, summary["coverage"]["setting_implemented"])

    def test_new_public_function_is_not_silently_unmapped(self):
        path = "include/MotorControlCAN/profiles/lichuan_c/Reads.h"
        self.assertRejected("function/overload inventory", edits={path: (ROOT / path).read_text() +
                            "\nStatus inventedTypedRead(ReadContext& output);\n"})

    def test_cli_inventory_ignores_braces_and_commas_inside_literals(self):
        source = '''const ConsoleCommand commands[] = {
            {"move", "move {absolute|relative POS} [OPTS]", "bridge", "caps", E::DEVICE_ACTION,
             C::ASYNCHRONOUS, "prose {braces}, and \\"quotes\\"", nullptr, 52},
            {"blocked", "blocked {thing}", "bridge", "caps", E::DEVICE_ACTION,
             C::ASYNCHRONOUS, "still gated", "Q25", 52}
        };
        bool equal(const char*, const char*);
        '''
        commands = checker.command_inventory(source)
        self.assertEqual({"move", "blocked"}, set(commands))
        self.assertTrue(commands["move"]["working"])
        self.assertIn("{absolute|relative POS}", commands["move"]["grammar"])
        self.assertFalse(commands["blocked"]["working"])

    def test_indented_namespace_free_function_is_not_silently_unmapped(self):
        path = "include/MotorControlCAN/profiles/lichuan_c/Reads.h"
        self.assertRejected("function/overload inventory", edits={path: (ROOT / path).read_text() +
                            "\nnamespace Added {\n  Status inventedTypedRead(ReadContext& output);\n}\n"})

    def test_family_only_legacy_schema_cannot_claim_new_entry_reconciliation(self):
        mapping = deepcopy(self.mapping)
        mapping["schema_version"] = 1
        self.assertRejected("requires API-evidence schema 2", mapping=mapping)

    def test_new_overload_is_not_silently_unmapped(self):
        path = "include/MotorControlCAN/profiles/lichuan_c/Reads.h"
        self.assertRejected("function/overload inventory", edits={path: (ROOT / path).read_text() +
                            "\nStatus prepareIdentity(ReadContext& output);\n"})

    def test_removed_public_declaration_invalidates_map(self):
        mapping = deepcopy(self.mapping)
        self.family(mapping, "Reads")["functions"]["prepareIdentity"] = 2
        self.assertRejected("function/overload inventory", mapping=mapping)

    def test_removed_implementation_fails_even_if_header_and_tests_remain(self):
        path = "src/profiles/lichuan_c/DriverReads.cpp"
        source = (ROOT / path).read_text().replace("Status prepareDriverRead(", "Status staleDriverRead(")
        self.assertRejected("missing implementation for prepareDriverRead", edits={path: source})

    def test_missing_registered_native_tests_rejects_completion_claim(self):
        mapping = deepcopy(self.mapping)
        self.family(mapping, "DriverSettings")["tests"] = []
        self.assertRejected("no behavioral test evidence", mapping=mapping)

    def test_removed_registration_is_not_replaced_by_a_test_filename(self):
        path = "test/CMakeLists.txt"
        source = (ROOT / path).read_text().replace("add_test(NAME driver_settings COMMAND driver_settings_test)", "")
        self.assertRejected("missing registered behavioral test", edits={path: source})

    def test_commented_registration_is_not_an_executable_test(self):
        path = "test/CMakeLists.txt"
        original = (ROOT / path).read_text()
        command = "add_test(NAME driver_settings COMMAND driver_settings_test)"
        for replacement in ("# " + command, "#[=[\n" + command + "\n]=]"):
            with self.subTest(replacement=replacement):
                self.assertRejected("missing registered behavioral test", edits={
                    path: original.replace(command, replacement)})

    def test_commented_python_registration_is_not_a_campaign_test(self):
        path = "test/CMakeLists.txt"
        source = (ROOT / path).read_text().replace("add_test(NAME bench_campaign_plans ",
                                                  "# add_test(NAME bench_campaign_plans ")
        self.assertRejected("Python scenario test is missing/unregistered", edits={path: source})

    def test_commented_executable_cannot_supply_a_registered_test_source(self):
        path = "test/CMakeLists.txt"
        source = (ROOT / path).read_text().replace(
            "add_executable(driver_settings_test driver_settings_test.cpp)",
            "# add_executable(driver_settings_test driver_settings_test.cpp)")
        self.assertRejected("missing registered behavioral test", edits={path: source})

    def test_cmake_comment_scanner_preserves_hash_in_quoted_arguments(self):
        source = 'set(label "keep # this") # remove this\n#[=[\nadd_test(NAME fake COMMAND fake)\n]=]\n'
        cleaned = checker.cmake_source(source)
        self.assertIn('"keep # this"', cleaned)
        self.assertNotIn("remove this", cleaned)
        self.assertNotIn("add_test", cleaned)

    def test_test_success_stub_has_no_reachable_asserted_behavior(self):
        self.assertRejected("no reachable assertions", edits={
            "test/driver_settings_test.cpp": "int main() { return 0; }\n"})

    def test_comments_and_strings_do_not_prove_calls(self):
        path = "test/driver_settings_test.cpp"
        self.assertRejected("no reachable native test call: prepareDriverRead", edits={path:
            '// prepareDriverRead(context);\nint main() { CHECK(true); const char* label = "prepareDriverRead()"; }\n'})

    def test_unused_asserted_fixture_does_not_prove_executed_call(self):
        path = "test/driver_settings_test.cpp"
        self.assertRejected("no reachable native test call: prepareDriverRead", edits={path:
            "void unused() { CHECK(prepareDriverRead(context)); }\nint main() { CHECK(true); }\n"})

    def test_missing_console_command_is_rejected(self):
        mapping = deepcopy(self.mapping)
        self.family(mapping, "Actions")["console"][0]["command"] = "stop-missing"
        self.assertRejected("CLI route absent or gated", mapping=mapping)

    def test_one_console_variant_cannot_stand_in_for_another(self):
        for family, command, entry in (("Reads", "read", "prepareState"),
                                       ("Reads", "read", "prepareConfig"),
                                       ("Position", "move", "prepareMoveRelative")):
            with self.subTest(entry=entry):
                mapping = deepcopy(self.mapping)
                routes = self.family(mapping, family)["console"]
                routes.remove(next(r for r in routes if r["entry"] == entry))
                self.assertTrue(any(r["command"] == command for r in routes))
                self.assertRejected(f"expected one {command} route for {entry}", mapping=mapping)

    def test_actual_console_gate_invalidates_claimed_route(self):
        path = "examples/common/ProbeConsole.cpp"
        source = (ROOT / path).read_text()
        start = source.index('{"stop", "stop normal|fast | stop ID|all [normal|fast]"')
        end = source.index('},', start)
        source = source[:start] + source[start:end].replace('nullptr', '"blocked"') + source[end:]
        self.assertRejected("CLI route absent or gated: stop", edits={path: source})

    def test_rpdo_check_cannot_replace_post_upload_preparation(self):
        path = "examples/common/ProbeCommissioning.cpp"
        source = (ROOT / path).read_text()
        self.assertRejected("CLI bridge does not call public entry prepareRpdoConfiguration",
                            edits={path: source.replace("L::prepareRpdoConfiguration(", "L::checkRpdoConfiguration(")})

    def test_inventory_description_does_not_replace_native_bridge(self):
        mapping = deepcopy(self.mapping)
        self.family(mapping, "Actions")["console"][0]["implementation"] = ["examples/common/ProbeConsole.cpp"]
        self.assertRejected("CLI bridge does not call public entry prepareStop", mapping=mapping)

    def test_descriptor_does_not_complete_typed_read(self):
        mapping = deepcopy(self.mapping)
        mapping["ledger_bindings"]["read"]["19"] = "ObjectDescriptors"
        self.assertRejected("descriptor/codec is not a typed read implementation", mapping=mapping)

    def test_binding_cannot_borrow_unrelated_family_entry_evidence(self):
        mapping = deepcopy(self.mapping)
        mapping["ledger_bindings"]["read"]["19"]["family"] = "DriverSettings"
        self.assertRejected("public entries do not belong to the selected family", mapping=mapping)

    def test_valid_api_for_a_different_claim_does_not_count(self):
        for facet, key, source, other in (
                ("manual", "save_parameters", "operation", "31"),
                ("manual", "save_parameters", "manual", "restore_factory_parameters"),
                ("read", "33", "read", "22"),
                ("read", "33", "read", "35"),
                ("setting", "20", "setting", "21"),
                ("manual", "normal_stop", "manual", "emergency_stop"),
                ("manual", "fault_reset_controlword", "manual", "fault_reset_vendor_object"),
                ("manual", "homing_negative_limit_17", "manual", "homing_positive_limit_18")):
            with self.subTest(key=key, other=other):
                mapping = deepcopy(self.mapping)
                groups = mapping["ledger_bindings"]
                groups[facet][key] = groups[source][other]
                self.assertRejected(f"{facet}[{key}]: expected", mapping=mapping)

    def test_group_requires_each_public_call_once_in_any_order(self):
        mapping = deepcopy(self.mapping)
        bindings = mapping["ledger_bindings"]
        bindings["read"]["19"]["entries"].reverse()
        bindings["operation"]["32"]["entries"].reverse()
        self.assertEqual([], self.check(mapping=mapping)[0])
        bindings["read"]["19"]["entries"] = ["Reads.prepareIdentity", "Reads.getIdentity"]
        self.assertRejected("read[19]: expected", mapping=mapping)
        mapping = deepcopy(self.mapping)
        mapping["ledger_bindings"]["manual"]["position_parameters"]["entries"] = [
            "Position.preparePositionParameters"]
        self.assertRejected("manual[position_parameters]: expected", mapping=mapping)

    def test_operation_index_requires_exact_owners_and_workflows(self):
        for change in ("empty", "missing", "extra", "wrong", "partial", "duplicate"):
            with self.subTest(change=change):
                mapping = deepcopy(self.mapping)
                operations = mapping["ledger_bindings"]["operation"]
                if change == "empty":
                    operations.clear()
                elif change == "missing":
                    del operations["31"]
                elif change == "extra":
                    operations["18"] = operations["31"]
                elif change == "wrong":
                    operations["30"] = operations["31"]
                elif change == "partial":
                    operations["39"]["entries"].remove("Persistence.prepareFactoryRestore")
                else:
                    operations["32"]["entries"].append("Actions.prepareClearAlarm")
                self.assertRejected("operation binding owners" if change in ("empty", "missing", "extra")
                                    else "operation[", mapping=mapping)

    def test_owner_aggregate_does_not_implement_an_eds_entry(self):
        ledger = deepcopy(self.ledger)
        row = next(e for obj in ledger["objects"] for e in obj["entries"] if e["key"] == "0x2300:00")
        row["operation_coverage"] = dict(documented=True, implemented=True, host_tested=True,
                                         hardware_qualified=False)
        row["operation_scope"] = "Borrow the persistence workflows."
        self.assertRejected("0x2300:00: EDS workflow requires its own reviewed binding", ledger=ledger)

    def test_another_test_in_the_family_cannot_replace_the_behavioral_test(self):
        mapping = deepcopy(self.mapping)
        tests = self.family(mapping, "Actions")["tests"]
        tests[:] = [test for test in tests if test["ctest"] != "stop_action"]
        self.assertRejected("manual[normal_stop]: stop_action missing call", mapping=mapping)
        path = "test/settings_write_test.cpp"
        edited = (ROOT / path).read_text().replace("prepareIoSettings(", "otherPreparation(")
        self.assertRejected("setting[21]: settings_write missing call to prepareIoSettings", edits={path: edited})

    def test_reachable_asserted_case_must_cover_the_claimed_variant(self):
        for path, old, new, claim in (
                ("test/driver_settings_test.cpp", "    actionWordReads();", "", "read[32]"),
                ("test/driver_settings_test.cpp", "DriverGroup::ALARM_RESET", "DriverGroup::POSITION_CLEAR", "read[32]"),
                ("test/driver_settings_test.cpp", "DriverGroup::POSITION_CLEAR", "DriverGroup::ALARM_RESET", "read[32]"),
                ("test/driver_settings_test.cpp", "    haltOptionRead();", "", "read[31]"),
                ("test/driver_settings_test.cpp", "DriverGroup::HALT_OPTION", "DriverGroup::PERSISTENCE", "read[31]"),
                ("test/driver_settings_test.cpp", "    positionTargetRead();", "", "read[33]"),
                ("test/persistence_test.cpp", "    commandsAndKnowledge();", "", "manual[save_parameters]"),
                ("test/stop_action_test.cpp", "StopKind::HALT", "StopKind::QUICK_STOP", "manual[normal_stop]"),
                ("test/alarm_clear_test.cpp", "AlarmClearMethod::OBJECT_2301",
                 "AlarmClearMethod::CONTROLWORD_BIT7", "manual[fault_reset_vendor_object]")):
            with self.subTest(path=path):
                text = (ROOT / path).read_text()
                self.assertIn(old, text)
                edited = text.replace(old, new + " /* " + old + " */")
                self.assertRejected(claim + ": missing asserted scenario", edits={path: edited})

    def test_group_getter_in_another_scenario_does_not_cover_the_claim(self):
        path = "test/reads_test.cpp"
        source = (ROOT / path).read_text(encoding="utf-8")
        start = source.index("void allRowsAndRealOwner()")
        end = source.index("void preparationAndGetters()", start)
        edited = source[:start] + source[start:end].replace("getConfig(", "otherGetter(") + source[end:]
        self.assertIn("getConfig(", source[end:])
        self.assertRejected("read[19]: missing asserted scenario", edits={path: edited})

    def test_refusals_do_not_replace_group_uploads_or_setting_readback(self):
        for case, scenario, claim in (
                ("io_settings", "realOwnerGroups", "read[21]"),
                ("tuning", "literalReadsAndOwnedEvidence", "read[22]"),
                ("communication", "allRowsThroughOwner", "read[38]"),
                ("settings_owner", "positionParametersEndToEnd", "setting[20]"),
                ("settings_owner", "measuredCountWidthSoftLimits", "setting[20]"),
                ("settings_owner", "subdivisionEndToEnd", "setting[20]"),
                ("settings_write", "successfulTransactions", "setting[21]"),
                ("tuning", "loopCandidatesAndRealWrite", "setting[22]"),
                ("heartbeat_communication", "exactWriteAndExplicitConfirmation", "setting[38]")):
            with self.subTest(case=case, scenario=scenario):
                path = f"test/{case}_test.cpp"
                source = (ROOT / path).read_text(encoding="utf-8")
                invocation = f"    {scenario}();"
                self.assertIn(invocation, source)
                self.assertRejected(claim + ": missing asserted scenario",
                                    edits={path: source.replace(invocation, "")})

    def test_moves_do_not_replace_position_arithmetic(self):
        path = "test/position_parameters_test.cpp"
        source = (ROOT / path).read_text(encoding="utf-8")
        edited = source.replace("    nativeRangesAndQuantization();", "")
        self.assertIn("preparePositionParameters(", edited)
        self.assertRejected("missing asserted position arithmetic", edits={path: edited})

    def test_generic_reads_do_not_replace_measured_width_replays(self):
        path = "test/reads_test.cpp"
        source = (ROOT / path).read_text(encoding="utf-8")
        for scenario in ("identityWidthVariants", "countWidthVariants"):
            with self.subTest(scenario=scenario):
                invocation = f"    {scenario}();"
                self.assertIn(invocation, source)
                self.assertRejected("missing asserted replay or getter in " + scenario,
                                    edits={path: source.replace(invocation, "")})

    def test_position_arithmetic_and_refusals_do_not_replace_owner_staging(self):
        for case in ("move_absolute", "move_relative"):
            path = "test/" + case + "_test.cpp"
            source = (ROOT / path).read_text(encoding="utf-8")
            for old, new in (("    golden();", "    // golden();"),
                             ("    golden();", "#if 0\n    golden();\n#endif"),
                             ("    golden();", "    if (false) golden();"),
                             ("    golden();", "    if (0) { golden(); }"),
                             ("downloadAt(", "otherCheck(")):
                with self.subTest(case=case, removed=old):
                    self.assertIn(old, source)
                    self.assertRejected("missing owner staging checks in " + case,
                                        edits={path: source.replace(old, new)})

    def test_literal_conditionals_preserve_active_scenarios(self):
        source = ("int main() {\n#if 0 // unused\n#if defined(DEBUG)\nunused();\n#endif\n"
                  "#elif 1\nactive();\n#else\nother();\n#endif\n"
                  "#if 1\nalsoActive();\n#else\ninactive();\n#endif\n"
                  "#if (0)\ninactive();\n#endif\n"
                  "if (false) { unused(); } else fallback();\nif (ready) conditional();\n}\n")
        graph, _ = checker.call_graph([source])
        self.assertEqual({"active", "alsoActive", "fallback", "conditional"}, graph["main"])

    def test_descriptor_does_not_complete_manual_workflow(self):
        mapping = deepcopy(self.mapping)
        mapping["ledger_bindings"]["manual"]["enable_transition"] = {
            "family": "ObjectDescriptors", "role": "workflow",
            "entries": ["ObjectDescriptors.readDescriptor"]}
        self.assertRejected("descriptor/codec is not a typed workflow implementation", mapping=mapping)

    def test_binding_requires_real_public_entry_in_its_named_family(self):
        mapping = deepcopy(self.mapping)
        mapping["ledger_bindings"]["manual"]["enable_transition"]["entries"] = ["Actions.prepareMissing"]
        self.assertRejected("absent public entry Actions.prepareMissing", mapping=mapping)

    def test_manual_workflow_entry_evidence_retains_implemented_facet(self):
        ledger = deepcopy(self.ledger)
        row = next(row for row in ledger["manual_only"] if row["key"] == "enable_transition")
        del row["operation_coverage"]
        self.assertRejected("lost its implemented operation facet", ledger=ledger)

    def test_operation_hardware_qualification_cannot_use_an_arbitrary_evidence_label(self):
        ledger = deepcopy(self.ledger)
        row = next(row for row in ledger["manual_only"] if row["key"] == "enable_transition")
        row["operation_coverage"]["hardware_qualified"] = True
        row["operation_qualification_evidence"] = "invented"
        self.assertRejected("prompts 47/48 must establish retained qualification evidence", ledger=ledger)

    def test_working_but_unrelated_command_is_not_a_cli_route(self):
        mapping = deepcopy(self.mapping)
        self.family(mapping, "Actions")["console"][0]["command"] = "profile"
        self.assertRejected("CLI API expression differs", mapping=mapping)

    def test_unrelated_call_in_bridge_file_does_not_prove_dispatch_reachability(self):
        mapping = deepcopy(self.mapping)
        route = self.family(mapping, "Axis")["console"][0]
        route["entry"] = "configureAxis"
        # ProbeAppLocal.cpp contains this call only in configureHostAxis, which
        # the console's offline executeHostAxis path does not call.
        self.assertRejected("CLI bridge does not call public entry configureAxis", mapping=mapping)

    def test_application_bridge_must_be_called_by_the_actual_console_dispatch(self):
        path = "examples/common/ProbeConsole.cpp"
        source = (ROOT / path).read_text().replace("app_.requestOrdinaryRead(", "app_.staleOrdinaryRead(")
        self.assertRejected("console dispatch does not call its declared application bridge", edits={path: source})

    def test_getter_bridge_must_call_the_native_getter_despite_sharing_its_name(self):
        source = "bool ProbeApp::getIo() { return true; }\n"
        self.assertFalse(checker.cli_reaches_entry([source], "ProbeApp::getIo", "getIo"))
        source = "bool ProbeApp::getIo() { return L::getIo(context); }\n"
        self.assertTrue(checker.cli_reaches_entry([source], "ProbeApp::getIo", "getIo"))

    def test_original_eds_obligation_cannot_be_deleted(self):
        ledger = deepcopy(self.ledger)
        ledger["objects"][-1]["entries"].pop()
        self.assertRejected("EDS typed entries not accounted exactly once", ledger=ledger)

    def test_original_manual_obligation_cannot_be_deleted(self):
        ledger = deepcopy(self.ledger)
        ledger["manual_only"].pop()
        self.assertRejected("manual obligation inventory incomplete", ledger=ledger)

    def test_pending_manual_mapping_cannot_be_deleted(self):
        mapping = deepcopy(self.mapping)
        del mapping["ledger_bindings"]["manual"]["termination_and_cabling"]
        self.assertRejected("manual API/pending inventory differs", mapping=mapping)

    def test_implemented_manual_workflow_requires_actual_public_family(self):
        ledger, mapping = deepcopy(self.ledger), deepcopy(self.mapping)
        next(row for row in ledger["manual_only"] if row["key"] == "enable_transition")["operation_coverage"] = {
            "documented": True, "implemented": True, "host_tested": True, "hardware_qualified": False}
        mapping["ledger_bindings"]["manual"]["enable_transition"] = None
        self.assertRejected("implemented manual workflow has no public family", mapping=mapping, ledger=ledger)

    def test_conditional_workflow_cannot_silently_promote_gated_semantics(self):
        ledger = deepcopy(self.ledger)
        row = next(r for r in ledger["manual_only"] if r["key"] == "enable_transition")
        row["coverage"]["implemented"] = row["coverage"]["host_tested"] = True
        self.assertRejected("unresolved semantic gates cannot be silently promoted", ledger=ledger)

    def test_operation_facet_rejects_nonboolean_or_missing_evidence_fields(self):
        for change in ({"implemented": "true"}, {"documented": True, "implemented": True,
                                               "host_tested": True}):
            with self.subTest(change=change):
                self.assertTrue(checker.operation_facet_errors({"key": "fixture", "operation_coverage": change}))

    def test_malformed_operation_facet_reports_error_without_crashing_reconciliation(self):
        ledger = deepcopy(self.ledger)
        ledger["manual_only"][0]["operation_coverage"] = True
        self.assertRejected("four boolean evidence fields", ledger=ledger)

    def test_operation_facet_requires_scope_and_consistent_evidence(self):
        base = {"key": "fixture", "operation_coverage": {"documented": True, "implemented": True,
                 "host_tested": True, "hardware_qualified": False}}
        self.assertIn("explicit operation_scope", " ".join(checker.operation_facet_errors(base)))
        base["operation_scope"] = "Conditional public workflow; source and hardware gates remain open."
        self.assertEqual([], checker.operation_facet_errors(base))
        base["operation_coverage"]["hardware_qualified"] = True
        self.assertIn("retained device evidence", " ".join(checker.operation_facet_errors(base)))
        base["operation_coverage"]["host_tested"] = False
        self.assertIn("requires host testing", " ".join(checker.operation_facet_errors(base)))

    def test_operation_map_cannot_become_a_second_device_dictionary(self):
        mapping = deepcopy(self.mapping)
        self.family(mapping, "Reads")["access_reviewed"] = "RW"
        self.assertRejected("cannot duplicate device facts", mapping=mapping)

    def test_missing_api_only_rationale_is_rejected(self):
        mapping = deepcopy(self.mapping)
        del self.family(mapping, "Native")["console_api_only_reason"]
        self.assertRejected("no CLI route or concrete API-only reason", mapping=mapping)

    def test_missing_python_scenario_is_rejected(self):
        mapping = deepcopy(self.mapping)
        self.family(mapping, "Velocity")["python_scenarios"] = []
        self.assertRejected("Python scenario catalogue differs", mapping=mapping)

    def test_python_family_claim_requires_its_ordinary_cli_route(self):
        mapping = deepcopy(self.mapping)
        self.family(mapping, "Reads")["python_scenarios"] = []
        self.family(mapping, "Reads")["python_api_only_reason"] = "Use the native read API."
        self.family(mapping, "Capabilities")["python_scenarios"] = ["quick"]
        self.assertRejected("Python scenario does not exercise a mapped family CLI route", mapping=mapping)

    def test_working_python_command_cannot_replace_the_claimed_family_plan(self):
        path = "scripts/bench_scenarios.py"
        original = (ROOT / path).read_text()
        self.assertIn('f"read identity ', original)
        source = original.replace('f"read identity ', 'f"profile list ')
        self.assertRejected("Python scenario does not exercise a mapped family CLI route", edits={path: source})

    def test_python_plan_is_built_and_rejects_absent_required_parameters(self):
        mapping = deepcopy(self.mapping)
        mapping["python_plans"]["velocity"] = []
        self.assertRejected("Python offline plan failed", mapping=mapping)

    def test_python_campaign_missing_tests_is_rejected(self):
        mapping = deepcopy(self.mapping)
        mapping["python_tests"] = []
        self.assertRejected("require registered offline behavioral tests", mapping=mapping)

    def test_function_scanner_does_not_count_generated_data(self):
        declarations = checker.public_functions('''
constexpr ObjectDescriptor OBJECT_1234_00 = {0x1234, 0, ScalarType::U16};
// Status invented();
const char* words = "prepareHome()";
inline bool readDescriptor(uint16_t index) { return index != 0; }
Status prepareHome(HomeContext& output);
Status prepareHome(HomeContext& output, int method);
''')
        self.assertEqual({"readDescriptor": 1, "prepareHome": 2}, dict(declarations))

    def test_free_function_scanner_excludes_members_independently_of_indentation(self):
        declarations = checker.public_functions('''
struct Value {
Status member();
struct Nested { bool nested() { return helper(); } };
};
class Other {
public:
    Status another() { return helper(); }
};
namespace API {
  Status prepareHome();
  inline Status checked() { return helper(); }
}
''')
        self.assertEqual({"prepareHome": 1, "checked": 1}, dict(declarations))


if __name__ == "__main__":
    unittest.main()
