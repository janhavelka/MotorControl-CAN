#!/usr/bin/env python3
"""Adversarial generation checks using small projections and full source validation."""

import copy
import json
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from check_lichuan_ledger import ROOT, load_json, validate_ledger
from generate_lichuan_objects import (LEDGER_PATH, OUTPUT_PATHS, catalogue_header,
                                      coverage_document, cpp_string, generate, objects_header,
                                      pdo_header, projected_rows, publish, read_descriptor_function)


def fixture_entry(index=0x1009, subindex=0):
    """A synthetic Prompt 19 version read. Other groups supply their own ownership."""
    return {
        "key": "0x{:04X}:{:02X}".format(index, subindex), "index": index, "subindex": subindex,
        "scope_id": "eds_family_unbound", "role": "value",
        "raw_fields": {"ParameterName": "Synthetic source version"},
        "type": {"eds_code": "0x0006", "name": "U16", "width_bytes": 2, "signed": False},
        "access_eds": "RO", "access_reviewed": "RO", "low_limit_eds": None,
        "high_limit_eds": None, "default_eds": None, "units": "raw code",
        "scaling": "unknown", "pdo_mapping_eds": "0", "pdo_mapping_reviewed": False,
        "effect": "unknown", "prerequisites": ["unbound fixture"], "edge_behavior": "unknown",
        "source_refs": [{"id": "EDS", "section": "1009", "line_start": 1, "line_end": 3}],
        "owner_prompt": 19, "read_owner_prompt": 19,
        "disposition": "supported_evidence", "exclusion_reason": None,
        "conflict_ids": [], "review": {"status": "complete", "generation_type": "resolved",
            "read_effect": "not_established", "write_policy": "not_writable",
            "gate_ids": ["Q01", "Q20"]}}


def fixture_objects(*entries):
    return [{"entries": list(entries)}]


