# Prompt 73 - Service timeouts, motion deadlines and freshness

## Timing inventory and decisions

Times below are monotonic owner microseconds unless the interface explicitly names a different unit.
Physical sampling time and physical completion remain separate from host observations.

| Rule and source | Value, owner and purpose |
| --- | --- |
| SDO attempt, `Timing.h`, `SdoClient`, `CanBusOwner` | Each binding defaults to 100,000 us, configurable from 1 to UINT32_MAX. Queue, staging and pending TX share one interval from admission. Handoff starts one response interval. These are finite service failure bounds. An earlier operation cutoff wins, including equality. A possibly transmitted write retains uncertainty. |
| Operation cutoff, move and home | Explicit absolute cutoff or named no-deadline state with zero cutoff. Deadlines are immutable. Failed services, stop, node invalidation, step exhaustion and request ID exhaustion still end work. Home can disable its poll-count limit with an unbounded operation. |
| Console move estimate | Magnitude of prepared displacement at native speed plus both ramp times, multiplied by a percentage (default 200), then margin (default 5 s). Same rule for reverse and zero displacement. An absolute estimate needs current 6064 in the command coordinate basis. Native motion with missing scale or position takes an explicit finite cutoff or `none`. Q11 leaves deceleration and speed changes inferred. |
| Replacement, position setup and velocity stop reserve | Reserve 13 service exchanges for move setup and 21 for replacement where the corresponding checked plan requires them. The velocity stop reserve covers eight exchanges. Exchange budget is 2 x responseTimeoutUs with wide arithmetic. A bounded replacement must fit what remains. An unbounded replacement inherits the explicit no-deadline state. |
| Move, velocity, home, stop, arming and PDO reuse | Independent binding policy. Each defaults to zero (off). Positive age includes equality and is measured from the earliest capture. Stop policy A-20 sizes a positive SDO reuse budget for at least five exchanges. An optional seven-field standstill cycle needs seven exchanges when guarded. |
| Decision evidence, `Reads`, `PdoState` and `AxisSession` | Mandatory current route map, binding, node generation, command acknowledgement order and component progression. Stop naming needs 2100, 6041 and 6061. Motion feedback additionally uses 6064 and 606C, and guarded inputs add 2101. Mode 6 HALT uses actual velocity alongside stop naming. A standstill fence uses 2100 and 606C. An absolute estimate needs the qualified position field in its coordinate basis. A complete report spans earliest to latest component. Every component must advance to count another cycle. Missing fields take the SDO path. |
| Liveness and network observation | Heartbeat producer period belongs to the drive. The application's heartbeat consumer window and boot-up invalidate liveness or dependent identity independently of sample age. SYNC intervals, event timers, route retirement and accepted correlation describe distinct evidence. Shared SYNC does not identify a same-instant sample (Q27). |
| Stop and controller recovery | Stops keep their urgent slot, selected word and application cutoff. Pending transport work must retire. An explicit QUICK_STOP may authorize one labelled unconfirmed write. A held unsent attempt retains its original bound. Controller TX lifetime and marker timeout are separate owner policies. Recovery starts no movement. |
| Motion sequencing | Observation intervals bound host polling. Enable word spacing and experimental observation windows belong to the relevant measured or gated sequence. For bench velocity the enable window is 2,000 ms and spacing is 300 ms. A finite velocity run stops at its chosen duration and has a separate settlement budget. |
| Other console operations | Regular action polling is 10 ms. The regular action observation window and default home cutoff are 10 s. Explicit read, scan, NMT and monitor windows follow the CLI contract. UART waits and output budgets affect delivery independently of native completion. |
| Bench route and arming | Route lifetime 60 s, individual read/write operations capped at 5 s, and backup-print wait 2 s. The binding's timeout drives derived move, mode and stop budgets. Single-axis armings persist independently. The paired route remains available. The optional arming guard measures each axis's own evidence. |
| Soak and negative tests | Soak interval 20 to 60,000 ms, separate operation budget 2 s, dump/final output waits 5 s and last finish bound 10 s. The diagnostic can choose a response or marker timeout to provoke and measure failure. No motor command is replayed. |
| Discovery, commissioning and retained evidence | Active discovery snapshots each target's service timeout separately. Typed identity, communication readback and heartbeat commissioning use the selected binding. An explicit drain marker uses its configured override or the binding timeout. The reviewed raw and PDO experiments validate their fixed 250 ms grants. NMT's 250 ms queue budget bounds transport handoff. |
| Python runners | Command and capture timeouts, keepalive, re-enumeration, paired handoff cutoff and planned stop time belong to the host. An unscaled native move supplies its own explicit command cutoff. The S2 preflight uses the selected binding's advertised timeout when available. It cannot change a binding by checking it. |

