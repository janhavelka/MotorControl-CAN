# Velocity limits, acceleration, microstepping and fault recovery, 2026-11-13

Bench session on the two-drive S2 fixture (CL86-C, one firmware: `1000=00040192`, `1009=000C`, `100A=0020`), velocity
mode 3, under the user's written waiver for this campaign: "Unattended, I accept it" (the option text: "Waiver for
this ladder campaign only: run the velocity ladder, above-limit probe and resolution grid without me at the bench. I
take responsibility; motors bolted, free shafts."). Requests that shaped it, verbatim: "check those boundaries with
practical tests - no need for stopping after first signs of problems - explore the boundaries well"; "try these
motors and how they behave regarding the speeds but also accelerations and microstepping"; "for the acceleration
sweeps - only test these at the edge speeds where it could matter"; "first read the datasheets and try different
approaches to recover a fault driver so you can recover and test more thoroughly the settings and be sure you can
recover from that". One physical observation, relayed by the user during the first fault: "I see the alarm on node 1
- record the shaft turns free and red light blinking." Every other result below is a drive report.

Evidence: [20261113-ladder](../bench/20261113-ladder/NOTE.txt) (log, one JSON line per run, packed record
directories, tools). Images: `28f23ec` (range probe, `2201` write), `6dee27b` (alarm clear in mode 3), `abe945b`
(controlword clear method, NMT reset experiments), `b350da4` (controlword experiment route); each flash and ping is
in its own `docs/bench/20261113T*` directory. Manual facts: [fault recovery and motor limits](2026-11-13_fault_recovery_and_motor_limits.md),
[units re-audit](2026-11-13_units_reaudit.md).

## Method

- Each run: release in mode 3, `60FF`/`6083`/`6084`, words 6, 7, 15 (ZH86 p13), 12 s at the rate, the run's own stop
  at due (HALT when the start report had no running latch, otherwise a quick stop), then reads. One run per MCU
  boot and campaign ledger (runner caps). Cruise speed comes from the record's own `6064` uploads and their times.
- Some quick-stop records ended in `DEADLINE` before settlement was observed. In trial 5112 the `6064` sample about 7 ms after the stop at 60 rpm was unchanged. This cannot bound stopping time at this or other speeds. “Clean” in the ladder means running observed with cruise at least 90% of command. It does not imply a confirmed stop.
- A fault (`FF05`) is recorded, the drive recovered (below), and the climb continues: a failing step repeats once,
  the boundary is bisected to the larger of 100 rpm and 5 %, and higher steps then run once each.

## Speed (2201 = 1000)

| Node | Clean | First fault (FF05) | Notes |
| --- | --- | --- | --- |
| 1 | 60 to 4000 rpm, 4125 rpm | 4250 rpm (4500 twice) | 2000 ms ramps from 1200 rpm |
| 2 | 60 to 4000 rpm, 4500 rpm | 4625 rpm (4750, 5000 twice, 5500, 6000) | same |

- The measured cruise was 0.987 to 0.992 of the command at every clean step (`6064` slope), the same ratio the night
  soak found; `606C` read within a few rpm of the command.
- Some above-range probe results exceeded 3000 rpm in the drive reports. The observations neither raise the documented range nor establish operation at arbitrary higher speeds.
- 1 rpm: `606C` never left 0, so the library never saw the run as running (its rule needs a nonzero `606C`).
- The FF05 came about 0.5 s after the ramp should have reached the speed, with no stop sent (node 1, 4500 rpm, trial
  5198: EMCY at 2.51 s after word 15's acknowledgement, the run's stop due 9.4 s later). The user suspected the fast
  stop; the record rules it out, and none of about 40 quick stops at up to 4000 rpm raised an alarm.
- The two specimens differ by about 400 rpm in top speed. The cause (motor, wiring, supply, tuning) is not
  established; the supply voltage is not recorded.

## Acceleration at the edge speeds (2201 = 1000)

| Speed | 1000 ms | 500 ms | 300 ms | 200 ms |
| --- | --- | --- | --- | --- |
| 1000 rpm, node 2 | clean | clean | clean | not run |
| 3500 rpm, node 2 | clean | clean | | clean (overshoot to 3626 rpm in the first report) |
| 4000 rpm, node 1 | clean | clean | | FF05 |
| 4000 rpm, node 2 | clean | clean | | FF05 |

So near the top speed both rate and acceleration matter: 4000 rpm in 200 ms (about 333 turns/s²) faults on both
drives, 3500 rpm in 200 ms (about 292 turns/s²) does not on node 2. The ramp is taken as the time from rest to the
commanded speed (EN86 p11 figure; units re-audit).

