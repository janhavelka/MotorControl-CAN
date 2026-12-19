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
  and EDS `1001`, `1003`, `1014`, `1017`, `2301`, `2302`, `603F` and `6040`.
  Page 15 requires clearing controlword bit 7 after reset and returning
  `2302` to zero after its rising edge. English p. 18 and the EDS list
  `2301`. Chinese p. 18 omits it. Its trailing zero is library policy.
  No `1016` consumer or guaranteed stop on host loss is established.
  See [Q13, Q14, Q18 and Q20](../../device_conflicts.md).
- In the [fault review](../../reports/prompt_50_fault_evidence.json)
  (series 54–122), trial 5323 acknowledged both `2301` writes but failed
  its observation rule and remained uncertain. Of nine later attempts
  with `2301`, eight follow-ups showed clear without release and one showed
  FF05 again. Eleven controlword attempts had later clear reports. Keep
  these mode 3 FF05 observations separate from the [full ladder](../../bench/20261113-ladder/results.jsonl).
  Of 34 requests, two stopped before writing, 11 had two acknowledged
  `2301` writes and 21 had two acknowledged `6040` writes. Trial 5696
  remained uncertain outside the review interval. These counts establish
  neither cause nor repeatability.
- [9 December](../../bench/20261209-attended/README.md) run 067 showed
  node 1 `6064` change from 110000 to zero without visible motion.
  Run 070 was the subsequent enable.
  Runs 012–013 read empty fault histories. The camera could not distinguish
  LED colour. [Later runs](../../bench/20261210-attended/README.md) 330–348
  include physical unplug and explicit recovery. In 829–835 an uncertain
  NMT command kept motion inhibited after boot until explicit reconciliation.

## Work

1. Correct the counts in [`AlarmClearMethod`](../../../include/MotorControlCAN/profiles/lichuan_c/Actions.h)
   and [the fault guide](../../fault_reference_actions.md#physical-cases).
   Distinguish the two intervals, attempts, acknowledgements and later
   observations. Include the December counter clear. For [I04](../../backlog.md)
   check standalone U16 `2301` and `2302` reads separately from the actions.
   Require a source-backed typed getter and one reviewed upload per
   object or document the specific Q20 blocker. Test wrong width, abort
   and timeout with unchanged getter output. A one-use upload grants no
   polling permission.
2. Preserve the incident before any reset. Through the owner, reuse the
   abort and lost-reply tests at each step of `prepareClearAlarm`
   (`6040` words `0080 → 0000` or `2301` values `1 → 0`) and
   `prepareSetDevicePosition` (`2302` values `0 → 1 → 0`). Retain
   `valueOneMayRemain`, possible counter change and the original baseline.
   Invalidate the affected reference even on uncertainty. A zero counter
   cannot establish a home. In a separate host test, drop the reply to
   the single `0080` in the `ALARM_CLEARED` release row. Verify release
   stays uncertain and no word is replayed. Never retry a reset, clear
   or motion command automatically. A clear does not enable.
3. Use a naturally occurring, reviewed fault only if evidence is missing.
   With a cutoff and stationary marked shaft capture EMCY, LED, `1001`,
   `603F`, `6041`, `2100` and motion before and after the permitted method.
   Read the `1003` count and available history within the documented range.
   Keep the raw EMCY even if the history is empty. Do not clear the history.
   Keep restart-only or unidentified faults blocked. Avoid inducing overload.
4. Test late and duplicate replies, boot-up during a write, bus-off and
   loss of one node. Verify peer service continues while the bus is usable.
   Keep stale operations, caches and PDO samples invalid. Reuse the unplug
   and reboot traces where sufficient. For a missing physical observation
   start released and record the interruption. Re-identify explicitly after
   reconnection and reacquire the evidence the next operation consumes.
   No implicit re-enable. D14 marker-based route reuse and host tests
   cannot supply [H04's independent wire evidence](../../backlog.md).

## Exit

Run `alarm_clear`, `counter_clear`, `reference_action`, `release_action`,
`can_bus_recovery`, `supervisor_recovery`, `probe_motion_actions`, `reads`,
`network_events`, `sdo_reconciliation` and `nmt_services`. Reconcile each
[P7 assignment](P7_coverage.md) with its evidence or blocker in the P5 report.
Record each incident, clear result, reference validity and communications
outcome separately. Verify release, standstill and faults on each reachable
node. Leave unresolved routes inhibited with the precise missing measurement.
A returned heartbeat cannot confirm an earlier write.
