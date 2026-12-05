# 02b — Profile registration and console family

Execute this stage under the [execution contract](execution_contract.md).
Status: NOT STARTED. Apply the [profile integration contract](../canopen_shared/02_profile_integration_contract.md)
after 02's checks pass. Land or extend seams S1; S2 with the S3, S10 and S13 default denies in the same commit; and
S6 (S7 landed or was extended in 02). No identity outcome exists at 02b, so identity-dependent routes are
unavailable. Commit tooling, core/profile and application/console changes separately, each tested.

Every seam item below follows the claim protocol of the [canopen_shared README](../canopen_shared/README.md):
recheck the seam table and Git log; if the seam is claimed or landed, extend it or wait; otherwise record the claim
(lead, stage, date) in that README before the first shared edit. This set holds no pre-assigned seam.

## Work

1. Reread the canopen_shared 01 record from stage 01 against the current HEAD; record deltas. Read the current
   `src/Discovery.cpp`, `Endpoint.h`, `SdoClient`, `CanBusOwner`, `ProbeConsole.cpp`, `ProbeConsoleText.h`,
   `ProbeApp.h`, `scripts/console_jsonl.py`, `scripts/s2_console.py` and their tests; do not apply line numbers
   from older reports.
2. Seam S1: append `Manufacturer::MAXON` and `DriveProfile::MAXON_EPOS4` (value per item 3) and one finite
   inventory row with `profileId` `maxon_epos4`. `DiscoveryCapabilities.nonChanging`, `exactModel` and `firmware`
   stay false. Node bounds 1..127 from `2000` (EPFW p124). Record per row how the node ID is set: on the Compact
   50/5 CAN 541718 (CB 534133) only, DIP switches SW1 1-5 set 1..31 and override `2000`, and the factory setting
   is node 1 with automatic bit-rate detection (EPHW pp41-43); the Module 50/5 534130 takes node ID and automatic
   bit-rate detection from motherboard pins B29-B34 (EPHW pp23-24, 73-74); every other row needs its own hardware
   reference before such a claim. Node 255 (unconfigured, the `2000` default from firmware 0x0170, EPRN p4)
   stays in initialization answering only LSS (EPFW p124; EPCOM p32, p35). No node or bit rate is assumed for a
   binding; the application declares both.
3. Seams S1 and S2 as canopen_shared 02 "Profile resolution" defines them. `DriveProfile` takes explicit nonzero
   values (`LICHUAN_C = 1`; `MAXON_EPOS4` the next unused value, never reused). `Endpoint.profile` carries that
   value. One pure lookup in `Discovery.h` accepts a binding only when the value is in the inventory and the
   protocol matches. Zero, unknown, foreign and protocol-mismatched values refuse before output or work. In the S2
   commit, migrate Lichuan callers that pass 41 or 1. The owner's S3, S10 and S13 defaults, console dispatch and
   the JSONL `profile` use the lookup. The test-only EPOS4 contrast in `test/multidrive_contract_test.cpp`
   (profile 17) keeps a value that never resolves. Tests: both directions, zero, unknown, protocol mismatch,
   rebind with a retained result, unchanged outputs, no frame.
4. Seam S3 per canopen_shared 02. The default deny (no configured shape: `INVALID`, no TX from
   `admitBestEffortStop`, also after a timeout and a rebind) lands in the S2 commit through the S2 lookup.
   Per-binding configuration holds the exact shape and ledger review ID, or an explicit no shape that overrides a
   profile default and survives rebind. Lichuan DEC-2 is unchanged. No EPOS4 shape exists until stage 04's
   every-state review opts one in, so an EPOS4 best-effort stop refuses before TX in this stage.
5. Seam S13 default deny, in the S2 commit. Through the S2 lookup, prompt 51's producer refuses `armSync` and
   `admitSync`, and the owner refuses node-0 NMT, on an interface with an EPOS4 binding. The owner refuses
   targeted NMT to an EPOS4 binding at its own entry point, not only in the console. Both hold until stage 09
   lands EPOS4's reviewed SYNC and per-command NMT effects. A running schedule is revoked when such a binding is
   admitted. Tests: zero SYNC and NMT TX for each case.
6. Seam S10: through the S2 lookup an EPOS4 binding's effective `SdoReuse` default is `NONE` (02 item 3);
   Lichuan keeps its default. Two-family owner tests with no explicit configuration: an EPOS4 timeout, then a
   late reply, sends no marker, sets no `acceptedCorrelation` and replays nothing; the Lichuan route keeps its
   marker.
7. Real probe: an explicit upload of `1000:00` through the public API, application and fake server. A reply of
   0x00020192 (EPFW p68) is published raw with "CiA 402 device type"; it does not identify maxon, a model or
   firmware. Its `read_effect` is reviewed in the ledger by object, access and evidence before it runs, and its
   retry class comes from the ledger (02 item 3); the probe is never repeated automatically. A checked abort is
   `PROTOCOL_REJECTED` with the full `abortCode`, including maxon codes above 0x0F000000 such as 0x0F00FFC0
   "wrong NMT state" (EPFW p285; EPCOM p47).
