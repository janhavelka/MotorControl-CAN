# P7 Coverage audit and missing functions

[Driver index](README.md) · [Common rules](../COMMON.md) · [Version 2](../archive/v2/README.md) 47 and 48 plus all completed API work

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

Start here. Reuse the [object ledger](../../reference/lichuan_objects.json),
[operations](../../reference/lichuan_operations.json), [generated catalogue](../../reference/lichuan_generated.md)
and [coverage](../../coverage.md). Read the [drive](../../audit/2026-12-18_cl86_drive.md)
and [CANopen](../../audit/2026-12-18_cl86_canopen.md) audits before checking
the cited originals. The target is CL86-C on the measured firmware. Preserve
the four withheld declarations and four reserved entries in the accounting.
Use [audit findings 1–3](AUDIT.md) to check the validation gaps. Until
P3 and P5 correct the address and reset summaries, use the raw records
identified in findings 8 and 13.

### Inventory at 30b976e4

Each index and its children have one lead. Expand the inclusive hex ranges
against the ledger and use the exact entry keys (for example `0x605D:00`)
and `manual_only` names. Keep the v2 owner fields for provenance.
Each use of a shared controlword or status bit needs its own evidence.
Assignment grants no permission to access a device.

| Lead | EDS indexes in hex | Indexes | Entries | Manual items |
| --- | --- | ---: | ---: | ---: |
| P7 | 1000, 1009, 100A, 1018, 2000, 2001 | 6 | 9 | 6 |
| P1 | 2100, 6040, 6041, 605D, 6060, 6061 | 6 | 6 | 6 |
| P2 | 2200–2201, 6064, 606C, 607A, 6081, 6083–6084, 60FF | 9 | 9 | 9 |
| P3 | 1017, 1200, 2203, 2300 | 4 | 6 | 5 |
| P5 | 1001, 1003, 1014, 2301–2302, 603F | 6 | 10 | 5 |
| P4 | 1005, 1400–1403, 1600–1603, 1800–1803, 1A00–1A03 | 17 | 89 | 0 |
| P6 | 2101–2102, 2202, 2400–2407, 2500–2520, 607C–607D, 6098–609A, 60FD–60FE | 51 | 73 | 22 |
| Total | All retained EDS indexes | 99 | 202 | 53 |

Manual assignments use names so that reordering the ledger preserves ownership.

- P7 — `termination_and_cabling`, `product_protocol_and_geometry`,
  `supply_voltage_applicability`, `status_interpretation_57`,
  `output_terminal_labels_57`, `supply_voltage_applicability_57`.
- P1 — `mode_selection`, `enable_transition`, `normal_stop`, `emergency_stop`,
  `status_interpretation`, `motion_monitor`.
- P2 — `position_parameters`, `position_trigger`, `position_update_policy`,
  `position_coordinate_mode`, `position_transition_examples`,
  `velocity_parameters`, `velocity_start_order`, `default_direction`,
  `subdivision_and_position_scale`.
- P3 — `save_parameters`, `restore_factory_parameters`, `software_node_setting`,
  `dip_node_selection`, `dip_bitrate_selection`.
- P5 — `clear_current_position`, `fault_reset_controlword`, `fault_reset_vendor_object`,
  `error_codes`, `led_alarm_and_reset_class`.
- P6 — `homing_parameters`, `homing_negative_limit_17`, `homing_positive_limit_18`,
  `homing_positive_origin_24`, `homing_negative_origin_29`, `homing_trigger_and_interrupt`,
  `homing_status`, `digital_input_observation`, `digital_output_observation`,
  `software_limit_enable`, `input_polarity`, `input_function_assignment`, `input_filter`,
  `output_polarity`, `output_function_assignment`, `user_output_command_and_mask`,
  `brake_output_wiring`, `drive_loop_mode`, `encoder_resolution`, `current_settings`,
  `tuning_settings`, `electrical_input_output_contract`.

## Work

1. Verify model, firmware, identity dialect, units, widths, access, command
   side effects and conflicts using the original PDFs and EDS. Record
   page, section, firmware and raw evidence. Treat supply, wiring and
   termination as fixture facts. Keep 57C exclusions explicit. Connector
   troubleshooting is outside scope. Retain D18's explicit model binding.
   Check the [identity tests](../../../test/reads_test.cpp) for the measured
   one-byte `1009/100A` replies against U16 declarations and raw `1018:00=5`.
   Do not probe an undeclared serial number or infer a unit from a shared tuple.
