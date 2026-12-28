# 27 Close drive, commissioning and recovery work on the host

Apply the [queue](README.md) to one host assignment. Use
[progress](PROGRESS.md) and the [claims](../../reports/residual_software_audit.md#01),
[recovery](../../reports/residual_software_audit.md#03) and
[stop](../../reports/residual_software_audit.md#04) results. Use simulation
and retained records only. No live port, reset, commissioning or motion.

## Evidence

Read the Evidence, Work and Exit sections of [20 · P1](20_enable_stop.md),
[21 · P2](21_motion.md), [22 · P3](22_configuration.md) and
[23 · P5](23_faults.md). Review their P reports and original sources.
Reuse qualified changes on unchanged paths, including the P1 host handoff.
Reconcile every [P7 key](../../reports/P7.md#inventory-at-30b976e4) owned
by these packages against actual implementations, examples and tests.
Check the current revision for each counterexample before assigning work.

## Work

1. **20 items 1–2.** Verify caller and console admission across mode,
   binding, freshness and start rows. Exercise already-enabled and
   already-released paths, lost replies, stop priority, the word-seven
   cancellation guard, separate interrupted results and signed I04 halt
   option reads. Cover the S57/S58 outcomes without prescribing another
   release. Keep unknown transitions closed.
2. **21 items 1–3 and 5.** Reconcile 019/025 separately, including the
   uncertain intervening stop. Test S22 observation spacing and the S19
   stop budget at the installed caller and console. Exercise record
   binding to the exact request, change one setting at a time and verify
   refusal before TX. Check signed targets, units, stale bases, replacement
   and lost or late acknowledgements. Preserve every closed record lacking
   evidence. No new speed range from a synthetic run.
3. **22 items 1, 3, 5 and 6.** Close any S28 gap in the typed two-slot
   confirmation route. Test route retirement, ambiguity, lost replies and
   refusals including unsupported bitrates. Build the volatile, cold,
   saved and restored field comparison. Inject save failures and boot-up,
   check the cap and backup guard, keep a per-drive attempt record across
   address changes and verify S56 refusals. Never replay a save or infer
   retention from a reply.
4. **23 items 1, 2 and 4 plus S62.** Exercise action-word uploads,
   cancellation and uncertainty on every clear step, coordinate invalidation,
   stale refresh, duplicate and late replies, bus loss and peer recovery.
   Assert no implicit replay, fault clear or enable. Preserve the difference
   between a physical effect and an uncertain terminal result.
5. For every admitted and refused path complete missing typed code,
   caller and fixture support, capture decoding, reports, documentation
   and negative tests now. Use the existing owner and evidence formats.
   For an unavailable device fact, verify the refusal and document the
   bounded observation and acceptance rule for [29](29_campaign_host.md).
   An unresolved implementation problem keeps this step open.

## Exit

Run every named host check from the four Exit sections, the applicable
ledger and operation checks and all affected package consumers. Record
revision, results, dispositions and restoration assertions under `## 27`
in [the audit](../../reports/residual_software_audit.md). Link each
package and planned trial ID to its consumer, test, retained evidence
or exact missing measurement. Update progress without closing a physical
case. Hand off all case inputs, limits, refusal and cleanup outcomes to 29.
