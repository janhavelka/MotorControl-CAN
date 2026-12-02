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
