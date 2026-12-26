# 12B — EPOS4 qualification and release reconciliation

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Software closeout is actionable without hardware; physical work requires an identified,
available and authorized EPOS4 fixture and follows [COMMON](../../COMMON.md)'s current bench rules. The CL86-C bench
is not that fixture.

## Work

### Software closeout

1. Reconcile every ledger row, `manual_only` function and EP-D01..EP-D34 (with any later review entry) against
   the callable APIs, console routes and tests. Mark missing code separately from unresolved device behavior,
   gated firmware, unavailable fixtures, `excluded` functions (EtherCAT, IDX, analog set value including `3161`
   values 8 and 9, touch probe, RS232/USB, program control, auto-tuning) and unsupported modes (profile torque,
   velocity mode, interpolated position).
2. Check EP-G01..EP-G10 one by one: resolved with cited evidence, still open with the exact missing fact, or not
   applicable to the released scope. EP-G01 is closed by the owner decision of 2026-12-05 (`c16add68`): keep the
   originals and extracts local-only and the rights note. An open gate keeps its dependent claim out of the
   release notes.
3. Reconcile the remaining dependencies and policies:
   - Seams: S11 (host heartbeat), S13 (SYNC and NMT effects) and S14 (RPDO data) landed, claimed or still
     blocking, with the operations each keeps `UNSUPPORTED` or Blocked (host `1016` entries, SYNC, NMT, CSP, CSV,
     CST). S4 and S5 (prompts 64 and 65): state whether the `epos4` console and common-verb dispatch are still
     Blocked on the Lichuan-typed console read path.
   - Settable guards and their defaults (contract and stage 10): configuration quiescence, NMT and restart
     admission without torque, foreign SDO/NMT detection, single-master and the PDO-persistence guard on;
     "reviewed firmware
     only" off. Release notes state each default and that a result names a guard that was off.
   - Firmware: each 03 item 3 gate refuses only its own operation; other software words run as firmware
     unqualified under the 0x0180 row, with declared and observed identities in every result.
4. Exercise clean source, install and PlatformIO packages, the bus package (`test/bus_package.py`), standalone
   headers, C++11/C++17/no-RTTI consumers, codec-only linking without catalogue strings, core-only, Lichuan-only,
   EPOS4-only and combined consumers, and the multidrive contrast test. Prove that no maxon file enters any
   package. Verify the exact final commit through all required CI jobs.
5. Update README, profile and discovery contracts, `docs/maxon_epos4_coverage.md`, CLI contract, API/CLI map,
   backlog, roadmap and release notes to the actual supported subset by order-number row and firmware. Keep the
   test-only EPOS4 contrast fixtures distinct from the profile. Choose any version under the real release policy;
   writing release notes authorizes no tag or publication.
6. Audit demonstrated reuse: the S3 and S8 decisions, one settings context, the shared PDO, SYNC and NMT
   services, prompt 64's `AxisSession` with EPOS4's `AxisProfileTable`, host RPDO frames only through prompt 61's
   `CanBusOwner::admitRpdo` as extended by S14 (no family raw transmitter), and the CANopen identifier check as an
   extension of `adapters/owner/IdentifierPlan.h`, not a copy. Remove accidental duplicate implementations
   introduced by this profile while keeping distinct device semantics, then re-run the affected profile and
   installed tests.

### Physical qualification when the fixture exists

Begin with [12A first-contact questions](12a_first_contact.md) as soon as their evidence paths and the fixture
exist; they do not wait for software closeout, grant no authorization and open no gate. This stage reviews their
evidence and qualifies the resulting named subset; it does not execute every research question automatically.

1. Record order number and nameplate, hardware and firmware read-out, the exported EDS hash, motor, sensor, gear
   and brake, STO arrangement, supply, wiring, node-ID and bit-rate setting (DIP switches or Module pins), node
   and bit rate, transceiver, board, image, shaft and load condition and the authorization. A row or firmware not
   read from the specimen is not qualified.
2. Begin with non-changing reads and retained raw frames; then the explicit enable and stop prerequisites with a
   restoration plan. Check small finite PPM moves, halt, quick stop with the drive still enabled, release
   with the read `605B`/`605C` reaction, and PVM runs with their expiry stop. Record post-ramp behavior
   separately (EP-G07). Measure scale and direction independently before any physical-unit claim.
3. Host-loss behavior (`1016`, `1029`, `6007`, `605B`, 0x8130 and stage 09's Reset Communication recovery
   composite), PDO/SYNC timing and cyclic modes each need their own bounded plan and their landed seams. CST needs
   set motor data and a bounded current. Homing needs the actual switches, index or end stop; persistence and
   communication changes need actual restart control.
4. Deliberate wire faults and lost-acknowledgement scenarios preserve no-replay and need an explicit bounded plan.
   No unbounded run, moving link-loss test or unattended soak is implied by this stage.
5. If a case fails, preserve it, reproduce deliberately within the authorization and keep bounded diagnostics.
   After a proper fix, rerun the original case and a short regression. Leave an investigation open with the exact
   missing measurement when the distinguishing evidence is absent.

## Deliver

- A matrix by order-number row, hardware word, firmware, sensor configuration and operation: documented,
  implemented, host-tested, firmware-built, hardware-tested, excluded, unsupported and unresolved, with the EP-G
  gate state, the seam state and the guard defaults.
- Updated user documentation and release notes for the actual subset; local and CI results; any hardware report
  with raw evidence under `docs/bench/` and its restoration outcome; report `maxon_epos4_canopen_12b.md`;
  PROGRESS rows.

## Acceptance

Every ledger row and EP-D/EP-G identifier has a final disposition with evidence; package checks prove that no
vendor file ships; CI passes on the exact final commit. No claim labels the family, another row, another
firmware or IDX qualified from one specimen, and no 12A result counts as qualification without this stage's
review. Completed implementation stages are archived only after the remaining qualification obligations move to
the maintained backlog. Without hardware, the software closeout is truthful and physical qualification stays
explicitly open.
