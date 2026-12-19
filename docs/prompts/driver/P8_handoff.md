# P8 Installed-package regression and firmware handoff

[Driver index](README.md) · [Common rules](../COMMON.md) · [Version 2](../archive/v2/README.md) 47, 48, 66 and 71

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

Use the P7 inventory and the measured outcomes and restrictions from
P1–P6. Check the [minimal consumer](../../../examples/minimal_idf/README.md),
[bus owner](../../can_owner.md), [bench example](../../../examples/s2_bench/README.md)
and [coverage](../../coverage.md). The minimal ESP-IDF example defaults to
inactive and its enabled path reads mode. The [native example](../../../examples/minimal_axis/CMakeLists.txt)
uses the probe application and a test board. The
[FieldCore example](../../../examples/fieldcore_consumer/README.md) supplies
synthetic motion prerequisites. The [bus consumer](../../../test/bus_consumer/CanBusOwner.cpp)
expects `prepareEnable` to return `UNSUPPORTED`. Reuse their public calls and
the [result contract](../../../include/MotorControlCAN/AxisSession.h).
Demonstrate motion separately with the isolated exports.
Keep test control, clocks and hardware configuration outside the installed core.

## Work

1. Build a minimal native example and one real ESP-IDF consumer from the
   isolated core and bus exports using only public interfaces. Verify the
   consumers have no dependency on the checkout, probe application or test boards.
   Keep startup passive and require explicit commands for writes. Demonstrate
   caller-owned time, one receiver and dispatch of heartbeat, PDO and EMCY
   during SDO work. Check both stages of transmission below before live motion.
2. On the chosen image check both bindings, identities, settings, release
   and standstill. Use only qualified starting states and ranges with an
   independent cutoff, shaft witnesses and separate travel and time bounds.
   Exercise explicit enable, one finite move, bounded velocity, stop and
   release through the installed API. Check physical behavior and both
   axes independently. Demonstrate two-drive use within measured limits.
   Link the P1–P6 examples for commissioning and special procedures.
3. Exercise one bounded loss or reboot case. Verify invalidation, retained
   uncertainty, fresh readback and no automatic replay or re-enable. Check
   peer service while the bus remains usable. Distinguish availability
   (`supports`) from live admission during preparation. Prove unsupported
   functions fail before transmission. Recheck release, zero speed, faults
   and restored settings before finishing.
4. Record the exact revision, build inputs, controller, firmware identity,
   wiring, CAN load, service gaps, test results and exclusions. Publish
   a short integration guide with initialization, calls, units, ownership,
   evidence lifetimes and error handling. State which consumer decisions
   remain, including retry policy, machine limits, persistence and recovery.
5. Use the existing native, Python, package, example and Doxygen gates
   and verify CI on the exact candidate commit after push. Before the
   AgentCore push, report local results and explicitly leave CI pending.
   Verify and link the run for the SHA the runner pushed in the post-push
   handoff. A local review cannot certify that run. Recheck CI if the
   candidate changes. Fix regressions and repeat affected checks only.
   No additional application
   soak, controller port, release publication or sibling firmware changes
   are part of this work.

### Consumer checks

Register host tests for these cases in the consumer. Use the
[firmware hook](../../../examples/common/FirmwareProbe.cpp) and
[dispatch example](../../../examples/common/EspProbeMain.cpp) as references.

- At [owner handoff](../../../adapters/owner/CanBusOwner.cpp), wire
  `Transport::beforeTransmit` for ordinary downloads. Match the binding,
  then check `ownsDownload` for the sequence and transfer before passing
  the caller's fault decision to [preflight](../../../adapters/owner/LichuanAxisSession.h).
  Preflight alone can return true for another sequence. Test an eligible
  move and separately a wrong binding, sequence or transfer, stale motion
  evidence and a pending fault after admission. On refusal verify no
  enqueue or replay and continued service of the other axis.
  Keep the explicit best-effort stop and its result distinct.
- After enqueue, force a deferred [TWAI](../../../adapters/twai/TwaiAdapter.cpp)
  submission. `promote` rechecks service eligibility on each attempt. A board
  interlock installed with `setDownloadInterlock` can recheck its own conditions
  there. Withdraw permission during deferral and verify a proved-unsent report,
  no later submission and continued peer service. Session preflight runs only
  at handoff. Document which conditions remain guarded until SDK submission.
  Preserve uncertainty once transmission is possible and unconfirmed.
- Retain the caller's request ID and generations with each `AxisOperationResult`.
  The operation ID, state, outcome, execution and completion are values.
  Copy the needed errors and uncertainty from the borrowed `native` record
  before replacing or retiring its operation. Test unread-result pressure
  and preserve both outcomes when a stop interrupts motion.
- Inject a distinguishable late reply from a retired binding and verify it
  cannot settle new work. Host IDs cannot distinguish identical wire replies.
  Check [quarantine](../../communication_practice.md#c9-quarantine) and record
  the premise and residual risk for any route reuse under P5.

## Exit

Run `common_axis_session`, `lichuan_axis_profile`, `fieldcore_consumer`,
`minimal_axis`, `move_relative`, `twai_adapter`, `sdo_reconciliation` and
the consumer regression.
Run `python scripts/verify.py --mode full --compiler gcc --build-dir .build/driver-candidate`.
Check firmware separately using the [workflow](../../../.github/workflows/verify.yml)
and its pinned ESP-IDF environment. Run
`python scripts/check_bus_firmware.py --target idf --build-dir .build/firmware-bus-idf`.
This builds the isolated bus fixture and sets `CONFIG_AXIS_READ_ON_BOOT=y`
for the ESP32-S3 mode read. Build the unchanged passive default separately
and verify startup without a request sends nothing. Report the two builds,
actual motion image and live results on the selected fixture separately.
Require linked exact-commit CI before declaring the candidate verified.

A firmware developer can build the consumer from the exported packages,
run the short regression and identify every supported or excluded function
without importing the bench application. Link each hardware claim to a
fixture result and each remaining gap to its owning package. Record a
scoped candidate separately from any claim of full product qualification.
