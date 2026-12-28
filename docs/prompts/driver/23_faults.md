# 23 P5 Faults, counter clear, communication loss and reboot

Use the [driver index](README.md) and [common rules](../COMMON.md).
Take the drive and bus primitives from [v2](../archive/v2/README.md) 32,
48, 66, 70 and 74. Expose what happened and what remains uncertain.
The firmware decides when to retry, reconcile, declare a node offline or
permit new motion. Exclude application startup policy and long soaks.

Case specification for [30](30_hil.md). Follow the
[session rules](README.md#running-one-package) and [progress](PROGRESS.md).
[Host 27](27_drive_host.md) owns all software, examples, source
checks and offline tests below, including the host checks in Exit.
[29](29_campaign_host.md) delivers the rehearsed procedures. Reuse
verified results for unchanged paths. Run only the admitted observations
under the [bench rules](../COMMON.md#current-bench-rules) during 30.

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
  these mode 3 FF05 observations separate from the [full ladder](../../bench/20261113-ladder/results.jsonl)
  and check acknowledgements in the [packed captures](../../bench/20261113-ladder/packed/MANIFEST.json).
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

Host 27 covers items 1, 2 and 4. Prepare all mixed items offline.
Take only the observations in items 3–4. Account for the retained
counter trial and one-use reads without repeating them by default.
Use campaign groups `P5-fault`, `P5-counter`, `P5-loss`.

1. Keep [`AlarmClearMethod` and `prepareClearAlarm`](../../../include/MotorControlCAN/profiles/lichuan_c/Actions.h),
   [the fault guide](../../fault_reference_actions.md#physical-cases),
   [S08](../../backlog.md) and [Q13/Q14](../../device_conflicts.md) consistent.
   Separate the two November intervals and the December trials. Distinguish
   attempts, acknowledgements, clear and release. Trial 5352 read
   `2100=0001` then `6041=8050`. The released pair `8050/0011` came
   from follow-up 5353. Include the December counter clear. For [I04](../../backlog.md)
   reuse the [standalone U16 reads](../../reports/P5.md#host-results)
   of `2301` and `2302`. Recheck `actionWordReads` and the offline example,
   including one reviewed upload per object, wrong width, abort and timeout
   with unchanged getter output. Keep Q20 open for read effects on the
   selected firmware. A one-use upload grants no polling permission.
2. Preserve the incident before any reset. Through the owner, reuse the
   abort and lost-reply tests at each step of `prepareClearAlarm`
   (`6040` words `0080 → 0000` or `2301` values `1 → 0`) and
   `prepareSetDevicePosition` (`2302` values `0 → 1 → 0`). Retain
   `valueOneMayRemain`, possible counter change and the original baseline.
   Test cancellation before the axis-aware transmission notice for
   `2302=1` with no coordinate change. At the notice invalidate the
   origins, reference and soft-limit qualification exactly once. Even a
   later unsent result cannot restore them. A zero counter cannot establish
   a home. In a separate host test, drop the reply to
   the single `0080` in the `ALARM_CLEARED` release row. Verify release
   stays uncertain and no word is replayed. Never retry a reset, clear
   or motion command automatically. A clear does not enable.
3. Use a naturally occurring, reviewed fault only if evidence is missing.
   With a cutoff and stationary marked shaft capture EMCY, LED, `6041`,
   `2100` and motion around the permitted method. Keep the action's
   initial `1001`, `603F` and single `1003` history acquisition and the
   final ERRORS read on observed clear. Never poll these diagnostics.
   Keep the raw EMCY even if the history is empty. Do not clear the history.
   Keep restart-only or unidentified faults blocked. Avoid inducing overload.
4. Test late and duplicate replies, boot-up during a write, bus-off and
   loss of one node. Verify peer service continues while the bus is usable.
   Keep stale operations, caches and PDO samples invalid. Reuse the unplug
   and reboot traces where sufficient. For a missing physical observation
   start released and record the interruption. Re-identify explicitly after
   reconnection and reacquire the evidence the next operation consumes.
   Keep an unresolved write uncertain across recovery. Never replay it,
   clear a fault or re-enable implicitly. For [H04/Q18](../../backlog.md)
   require an independent listen-only observer to check late replies,
   request ordering and duplicates, or record the missing capture. D14's
   accepted ordering premise and host tests cannot supply this evidence.

For S62 verify the boundary with [stage 03](../../reports/residual_software_audit.md#03).
After resynchronization, a stale input or limit snapshot must still
prevent a move. Require a fresh, authorized acquisition for the current
binding and generation before a new request can be considered. Check a
refused refresh, continued peer service and absence of replay. Keep the
runner's refresh sequence in stage 03. P5 owns the invalidation and original
outcome, P6 owns limit admission and P8 demonstrates the consumer path.

## Exit

Before freeze, run `alarm_clear`, `counter_clear`, `reference_action`, `release_action`,
`can_bus_recovery`, `supervisor_recovery`, `probe_motion_actions`, `reads`,
`network_events`, `sdo_reconciliation`, `nmt_services`, `driver_settings`
and `driver_settings_preview`. Reconcile each
[P7 assignment](../../reports/P7.md#inventory-at-30b976e4) with its evidence or blocker in the P5 report.
Record each incident, clear result, reference validity and communications
outcome separately. Verify release, standstill and faults on each reachable
node. Leave unresolved routes inhibited with the precise missing measurement.
A returned heartbeat cannot confirm an earlier write.