## Source and applicability

- MotorControl-RS at `4d5c0b4840d767cc5462fff23e21ab9e2c1753fc` had six modified LC57BK/profile console files on inspection. `src/Axis.cpp::evidence` treats zero age as off while validating identity, generation and ordering. `src/profiles/ess_rs/Position.cpp::prepareMoveAbsolute` and its step deadline retain the operation cutoff. These behaviors carry over. RS485 framing and scheduling remain protocol-specific.
- FieldCore-node at `b5ab02a9a0246bd258a9c61031bf96f216e3163e`, clean on rodtester. `src/devices/rs485_motor/Rs485MotorModule.cpp::applyRuntimeConfig` and `nextStep` apply per-device response timing and avoid motor retries. The command deadline belongs to the caller in `src/cli/owners/Rs485Cli.cpp`.
- CANopenNode's pinned `301/CO_SDOclient.c` upload/download initiation takes a caller-selected timeout in milliseconds. The project's 100 ms default allows host contention. Prompt 56 measured TX done to next RX at 0.15 to 0.26 ms, mean 0.20 ms. Complete event-woken soak reads averaged 4.22 ms. [Measurement](prompt_56.md)
- The 86C English manual p. 17, Chinese manual p. 18 and EDS entries 2100 and 2101 describe U16 monitor and input status. The EDS allows PDO mapping and lists RW where the manuals describe observation. Only decoding was added. The live TPDO1 map lacks 2100 and 606C. No remap was performed. [Stream readback](2026-11-06_pdo_stream.md)
- Existing qualified start-ramp measurements support the 6083 interpretation for acceleration. The use of both ramps for the estimate is application policy. The vendor sources establish neither host acquisition simultaneity nor an absolute coordinate relation across enable. [Ramp analysis](../bench/20261127-p60-ramp-analysis/README.md)

## Verification and fixture

The initial read-only preflight used the installed S2 revision 83d90d2c on COM15, ESP-Prog2 serial 94A990398B40.
Both bindings supplied heartbeats and completed 22 read-only SDOs each. Node 1 reported 2100=0011,
6041=8050, mode 1, actual position -1534 and zero velocity. Node 2 reported 0010, 0050, mode 1,
position 1275 and zero velocity. These readings describe the initial state of the earlier image.

Independent review exercised overlapping PDO maps, a route withdrawn before TX, a missing velocity capture,
duplicate samples, and the coordinate-generation transition owned by homing. The two-map homing regression
accepts a measured 100 ms evidence cap with a 100 ms response timeout. Withdrawal before its trigger
prevents 001F. After the trigger, fresh SDO captures establish the observation in the new generation.
A separate stop regression observes HALT on a qualified TPDO after an aged SDO report, with exactly
one controlword write. These are native tests.

Node 1 completed a 38.156 s, 1 rpm move at 1000 native increments per revolution. A separate
18 s return accepted its replacement 10.844 s after issuing the return command. The sequenced HALT and the
QUICK_STOP requested 5.328 s after its observed terminal both completed. The retained evidence
includes the two earlier admission refusals and the independent same-node restoration.
[Raw bench evidence](../bench/20261202-p73-timing/README.md)

The deadline estimator matched an independent integer-rational calculation in 5,000
cases, including 2,380 representable deadlines. The tests cover checked 6064 provenance,
fractional travel time, wide scale products and named request-ID exhaustion after a
confirmed home trigger. The console accepts a 64-bit stop cap large enough to cover
five exchanges at the maximum supported service timeout.