## Microstepping (2201, node 1)

| 2201 | Clean (rpm, pulse rate) | First fault |
| --- | --- | --- |
| 1000 | to 4125 (69 kHz) | 4250 |
| 4000 | to 4250 (283 kHz) | 4375 |
| 10000 | to 4250 (708 kHz) | 4375 |
| 25600 | to 4000 (1.71 MHz) | 4500 (not bisected) |
| 51200 | to 2344 (2.0 MHz) | 3516 (3.0 MHz) |

- At 60 rpm after `2201` changes, `6064` rose 3947, 9868, 25266 and 50526 counts/s at 4000, 10000, 25600 and 51200. This is consistent with a changing reported scale. Shaft speed and the separate `6081` path were not measured in that test. The clean probe results include nominal rates up to 2 MHz. The cause of the higher-rate failures is unresolved.
- At 51200 the limit fell to between 2344 and 3516 rpm. Two explanations fit and neither is established: a pulse
  rate ceiling between 2 and 3 MHz, or the deviation threshold `250A=4000`, which in command pulses is only about
  28° of rotor angle at 51200. Also at 51200, after one alarm clear the FF05 came back (below), which fits the
  second explanation.

## Fault and recovery

**Scope correction, 19 December 2026.** The method comparison below covers
[series 54–122](prompt_50_fault_evidence.json). Trial 5323 acknowledged both
`2301` writes but failed its observation rule and remained uncertain. It
preceded the nine further attempts. The [full ladder](../fault_reference_actions.md#physical-cases)
includes later requests and a second uncertain `2301` result in trial 5696.

FF05 records include `2100=001D`, `6041=C018`, `1001=81` and `603F=FF05`. The user reported a free
shaft and a blinking red LED. EN86/ZH86 p20 lists five flashes in five seconds for position out of
tolerance. The changing `6064` readings after a release report do not establish coast distance.

| Approach | Result |
| --- | --- |
| `prepareClearAlarm` before 2026-11-13 | Refused: it required mode 1, and the mode 1 write is refused while the error register is set |
| `2301` = 1 then 0 (`prepareClearAlarm`, `OBJECT_2301`, now admitted in mode 3) | Of nine attempts after 5323, eight follow-ups showed clear without release (`6041=8010`, `2100=0001`). FF05 recurred after 5616 at `2201=51200`. |
| NMT Reset Node to the drive in `8010` | Boot-up frame within about 1 ms; mode, position, `60FF` and the `8010` report unchanged. Not a power-cycle substitute |
| `6040` = 0x0000, 0x000B or 0x0006 in `8010` | No change (trials 5402 to 5404) |
| `6040` = 0x0080 in `8010` | The first observation cycle in trial 5405 reported `8050`, `2100=0011`, with mode and position unchanged. Eight further cases reported that pair. Shaft release and timing were unmeasured. |
| `prepareClearAlarm`, `CONTROLWORD_BIT7` (`6040` = 0x0080 then 0x0000) | Eleven attempts across both drives had separate follow-ups reporting clear and released. Trial 5352 read `2100=0001` then `6041=8050`. Follow-up 5353 reported `8050`/`0011`. |
| Toggling enable (6, 7, 15) | Not a documented reset; not tried: in mode 3 it starts the motor at the stored `60FF` |

In [series 61](../bench/20261113-ladder/packed/S0061-n1-L60.tar.xz),
trial 5342 on node 1 reported a settled HALT after the 60 rpm run.
Trial 5343 was the separate `p1` read. The controlword
method became the library's default that afternoon (`8090d85`). The earlier
recommendation to follow `2301` with `6040=0080` applied to the observed
`8010/0001` state. The [separate release decision](../fault_reference_actions.md#two-reset-methods)
requires fresh evidence. Never append that word to the alarm-clear sequence.

## Library and bench changes made for this session

`28f23ec` range probe (up to 6000 rpm, attended experiment only), over-speed stop, typed volatile `2201` write;
`6dee27b` alarm clear in mode 3; `abe945b` controlword clear method, measured mode 3 completion, NMT reset
experiments; `b350da4` single-controlword experiment route. All host-tested; CI runs on each push.

## State before the afternoon campaign

Both drives released and alarm-free in mode 3 (`6041=8050`, `2100=0011`), `2201=1000`, `60FF=60` (written and read
back as hygiene), `6064` far from zero (node 1 about 183 million counts after the high-resolution runs). Not run: the
position-mode ladder, reverse velocity, `2201` outside the five grid values, the 25600 bisection, whether a `2201`
value survives a power cycle.

## Afternoon: position mode, the 51200 limit and the enable-fault state

The user then asked: "Do this> the position-mode speed ladder, reverse velocity, and pinning down the 51200 limit",
and "Alarm clear - pick the best method". The controlword reset became the library default (`8090d85`).

**Position mode (node 2, 2201 = 1000).** Finite moves through the library's `move` route under the measured move
record, travelling long enough to cruise (half of each ramp plus 1.2 s at speed):

| rpm | Peak `606C` | Peak `6064` slope | Arrival error |
| --- | --- | --- | --- |
| 300 | 300 | 298 | 0 |
| 600 | 596 | 595 | 0 |
| 1200 | 1192 | 1154 | 0 |
| 1800 | 1786 | 1730 | 0 |
| 2400 | 2381 | 2307 | 0 |
| 3000 | 2975 | 2884 | 0 |

Every move ended exactly on its target. The slope column is coarse (one to two second samples). Node 1's position
ladder could not run (below). Above 3000 rpm position mode needs its own probe (`6081` is capped at the documented
3000 rpm in the library); not done.

**Node 2 at `2201=51200`.** With 2000 ms ramps, targets of 60, 2344, 2600, 2800 and 3000 rpm
preceded the first FF05. [Trial 5877](../bench/20261113-ladder/ladder.jsonl) recorded `606C=2976`
twice at 3000 rpm (2.56 MHz nominal). Its quick stop ended uncertain (`rc=3`, `completion=0`,
`needs=1`). Trial 5881 at 3200 rpm (2.73 MHz) recorded FF05 before cruise. Node 1 had reached
2344 and faulted at 3516. Neither sequence locates an internal ceiling or eliminates deviation-related
causes. The [later 500 ms ramp trial](2026-11-16_hil_campaign.md#s21-discriminator-and-2500-persistence) ran on node 1.

**The enable-fault state.** After an FF05 at 51200, both drives (node 1 at 15:22Z, node 2 at 15:48Z) fault at every
later enable. At enable word 7 (`6041=8033`, before word 15) the drive reports 175 to 256 rpm in `606C` with no motion
command. The library's velocity enable refuses it at once (word 7's cycle must be stationary), and the drive raises
FF05 (`6041=803B`). Node 1’s position report changed by roughly 7,300 counts. No shaft witness established travel. The controlword and `2301` clears removed the alarm but further enables faulted. Counter zero, NMT Reset Node and subdivision changes did not resolve the recurrence. The observed word 7 count step alone cannot explain it.
The later investigation, with the power cycle that cleared the state, the loop selector, the open-loop enable and
`6040=0x0000`, is in [the enable-fault report](2026-11-13_enable_fault_state.md).

**Reverse velocity.** Implemented and host-tested (`8090d85`: `VelocityEvidence::reverseProbe`, runner `--reverse`,
route protocol 12). Run on node 1 at 17:08Z to 17:13Z, after the power cycle, at `2201=1000` (image `0db0c1f`), one
run per step through the reverse probe, with 1000 ms ramps up to 1000 rpm and 2000 ms above:

| Command | `606C` cruise | `6064` slope | Ratio | Stop |
| --- | --- | --- | --- | --- |
| −60 | −60 | −59.5 | 0.992 | HALT, confirmed |
| −300 | −296, −298 | −297.6 | 0.992 | HALT, confirmed |
| −1000 | −991 | −989.5 | 0.990 | Quick stop, unconfirmed (the known reserve limit) |
| −2000 | −1983 | −1980.0 | 0.990 | As above |
| −3000 | −2975, −2973 | −2972.3 | 0.991 | As above |

A negative `60FF` (two's complement) runs `6064` down and reports a negative `606C` at the same ratio as forward
runs; no run tripped the 2 rpm sign check. Which way the shaft turns was not observed, so Q03's physical direction
stays open. Node 2 was not run (enable-fault state). Afterwards node 1's `60FF` was written back to 60 (trial 6030,
read back).

After the reverse series node 1’s target was restored. The [enable investigation](2026-11-13_enable_fault_state.md) records the distinct node states before and after the second power cycle. The [November 16 campaign](2026-11-16_hil_campaign.md) covered the remaining node 1 position and node 2 reverse probes. See [P2](P2.md) for the open reverse qualification.

## Open questions

- Why the top speed differs by about 400 rpm between the specimens; the supply voltage and motor nameplates.
- The FF05 and subsequent enable-fault mechanisms. A power cycle cleared the observed recurrence under the recorded conditions. No threshold-setting experiment has established the cause.
- The cruise ratio of about 0.99 (units re-audit) and the step back of `6064` at enable.
