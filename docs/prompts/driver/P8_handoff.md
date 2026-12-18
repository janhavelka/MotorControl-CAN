# P8 Installed-package regression and firmware handoff

[Driver index](README.md) · [Common rules](../COMMON.md) · [Version 2](../archive/v2/README.md) 47, 48, 66 and 71

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

Use the P7 inventory and the measured outcomes and restrictions from
P1–P6. Check the [minimal consumer](../../../examples/minimal_idf/README.md),
[bus owner](../../can_owner.md), [bench example](../../../examples/s2_bench/README.md)
and [coverage](../../coverage.md). Reuse existing consumers. Keep test
control, clocks and hardware configuration outside the installed core.

## Work

1. Build the two exported packages in isolation. Keep a minimal native
   example and one real ESP-IDF consumer using only public interfaces.
   Demonstrate caller-owned time, one receiver and dispatch of heartbeat,
   PDO and EMCY during SDO work. No application services required on boot.
2. On the chosen image check both identities, settings and release state.
   Exercise explicit enable, one finite move, bounded velocity, stop and
   release through the installed API. Check physical behavior and both
   axes independently. Demonstrate two-drive use within measured limits.
   Link the P1–P6 examples for commissioning and special procedures.
3. Exercise one bounded loss or reboot case. Verify invalidation, retained
   uncertainty, fresh readback and no automatic replay or re-enable.
   Prove unsupported functions fail before transmission. Recheck release,
   zero speed and restored settings before finishing.
4. Record the exact revision, build inputs, controller, firmware identity,
   wiring, CAN load, service gaps, test results and exclusions. Publish
   a short integration guide with initialization, calls, units, ownership,
   evidence lifetimes and error handling. State which consumer decisions
   remain, including retry policy, machine limits, persistence and recovery.
5. Use the existing native, Python, package, example and Doxygen gates
   and verify CI on the exact candidate commit after push. In AgentCore,
   record that post-push check in the handoff for the operator. Fix
   regressions and repeat affected checks only. No additional application soak, controller port,
   release publication or sibling firmware changes are part of this work.

## Exit

Run `python scripts/verify.py --mode full --compiler gcc --build-dir .build/driver-candidate`
and check the candidate against the repository workflows.

A firmware developer can build the consumer from the exported packages,
run the short regression and identify every supported or excluded function
without importing the bench application. Link each hardware claim to a
fixture result and each remaining gap to its owning package. Record a
scoped candidate separately from any claim of full product qualification.