8. Fake server `test/support/MaxonEpos4Drive.h`, labelled synthetic, built from documented frames only: boot-up
   0x700+ID with data 0x00 (EPAN p58); heartbeat states 0x00, 0x04, 0x05, 0x7F (EPAN p71); SDO server
   0x600+ID/0x580+ID (EPFW p81); expedited replies; aborts 0x06020000 and 0x06090030 (p225); the segmented upload
   of `1008` "EPOS4" (five bytes, p70) through CANopenNode behind `SdoClient`; no PDO unless a test maps one.
9. Seam S6 per canopen_shared 02 "Console, help and JSONL". JSONL `profile` is `null` on untargeted records and
   on refusals whose target did not resolve, the target's `profileId` on other targeted records, and the
   admission `profileId` on an operation's records and retained result, also after a rebind. The validator checks
   a non-null value against the request or operation correlated by `id`; revise `docs/cli_contract.md`,
   `scripts/console_jsonl.py`, `scripts/s2_console.py` and their tests. Tests: two families interleaved, a
   retained result after rebind, untargeted `help`, an invalid request, a mismatched record. `profile list`,
   `caps` and `help` derive from the inventory and claim no detection; existing verbs keep their Lichuan meaning;
   no selected-profile mode. The `epos4` console family (one `commands[]` entry in
   `examples/common/ProbeConsole.cpp`, parser and formatter in `examples/common/MaxonEpos4Console.{h,cpp}`, route
   `epos4 probe NODE`), common-verb dispatch and API/CLI parity consume S4 and stay Blocked until the console read
   path is profile-neutral; `ProbeApp::requestOrdinaryRead` is Lichuan-typed and is not used. Registration
   delivers the API-level probe. `nmt`, `heartbeat`, `network`, `sync` and `pdo` stay refused for an EPOS4 binding, at
   the owner (item 5) and in the console, until stage 09 admits them.
10. Owner integration through the real `CanBusOwner`, `SdoClient` and fake server: checked abort versus malformed
    reply, timeout and a late identical reply (under the S10 default of item 6), stale binding generation,
    retained results and release, cancel that is not a stop, an urgent Lichuan stop admitted under EPOS4 queue
    pressure, no replay after a lost reply, heartbeat and EMCY dispatch continuing during an EPOS4 SDO transfer.
11. Multi-profile: Lichuan and EPOS4 axes on separate interfaces (owner and transport each), with independent
    stops, caches and results; `test/multidrive_contract_test.cpp` unchanged. On one interface, reservations
    conflict on the same bus and node whatever the label, and the unanalysed shared domain is refused (negative
    tests, run at registration). The one-interface positive test waits for stage 11's recorded analysis.
12. Package and consumers, in the commit that adds the first public header if 02 has not: `MOTORCONTROLCAN_SOURCES`
    (the IDF component reuses it), an `install(FILES ...)` rule for `profiles/maxon_epos4/`, and the
    `test/package_test.py` `HEADERS` and exact archive set. `library.json` and `scripts/check_repository.py`
    `EXPORTS` stay unchanged. Follow prompt 65's layout: an EPOS4 axis profile or session for the bus package goes
    into `packaging/bus` with `test/bus_package.py`. C++11 consumers of core only, Lichuan only, EPOS4 only and
    both. No profile-selection build option; catalogue strings stay optional. Build the Arduino and IDF targets to
    prove it and measure RAM/flash changes of the shared application.

## Deliver

- The inventory row and guards; the S3, S10 and S13 default denies; the probe API; the console family
  (`MaxonEpos4Console.{h,cpp}`, `epos4 probe NODE`) recorded Blocked until S4's read path is profile-neutral;
  `test/support/MaxonEpos4Drive.h`,
  `test/maxon_epos4_discovery_test.cpp`, `test/maxon_epos4_owner_test.cpp`, `test/maxon_epos4_app_test.cpp`,
  Python profile validation and its test, package entries.
- Documentation with the code: README scope ("compiled candidate, hardware-untested"), CHANGELOG `Unreleased`,
  `docs/maxon_epos4_coverage.md` linked from `docs/coverage.md` and `docs/profile_contract.md`,
  `docs/api_cli_mapping.md`, `docs/cli_contract.md`, `docs/source_map.md`, backlog and roadmap; the seam table
  in the [canopen_shared README](../canopen_shared/README.md) updated for each seam claimed, landed or extended.
- Report `docs/reports/maxon_epos4_canopen_02b.md` and the PROGRESS row.

## Acceptance

The probe runs through the real owner, `SdoClient` and fake server, and its `1000:00` read effect was reviewed by
object, access and evidence before it ran. With no identity outcome, every identity-dependent write and motion
route is unavailable with zero changing TX. Foreign-profile refusals send nothing in both directions. The S3, S10
and S13 default-deny tests pass (no best-effort stop TX, no marker, no SYNC or NMT TX), and so do the one-interface
negative tests. JSONL records follow S6; Lichuan wire output and tests are unchanged; checker negative tests still
fail as intended; all consumers build in C++11. `python scripts/verify.py --mode quick` and `--mode full`, the
firmware builds of the contract and the family checks pass, and CI passes on the exact final pushed commit. Host
tests establish no hardware qualification; hardware NOT RUN.