class ProjectionTests(unittest.TestCase):
    def reject(self, entry, fragment):
        with self.assertRaisesRegex(ValueError, fragment):
            projected_rows(fixture_objects(entry))

    def test_cpp_literal_uses_utf8_bytes_without_trigraphs_or_escape_ambiguity(self):
        self.assertEqual(cpp_string(None), "nullptr")
        self.assertEqual(cpp_string('quote " slash \\ ??/ \u00b0\U0001f50d\x017\n'),
                         r'"quote \" slash \\ \?\?/ \302\260\360\237\224\215\0017\012"')
        with self.assertRaises(UnicodeEncodeError):
            cpp_string("isolated \ud800 surrogate")

    def test_small_projection_is_ordered_and_preserves_native_version(self):
        rows = projected_rows(fixture_objects(fixture_entry(0x100A), fixture_entry()))
        self.assertEqual([row["index"] for row in rows], [0x1009, 0x100A])
        header = objects_header(rows)
        self.assertIn("ScalarType::U16, 2, false, SdoAccess::READ_ONLY", header)
        self.assertNotIn("Catalogue.h", header)
        self.assertNotIn("const char*", header)
        self.assertNotIn("canWrite", header)

    def test_duplicate_address_rejected(self):
        entry = fixture_entry()
        with self.assertRaisesRegex(ValueError, "duplicate entry address"):
            projected_rows(fixture_objects(entry, copy.deepcopy(entry)))

    def test_invalid_addresses_and_numeric_booleans_rejected(self):
        for field, value in (("index", True), ("index", -1), ("index", 0x10000),
                             ("subindex", False), ("subindex", -1), ("subindex", 256)):
            with self.subTest(field=field, value=value):
                entry = fixture_entry()
                entry[field] = value
                self.reject(entry, "invalid entry address")

    def test_invalid_type_width_and_sign_rejected(self):
        for field, value in (("width_bytes", True), ("width_bytes", 0), ("width_bytes", 4),
                             ("signed", 0), ("signed", True), ("name", "STRING")):
            with self.subTest(field=field, value=value):
                entry = fixture_entry()
                entry["type"][field] = value
                self.reject(entry, "datatype/width/signedness mismatch")

    def test_invalid_numeric_bounds_and_reversal_rejected(self):
        for field, value in (("low_limit_eds", "-1"), ("high_limit_eds", "65536"),
                             ("default_eds", True), ("default_eds", "1.5"),
                             ("low_limit_eds", "$NODEID+0x600")):
            with self.subTest(field=field, value=value):
                entry = fixture_entry()
                entry[field] = value
                self.reject(entry, "numeric")
        entry = fixture_entry()
        entry.update(low_limit_eds="10", high_limit_eds="9")
        self.reject(entry, "reversed numeric limits")

    def test_absent_limits_and_node_expression_are_preserved(self):
        entry = fixture_entry()
        entry["default_eds"] = "$NODEID+0x600"
        rows = projected_rows(fixture_objects(entry))
        header = catalogue_header(rows, [{"id": "eds_family_unbound", "firmware": None}])
        self.assertIn('"$NODEID+0x600"', header)
        self.assertIn("nullptr,\n    nullptr", header)
        self.assertNotIn("0x601", header)

    def test_missing_evidence_applicability_or_disposition_rejected(self):
        for field, value, message in (("source_refs", [], "source evidence"),
                                      ("scope_id", None, "applicability")):
            entry = fixture_entry()
            entry[field] = value
            self.reject(entry, message)
        entry = fixture_entry()
        del entry["review"]["generation_type"]
        self.reject(entry, "generation type disposition")

    def test_pending_review_cannot_generate_a_descriptor(self):
        entry = fixture_entry()
        entry["review"]["status"] = "pending"
        self.reject(entry, "pending documentary review")
        entry["review"].update(status="complete", generation_type="pending")
        self.reject(entry, "generation type disposition")

    def test_reserved_entry_excluded_from_both_headers(self):
        entry = fixture_entry(0x2400, 9)
        entry.update(role="reserved", disposition="excluded", exclusion_reason="Reserved source slot",
                     access_reviewed=None, read_owner_prompt=None)
        entry["review"].update(generation_type="excluded", write_policy="reserved")
        rows = projected_rows(fixture_objects(entry))
        self.assertNotIn("OBJECT_2400_09", objects_header(rows))
        self.assertNotIn("METADATA_2400_09", catalogue_header(rows, []))
        entry["access_reviewed"] = "RW"
        self.reject(entry, "reserved entry grants access")

    def test_unresolved_signed_types_are_withheld(self):
        # These four rows differ in access, read owner and native representation.
        entries = {row["index"]: row for obj in load_json(ROOT / LEDGER_PATH)["objects"]
                   for row in obj["entries"] if row["subindex"] == 0}
        for index in (0x6060, 0x6061, 0x6098, 0x60FF):
            with self.subTest(index=index):
                entry = entries[index]
                self.assertEqual(entry["review"]["generation_type"], "withheld")
                entry["review"]["generation_type"] = "resolved"
                self.reject(entry, "generation type disposition")
                entry["review"]["generation_type"] = "withheld"
                rows = projected_rows(fixture_objects(entry))
                self.assertNotIn("OBJECT_{:04X}_00".format(index), objects_header(rows))
                self.assertNotIn("METADATA_{:04X}_00".format(index), catalogue_header(rows, []))

    def test_sdo_access_write_policy_and_read_effect_cannot_widen(self):
        for field, value, message in (("access_reviewed", "RW", "SDO access"),
                                      ("pdo_mapping_reviewed", True, "PDO policy")):
            entry = fixture_entry()
            entry[field] = value
            self.reject(entry, message)
        entry = fixture_entry()
        entry["review"]["read_effect"] = "non_changing"
        self.reject(entry, "unreviewed effect")
        entry["review"].update(read_effect="not_established", write_policy="allowed")
        self.reject(entry, "unqualified write policy")

    def test_gate_shape_duplicates_and_owner_boolean_rejected(self):
        for gates in (["Q00"], ["Q22"], ["Q01", "Q01"], [None], [[]]):
            entry = fixture_entry()
            entry["review"]["gate_ids"] = gates
            self.reject(entry, "qualification gates")
        entry = fixture_entry()
        entry["owner_prompt"] = True
        self.reject(entry, "unreviewed effect or owner")

    def test_count_has_its_own_width_and_access(self):
        entry = fixture_entry(0x2400)
        entry.update(role="count", owner_prompt=21, read_owner_prompt=21)
        rows = projected_rows(fixture_objects(entry))
        self.assertIn("ScalarType::U16, 2, false, SdoAccess::READ_ONLY", objects_header(rows))
        self.assertIn("WritePolicy::FORBIDDEN, PdoPolicy::FORBIDDEN", objects_header(rows))

    def test_read_projection_requires_explicit_ownership_and_preserves_effects(self):
        action = fixture_entry(0x2301)
        action.update(owner_prompt=32, read_owner_prompt=32)
        self.reject(action, "requires the reviewed Prompt 32 U16 RW native read shape")
        entry = fixture_entry()
        header = objects_header(projected_rows(fixture_objects(entry)))
        self.assertIn("{0x1009, 0x00, 2, ReadRepresentation::UNSIGNED, ReadEffect::UNQUALIFIED", header)
        for owner in (True, "19", 0, 51):
            entry["read_owner_prompt"] = owner
            self.reject(entry, "read owner must be an integer")
        entry["read_owner_prompt"] = 19
        entry["access_eds"] = entry["access_reviewed"] = "WO"
        entry["review"]["write_policy"] = "qualification_required"
        self.reject(entry, "read owner requires a nonreserved readable")

    def test_accepted_read_effect_comes_only_from_the_ledger_field(self):
        entry = fixture_entry()
        entry["read_owner_prompt"] = 19
        for present, effect in ((False, "UNQUALIFIED"), (True, "ACCEPTED_UNQUALIFIED")):
            with self.subTest(present=present):
                if present:
                    entry["read_disposition"] = "accepted_not_qualified"
                header = objects_header(projected_rows(fixture_objects(entry)))
                self.assertIn("ScalarType::U16, 2, false, SdoAccess::READ_ONLY,\n"
                              "    ReadEffect::{}, WritePolicy::FORBIDDEN".format(effect), header)
                self.assertIn("{{0x1009, 0x00, 2, ReadRepresentation::UNSIGNED, ReadEffect::{}, "
                              "SourceScope::EDS_FAMILY_UNBOUND}}".format(effect), header)
                self.assertNotIn("REVIEWED_NON_CHANGING", header)
        # The enable prerequisite is the other accepted classification, never a typed read row.
        entry["read_disposition"] = "accepted_action_prerequisite"
        self.assertIn("ReadEffect::ACCEPTED_UNQUALIFIED, WritePolicy::FORBIDDEN",
                      objects_header(projected_rows(fixture_objects(entry))))
        # Any other value, or an address that happens to be on the list, does not select it.
        for value in ("accepted", "ACCEPTED_NOT_QUALIFIED", True, None):
            entry["read_disposition"] = value
            self.assertNotIn("ACCEPTED_UNQUALIFIED",
                             objects_header(projected_rows(fixture_objects(entry))))
        del entry["read_disposition"]
        for address in (0x1000, 0x6041):
            self.assertNotIn("ACCEPTED_UNQUALIFIED",
                             objects_header(projected_rows(fixture_objects(fixture_entry(address)))))
        # The field never widens write or PDO policy.
        entry = fixture_entry()
        plain = objects_header(projected_rows(fixture_objects(entry)))
        entry["read_disposition"] = "accepted_not_qualified"
        self.assertEqual(objects_header(projected_rows(fixture_objects(entry))),
                         plain.replace("ReadEffect::UNQUALIFIED", "ReadEffect::ACCEPTED_UNQUALIFIED"))

    def test_read_projection_cannot_silently_drop_read_ownership(self):
        for missing in (True, False):
            with self.subTest(missing=missing):
                entry = fixture_entry()
                if missing:
                    entry.pop("read_owner_prompt")
                else:
                    entry["read_owner_prompt"] = None
                self.reject(entry, "read owner required for a nonreserved readable")

    def test_read_projection_rejects_reserved_and_unassigned_groups(self):
        entry = fixture_entry()
        entry["read_owner_prompt"] = 40
        self.reject(entry, "read owner outside the reviewed standalone read assignments")
        entry = fixture_entry(0x2400, 9)
        entry.update(role="reserved", disposition="excluded", exclusion_reason="Reserved source slot",
                     access_reviewed=None, read_owner_prompt=19)
        entry["review"].update(generation_type="excluded", write_policy="reserved")
        self.reject(entry, "read owner requires a nonreserved readable")
        entry = fixture_entry(0x2203)
        entry["read_owner_prompt"] = 19
        self.reject(entry, "read owner outside the reviewed Prompt 19")

    def test_raw_mode_byte_is_preserved_without_a_resolved_object_declaration(self):
        entry = fixture_entry(0x6061)
        entry["read_owner_prompt"] = 19
        entry["review"]["generation_type"] = "withheld"
        self.reject(entry, "unresolved read type")
        entry["type"] = dict(eds_code="0x0005", name="U8", width_bytes=1, signed=False)
        header = objects_header(projected_rows(fixture_objects(entry)))
        self.assertIn("{0x6061, 0x00, 1, ReadRepresentation::RAW, ReadEffect::UNQUALIFIED", header)
        self.assertNotIn("OBJECT_6061_00", header)

    def test_velocity_read_keeps_raw_sign_and_action_only_acceptance_scoped(self):
        entry = fixture_entry(0x60FF)
        entry.update(owner_prompt=35, read_owner_prompt=35,
                     read_disposition="accepted_action_prerequisite")
        entry["type"] = dict(eds_code="0x0004", name="I32", width_bytes=4, signed=True)
        entry["review"]["generation_type"] = "withheld"
        header = objects_header(projected_rows(fixture_objects(entry)))
        self.assertIn("{0x60FF, 0x00, 4, ReadRepresentation::RAW, ReadEffect::UNQUALIFIED", header)
        self.assertNotIn("OBJECT_60FF_00", header)
        self.assertNotIn("ACCEPTED_UNQUALIFIED", header)
        entry["type"] = dict(eds_code="0x0007", name="U32", width_bytes=4, signed=False)
        self.reject(entry, "raw Prompt 35 EDS I32 claim")

    def test_homing_projection_preserves_raw_method_and_exact_native_shapes(self):
        shapes = ((0x607C, 0, "0x0004", "I32", 4, True, "SIGNED"),
                  (0x6098, 0, "0x0005", "U8", 1, False, "RAW"),
                  (0x6099, 0, "0x0005", "U8", 1, False, "UNSIGNED"),
                  (0x6099, 1, "0x0007", "U32", 4, False, "UNSIGNED"),
                  (0x6099, 2, "0x0007", "U32", 4, False, "UNSIGNED"),
                  (0x609A, 0, "0x0007", "U32", 4, False, "UNSIGNED"))
        for index, subindex, code, name, width, signed, representation in shapes:
            row = fixture_entry(index, subindex)
            row.update(owner_prompt=36, read_owner_prompt=36)
            row["type"] = dict(eds_code=code, name=name, width_bytes=width, signed=signed)
            if index == 0x6098:
                row["review"]["generation_type"] = "withheld"
            if index == 0x6099 and subindex == 0:
                row.update(role="count", access_eds="RO", access_reviewed="RO")
                row["review"]["write_policy"] = "not_writable"
            header = objects_header(projected_rows(fixture_objects(row)))
            self.assertIn("{{0x{:04X}, 0x{:02X}, {}, ReadRepresentation::{}, ReadEffect::UNQUALIFIED".format(
                index, subindex, width, representation), header)
            self.assertNotIn("ACCEPTED_UNQUALIFIED", header)
            if index == 0x6098:
                self.assertNotIn("OBJECT_6098_00", header)
            row["type"] = dict(eds_code="0x0006", name="U16", width_bytes=2, signed=False)
            self.reject(row, "Prompt 36 EDS native read shape")

    def test_tuning_projection_rejects_owner_and_consistent_wrong_native_types(self):
        entry = fixture_entry(0x2500)
        entry.update(owner_prompt=22, read_owner_prompt=22)
        for native in (dict(eds_code="0x0005", name="U8", width_bytes=1, signed=False),
                       dict(eds_code="0x0003", name="I16", width_bytes=2, signed=True),
                       dict(eds_code="0x0007", name="U32", width_bytes=4, signed=False)):
            entry["type"] = native
            self.reject(entry, "Prompt 22 U16 native read type")
        entry = fixture_entry(0x2500)
        entry["read_owner_prompt"] = 22
        self.reject(entry, "Prompt 22 scalar read scope")
        for index, sub in ((0x24FF, 0), (0x2521, 0), (0x2500, 1)):
            entry = fixture_entry(index, sub)
            entry.update(owner_prompt=22, read_owner_prompt=22)
            self.reject(entry, "Prompt 22 scalar read scope")

    def test_tuning_projection_keeps_descriptor_writes_and_read_effects_gated(self):
        entry = fixture_entry(0x2500)
        entry.update(owner_prompt=22, read_owner_prompt=22, access_eds="RW", access_reviewed="RW",
                     setting_scope="explicit_loop_mode_86c",
                     setting_coverage=dict(documented=True, implemented=True,
                                           host_tested=True, hardware_qualified=False))
        entry["review"]["write_policy"] = "qualification_required"
        header = objects_header(projected_rows(fixture_objects(entry)))
        self.assertIn("ReadEffect::UNQUALIFIED, WritePolicy::QUALIFICATION_REQUIRED", header)
        self.assertIn("{0x2500, 0x00, 2, ReadRepresentation::UNSIGNED, ReadEffect::UNQUALIFIED", header)
        self.assertNotIn("canWrite", header)
        entry["review"]["write_policy"] = "allowed"
        self.reject(entry, "unqualified write policy")

    def test_read_descriptor_capacity_rejects_a_197th_row(self):
        # Exercise the independent renderer bound; projection rejects duplicate addresses earlier.
        row = fixture_entry(0x2500)
        row.update(owner_prompt=22, read_owner_prompt=22)
        with self.assertRaisesRegex(ValueError, "capacity exceeds 196"):
            read_descriptor_function([row] * 197)


class GenerationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.ledger = load_json(ROOT / LEDGER_PATH)

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="lichuan-generator-test-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)

    def snapshot(self):
        return {path: (self.root / path).read_bytes() for path in OUTPUT_PATHS}

    def changed_ledger(self, mutate):
        data = copy.deepcopy(self.ledger)
        mutate(data)
        path = self.root / "ledger.json"
        path.write_text(json.dumps(data, ensure_ascii=True), encoding="utf-8")
        return path

    def test_repeated_generation_and_check_are_byte_identical(self):
        first = generate(ROOT / LEDGER_PATH, self.root)
        times = {path: (self.root / path).stat().st_mtime_ns for path in OUTPUT_PATHS}
        self.assertEqual(generate(ROOT / LEDGER_PATH, self.root), first)
        self.assertEqual(generate(ROOT / LEDGER_PATH, self.root, check=True), first)
        self.assertEqual(times, {path: (self.root / path).stat().st_mtime_ns for path in OUTPUT_PATHS})
        self.assertEqual(len(first), 5)
        self.assertEqual(len(self.ledger["objects"]), 99)
        rows = projected_rows(self.ledger["objects"])
        self.assertEqual(len(rows), 202)
        self.assertEqual(sum(row["review"]["generation_type"] == "resolved" for row in rows), 194)
        self.assertEqual(sum(row["review"]["generation_type"] == "withheld" for row in rows), 4)
        self.assertEqual(sum(row["review"]["generation_type"] == "excluded" for row in rows), 4)
        self.assertEqual(len(self.ledger["manual_only"]), 53)

    def test_read_table_has_exact_reviewed_scope_widths_and_raw_representation(self):
        rows = projected_rows(self.ledger["objects"])
        header = objects_header(rows)
        actual = re.findall(r"\{0x([0-9A-F]{4}), 0x([0-9A-F]{2}), ([124]), ReadRepresentation::(UNSIGNED|SIGNED|RAW), ReadEffect::(UNQUALIFIED|ACCEPTED_UNQUALIFIED), SourceScope::EDS_FAMILY_UNBOUND\}", header)
        # Literal address/shape oracle reviewed independently of the ledger and selection helpers.
        source_shapes = """
1000:00 4 UNSIGNED
1001:00 1 UNSIGNED
1003:00 1 UNSIGNED
1003:01 4 UNSIGNED
1003:02 4 UNSIGNED
1003:03 4 UNSIGNED
1003:04 4 UNSIGNED
1005:00 4 UNSIGNED
1009:00 2 UNSIGNED
100A:00 2 UNSIGNED
1014:00 4 UNSIGNED
1017:00 2 UNSIGNED
1018:00 1 UNSIGNED
1018:01 4 UNSIGNED
1018:02 4 UNSIGNED
1018:03 4 UNSIGNED
1200:00 1 UNSIGNED
1200:01 4 UNSIGNED
1200:02 4 UNSIGNED
2000:00 2 UNSIGNED
2001:00 2 UNSIGNED
2100:00 2 UNSIGNED
2101:00 2 UNSIGNED
2102:00 2 UNSIGNED
2200:00 2 UNSIGNED
2201:00 2 UNSIGNED
2202:00 2 UNSIGNED
2400:00 2 UNSIGNED
2400:01 2 UNSIGNED
2400:02 2 UNSIGNED
2400:03 2 UNSIGNED
2400:04 2 UNSIGNED
2400:05 2 UNSIGNED
2400:06 2 UNSIGNED
2400:07 2 UNSIGNED
2400:08 2 UNSIGNED
2400:0C 2 UNSIGNED
2400:0D 2 UNSIGNED
2400:0E 2 UNSIGNED
2400:0F 2 UNSIGNED
2401:00 2 UNSIGNED
2402:00 2 UNSIGNED
2403:00 2 UNSIGNED
2404:00 2 UNSIGNED
2405:00 2 UNSIGNED
2406:00 2 UNSIGNED
2407:00 2 UNSIGNED
2500:00 2 UNSIGNED
2501:00 2 UNSIGNED
2502:00 2 UNSIGNED
2503:00 2 UNSIGNED
2504:00 2 UNSIGNED
2505:00 2 UNSIGNED
2506:00 2 UNSIGNED
2507:00 2 UNSIGNED
2508:00 2 UNSIGNED
2509:00 2 UNSIGNED
250A:00 2 UNSIGNED
250B:00 2 UNSIGNED
250C:00 2 UNSIGNED
250D:00 2 UNSIGNED
250E:00 2 UNSIGNED
250F:00 2 UNSIGNED
2510:00 2 UNSIGNED
2511:00 2 UNSIGNED
2512:00 2 UNSIGNED
2513:00 2 UNSIGNED
2514:00 2 UNSIGNED
2515:00 2 UNSIGNED
2516:00 2 UNSIGNED
2517:00 2 UNSIGNED
2518:00 2 UNSIGNED
2519:00 2 UNSIGNED
251A:00 2 UNSIGNED
251B:00 2 UNSIGNED
251C:00 2 UNSIGNED
251D:00 2 UNSIGNED
251E:00 2 UNSIGNED
251F:00 2 UNSIGNED
2520:00 2 UNSIGNED
603F:00 2 UNSIGNED
6041:00 2 UNSIGNED
6061:00 1 RAW
6064:00 4 SIGNED
606C:00 4 SIGNED
607A:00 4 SIGNED
607C:00 4 SIGNED
607D:00 1 UNSIGNED
607D:01 4 SIGNED
607D:02 4 SIGNED
6081:00 4 UNSIGNED
6083:00 4 UNSIGNED
6084:00 4 UNSIGNED
6098:00 1 RAW
6099:00 1 UNSIGNED
6099:01 4 UNSIGNED
6099:02 4 UNSIGNED
609A:00 4 UNSIGNED
60FD:00 4 UNSIGNED
60FE:00 1 UNSIGNED
60FE:01 4 UNSIGNED
60FE:02 4 UNSIGNED
60FF:00 4 RAW
"""
        expected = {}
        for line in source_shapes.splitlines():
            if line:
                address, width, representation = line.split()
                index, sub = address.split(":")
                expected[(int(index, 16), int(sub, 16))] = (int(width), representation)
        # Original EDS PDO record shapes, independently of the generated declarations.
        for base in (0x1400, 0x1800):
            for record in range(base, base + 4):
                for sub, width in enumerate((1, 4, 1, 2, 1, 2)):
                    expected[(record, sub)] = (width, "UNSIGNED")
        for base in (0x1600, 0x1A00):
            for record in range(base, base + 4):
                for sub, width in enumerate((1, 4, 4, 4, 4)):
                    expected[(record, sub)] = (width, "UNSIGNED")
        expected[(0x2203, 0)] = (2, "UNSIGNED")
        expected[(0x605D, 0)] = (2, "SIGNED")
        expected[(0x2300, 0)] = (2, "UNSIGNED")
        expected[(0x2301, 0)] = (2, "UNSIGNED")
        expected[(0x2302, 0)] = (2, "UNSIGNED")
        self.assertEqual(len(expected), 196)
        self.assertEqual(len(actual), 196)
        self.assertEqual({(int(index, 16), int(sub, 16)): (int(width), sign)
                          for index, sub, width, sign, _ in actual}, expected)
        # DEC-1, transcribed from the repair audit. Every other row in this table stays unqualified.
        accepted = {(0x1000, 0), (0x1009, 0), (0x100A, 0), (0x1018, 0), (0x1018, 1), (0x1018, 2),
                    (0x1018, 3), (0x2000, 0), (0x2001, 0), (0x2100, 0), (0x2101, 0), (0x2102, 0),
                    (0x6041, 0), (0x6061, 0), (0x6064, 0), (0x606C, 0)}
        self.assertEqual({(int(index, 16), int(sub, 16)) for index, sub, _, _, effect in actual
                          if effect == "ACCEPTED_UNQUALIFIED"}, accepted)
        self.assertNotIn("REVIEWED_NON_CHANGING", header)
        self.assertIn("i < 196", header)
        self.assertNotIn("Catalogue.h", header)
        self.assertNotIn("OBJECT_6061_00", header)

    def test_read_coverage_and_ownership_are_reported_without_whole_object_claims(self):
        data = copy.deepcopy(self.ledger)
        for obj in data["objects"]:
            for row in obj["entries"]:
                row.pop("read_coverage", None)
        for row in (row for obj in data["objects"] for row in obj["entries"]
                    if row["key"] in ("0x1005:00", "0x6061:00")):
            row["read_coverage"] = dict(documented=True, implemented=True,
                                        host_tested=True, hardware_qualified=False)
        document = coverage_document(data, projected_rows(data["objects"]))
        self.assertIn("| Read shape descriptors | 196 |", document)
        self.assertIn("| Typed settings | 15 |", document)
        self.assertIn("| Typed heartbeat workflows | 1 | Explicit typed heartbeat scope only", document)
        self.assertIn("position_parameters_86c", document)
        self.assertIn("explicit_di_configuration_86c", document)
        self.assertIn("explicit_loop_mode_86c", document)
        self.assertIn("| Typed reads | 2 |", document)
        self.assertIn("| Read owner prompt | 19 |", document)
        self.assertIn("| Read owner prompt | 38 |", document)
        self.assertIn("| Read representation | RAW |", document)
        self.assertIn("| Read coverage D/I/H/Q | yes/yes/yes/no |", document)
        self.assertIn("| Semantic coverage D/I/H/Q | yes/no/no/no |", document)
        self.assertIn("pending Q20 probe", document)

    def test_tuning_source_shapes_never_generate_generic_write_permission(self):
        rows = projected_rows(self.ledger["objects"])
        header = objects_header(rows)
        for row in rows:
            if not 0x2500 <= row["index"] <= 0x2520:
                continue
            self.assertEqual(row["raw_fields"]["ObjectType"], "7")
            self.assertEqual(row["raw_fields"]["DataType"], "0x0006")
            self.assertEqual(row["raw_fields"]["AccessType"], "RW")
            self.assertEqual(row["raw_fields"]["PDOMapping"], "1")
            for field in ("low_limit_eds", "high_limit_eds", "default_eds"):
                self.assertIsNone(row[field])
            declaration = re.search(r"constexpr ObjectDescriptor OBJECT_{:04X}_00 = \{{(.*?)\}};".format(
                row["index"]), header, re.DOTALL).group(1)
            self.assertIn("ScalarType::U16, 2, false", declaration)
            self.assertIn("ReadEffect::UNQUALIFIED", declaration)
            self.assertIn("WritePolicy::" + ("QUALIFICATION_REQUIRED" if row["index"] == 0x2500
                                             else "FORBIDDEN"), declaration)
            self.assertNotIn("WritePolicy::ALLOWED", declaration)
            self.assertNotIn("WritePolicy::APPROVED", declaration)
        self.assertNotIn("canWrite", header)
        # Each withheld write's next evidence reaches the generated coverage, row by row.
        document = coverage_document(self.ledger, rows)
        tuning = [row for row in rows if 0x2500 <= row["index"] <= 0x2520]
        self.assertEqual(len(tuning), 33)
        for row in tuning:
            section = document.split("### {}\n".format(row["key"]), 1)[1].split("\n### ", 1)[0]
            self.assertIn(row["review"]["next_evidence"], section)
        self.assertEqual(document.count("| Typed setting scope | explicit_loop_mode_86c |"), 1)

    def test_stale_exact_bytes_fail_without_mutation(self):
        generate(ROOT / LEDGER_PATH, self.root)
        path = self.root / OUTPUT_PATHS[1]
        path.write_bytes(path.read_bytes().replace(b"ScalarType::U16", b"ScalarType::U32", 1))
        before = self.snapshot()
        with self.assertRaisesRegex(ValueError, "missing or stale.*Objects.h"):
            generate(ROOT / LEDGER_PATH, self.root, check=True)
        self.assertEqual(self.snapshot(), before)
        generate(ROOT / LEDGER_PATH, self.root)
        generate(ROOT / LEDGER_PATH, self.root, check=True)

    def test_line_ending_drift_is_stale(self):
        generate(ROOT / LEDGER_PATH, self.root)
        path = self.root / OUTPUT_PATHS[0]
        path.write_bytes(path.read_bytes().replace(b"\n", b"\r\n"))
        with self.assertRaisesRegex(ValueError, "missing or stale.*Types.h"):
            generate(ROOT / LEDGER_PATH, self.root, check=True)

    def test_autocrlf_checkout_preserves_every_generated_product(self):
        generate(ROOT / LEDGER_PATH, self.root)
        before = self.snapshot()
        (self.root / ".gitattributes").write_bytes((ROOT / ".gitattributes").read_bytes())

        def git(*arguments):
            subprocess.run(["git", "-c", "core.autocrlf=true", "-c", "core.safecrlf=false",
                            *arguments], cwd=self.root, check=True, capture_output=True,
                           timeout=30)

        git("init", "--quiet")
        git("add", "--", ".gitattributes", *OUTPUT_PATHS)
        for path in OUTPUT_PATHS:
            (self.root / path).unlink()
        git("checkout-index", "--all")
        for path in OUTPUT_PATHS:
            with self.subTest(path=path):
                self.assertEqual((self.root / path).read_bytes(), before[path])
        generate(ROOT / LEDGER_PATH, self.root, check=True)

    def test_missing_output_check_does_not_create_a_file(self):
        with self.assertRaisesRegex(ValueError, "missing or stale"):
            generate(ROOT / LEDGER_PATH, self.root / "absent", check=True)
        self.assertFalse((self.root / "absent").exists())

    def test_full_validation_failure_leaves_every_output_unchanged(self):
        generate(ROOT / LEDGER_PATH, self.root)
        before = self.snapshot()
        mutations = [
            lambda data: data["objects"][0]["entries"].append(copy.deepcopy(data["objects"][0]["entries"][0])),
            lambda data: data["objects"][0]["entries"][0].update(source_refs=[]),
            lambda data: data["objects"][0]["entries"][0]["type"].update(width_bytes=True),
            lambda data: data["objects"][0]["entries"][0]["review"].pop("generation_type"),
            lambda data: data["objects"][0]["entries"][0]["review"].update(generation_type="withheld"),
            lambda data: data["objects"][0]["entries"][0]["review"].update(gate_ids=["Q20"]),
            lambda data: data["conflicts"][0].update(resolution="resolved"),
        ]
        for mutate in mutations:
            with self.subTest(mutate=mutate):
                path = self.changed_ledger(mutate)
                with self.assertRaisesRegex(ValueError, "ledger validation failed"):
                    generate(path, self.root)
                self.assertEqual(self.snapshot(), before)

    def test_duplicate_json_member_fails_before_publication(self):
        generate(ROOT / LEDGER_PATH, self.root)
        before = self.snapshot()
        path = self.root / "duplicate.json"
        path.write_text('{"schema_version":2,"schema_version":2}', encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "duplicate JSON member"):
            generate(path, self.root)
        self.assertEqual(self.snapshot(), before)

    def test_render_failure_precedes_publication(self):
        generate(ROOT / LEDGER_PATH, self.root)
        before = self.snapshot()
        with patch("generate_lichuan_objects.catalogue_header", side_effect=ValueError("candidate failure")):
            with self.assertRaisesRegex(ValueError, "candidate failure"):
                generate(ROOT / LEDGER_PATH, self.root)
        self.assertEqual(self.snapshot(), before)

    def test_unencodable_source_text_does_not_publish_partial_outputs(self):
        generate(ROOT / LEDGER_PATH, self.root)
        before = self.snapshot()
        path = self.changed_ledger(lambda data: data["objects"][0]["entries"][0].update(
            units="unknown \ud800"))
        with self.assertRaises(UnicodeEncodeError):
            generate(path, self.root)
        self.assertEqual(self.snapshot(), before)

    def test_replacement_failure_rolls_back_existing_and_new_files(self):
        for existing in (False, True):
            with self.subTest(existing=existing):
                root = self.root / str(existing)
                outputs = {"a/header.h": b"first", "b/header.h": b"second", "report.md": b"third"}
                if existing:
                    publish({name: b"old" for name in outputs}, root)
                actual_replace = os.replace
                count = 0

                def fail_second(source, target):
                    nonlocal count
                    count += 1
                    if count == 2:
                        raise OSError("deliberate second replacement failure")
                    actual_replace(source, target)

                with patch("generate_lichuan_objects.os.replace", side_effect=fail_second):
                    with self.assertRaisesRegex(OSError, "deliberate second"):
                        publish(outputs, root)
                for name in outputs:
                    path = root / name
                    if existing:
                        self.assertEqual(path.read_bytes(), b"old")
                    else:
                        self.assertFalse(path.exists())
                self.assertEqual(list(root.glob(".lichuan-candidate-*")), [])

    def test_cli_source_validation_is_not_bypassed_by_external_output_root(self):
        result = subprocess.run([sys.executable, str(ROOT / "scripts/generate_lichuan_objects.py"),
                                 "--root", str(self.root / "output"),
                                 "--source-root", str(self.root / "no originals")],
                                capture_output=True, text=True, timeout=20, check=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("generation failed", result.stderr)
        self.assertFalse((self.root / "output").exists())

    def test_full_validator_rejects_generation_disposition_forgery(self):
        for key, value in (("0x6060:00", "resolved"), ("0x60FF:00", "resolved"),
                           ("0x2400:09", "resolved"), ("0x1009:00", "excluded")):
            data = copy.deepcopy(self.ledger)
            entry = next(entry for obj in data["objects"] for entry in obj["entries"] if entry["key"] == key)
            entry["review"]["generation_type"] = value
            self.assertTrue(any("generation type disposition" in error for error in validate_ledger(data)))

    def test_full_validator_and_generation_reject_accepted_list_forgery(self):
        def accept_fault_code(data):
            next(entry for obj in data["objects"] for entry in obj["entries"]
                 if entry["key"] == "0x603F:00")["read_disposition"] = "accepted_not_qualified"
        def drop_identity(data):
            del next(entry for obj in data["objects"] for entry in obj["entries"]
                     if entry["key"] == "0x1009:00")["read_disposition"]
        generate(ROOT / LEDGER_PATH, self.root)
        before = self.snapshot()
        for mutate in (accept_fault_code, drop_identity):
            with self.subTest(mutate=mutate.__name__):
                data = copy.deepcopy(self.ledger)
                mutate(data)
                self.assertTrue(any("read disposition must match" in error
                                    for error in validate_ledger(data)))
                with self.assertRaises(ValueError):
                    generate(self.changed_ledger(mutate), self.root)
                self.assertEqual(self.snapshot(), before)

    def test_coverage_preserves_model_specific_gates_and_family_binding(self):
        data = copy.deepcopy(self.ledger)
        for obj in data["objects"]:
            for row in obj["entries"]:
                row.pop("read_coverage", None)
                row.pop("setting_coverage", None)
        for row in data["manual_only"]:
            row.pop("operation_coverage", None)
        data["semantic_review"]["binding_policy"] = "Unique explicit binding policy marker"
        data["semantic_review"]["families"][0]["limitations"] = "Unique family capability limit marker"
        data["semantic_review"]["gates"][0]["models"] = ["Unique gate model marker"]
        document = coverage_document(data, projected_rows(data["objects"]))
        self.assertIn("Unique explicit binding policy marker", document)
        self.assertIn("Unique family capability limit marker", document)
        self.assertIn("Unique gate model marker", document)
        self.assertIn("| Models | Owners |", document)
        self.assertIn("| Typed reads | 0 |", document)
        self.assertIn("| Typed settings | 0 |", document)
        self.assertIn("| Action obligations with conditional public paths | 0 |", document)
        self.assertIn("| Other manual obligations with conditional public paths | 0 |", document)
        self.assertIn("| Typed heartbeat workflows | 0 |", document)

    def test_conditional_workflow_facets_do_not_promote_source_or_hardware_coverage(self):
        before = copy.deepcopy(self.ledger)
        document = coverage_document(self.ledger, projected_rows(self.ledger["objects"]))
        self.assertEqual(before, self.ledger)
        self.assertIn("| Action obligations with conditional public paths | 6 |", document)
        self.assertIn("| Other manual obligations with conditional public paths | 17 |", document)
        self.assertIn("| mode_selection | 20 | yes/yes/yes/no | Actions.h prepareModeSelect", document)
        self.assertIn("| normal_stop | 31 | yes/yes/yes/no |", document)
        self.assertIn("StopKind::HALT", document)
        self.assertIn("Original semantic gates and hardware qualification remain independent", document)
        for row in self.ledger["manual_only"]:
            self.assertFalse(row["coverage"]["implemented"])
            self.assertFalse(row["coverage"]["hardware_qualified"])

    def test_coverage_lists_all_three_source_rpdo1_words(self):
        document = coverage_document(self.ledger, projected_rows(self.ledger["objects"]))
        self.assertIn("default RPDO1 source words 0x60400010, 0x60ff0020, 0x60600008", document)
        self.assertIn("do not grant SDO reads of WO 6040/6060 or any ungated action", document)

    def test_pdo_header_preserves_independent_default_vectors_and_raw_conflicts(self):
        data = copy.deepcopy(self.ledger)
        before = copy.deepcopy(data)
        header = pdo_header(data["objects"], projected_rows(data["objects"]))
        self.assertEqual(data, before)
        self.assertIn("#include <MotorControlCAN/canopen/Pdo.h>", header)
        self.assertNotIn("Catalogue.h", header)
        self.assertNotIn("const char*", header)
        self.assertIn("profile.sets = 4", header)
        self.assertIn("profile.slots = 4", header)
        self.assertEqual(header.count("CANOPEN::PdoObject("), 12)
        for index in ("2100", "2101"):
            self.assertIn("PdoObject(0x" + index + ", 0x00, 2, CANOPEN::PdoSign::UNSIGNED, "
                          "CANOPEN::PdoRole::RAW, false, true)", header)
        for word in ("60400010", "60FF0020", "60600008", "607A0020", "60810020",
                     "60410010", "60FD0020", "60610008", "60640020", "606C0020"):
            self.assertIn("0x" + word + "u", header)
        for index, width in (("6060", 1), ("6061", 1), ("60FF", 4)):
            self.assertIn("PdoObject(0x" + index + ", 0x00, " + str(width) +
                          ", CANOPEN::PdoSign::RAW", header)
        self.assertIn("PdoObject(0x6064, 0x00, 4, CANOPEN::PdoSign::SIGNED, CANOPEN::PdoRole::ACTUAL", header)
        self.assertEqual(header.count("candidate.count = 0;"), 4)
        self.assertIn("output = candidate", header)

    def test_bad_pdo_metadata_cannot_publish_any_generated_output(self):
        generate(ROOT / LEDGER_PATH, self.root)
        before = self.snapshot()
        def mutate(data):
            target = next(entry for obj in data["objects"] for entry in obj["entries"]
                          if entry["key"] == "0x6061:00")
            target["review"]["pdo_observation"]["representation"] = "SIGNED"
        with self.assertRaisesRegex(ValueError, "PDO observation representation conflicts"):
            generate(self.changed_ledger(mutate), self.root)
        self.assertEqual(self.snapshot(), before)

    def test_generation_preserves_original_source_bytes_and_unqualified_policies(self):
        originals = list((ROOT / "docs/reference/vendor").glob("*"))
        before = {path: path.read_bytes() for path in originals if path.is_file()}
        ledger_before = (ROOT / LEDGER_PATH).read_bytes()
        generate(ROOT / LEDGER_PATH, self.root)
        self.assertEqual(before, {path: path.read_bytes() for path in before})
        self.assertEqual(ledger_before, (ROOT / LEDGER_PATH).read_bytes())
        self.assertIn("PdoPolicy::UNQUALIFIED", (self.root / OUTPUT_PATHS[1]).read_text(encoding="utf-8"))
        self.assertNotIn("OBJECT_6061_00", (self.root / OUTPUT_PATHS[1]).read_text(encoding="utf-8"))

    def test_coverage_preserves_each_documentary_disposition(self):
        document = coverage_document(self.ledger, projected_rows(self.ledger["objects"]))
        for row in projected_rows(self.ledger["objects"]):
            section = document.split("### " + row["key"] + "\n", 1)[1].split("\n### ", 1)[0]
            self.assertIn("| Documentary disposition | " + row["disposition"] + " |", section)


if __name__ == "__main__":
    unittest.main()
