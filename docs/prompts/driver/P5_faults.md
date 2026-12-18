# P5 Faults, counter clear, communication loss and reboot

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the drive and bus primitives from [v2](../archive/v2/README.md) 32,
48, 66, 70 and 74. Expose what happened and what remains uncertain.
The firmware decides when to retry, reconcile, declare a node offline or
permit new motion. Exclude application startup policy and long soaks.

Execute only this package. Follow the [session instructions](README.md#running-one-package)
and update [its progress row](PROGRESS.md) with the results.

## Evidence

- Reopen the 86C English and Chinese manuals, PDF pp. 15–16, 18 and 20,
  and EDS `603F`, `6040`, `2301`, `2302`, `1014` and `1017`. Controlword
  bit 7 and `2301` are distinct paths. The Chinese p. 18 omits `2301`.
  `2302` clears the counter and requires return to zero. No `1016` consumer
  or guaranteed stop on host loss is established. See [Q13, Q14, Q18 and
  Q20](../../device_conflicts.md).
- The [fault review](../../reports/prompt_50_fault_evidence.json) retains
  failed trial 5323. Of nine later `2301` attempts, eight later reports
  showed clear without release and one alarm recurred. Eleven controlword
  attempts reported clear. These mode 3 FF05 observations cannot establish
  the cause of other incidents or whether the same reset will work.
- [9 December](../../bench/20261209-attended/README.md) runs 067 and 070
  showed node 1 `6064` change from 110000 to zero without visible motion.
  Runs 012–013 read empty fault histories. The camera could not distinguish
  LED colour. [Later runs](../../bench/20261210-attended/README.md) 330–348
  include physical unplug and explicit recovery. In 829–835 an uncertain
  NMT command kept motion inhibited after boot until explicit reconciliation.

## Work

1. Check [fault and reference actions](../../fault_reference_actions.md)
   through `prepareClearAlarm`, `prepareSetDevicePosition` and the owner.
   For [I04](../../backlog.md) resolve standalone U16 `2301/2302` reads separately. Require
   source-backed typed access and one reviewed upload each, or document
   why access remains closed. Preserve the incident before any reset.
2. Test an abort or missing acknowledgement on each edge. Retain
   `valueOneMayRemain`, a possible counter change and the original baseline.
   Invalidate the affected reference even on uncertainty. Never retry a
   reset, clear or motion command automatically. A clear does not enable.
3. Use a naturally occurring, reviewed fault only if evidence is missing.
   With a cutoff and stationary marked shaft capture EMCY, LED, `1001`,
   `603F`, `6041`, `2100` and motion before and after the permitted method.
   Read the `1003` count and available history within the documented range.
   Keep the raw EMCY even if the history is empty. Do not clear the history.
   Keep restart-only or unidentified faults blocked. Avoid inducing overload.
4. Test late replies, boot-up during a write, bus-off and loss of one node
   while another remains reachable. Check stale operations, caches and PDO
   samples stay invalid. Reuse the unplug and reboot traces where sufficient.
   For a missing physical observation start released, record the interruption
   and re-identify explicitly after reconnection. No implicit re-enable.

## Exit

Run `alarm_clear`, `counter_clear`, `reference_action`, `can_bus_recovery`, `supervisor_recovery` and
`probe_motion_actions`. Record each incident, clear result, reference validity
and communications outcome separately. Verify release, standstill and faults
on each reachable node. Leave unresolved routes inhibited with the precise
missing measurement. A returned heartbeat cannot confirm an earlier write.
