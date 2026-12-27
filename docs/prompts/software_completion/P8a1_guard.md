# P8a1 Guard the installed consumer against missed faults

Follow the [queue](README.md) for this stage only. Read the
[parent](../driver/P8_handoff.md) and [progress](PROGRESS.md).
Use the relocated [P8a exports](P8a_consumers.md) and host fakes only.
Leave firmware integration to [P8b](P8b_integration.md) and live tests to P8.

## Evidence

Reproduce the [preparation check](../../reports/residual_software_audit.md#preparation-checks)
in the [I02 fixture](../../../test/bus_consumer/Motion.cpp). After
`bus.admit()` in `refuse(Refusal::FAULT)`, queue two eight-byte EMCYs
for slot 0 on `0x81`, code 1 then code 0 one microsecond later. Make
both due in one `bus.turn()`. At `f83fd62f`, the installed fixture's
[Bus::guard](../../../test/bus_consumer/HostBus.h) checks only the retained
code and lets one simulated download through.
[Network.cpp](../../../adapters/canopennode/Network.cpp) counts both events.
[Session preflight](../../../adapters/owner/LichuanAxisSession.h) relies
on the application's fault decision. Keep this fix in the consumer.

## Work

1. Extend the isolated TWAI regression. Record `emcyCount`, retained code,
   `enqueued`, `sdk.attempts` and `sdk.sent` before and after the fix.
   Keep binding and exact `ownsDownload` checks ahead of `preflight`.
   Track which EMCYs the application has handled per binding and node
   generation. Pass a possible fault to preflight whenever the evidence
   cannot rule one out. Keep the fixture independent of probe sources.
2. With valid prerequisites, allow the move when no EMCY arrived or
   the only new event is a verified zero. Keep prior faults latched.
   Refuse a single nonzero code, multiple unhandled events ending in zero,
   missing or mismatched route evidence and ambiguous counts or ordering.
   Include saturation and a stale retained zero. Verify `faultBlocked()`
   for the faulted move, no enqueue, no SDK attempt, no replay and
   `NOT_TRANSMITTED`. Show that a peer EMCY leaves this move eligible
   and that the peer still completes a read after a local refusal.
3. Force `DEFERRED`, then inject the pair before the next promotion
   with the board permit still true. Recheck the application's fault
   decision through [setDownloadInterlock](../../../adapters/twai/TwaiAdapter.h)
   on each move download attempt. Expect one handoff, one
   deferred SDK attempt, a proved-unsent report and no later submission.
   Keep the separate permit withdrawal case. With a possible fault,
   exercise the explicit best-effort stop independently. Retain both
   outcomes (sent without confirmation or timed out before transmission)
   separately from the interrupted move's uncertainty after a possible trigger.

## Exit

Run `network_events`, `can_bus_owner`, `move_relative`, `stop_action` and
`twai_adapter` in the configured CTest build. Run the relocated regression
through `python test/package_test.py --compiler g++`.

Record the failing and corrected traces, results and guard requirements
for P8b in `docs/reports/P8.md` under `## P8a1`. Link the section from
[progress](PROGRESS.md) and update the [parent row](../driver/PROGRESS.md).
Stop after the isolated host checks. Two-drive qualification remains open.
