# Enable-fault state (backlog S21): investigation, 2026-11-13

The user's request after the first power cycle: "power cycled - investigate the finding thoroughly and investigate
all other possible options". Two CL86-C specimens, one firmware (`1000=00040192`, `1009=000c`, `100A=0020`), S2 bench
on COM15, under the user's unattended waiver for this campaign. Every value below is a drive report unless it is
marked otherwise. Labels: **M** measured, **I** inferred, **D** documented. Earlier context:
[afternoon report](2026-11-13_velocity_limits_and_fault_recovery.md#afternoon-position-mode-the-51200-limit-and-the-enable-fault-state)
and the [source audit](2026-11-13_enable_pull_sources.md). Evidence: `docs/bench/20261113-ladder/` (series S0163 to
S0197, `night.log`, `ladder.jsonl`, the NMT plans' directories).

## Summary

- **Preceding events (M, 3 of 3).** An FF05 during high-rate runs at `2201=51200`: node 1 at
  3516 rpm (trial 5612), node 2 at 3200 rpm (trial 5881), and node 2 again at 3300 rpm (trial 5935) right after a
  power cycle had cleared the state. FF05s at `2201` 1000, 10000 and 25600 (speed and acceleration limits) were
  followed by clean enables.
- **Signature (M).** In nine [velocity attempts](../records/lichuan_c_velocity_forward.md) the drives reported
  `6041=8033` and `606C` 121 to 256 rpm at word 7 before a motion command. Eight logged FF05. The closed-loop fault appeared 0.50 to 0.51 s after acknowledgement (`6041=803B`, `2100=0019`). The released position readings differed by about 8,150 counts between attempts. No shaft witness established the travel.
- **Recovery (M).** Of the interventions tried, only a drive power cycle cleared the observed condition. The attempts included
  NMT Reset Communication, the loop selector `2500` toggle, an open-loop enable, `6040=0x0000` from the
  switched-on state and a second NMT Reset Node.
- **Open-loop case.** The velocity enable refused at word 7. Node 2 reported switched on (`8033`, `2100=0001`, no alarm). At this revision the bench [controlword route](../hardware_bench.md) sent `6040=0x0000` and the next report indicated release (`8050`, `2100=0011`). This one observation does not establish a general release procedure.
- **Limit.** These cases do not establish a safe command rate. The later [software guard](prompt_72.md) is a project policy.

## The two counters (M, with I where marked)

A change in the reported position reference is a plausible explanation for the abrupt `6064` steps within one 42 ms cycle while `606C` read zero. The [source review](2026-11-13_enable_pull_sources.md#1-6064-and-606c) found no documented counter selection. The data below cannot identify internal counters or exclude simultaneous shaft motion.

| Node 2 trial | Run before | Word 7 step | Note |
| --- | --- | --- | --- |
| 5266 to 5290 | quick stops 2400 to 4000 rpm, `2201=1000` | −2,365 to −13,332 | Increasing reported offset |
| 5294 to 5302 | quick stops at 1000 rpm | −16,709 to −17,094 | About 190 counts per stop |
| 5684 to 5740 | HALT stops at 60 rpm | −47,946 to −47,929 | Small variation after HALT |
| 5922 | First enable after the power cycle, `2201=51200` | 0 | Clean |
| 5932 | After one 2344 rpm quick stop | −51,843 | About one nominal turn of count difference |
| 5935 | After a HALT | −51,581 | Clean |
| 5873, 5877, 5881 | Quick stops at 2800 and 3000 rpm, before the first fault | −65,470, −142,394, −232,590 | All clean at word 7 |
| 5942, 5951, 5965, 5976 | Fault state, after the 3300 rpm FF05 | −161,279, −153,112, −144,908, −136,818 | `606C` 256 at word 7. FF05 on the first three attempts. No FF05 in open-loop trial 5976. |

Clean enables had steps up to 232,590 counts, and faulting enables had smaller ones; one faulting enable on node 1
(trial 5733, after `2302`) had none. The visible step alone does not predict the fault. In the fault state, word 7 always showed
the same command count on node 2 (26,655,924 at 16:28Z to 16:45Z), while the released count fell 8,167, then 8,204,
then 8,090 counts between successive attempts. One hypothesis is that the closed loop drove the
rotor toward the command position for about 0.5 s before faulting. No independent shaft measurement
confirms the direction or travel in these trials.

## Recovery options tried

Node 2 unless stated; each step in a fresh MCU boot.

| Option | When (UTC) | Result |
| --- | --- | --- |
| `6040` 0x0080 then 0x0000 (library default clear) | Node 1, afternoon; 16:27 to 16:44 | Alarm cleared, released `8050`/`0011`; the next enable faulted |
| `2301` 1 then 0 | Node 1, afternoon | Same |
| Counter zero `2302` | Node 1, trials 5733, 5835 | Both counters 0; the next enable faulted |
| `2201` to 51200 or 1000 | Both nodes, afternoon | No change |
| NMT Reset Node | Node 1 afternoon; node 2 17:02 | Boot-up frame only; reports unchanged |
| NMT Reset Communication | 16:28 | Boot-up frame only; the next enable faulted (16:30) |
| `2500` 2 → 1 → 2, released, read back | 16:42 to 16:44 | Written and confirmed; the next enable faulted (16:44) |
| Open-loop enable (`2500=1`, 60 rpm) | 16:45, trial 5976 | Word 7: `8033`, `606C` 256, `6064` the command count. The library refused before word 15; no FF05. The drive stayed switched on, `8033`, `2100=0001` |
| Stop route on that state | 16:45, 16:47 | Refused: a stationary report has nothing to stop |
| `6040=0x0000` from `8033` | 17:00, trial 5991 | Released, `8050`/`0011`. `606C` then read 1711 with `6064` at the command count, both constant from 17:00 to 17:03 across MCU boots |
| `2500=2` again, released | 17:01 | Written and confirmed; reports unchanged |
| Power cycle (user) | Before 16:17 | Cleared both drives: power-up `8037`/`0001`, `6064` 0; node 2 then ran clean at 60 and 2344 rpm at 51200 |

This session omitted factory restore `2300`, unwired DI function 4 and a mode 1
enable in that state. Nonzero `606C` after the open-loop test prevented another enable.
[10 December run 212](../bench/20261210-attended/README.md) later exercised the guarded
mode 1 path on node 2. A separate release succeeded while the enable remained uncertain.

The three-minute `606C=1711` reading while released does not establish constant rotor speed. No one observed the shaft. The open-loop source of `6064` remains uncertain.

## What the state is

The repeated FF05 near word 7 is consistent with a persistent internal condition. No documented mechanism was identified. At `2201=51200` node 2 reported 2976 rpm twice at a 3000 rpm target (trial 5877, stop uncertain) and faulted at 3200 rpm, equivalent to nominal rates of 2.56 and 2.73 MHz. These samples do not locate an internal rate ceiling or rule out deviation-related behavior. The [later trial](2026-11-16_hil_campaign.md#s21-discriminator-and-2500-persistence) at 3000 rpm and 500 ms was on node 1.

## Consequences

A cleared alarm and green LEDs did not prove the next enable would succeed. Trial 5733 faulted without a visible position step. Keep the fault and execution history, and do not infer that a power cycle makes another enable safe.

[Prompt 72](prompt_72.md) implemented a pulse-rate check, per-axis advisory and conditional release path. The earlier proposal to send `0000` immediately on a nonzero `606C` is superseded. The library uses the acknowledged word 7, evidence that word 15 was unsent and fresh observations. [P1](P1.md) keeps the physical cancellation, displacement and torque questions open.

## State left and next measurements

- Node 2, before the second power cycle: released `8050`/`0011`, mode 3, `2201=51200`, `2500=2` (read back), `606C`
  reading 1711, `6064=26655924`, `60FF=60`, in the enable-fault state. Every enable route refused it while `606C`
  was nonzero.
- Node 1, before the second power cycle: clean since the first; after its reverse runs, released (`6041=C050`,
  `2100=0015`), `2201=1000`, `60FF=60`.
- 17:30Z (user, relayed): "i see both drives green leds - not cycled yet". At 17:33Z a check through the library:
  node 1 ran 60 rpm (running reported, cruise ratio 0.987, released afterwards); node 2 was refused before any write
  (`606C` 1711 while released, trial 6036). Node 2 is not operable until a power cycle; its green LED matches its
  report of no alarm, which this state does not need.

**Second power cycle (user, "cycled", before 17:38Z).** Both drives came up in the power-up report (`8037`/`0001`,
`6064` 0, `606C` 0, `60FF=120`, the EDS default). Node 2's `2201` read 1000 (trial 6048): the 51200 written at
16:23Z without a save did not survive that power cycle. `2500` read 2, as before the cycle, so its
persistence could not be determined from that cycle. After the usual power-up release both drives ran 60 rpm at `2201=1000` cleanly (node 2
trial 6052, node 1 trial 6063, ratio 0.992, HALT confirmed). So the power cycle cleared the state again, for the
second time on node 2.

**Later work.** The [November 16 campaign](2026-11-16_hil_campaign.md) covered the node 1 position ladder and node 2 reverse probe. One unsaved `2500=1` returned to 2 on node 2 after a power cycle. Node 1’s [earlier negative velocity results](2026-11-13_velocity_limits_and_fault_recovery.md) included unconfirmed quick stops. Neither series qualifies reverse operation. See [P2](P2.md).