On the corrected firmware sources, 187 local CTest targets passed together, including
package consumers. The three remaining registered commands passed on a clean archive
of `3ada5d1e`: 22 planning-validator tests, 22 repository tests and 10 offline bench CLI
tests. The archive excludes the unrelated untracked Maxon references in the working
directory. Strict Doxygen 1.13.2 and both ESP32-S2 and ESP32-S3 stack gates
passed. The Linux Clang sanitizer originally caught an unused test constant, then an
atomicity assertion that compared output bytes across a successful evidence read.
The test now checks each refusal against the immediately preceding output.
The corrected firmware commit passed all five CI jobs, including GCC and
Clang under ASan/UBSan, Windows GCC, Arduino and ESP-IDF.
[CI for the flashed revision](https://github.com/janhavelka/MotorControl-CAN/actions/runs/46875301211)

The S2 initially refused its second independent arming before motion. Splitting
the axis attachment into two bounded allocations allowed both drives to arm with
their own evidence. HM1 completed two overlapping moves, HM2 halted one while
its peer completed, and HM3 confirmed both group stops 5.359 s apart from the
HALT terminal to the QUICK_STOP request. With a target of 4000, node 2 reported
4001 on HM1 both while enabled and after release. A separate HM2 repeat reported
4000 at both reads. No position tolerance was inferred.

The subsequent 44-upload, two-node regression verified released standstill and
the five original settings on each drive. HM5 was deferred here; it ran on 2026-12-05 (prompt 66 run 261, below). At the time:
both saved modes are 1, and simultaneous velocity operation would require keeping
one drive in mode 3 while selecting the other. The historical fault-injection
cases also retain their existing fixture limitations. The installed map cannot
qualify a complete stop report on hardware. The corresponding TPDO paths passed
native tests. [Raw records and measured positions](../bench/20261202-p73-timing/README.md)

## Independent audit

Native regressions reproduced a homing and velocity admission failure at the largest
configurable age, `UINT64_MAX`. Age is an unsigned duration. Timestamp ordering and
the monotonic clock domain are checked separately. The corrected homing result can also
be used as an axis reference with this age. Additional tests distinguish age expiry in
reused position and homing inputs from a change of node generation.

MotorControl-RS was clean at `42730d58`. Its `src/Axis.cpp::evidence` checks the age
as a duration and validates reference provenance. FieldCore-node was at `890adee6`
with local changes outside the RS485 motor module. Its `Rs485MotorModule::applyRuntimeConfig`
validates the per-device timeout and rejects automatic motor retries. Neither change
to the CAN age checks alters the device protocol.

Two fake-transport cases exercised decisions at transmit handoff. A home setup or trigger
that waited past the binding's PDO age cap was refused before transmission, including
after the coordinate-generation change. A move that switched to SDO after its TPDO route
was withdrawn completed both observation cycles and sent its final rearm once. The
handoff uses the most recent completed decision cycle for this check.

Changing the binding timeout after velocity arming now updates the automatic eight-exchange
stop reserve at admission. The fake bench exercised a 110,000 µs timeout and retained a
1,760,000 µs reserve. Typed commands and jobs retain named guard refusals and their effective
caps. Replacement refusals report the original operation's cap.

The [integrated verification](prompt_68.md#integrated-verification) covers both audits.

## HM5 on the bench (2026-12-05, prompt 66)

HM5 ran unattended under the owner's return statement of 2026-12-05, in runs 234 to 276 on images
`dcd228cd` and `4dbad890` ([prompt 66 report](prompt_66.md)). The S2 bench has no external I/O wired.

- **Earlier attempts on `6af33075` (runs 172 to 198) did not fit the heap.** With both nodes in mode 3,
  the first console arming (TB1) armed and the second (TB2) was refused `reason=memory`, twice on fresh
  boots; the paired arming `Te` was refused `reason=memory`. Free heap after the console opened was
  15796 bytes, largest block 7680. Mode 1 was restored on both, all five settings read back unchanged,
  and no motion was sent (backlog S38).
- **Heap after the fix.** `f1970e7c` allocates RouteWork (9408 bytes) on demand, and `4dbad890` frees it
  once no route holds it. On `dcd228cd` (run 242) free heap was 27312 bytes after the console opened,
  15340 after arming 1 and 3368 after arming 2, with a largest block of 1280. On `4dbad890` (run 261)
  it was 27296, 15324 and 3352, largest block 1280.
- **DI wiring declaration.** The console velocity was refused "DI1 input admission refused" (242, and
  249 on `4dbad890`) until every DI was declared `io wiring K unconnected` (K = 0 to 6) on each host.
  That declaration states the fixture fact; it does not disable a guard.
- **HM5 (run 261).** Both nodes went to mode 3 first (234 to 237). Trials 1204 and 1205 armed both
  nodes. Then `velocity 30 rpm motor 12000 configured fast` ran on host 0 (node 1) and host 1 (node 2)
  concurrently. Both terminals ended `OBSERVED`, `uncertain=false`, `execution_code=1`. Node 1's `6064`
  moved 35641 to 41170 (5529 counts) and node 2's 24399 to 29930 (5531 counts). Both were left at
  `C050`/`0015`, released and still. A later console `result 161` answered `unknown_operation`, because
  the terminal had already been retired.
- **Restore (269 to 276).** Mode 1 on both nodes. The settings read back unchanged. Nothing was saved.

HM5 is done on these two specimens and this firmware, judged from the drives' reports; the shaft was not
observed.
