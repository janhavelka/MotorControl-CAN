# 11 — Console and mixed-profile integration

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs the implemented subsets of 02b-10 and, for item 2, prompt
[64](../../archive/v2/64_common_axis_interface.md) (software implemented, `066158a5`); package work follows prompt
[65](../../archive/v2/65_application_package.md) (software implemented, `ff96e72f`), node tables prompt
[75](../../archive/v2/75_runtime_node_table.md), the identifier check prompt [63](../../archive/v2/63_mixed_protocols.md), and RPDO frames
stay prompt [61](../../archive/v2/61_drive_configuration.md)'s one-shot `admitRpdo`. Owns EP-D20. Reinspect landed Lichuan and
other family changes before extending the 02b seams. Each shared change below (console read path, identifier
check, `RuntimeNodeEntry`) follows the [canopen_shared README](../canopen_shared/README.md) claim protocol:
recheck its table and the Git log, extend a claimed or landed change or wait, otherwise record the claim before
the first shared edit.

## Work

1. The `epos4` console and common-verb dispatch stay Blocked (02b item 9) until the console read path is
   profile-neutral: `examples/common/ProbeApp.h` `requestOrdinaryRead` takes `LICHUAN_C::ReadKind`. This stage
   makes it profile-neutral as a shared change with Lichuan regressions. Until then every stage delivers its API
   and tests and records its console routes Blocked. Once unblocked, audit the `epos4` family and every route
   delivered in 03-10 against the [CLI contract](../../../cli_contract.md) and the
   [API/CLI map](../../../api_cli_mapping.md). Existing top-level verbs keep their Lichuan meaning; there is no
   modal profile selector. Every route calls the installed public API; no conversion, word encoding or motion
   workaround lives only in a console handler, a Python runner or a HIL path.
2. Prompt 64 landed `AxisSession` with one immutable `AxisProfileTable` per profile (`supports`, `prepare`,
   `service`, `inspect`, `getFeedback`, `getMode`). Implement EPOS4's table for the `AxisOperation` values it
   supports. The common verbs `read` (feedback and mode), `enable`, `motor-release`, `moveto`, `moveby`, `move`,
   `velocity`, `home` and `stop` dispatch through it by the target axis's bound profile with unchanged grammar
   and units, and refuse an unsupported capability before admission with the EPOS4 reason. `alarm-clear` and
   `read identity|config|state` have no `AxisOperation` and stay `epos4` routes unless a main-sequence change adds
   them. Pass prompt 64's session and owner tests; add no second session.
3. Arduino and native ESP-IDF compile the same application, owner and console; platform sources provide clock,
   transport and startup only. Build every affected Arduino and IDF target with the pinned toolchains. Packages
   follow prompt 65's layout: an EPOS4 axis profile or session for the bus package goes into `packaging/bus` and
   is checked by `test/bus_package.py`; `library.json` and `scripts/check_repository.py` `EXPORTS` stay unchanged.