2. For each applicable entry and manual procedure, trace the typed call,
   checked result, public example or console route, registered behavioral
   test and capture. Include services without a unique object, such as
   discovery, NMT, heartbeat, EMCY, PDO and SYNC.
   Record missing links for the lead package with the next test or measurement.
   Identify the transfer or refusal, order, state and completion the test
   actually asserts. Separate restricted `2300` upload, save, factory restore
   and cold survival. Cross-check P4's profile and CANopen services separately.
   A descriptor or prerequisite read cannot satisfy a standalone getter.
   Assign a missing applicable call and its test to the lead package.
   Lack of a public call alone cannot justify excluding the function.
3. Run the existing checks below and review their scope before accepting
   the inventory.
   In [coverage](../../coverage.md), date historical counts and reconcile
   the prompt 46 summary and R13 with current checker output. Correct R06's
   claim that no alarm clear ran and the empty node-setting trial row from
   the [fault inventory](../../reports/prompt_50_fault_evidence.json) and
   [December trials](../../bench/20261210-attended/README.md).
   Retain the ledger's [December readback correction](../../audit/2026-12-18_cl86_drive.md#results-and-what-still-needs-evidence)
   for `60FE:01/02`. A two-byte zero count did not prevent child reads.
   At the audit, 193 reads, 15 settings and 23 manual workflows had implementation
   claims. The 92 blocked setting or workflow rows overlap action coverage.
   Keep the four hardware counts separate and preserve the schema's restriction
   on workflow promotion. Link measurements without inferring a completion rate.
4. Update the existing ledger, operation map and coverage links. Fix small
   confirmed gaps. For [I04](../../backlog.md), verify P1 owns signed
   I16 `605D` and P5 owns U16 `2301` and `2302` under [Q20](../../device_conflicts.md).
   Cross-check the assignments against the receiving prompts and any existing
   package reports. P1 and P5 report a checked standalone read or the precise
   blocker when they run. P7 need not wait for those reports.
5. Record documentation, implementation, host tests and physical observations
   independently for each read, write and effect. Name the fixture and scope
   for an observation, even if ordinary use remains blocked. Distinguish
   supported and experimental procedures, missing evidence and exclusions.

### Validator acceptance

All [five false passes](AUDIT.md#2-p7-validators-accept-incorrect-evidence-links)
were reproduced on copies at `93de79fb` and now have regression tests.
Run the cases below and add negative and positive controls for any gaps.

- In the [operation checker](../../../scripts/check_lichuan_operations.py)
  and [tests](../../../test/lichuan_operations_test.py), reject a save bound
  to `Actions.prepareStop` and a `607A` read borrowing the tuning binding
  (`read["33"]` replaced by `read["22"]`). Also substitute the factory restore
  binding for save within `Persistence`. Reject that swap even though the
  family matches. Also reject an identity-only binding for the whole
  `read["19"]` group and `setting["21"]` substituted for `setting["20"]`.
  The checker matches calls to registered tests and checks selected variants
  in reachable scenarios. Read and run the tests. Verify the actual transfer,
  refusal and result for each key, including both stops and both alarm resets.
  For position staging, check both move paths as well as the arithmetic helper.
- `ledger_bindings.operation` now lists the public calls for each v2 owner
  of an implemented manual workflow. The former placeholders for 18, 19, 21,
  22 and 38 had no such claims. Their read, setting and service obligations
  remain. Reject missing or extra owners, changed calls and an empty index.
  Any future EDS workflow claim needs its own entry and test.
- Keep the [prompt checker](../../../scripts/check_promptset.py) and its
  [tests](../../../scripts/check_promptset_test.py) comparing the expanded
  allocation with ledger keys, reviewed leads and per-package counts. Reject
  duplicate `1009` in place of `100A` and omission of `supply_voltage_applicability_57`
  (formerly item 53) independently. Check ownership even when counts
  match. Swap `605D` with `603F` and, separately, `save_parameters` with
  `clear_current_position`. Reject both. Accept a reordered ledger.
- Require the exact `docs/reports/Pn.md` for each `COMPLETE` row and a
  bench reference identified in that package's report. For P7 and P8,
  separately reject report 31 and a bench index absent from the sample report.
  Review the linked trial and scope by hand. P7 can cite retained captures.
  P8 needs evidence from its actual consumer.

## Exit

Check source hashes and regenerate affected outputs. Run
`python scripts/check_promptset.py`, `python scripts/check_promptset_test.py`,
`python scripts/generate_lichuan_objects.py --check` and
`python scripts/check_lichuan_operations.py --json`. Inspect the coverage
and pending rows, including the remaining I04 keys. Run `lichuan_operations_contract`,
`ledger_validator_contract`, `reads`, `api_ownership` and `multidrive_contract`.

Account for every entry and semantic key once, with cross-references for
shared use. List exact gaps and responsible packages. The inventory can
close before hardware runs. Later measurements update their own rows.
Treat additional drive models as separate products.
