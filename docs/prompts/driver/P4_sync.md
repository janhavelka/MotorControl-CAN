# P4 PDO, synchronization and two drives

[Driver index](README.md) · [Common rules](../COMMON.md) · [Version 2](../archive/v2/README.md) 18, 51, 54 and 61

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

Use the [CANopen review](../../audit/2026-12-18_cl86_canopen.md),
[PDO evidence](../../reports/prompt_18.md), [SYNC procedure](../../sync.md)
and [device conflicts](../../device_conflicts.md) Q17, Q27 and Q28.
Read the original EDS 1005, 1400–1403, 1600–1603, 1800–1803 and 1A00–1A03
and both 86C manuals pp. 11–12, 15–16. Check the actual map on each unit.

- In the [30-minute run at 10 ms](../../reports/prompt_56.md#sync-10-ms-30-minutes)
  the host confirmed 180,000 local SYNC transmissions and received 180,000
  TPDO1 frames per node. The counts cannot date each sample.
  The [TPDO1 map in run 1114](../../bench/20261217-clocked/restoration.zip)
  contains `6041/6061/6064` and lacks `2100` and `606C`.
- [Type-1 RPDO2](../../bench/20261216-targets/README.md#target-only-result)
  exposed the latest target before SYNC. In [both RPDO4 tests](../../bench/20261217-clocked/README.md)
  node 1 acted on `0006` without another pulse. Neither experiment sent a
  bit 4 start edge. Both maps were restored. S2 timestamps cannot tell
  which side of the nominal boundary the drive acted on.
- [Independent starts](../../bench/20261217-pair/README.md) were 220–240 ms
  apart in one console trial. Use this only as a comparison.

## Work

1. For each of four RPDOs and four TPDOs distinguish observed maps,
   supported typed edits and actual use. Check direction, payload, COB-ID,
   type, inhibit and event timer readbacks. Reuse the TPDO1 and asynchronous
   RPDO4 cases. Test refusal of unsupported combinations. Measure receiver
   timer behavior separately before attributing any host-loss action to it.
   Keep ambiguous samples unqualified on reused routes.

   Reuse [S25 collision tests](../../../test/probe_commissioning_app_test.cpp)
   for live local identifiers and the application list. Include relevant
   peer identifiers in that list. Test a changed ID separately from a
   same-ID remap. [`rpdoItem`](../../../src/profiles/lichuan_c/PdoConfiguration.cpp)
   currently writes the requested ID and disable bit together.
   [CiA 301 §7.5.2.35](https://blog.mbedded.ninja/misc/can-protocol/cia-301-canopen-specification-document.pdf#page=130)
   forbids changing bits 0–29 while valid. Use a strict host fixture that
   rejects this combined change. Require invalidation with the old ID first,
   then change the ID while invalid, enable and verify the full readback,
   or refuse the change before any write. Inject abort and lost reply.
   Preserve the last confirmed step and possible partial effects without
   automatic rollback.
2. For the remaining timing question use an independent timestamped capture
   of SYNC, RPDO, TPDO and SDO, including 080, 501 and 181 on node 1.
   First test a released axis with no start edge. Compare wire events with
   the intended cycle. Wire order alone cannot establish internal latching
   or same-cycle sampling (Q27). Do not repeat the same S2-only trial.
3. Establish whether data is held, replaced and discarded on each specimen.
   Require a verified way to withdraw pending commands remotely before
   queuing a start. Local disarm, timer expiry and a successful download
   alone prove none of these. If this cannot be demonstrated, refuse the
   synchronized start through the public path and report the limitation.
   Reuse the `001F` console refusal with zero sends while Q28 is unresolved.
4. Only with those facts and the P1/P2 prerequisites, check a bounded
   common trigger. Confirm both RPDO transmissions before the shared pulse.
   Measure both shaft starts independently, record skew and resolution,
   and distinguish physical starts from feedback timing. Test cyclic target
   changes only for proved set-point semantics. No trajectory planner.
5. Reuse concurrent motion and stop results. Close remaining group-stop
   cases with an occupied channel, a refused or lost result, and a fault
   on one axis where available. Record each axis separately and measure
   wire skew. Keep lost acknowledgements uncertain. Record a separate
   decision for [M16](../../backlog.md). Neither trial 161307's per-axis
   stops nor one drive's asynchronous `000B` at rest demonstrates a shared
   quick-stop frame. Keep collision checks in force. P6 owns wired inputs.
6. Disarm SYNC, check standstill and release, restore the original maps,
   re-read the baseline and record any unresolved buffered work. No
   implicit save or replay. Restore after an interrupted trial before reuse.

## Exit

Run `pdo_configuration`, `pdo_observations`, `pdo_experiment`,
`probe_commissioning_app`, `sync`, `sync_owner`, `probe_sync_console`,
`sync_watch_contract`, `paired_motion` and `group_stop`. Reconcile the
[P7](P7_coverage.md) assignments in the P4 report. Provide example commands,
capture references and results per map, identifier change, timer, feedback,
start and stop capability. Keep unsupported features closed.
Record exact missing observations for unresolved claims. A common
start requires evidence from both drives. Consumer streaming, retries and
machine sequence policy are outside this package.