4. CANopen identifier check for a bus shared with another CANopen family. The default is one protocol domain per
   interface. The same-domain analysis is canopen_shared 02's recorded analysis (node IDs, configured COB-IDs,
   bit rate, NMT-broadcast and SYNC effects on both families), not a copy of `IdentifierPlan`. The check extends
   prompt 63's `adapters/owner/IdentifierPlan.h` and reuses the owner's configured-route scan
   (`CanBusOwner::syncRoutesCompatible`, prompt 63 report), or extends the check another family claimed or
   landed; it is never a family copy. It lands in its own commit before stage 09 admits a Start or COB-ID change.
   With a raw domain on the interface, EPOS4 consumes S9 and reruns `mixed_protocol`, and the contract's write
   preflight refuses `2000` and `2001`.
   - one bit rate for all nodes; EPOS4 automatic detection needs a fixed-rate node and host frames first (EPAN
     p57, p71); distinct node IDs; DIP, pin and `2000` facts recorded per node (stage 10);
   - a table of every identifier on the bus per node (NMT, SYNC, EMCY, TPDO/RPDO, SDO, heartbeat, LSS) from
     read-back records, rejecting overlap; no frame from any producer on an EPOS4 TxPDO identifier (0x8150,
     EPFW p277), so a bus monitor must be listen-only;
   - one SYNC producer, the host, under S13 (stage 09 item 7); a SYNC period chosen for EPOS4 cyclic modes
     changes the load and the synchronous PDO timing of the other nodes and needs their own evidence and a
     measured bus load;
   - NMT commands address the bound node only; a node-0 command passes S13's NMT-broadcast admission and stage
     09's rows for every included node, and none is sent on a mixed bus without the recorded analysis;
   - an EPOS4 heartbeat consumer (`1016`) watching the host needs the owner's S11 producer, configured by the
     application (stage 09 item 9); S11 has not landed;
   - no USB or RS232 gateway session (for example EPOS Studio) is active while the host owns the bus (EPFW p62;
     EPCOM p45), under the contract's ownership premise.
   Different node numbers alone do not prove a safe shared bus.
5. EP-D20: X11 and X12 are both labelled CAN with identical pinout and cables (EPHW pp26, 38), but internal
   paralleling and a single controller are not stated. Wiring guidance claims neither; the fixture records it.
6. Storage: size request, event, result and cache storage for the largest EPOS4 operations (segmented `1008` and
   `2100:01` uploads, PDO remap sequences, cyclic leases); keep fixed caller-owned storage; measure RAM, stack and
   flash differences against the recorded baseline.
7. Discovery: bounded probes only at declared nodes through the 02b probe; no global CAN-ID sweep and no probe
   with another family's frames; an EPOS4 identity read is an explicit operation; `profile list`, `caps` and
   `help` claim no detection. Runtime node entries (prompt 75) record profile `maxon_epos4`, role and the expected
   order-number row; a monitor-only EPOS4 node is observed passively. `RuntimeNodeEntry::expectedIdentity` is
   Lichuan-typed (`LICHUAN_C::IdentityValues`): generalize it as a shared change with Lichuan regressions, or keep
   a family record keyed to the entry.
8. Diagnostics: copied debug traffic is labelled by the admitted profile; an unassociated frame stays raw; passive
   observers never consume owner RX or block protocol progress under console pressure.
9. Python: extend `scripts/console_jsonl.py` profile validation and the runner modules for the `epos4` family with
   offline parser tests; no second motion path in Python; no replay of uncertain commands.
10. FieldCore-node read-only: record which EPOS4 facts a consumer needs (profile id, row, units, capability
    refusals) without importing its types or changing it.

## Deliver

`MaxonEpos4Console` extensions once item 1 unblocks the console, EPOS4's `AxisProfileTable`,
`test/maxon_epos4_scan_test.cpp`, mixed-profile owner and console cases in `test/maxon_epos4_app_test.cpp`, the
CANopen identifier check as an `IdentifierPlan.h` extension and its test, Python module and tests, measured
resources, coverage, CLI map, firmware guide notes; report `maxon_epos4_canopen_11.md`.

## Acceptance

Tests run a Lichuan axis and an EPOS4 axis on separate interfaces (owner and transport each) with independent
stops, caches and results, and `multidrive_contract_test.cpp` unchanged. On one interface, reservations conflict
on the same bus and node whatever the label, and the unanalysed shared domain is refused (negative tests). With
the recorded analysis, one-interface cases add profile changes with work pending, wrong-target frames, a frame on
an EPOS4 TxPDO identifier rejected by the check, fair scheduling, urgent stop on either axis, late replies, console
saturation and exact API/CLI parity. Unsupported common verbs refuse before admission. All affected Arduino and
IDF targets build; `test/bus_package.py`, quick and full verification and exact-final-commit CI pass for all
required jobs. Flashing is not needed to prove compilation; if an image reaches an authorized board, run the short
existing-profile regression and never send EPOS4 frames to the CL86-C bench. Hardware NOT RUN.
