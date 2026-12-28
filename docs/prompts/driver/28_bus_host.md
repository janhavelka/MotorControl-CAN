# 28 Close PDO, I/O and installed consumer work on the host

Use the [queue](README.md) and [progress](PROGRESS.md). Verify the
[P6 review](09_review.md) and [consumer integration](12_integration.md).
Stay offline. Leave physical operations, including bench preflight on
an actual controller, to [30](30_hil.md).

## Evidence

Review Evidence, Work and Exit in [24 · P4](24_sync.md),
[25 · P6](25_homing_io.md) and [26 · P8](26_handoff.md), including
all Consumer checks. Reconcile P4 and P6 against the
[P7 allocation](../../reports/P7.md#inventory-at-30b976e4), the exact
fixture traces and the P reports. Inspect actual callers, exported
consumers and registered regressions. Reuse verified results for unchanged
inputs and preserve all outstanding questions.

## Work

1. **24 items 1, 3, 5 and 6.** Exercise each direction and slot, typed
   configuration, map readback, `pdoMapFromReadback`, `configurePdo`
   and `qualifyPdo` in a consumer. Check old-ID invalidation, collision
   lists, strict receiver, stale baselines, abort and late samples. Inject
   one missing confirmation and prove SYNC stays inhibited across local
   recovery without remote retirement. Exercise busy channels, pressure,
   lost results and per-axis group-stop outcomes. Test interrupted
   restoration. Keep Q27/Q28 and M16 limitations explicit.
2. **25 items 1–5.** Verify the completed 05–09 work against the combined
   image. Rehearse O1–O4, B4, restoration and interruption in simulation.
   Verify the first-observation procedure for each homing method or its
   checked refusal. Preserve Q11/Q14 limits. Check both limit orders and
   the selector boundary, output conflicts, filter and tuning refusals
   with zero forbidden frames. No synthetic reference may arm real motion.
3. **26 items 1–5 and Consumer checks.** Revalidate 10–12 with relocated
   exports and a fresh compile-only image. Exercise passive and opt-in
   startup, crossed bindings, fault then zero-code EMCY, handoff and
   deferred interlocks, possible transmission, retained interrupted
   outcomes, stale route reuse, peer service and explicit recovery.
   Rehearse independent mode admission for both axes and loss on fakes.
   Keep the installed image and test board distinct. Supply 19 with
   public examples, build inputs, limits and guide corrections.
4. Implement missing production, application, fixture, decoder and
   verification paths for every supported case. Leave an unknown device
   behavior gated with a negative check. Deliver commands, prerequisites,
   physical observables and verified cleanup logic for each trial to
   [29](29_campaign_host.md).

## Exit

Run all named host checks from the three Exit sections including the
installed package regression, full verifier and pinned SDK gates. Use
the exact report inputs for retained unchanged results. Record the
revision, candidate images, checks, P7 dispositions, case mappings,
exclusions and outstanding measurements under `## 28` in
[the audit](../../reports/residual_software_audit.md). Update progress.
Missing code, harnesses or required host checks keep this stage open.
The final combined build, guide and exact-commit CI remain with
[19](19_candidate.md) and the lead.
