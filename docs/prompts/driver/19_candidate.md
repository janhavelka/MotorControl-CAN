# 19 Prepare the scoped firmware handoff

Follow the [queue](README.md) for this stage only. Use the
[parent](26_handoff.md) items 4–5 and [progress](PROGRESS.md).
Deliver a reproducible local candidate and describe what remains for
the lead. Do not start a live trial, activate CI or publish a release.

## Evidence

Check the artifacts from stages [10](10_consumers.md),
[12](12_integration.md), [09](09_review.md) and
[18](18_review.md) against the current diff. Inspect the
[driver status](PROGRESS.md#driver-qualification), [coverage](../../coverage.md),
[I02 results](../../reports/residual_software_audit.md#installed-consumer--i02)
and [prospective FieldCore boundary](../../fieldcore_handoff.md).
Keep the old bench captures, simulated consumer and candidate firmware
separate. A consumer regression cannot certify an installation.

## Work

1. Prepare one short guide for a firmware developer. Link it from the
   public README. The [package test](../../../test/package_test.py)
   checks local archive paths. If shipping a new guide update the inventory
   and tests together. For a repository URL check the tracked path and
   section and the exported README text locally. Give the lead the URL
   to verify on the pushed revision after AgentCore finishes.
   Check the distinct core and bus READMEs where each link appears.
   Give exact build and run steps for the relocated native
   example and compile-only IDF images, required packages and SDK, board
   inputs and the passive default. Test the steps in a fresh directory.
   Include explicit request, deadline and unit examples, one receiver,
   result ownership, evidence lifetimes, handoff and submission guards,
   stop outcomes and handling of possible effects after a lost reply.
2. Map supported calls to their prerequisites, tested example, host
   result and any applicable physical record. Give excluded cases with
   reasons and the owning P1–P6 report or outstanding assignment. Include
   commissioning, homing, mode transitions and motion restrictions.
   Keep retries, recovery, limits and persistence decisions in the
   consuming application. Do not imply deployed FieldCore support.
3. Check what changed since independent review. Resolve reproducible
   regressions and repeat affected checks and review. For the attended
   parent, list missing fixture evidence for both drives, the short
   enable, move, velocity, stop and release cases with their own
   starting states and mode prerequisites, one interrupted
   case and final restoration. Include any unverified no-traffic claim.
   Retain uncertainty and name the next measurement for each open case.

4. Freeze the [campaign](30_hil.md) with its exact reviewed commands,
   manifest and trial IDs, tool and firmware versions, hashes, candidate
   inputs, artifact locations, fixture assumptions and restoration records.
   Rehearse the combined inputs offline and verify the host and hardware
   gates fail closed. Keep live work blocked pending a verified final SHA,
   all host exits and fresh attendance. Cross-link the freeze in the P8
   report and record any outstanding observation beside its case.

## Exit

Run all seven named [P8 tests](26_handoff.md#exit) and the
regressions from stages 10, [11](11_guard.md) and 12.
Use the [workflow](../../../.github/workflows/verify.yml)
and [verification guide](../../verification.md) for the applicable SDK
gates. The full verifier runs the package test separately from CTest.

```sh
python scripts/verify.py --mode full --compiler gcc --build-dir .build/driver-candidate
python scripts/check_bus_firmware.py --target idf --build-dir .build/firmware-bus-idf
```

In `docs/reports/P8.md` under `## 19` record the exact input revision
and local changes, example names, image identities, toolchain, checks,
guide link, independent verdict and unresolved work. Distinguish the
passive build, opt-in mode read and two-axis image. Link that section
from [progress](PROGRESS.md) and update the P8 row.

The host exit requires a reproducible supported subset and passing local
checks. Report remote CI as deferred under the
[temporary policy](../START_HERE.md#agentcore-in-vs-code) while disabled.
The lead records the pushed revision after it exists and verifies its
required runs when normal policy applies. Keep P8 open until its attended
and exact-commit CI criteria are met.
