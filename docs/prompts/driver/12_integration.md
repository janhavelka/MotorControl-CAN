# 12 Exercise explicit two-axis operation and loss

Follow the [queue](README.md) for this stage only. Use the
[parent](26_handoff.md) items 1–3 and
[progress](PROGRESS.md). Build firmware and run host fakes only.
Do not open a port, flash, move a shaft or provoke a physical fault.

## Evidence

Verify the isolated exports from [stage 10](10_consumers.md), the installed
[fault guard](11_guard.md) from stage 11 and the
recovery contract from [stage 03](03_recovery.md) and
[the verified sequence](../../reports/residual_software_audit.md#03). Review
[P1](../../reports/P1.md), [P2](../../reports/P2.md),
[P4](../../reports/P4.md), [P5](../../reports/P5.md),
[P7 identity evidence](../../reports/P7.md#identity-and-fixture) and the applicable
[limit checks](06_limits.md). Inherited hardware gaps still apply.

Read [I02](../../reports/residual_software_audit.md#installed-consumer--i02),
[Motion.cpp](../../../test/bus_consumer/Motion.cpp) and
[HostBus.h](../../../test/bus_consumer/HostBus.h). They exercise a
simulated absolute move, refusals, a deferred transmission, peer service,
two stop outcomes and a distinguishable late reply. Keep synthetic
prerequisites, fabricated responses and test-only setup out of firmware.

## Work

1. Provide a small ESP-IDF example for two independent bindings through
   the installed [axis API](../../../include/MotorControlCAN/AxisSession.h)
   and bus package. Compile and link it outside the checkout. Exercise
   its command handling with supplied time and a fake driver on the host.
   Keep startup passive and requests explicit. Use one receiver for both
   drives and keep heartbeat, PDO and EMCY dispatch running during SDO
   transfers. Preserve the minimal mode-read example.
   Verify object placement, the linked map and stack budget of this image.
   The probe and bench stack checks do not cover the new entry point.
   Identify any remaining stack and heap measurements under load.
2. Check both axes as the selected target and as the peer. Demonstrate
   explicit enable, a finite move, bounded velocity, stop and release in
   separately admitted scenarios. Test missing or stale prerequisites
   and unsupported operations before transmission. Where actual evidence
   is absent, keep the firmware path closed and record the precise missing
   input. Never substitute a test record, implicit enable or mode switch.
   Apply `checkRecordEnable`, `checkRecordMove` and the applicable
   [velocity check](../../reports/P2.md#host-admission-and-independent-review)
   before ordinary motion. The common profile alone cannot enforce the
   application record. Test a broad synthetic record with wrong duration,
   missing CONTROL and stale `2201` reservation evidence. Require zero
   motion downloads and no fallback to experiment permissions.
3. Use the [parent consumer checks](26_handoff.md#consumer-checks)
   on the example's own path. Require binding and exact transfer ownership
   before preflight. Recheck the board interlock at deferred submission.
   Assert transmitted bytes or their absence, peer progress, retained
   request identities and separate motion and stop results. Copy borrowed
   evidence before reuse. Preserve the distinction between proved unsent
   and an unconfirmed possible write.
   Repeat the paired EMCYs from stage 11 at both boundaries
   on the example's own path.
4. Inject a lost reply and a reboot or binding change. Show that prior
   state, limits and reference cannot authorize new motion. After explicit
   resynchronization, use the stage 03 checks to reacquire the current
   identity, input assignments, soft limits and effective levels through the public
   API. Verify that only a new request with all prerequisites may proceed.
   Preserve the original uncertainty. Exercise missing and failed refreshes
   with no download, replay, implicit re-enable or fault clear. Keep
   identical late replies subject to the documented route reuse premises.
   Test swapped specimens with equal identities. Require independent
   binding evidence before motion. A fresh epoch cannot identify a
   physical axis or qualify delayed same-ID, same-length PDOs.
   Exercise Q20 at the application boundary even on a confirmed channel.
   Refuse unreviewed `2400` and `607D` uploads before sending. Keep each
   required permission single-use and separate from ordinary identity reads.
   The I02 fake returns the requested width. Compare the explicit
   [specimen options](../../../examples/s2_bench/BenchRoute.cpp) for
   identity U8 and `607D` count U16 with the
   [read defaults](../../../include/MotorControlCAN/profiles/lichuan_c/Reads.h).
   Test a mismatch without autodetection or retry. Keep overrides scoped
   to evidenced fixtures. Record any unavailable acquisition as a blocker.

## Exit

Register new host cases and the isolated image build in the existing
gates. Run `common_axis_session`, `lichuan_axis_profile`, `move_relative`,
`motion_limits`, `record_checks`, `twai_adapter`, `twai_driver`, `can_bus_recovery` and
`sdo_reconciliation` in the configured CTest build, plus new cases.
Run the following checks and identify which artifacts cover the example.

```sh
python test/package_test.py --compiler g++
python scripts/check_bus_firmware.py --target idf --build-dir .build/p8b-bus-idf
```

Record command traces, refusals, build inputs, guard timing and excluded
cases in `docs/reports/P8.md` under `## 12`. Link that section from
[progress](PROGRESS.md) and update the P8 row.
Identify the image and the separate attended tests still due under P8.
