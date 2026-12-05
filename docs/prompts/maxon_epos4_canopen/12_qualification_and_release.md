# 12B — EPOS4 qualification and release reconciliation

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Software closeout is actionable without hardware; physical work requires an identified,
available and authorized EPOS4 fixture. The CL86-C bench is not that fixture.

## Work

### Software closeout

1. Reconcile every ledger row, `manual_only` function and EP-D01..EP-D28 against the callable APIs, console
   routes and tests. Mark missing code separately from unresolved device behavior, gated firmware, unavailable
   fixtures, excluded rows (EtherCAT, IDX, analog set value) and unsupported modes (profile torque, velocity mode,
   interpolated position).
2. Check EP-G01..EP-G10 one by one: resolved with cited evidence, still open with the exact missing fact, or not
   applicable to the released scope. An open gate keeps its dependent claim out of the release notes.
3. Exercise clean source, install and PlatformIO packages, standalone headers, C++11/C++17/no-RTTI consumers,
   codec-only linking without catalogue strings, core-only, Lichuan-only, EPOS4-only and combined consumers, and
   the multidrive contrast test. Prove that no maxon file enters any package. Verify the exact final commit through
   all required CI jobs.
4. Update README, profile and discovery contracts, `docs/maxon_epos4_coverage.md`, CLI contract, API/CLI map,
   backlog, roadmap and release notes to the actual supported subset by order-number row and firmware. Keep the
   test-only EPOS4 contrast fixtures distinct from the profile. Choose any version under the real release policy;
   writing release notes authorizes no tag or publication.
5. Audit demonstrated reuse: the S3 and S8 decisions, one settings context, the shared PDO, SYNC and NMT services.
   Remove accidental duplicate implementations introduced by this profile while keeping distinct device semantics,
   then re-run the affected profile and installed tests.

### Physical qualification when the fixture exists

Begin with [12A first-contact questions](12a_first_contact.md) as soon as the relevant routes and fixture exist;
they do not wait for software closeout and grant no authorization. This stage qualifies the resulting named
subset; it does not execute every research question automatically.

1. Record order number and nameplate, hardware and firmware read-out, the exported EDS hash, motor, sensor, gear
   and brake, STO arrangement, supply, wiring, DIP switches, node and bit rate, transceiver, board, image, shaft and
   load condition and the authorization. A row or firmware not read from the specimen is not qualified.
2. Begin with non-changing reads and retained raw frames; then the explicit enable and stop prerequisites with a
   restoration plan; then small finite PPM moves, halt, quick stop with its energized hold, release with the read
   `605B`/`605C` reaction, and PVM runs with their expiry stop. Measure scale and direction against an independent
   observation before any physical-unit claim.
3. Host-loss behavior (`1016`, `1029`, `6007`, 0x8130 and its Reset Communication recovery), PDO/SYNC timing and
   cyclic modes each need their own bounded plan. CST needs set motor data and a bounded current. Homing needs the
   actual switches, index or end stop; persistence and communication changes need actual restart control.
4. Deliberate wire faults and lost-acknowledgement scenarios preserve no-replay and need an explicit bounded plan.
   No unbounded run, moving link-loss test or unattended soak is implied by this stage.
5. If a case fails, preserve it, reproduce deliberately within the authorization and keep bounded diagnostics.
   After a proper fix, rerun the original case and a short regression. Leave an investigation open with the exact
   missing measurement when the distinguishing evidence is absent.

## Deliver

- A matrix by order-number row, hardware word, firmware, sensor configuration and operation: documented,
  implemented, host-tested, firmware-built, hardware-tested, unsupported and unresolved, with the EP-G gate state.
- Updated user documentation and release notes for the actual subset; local and CI results; any hardware report
  with raw evidence under `docs/bench/` and its restoration outcome; report `maxon_epos4_12b.md`; PROGRESS rows.

## Acceptance

Every ledger row and EP-D/EP-G identifier has a final disposition with evidence; package checks prove that no
vendor file ships; CI passes on the exact final commit. No claim labels the family, another row, another
firmware or IDX qualified from one specimen. Completed implementation stages are archived only after the
remaining qualification obligations move to the maintained backlog. Without hardware, the software closeout is
truthful and physical qualification stays explicitly open.
