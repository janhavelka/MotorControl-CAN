# 11 — Console and mixed-profile integration

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Needs the implemented subsets of 02b-10 and, for item 2, prompt
[64](../64_common_axis_interface.md); package work follows prompt [65](../65_application_package.md) and node
tables prompt [75](../75_runtime_node_table.md). Owns EP-D20. Reinspect landed Lichuan and other family changes
before extending the 02b seams.

## Work

1. Audit the `epos4` family and every route delivered in 03-10 against the [CLI contract](../../cli_contract.md)
   and the [API/CLI map](../../api_cli_mapping.md). Existing top-level verbs keep their Lichuan meaning; there is no
   modal profile selector. Every route calls the installed public API; no conversion, word encoding or motion
   workaround lives only in a console handler, a Python runner or a HIL path.
2. After prompt 64, implement EPOS4's row of the common axis interface: common verbs (`read`, `enable`,
   `motor-release`, `moveto`, `moveby`, `move`, `velocity`, `home`, `stop`, `alarm-clear`) dispatch by the target
   axis's bound profile with unchanged grammar and units, and refuse an unsupported capability before admission
   with the EPOS4 reason. Pass prompt 64's session and owner tests; add no second session.
3. Arduino and native ESP-IDF compile the same application, owner and console; platform sources provide clock,
   transport and startup only. Build every affected Arduino and IDF target with the pinned toolchains.
4. Shared bus with another CANopen family (the default is one protocol domain per interface; both families are
   CANopen, so this is an identifier plan, not prompt 63's mixed-protocol work):
   - one bit rate for all nodes; EPOS4 automatic detection needs a fixed-rate node and host frames first (EPAN
     p57, p71); distinct node IDs; DIP and `2000` facts recorded per node (stage 10);
   - a table of every identifier on the bus per node (NMT, SYNC, EMCY, TPDO/RPDO, SDO, heartbeat, LSS) from
     read-back records, rejecting overlap; no frame from any producer on an EPOS4 TxPDO identifier (0x8150,
     EPFW p277), so a bus monitor must be listen-only;
   - one SYNC producer, the host; a SYNC period chosen for EPOS4 cyclic modes changes the load and the
     synchronous PDO timing of the other nodes and needs their own evidence and a measured bus load;
   - NMT commands address the bound node only; no broadcast (node 0) on a mixed bus;
   - an EPOS4 heartbeat consumer (`1016`) watching the host needs the host's producer; that producer is an
     application setting, not a profile default.
   Different node numbers alone do not prove a safe shared bus.
5. EP-D20: X11 and X12 are both labelled CAN with identical pinout and cables (EPHW pp26, 38), but internal
   paralleling and a single controller are not stated. Wiring guidance claims neither; the fixture records it.
6. Storage: size request, event, result and cache storage for the largest EPOS4 operations (segmented `1008` and
   `2100:01` uploads, PDO remap sequences, cyclic leases); keep fixed caller-owned storage; measure RAM, stack and
   flash differences against the recorded baseline.
7. Discovery: bounded probes only at declared nodes through the 02b probe; no global CAN-ID sweep and no probe
   with another family's frames; an EPOS4 identity read is an explicit operation; `profile list`, `caps` and
   `help` claim no detection. Runtime node entries (prompt 75) record profile `maxon_epos4`, role and the expected
   order-number row; a monitor-only EPOS4 node is observed passively.
8. Diagnostics: copied debug traffic is labelled by the admitted profile; an unassociated frame stays raw; passive
   observers never consume owner RX or block protocol progress under console pressure.
9. Python: extend `scripts/console_jsonl.py` profile validation and the runner modules for the `epos4` family with
   offline parser tests; no second motion path in Python; no replay of uncertain commands.
10. FieldCore-node read-only: record which EPOS4 facts a consumer needs (profile id, row, units, capability
    refusals) without importing its types or changing it.

## Deliver

`MaxonEpos4Console` extensions, EPOS4 rows of the axis table, `test/maxon_epos4_scan_test.cpp`, mixed-profile
owner and console cases in `test/maxon_epos4_app_test.cpp`, the identifier-plan check and its test, Python
module and tests, measured resources, coverage, CLI map, firmware guide notes; report `maxon_epos4_11.md`.

## Acceptance

Tests run a Lichuan axis and an EPOS4 axis through one owner: profile changes with work pending, wrong-target
frames, a frame on an EPOS4 TxPDO identifier rejected by the plan, fair scheduling, urgent stop on either axis,
late replies, console saturation and exact API/CLI parity. All affected Arduino and IDF targets build; quick and
full verification and exact-final-commit CI pass for all required jobs. Flashing is not needed to prove
compilation; if an image reaches an authorized board, run the short existing-profile regression and never send
EPOS4 frames to the CL86-C bench. Hardware NOT RUN.
