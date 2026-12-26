# Motion campaign and overnight communication stress, 2026-11-05

The user asked for every currently possible drive setting and motion to be run with the existing code: speeds, accelerations, normal and fast stops, and microstepping, watching for any unexpected behavior, error or state change. That was followed by a communication stress campaign until 14:00 local the next day. **One firmware, two specimens; nothing here qualifies a firmware or a production capability.** It continues the [2026-11-04 session](2026-11-04_bench.md).

**Not run: microstepping.** `2201` (command pulses per revolution) has no typed write in the library: its gate stays closed because the manuals give contradictory ranges (`0..65535` against `400..51200`) and no effect, and the request was not to add code ([packet 12](handoff_19_33/packet_12.md)).

**The overnight campaign started a day late.** A blocking question asking for the drive power cycle, sent at 19:08Z on 2026-11-04, was answered at 15:36Z on 2026-11-05, and the bench stayed idle meanwhile. The communication stress therefore ran from 15:42Z on 2026-11-05 to 13:00Z on 2026-11-06.

## Motion campaign

| Item | Value |
| --- | --- |
| Fixture | As on 2026-11-04: ESP-Prog-2 on COM15, ESP32-S2, two CL86-C, nodes 1 and 2, 1 Mbit/s, motors fixed to the table, shafts free |
| Image | `2920479` ([upload](../bench/20261104T1849Z-s2-upload/build.json)), reset by esptool, controller started |
| Power-up | The user power-cycled both drives at about 15:36Z. The lead entered `HOLDING` from the drive reports for 704 and 712. No one checked the shafts by hand. The provenance notes are linked below. |
| Ledger | [`20261105-campaign.jsonl`](../bench/20261105-campaign.jsonl), 12 motion admissions, the firmware's per-boot cap |
| Observation | Drive reports only |

| Trial | Node | Case | Result |
| --- | --- | --- | --- |
| [701](../bench/20261105T1537Z-p1-node1-701/rx.txt), [702](../bench/20261105T1537Z-p1-node2-702/rx.txt) | 1, 2 | Reads | Both at the power-up state: `8037`, `2100=0001`, mode 0, `6064=0`, no error |
| 703, 704 | 1 | Mode 1, enable | As on every power-up: 6 → `8031`/`0011`, 7 → `8033`/`0001`, 15 → `8437`/`0001` |
| [705](../bench/20261105T1538Z-move10-node1-705/rx.txt) | 1 | Library move 0 → 1000, **10 rpm**, ramps 200/200 ms | `SUCCEEDED` at **1000**: `6064` 0, 241, 496, 751, 998, 1000 at 1.55 s cycles, about 165 pulses/s; `606C` 11, 9, 9, 1 |
| [706](../bench/20261105T1539Z-move60neg-node1-706/rx.txt) | 1 | Library move 1000 → −1000, **60 rpm**, ramps 1000/1000 ms | `SUCCEEDED`, **completion reported at −999**; `606C` −60 and −54: signed rpm. A read 40 s later ([707](../bench/20261105T1540Z-p1-node1-707/rx.txt)) gave −1000 with `607A=−1000` |
| [708](../bench/20261105T1540Z-moverel120-node1-708/rx.txt) | 1 | Library **relative** move +3000, **120 rpm**, ramps 100/100 ms, base `ACTUAL` | `SUCCEEDED` at **2000** exactly; `606C=120` at speed |
| [709](../bench/20261105T1540Z-position300-halt-node1-709/rx.txt) | 1 | Position 2000 → 12000, **300 rpm**, ramps 500/500, **HALT** after 2 cycles | `010F` at `6064=3336`, `606C=296`; running cleared about 0.6 s later, stop `OBSERVED` |
| [710](../bench/20261105T1541Z-rearm-halt-node1-710/rx.txt) | 1 | Rearm from the halt | Stopped at **4728**, 1,392 pulses after the `010F`; `000F` did not resume the move |
| 711, 712 | 2 | Mode 1, enable | As node 1 |
| [713](../bench/20261105T1541Z-position200-quick-node2-713/rx.txt) | 2 | Position 0 → 10000, **200 rpm**, ramps **2000/2000**, **quick stop** after 2 cycles | `000B` at `6064=854`, `606C=101`, still accelerating. Reported release with `2100=0014` (running latched), `6064` rose to **896**, and two still cycles completed the stop `OBSERVED` |
| [714](../bench/20261105T1542Z-p1-node1-714/rx.txt), [715](../bench/20261105T1542Z-p1-node2-715/rx.txt) | 1, 2 | Reads | Node 1 enabled at 4728 (`0037`, `2100=0000`); node 2 released at 896 (`4050`, `2100=0014`) |

Every record: TEC and REC 0 at admission and terminal, `lost=0`, largest service gap 5 ms, least stack ever free 6,992 of 12,288 bytes. No EMCY, alarm, error register, refused route or console loss.

### What the drives showed

- **Speed and direction.** Position changes tracked commands at 10, 60, 120 and 300 rpm. Trial 713 stopped during acceleration toward 200 rpm. Its `606C` samples were 0, 101 and 0. Negative motion gave a negative reading in the 60 rpm test.
- **Completion.** Trial 706 reported −999 at completion and −1000 later. Trial 121 had shown 251 then 250. These offsets cannot establish the width of the in-place window.
- **Deceleration.** In trial 709 the 300 rpm HALT with a 500 ms setting covered 1,392 reported counts, compared with 1,250 for an ideal linear ramp from 5,000 counts/s. A single trial cannot determine the ramp law or reaction time.
- **Quick stop.** After `000B` in trial 713, the drive reported release and a further 42 counts. No shaft or torque measurement establishes the stopping distance.
- **After HALT.** No resumption was reported within 2 s in 710 or within 8 s in 408. These windows give no guarantee for other conditions.

Nothing unexpected beyond these: no fault, no lost record, and every library outcome matched the drive's reports.

## Console-loss A/B, completed

Two runs of 3 h each with the drives answering, 20 ms reads, 60 s summaries, on `e7f28ac` and `2920479`:

| Run | Keepalive | Reads per node | Losses | When |
| --- | --- | --- | --- | --- |
| A [`20261104-soak-ab-plain3`](../bench/20261104-soak-ab-plain3/summary.txt) | Off | 186,169 | 2 in 180 bursts | 17:19:11, 17:50:11 |
| B [`20261104-soak-ab-keepalive3`](../bench/20261104-soak-ab-keepalive3/summary.txt) | 1 s, 10,568 newlines sent | 186,159 | 3 in 180 bursts | 19:55:53, 21:07:53, 21:12:53 |

All five events fell in the first lines after about 60 s of quiet. Run B still showed damage with keepalive active. The later [byte review](bench_closure_18_33/packet_5.md) found truncation and replacement of different lengths. The cumulative counters reported successful reads.

## Overnight communication stress

Read-only soaks on `2920479`, motion waived off: no enable, mode change, write or motion. Before each run the S2 was reset through esptool's hard reset and pinged twice. The first ping catches the boot banner and is kept only in disposable build output; the second is retained. Node 1 reported enabled at 4728 and node 2 reported release at 896 with `2100=0014`, as the motion campaign left them.

### R1: 20 ms reads, 1 s summaries

[`20261105-stress-r1-summary1s`](../bench/20261105-stress-r1-summary1s/transitions.txt), 15:42Z to 18:42Z. Its capture, timing and summary files are stored as lossless xz; `COMPRESSED.json` holds the original SHA-256 values, and the `rx.bin` value matches the runner's record. R2 is stored the same way.

**CAN: clean.** 184,761 operations and 646,669 SDO steps per node, every one successful. No timeout, abort, TX rejection, drop, bus error or recovery; TEC and REC 0 throughout. Largest service gap 4.8 ms, slowest operation 6.9 ms, least free stack 9,008 bytes, heap unchanged. Against the 60 s-summary A/B runs, the extra console output cost 0.8% of the read rate (184,761 against 186,169 operations).

**Transitions.** At the first replies both nodes went from `health=UNINIT` to `READY` and from `eligibility=0x4` to `0xE`, as at every start. After that only node 2's position changed:

| UTC | Node 2 `6064` | `606C` |
| --- | --- | --- |
| 16:42:01 | 896 → 895 → 850 → 814 → 741 → 690 → 654 | 0, −45, 0, −45, −22, −5, 0 rpm |
| 16:42:03 | 654 → 658 → 721 → 781 → 821 | 9, 35, 1, 0 rpm |

**User-reported hand turn.** The [attendant’s note](../bench/20261105-stress-r1-summary1s/NOTE.txt) explains the change on node 2. Its reported position changed by 242 counts one way and 167 back within 2 s. `6041` stayed `4050` and `2100` stayed `0014`. The S2 sent only reads. Node 1’s reported position did not change. No torque was measured.

**Console.** R1 had 182 events in 10,686 bursts (1.7%), with 20, 25, 28, 32, 42 and 35 per half hour. They occurred in the first 600 bytes despite under a second of quiet. Long idle is therefore unnecessary. The earlier 60 s runs had only two and three events each.

On November 3 the 200 ms read run showed no detected damage in 1,199 bursts ([record](../bench/20261103-soak-burst1s/summary.txt)). Both the image and read interval differed from R1.

### R2: R1 repeated after an S2 reset

[`20261105-stress-r2-summary1s-repeat`](../bench/20261105-stress-r2-summary1s-repeat/transitions.txt), 18:45Z to 21:45Z, same settings.

**CAN: clean**, as R1: 184,764 operations and 646,680 steps per node, all successful; TEC and REC 0; largest gap 4.8 ms. **No signal changed after the first replies**: node 2 reported 821.

**Console.** R2 had 212 events in 10,672 bursts (2.0%), with 28, 42, 25, 36, 45 and 36 per half hour. All were in the first 602 bytes. The half-hour counts did not repeat R1’s pattern. Their cause remains unknown.

The runner refuses read intervals under 20 ms (`--interval-ms must be 20..60000`), so a 5 ms run was not possible; 20 ms is the heaviest load it offers.

### R3: 200 ms reads, 1 s summaries

[`20261105-stress-r3-reads200ms`](../bench/20261105-stress-r3-reads200ms/transitions.txt), 21:46Z to 00:46Z, on a fresh S2 reset with the same image and the same bridge session.

**CAN: clean.** 26,997 operations and 94,495 steps per node, all successful, exactly one operation per node every 400 ms. TEC and REC 0, largest gap 4.2 ms, no signal changed after the first replies.

**Console.** No damage was detected in 10,791 bursts with the same 1 s summaries, roughly 16.6 MB and the R1/R2 image. This is consistent with a load-dependent effect.

**What the read load changes.** At 20 ms the S2 slipped 140,119 ticks and waited for the preceding operation in 2.0 million turns, giving about 34 operations/s against 50 scheduled. Both counts were zero at 200 ms. The firmware submitted at most 16 bytes to the UART FIFO per turn. Less frequent servicing can change UART timing. FIFO acceptance alone cannot demonstrate what left GPIO43.

### R4: 50 ms reads, 1 s summaries

[`20261106-stress-r4-reads50ms`](../bench/20261106-stress-r4-reads50ms/transitions.txt), 00:47Z to 03:47Z, fresh S2 reset.

**CAN: clean.** 107,990 and 107,989 operations per node, all successful, one per node every 100 ms; TEC and REC 0, largest gap 4.6 ms, no signal change after the first replies.

**Console: 72 losses in 10,799 bursts (0.67%)**, 19, 12, 12, 12, 9 and 8 per half hour. **The schedule held**: 0 slips, and only 39 turns in which an operation waited for its predecessor. So a saturated loop is not needed for the loss; its rate rises with the CAN operation rate. The losses also spread further into a burst than at 20 ms: reported lines began up to 1,455 bytes after the summary line, against at most 602.

**Character checks.** All captured lines used printable ASCII, but some contained altered or duplicated bytes. The packet 5 review below identifies examples. These data do not localize the fault.

### R5: 100 ms reads, 1 s summaries

[`20261106-stress-r5-reads100ms`](../bench/20261106-stress-r5-reads100ms/transitions.txt), 03:48Z to 06:48Z, fresh S2 reset.

**CAN: clean.** 53,995 and 53,994 operations per node, all successful; TEC and REC 0, largest gap 4.2 ms, 0 slips, no signal change after the first replies.

**Console: 8 losses in 10,799 bursts (0.07%)**, between 375 and 1,421 bytes into a burst; no byte outside printable ASCII.

### The loss against the read rate

All five runs used the same image and 1 s summaries. They ran sequentially, so time and host load were uncontrolled.

| Run | Reads | Operations per second | Slips | Bursts | Losses | Per burst |
| --- | --- | --- | --- | --- | --- | --- |
| R1 | 20 ms | 34 | 140,119 | 10,686 | 182 | 1.7% |
| R2 | 20 ms | 34 | 140,026 | 10,672 | 212 | 2.0% |
| R4 | 50 ms | 20 | 0 | 10,799 | 72 | 0.67% |
| R5 | 100 ms | 10 | 0 | 10,799 | 8 | 0.07% |
| R3 | 200 ms | 5 | 0 | 10,791 | 0 | 0 |

R4 had 72 detected events against eight in R5. R3 had none in its 3 h window. These observations cannot establish a loss-free operating rate. Reported SDO results and completeness of the serial record are separate.

### R6: closing endurance soak, cut by a power failure

[`20261106-stress-r6-endurance`](../bench/20261106-stress-r6-endurance/transitions.txt), 20 ms reads and 60 s summaries from 06:49Z, planned until 13:00Z.

**The host PC lost mains power at about 08:34Z**, 1 h 45 min in. The S2 and the ESP-Prog-2, powered from its USB, went down with it, so the runner wrote no `run.json` and the trial replays as `incomplete` (`capture_failed`, `soak_no_end`). Up to the cut, the last summary at 08:34:03Z:

- **CAN: clean.** 108,607 and 108,608 operations per node, all successful except one per node still in flight when that summary was printed; 760,253 frames each way with no TX rejection, drop, timeout or bus error; TEC and REC 0; largest gap 4.8 ms; no signal change after the first replies.
- **Console: no loss in 105 bursts.** At the A/B's 60 s-summary rate about 1.5 to 2 were expected, so this is not a significant difference.

**The drives kept their power.** After the PC came back, the S2 was reset and pinged, and the first replies of R7 at 09:17Z read both nodes exactly as before the cut: node 1 enabled (`0037`) at 4728 with `2100=0000`, node 2 released (`4050`) at 821 with `2100=0014`. These matching samples do not establish drive behavior during the outage or in other host-loss cases. The S2 lost its session, as on every MCU restart, and sent no write when it came back.

### R7: closing soak after the outage

[`20261106-stress-r7-after-outage`](../bench/20261106-stress-r7-after-outage/transitions.txt), 20 ms reads and 60 s summaries, 09:17Z to 13:00Z (14:00 local), as planned. The runner process outlived the session that started it and ended at its stated time.

- **CAN: clean.** 230,241 operations and 805,849 steps per node, all successful; TEC and REC 0; largest gap 4.8 ms; no signal changed after the first replies.
- **Console: 3 losses in 222 bursts (1.4%)**, the A/B's rate at 60 s summaries. The trial replays as `incomplete` only for those lost lines.

### Campaign summary

| Run | Reads | Summaries | Duration | Approximate operations per node | Detected console events per burst |
| --- | --- | --- | --- | --- | --- |
| R1 | 20 ms | 1 s | 3 h | 184,761 | 1.7% |
| R2 | 20 ms | 1 s | 3 h | 184,764 | 2.0% |
| R3 | 200 ms | 1 s | 3 h | 26,997 | 0 |
| R4 | 50 ms | 1 s | 3 h | 107,990 | 0.67% |
| R5 | 100 ms | 1 s | 3 h | 53,995 | 0.07% |
| R6 | 20 ms | 60 s | 1 h 45 min, cut by the power failure | 108,607 | 0 of 105 |
| R7 | 20 ms | 60 s | 3 h 43 min | 230,241 | 1.4% |

The S2 reported about 897,000 operations per node across the campaign. The available summaries showed no CAN error or timeout. R6 ended during a power failure with operations pending, and serial damage limited reconstruction of individual events. The user reported the R1 hand turn.

## Correction, 2026-11-06 (bench continuation packet 1)

A later review compared this report's prose with its retained trial records. The findings above incorporate these corrections. Quoted claims in this table are superseded. The motion campaign's results are drive reports: nobody observed a shaft, and the user's only physical statement about one is the R1 hand turn below.

| Original sentence | Provenance and correction |
| --- | --- |
| Power-up: "the enable's power-up observation was taken from the drives' own reports" | Trials 704 and 712 nonetheless store HOLDING in `operator.power_up_shaft`, entered by the lead from the start report, and a typed ATTENDED confirmation also entered by the lead. Neither is an observation; see their NOTE.txt ([704](../bench/20261105T1537Z-p3-node1-704/NOTE.txt), [712](../bench/20261105T1541Z-p3-node2-712/NOTE.txt)) |
| Trial 713: "coasted to **896**" | The position report advanced to 896 after the release; no shaft was observed |
| "`6064` followed the commanded rate at 10, 60, 120, 200 and 300 rpm" | Not at 200: trial 713 was stopped while accelerating and never reached it (`606C` 0, 101, 0). The other four rates stand as drive reports |
| "So `2100` bit 0 comes on within one pulse of the target" | Observed offsets were 0 or 1 pulse (121 and 706: 1; 211, 411, 705 and 708: 0). The window's size is not measured |
| "Deceleration follows the ramp setting" | One HALT (709), one ramp setting |
| "A fast stop releases the motor at any speed", "the free shaft coasted 42 pulses" | Drive-reported release (`2100` bit 4 set, `6041` low bits 000) at standstill (124 on node 2 from `000F`; 126 and 208 on node 1 from `010F`), during moves from `001F` in mode 1 at 30 rpm (213 on node 2, 413 on node 1) and at about 100 rpm while accelerating (713 on node 2), and at power-up (503). The 42 pulses are position reports. Torque was not observed in any of these trials |
| "Clearing a halt never resumes it" | It did not resume within 2 to 8 s on node 1 in two trials (408 after 406 at 6 rpm; 710 after 709 at 300 rpm), with the target retained (`607A=12000` in 714) |
| Overnight stress: "Node 1 stayed enabled and holding at 4728"; R1: "node 1, enabled and holding, did not move" | Drive reports (`6041=0037`, `2100=0000`, `6064` unchanged); node 1's shaft was not observed |
| R1: "A drive in that state applies no torque, so an outside force turned the shaft" | The cause is the user's own statement of 2026-11-06 09:56Z that they turned node 2's released shaft by hand ([NOTE](../bench/20261105-stress-r1-summary1s/NOTE.txt)); "applies no torque" is an inference from the drive's report, consistent with that hand turn |
| R6: "A host or MCU power loss therefore left the drives' state unchanged" | This one outage: the drives kept their own supply, and the reports before and after the cut matched. No other host or MCU power loss is covered |

## Correction, 2026-11-06 (bench continuation packet 5)

An independent review of the console-loss sections against the retained host bytes, with `scripts/s2_uart_compare.py` and same-kind neighbouring lines, found these claims overstated or wrong. The results above incorporate the corrections. Estimates of missing text use neighbouring summaries.

| Claim above | Correction |
| --- | --- |
| A/B: "Every loss, in both runs, was a 64-byte transfer in the first lines of a summary burst" | Each of the five losses fell in the first lines of a burst after about 60 s of quiet. Run A lost 64 bytes in line 1070, and line 1411 had 32 bytes replaced by the bytes 64 later; run B lost 64 bytes across lines 772-773, lost 32 bytes in line 1619, and line 1564 had 48 bytes replaced by the bytes 64 later |
| R1: "The rate per burst did not change with the quiet spell" | It was similar (1.7% against 1.1 to 1.7%, the latter from 2 and 3 events); losses after under 1 s of quiet show that long idle is not required |
| R3: "A loop busy with CAN service feeds less, and the UART stream breaks up. It still cannot drop a byte the FIFO accepted." and "What vanishes is a whole 64-byte USB full-speed transfer" | A turn lengthened by CAN service feeds less; whether the UART output then breaks into groups is inferred, not measured. In the firmware no path discards a formatted console byte (`Soak::pump` waits for room for the whole line, `ProbePlatform` dequeues only bytes `uart_tx_chars` accepted, `lines=` equals `n=`, `conRej=0`); that covers formatting and console admission only, and nothing shows that every accepted byte left GPIO43. In the host bytes about 140 of R1's 182 damaged lines lost exactly 64 bytes, 19 lost 16, 32 or 48, about 20 lost 11 to 58, and 3 kept their length; at 50 ms only 15 of 71 were exactly 64 bytes, at 100 ms none of 8. Hypotheses, not shown: the bridge mishandles the stream under CAN load; the 64-byte period suggests USB packet or bridge buffer handling; the 8 and 16-byte granularity fits the firmware's 16-byte feed per turn as well as short USB packets |
| R4: "No byte was ever altered ... every damaged line is a clean splice" | No line holds a byte outside printable ASCII, but R1 line 92107 holds `t=839v938639` where its neighbours bound the value to 8394938639 (0x34 received as 0x76), and four lines carry 32 to 48 bytes copied from 64 bytes later (A line 1411, B line 1564, R1 lines 11550 and 99583). UART noise is not excluded, and an ASCII check cannot detect one digit changed into another |
| "All five runs used the same image and 1 s summaries, so they differ only in the read interval" | The read interval was the only setting changed; the runs were sequential, one per interval except 20 ms, so host load and time of night were not controlled |
| "Doubling it from 10 to 20 operations per second multiplied the loss by about 9" | By about 9 (8 against 72 events; the ratio lies between about 4.5 and 20) |
| "at up to 5 read operations per second the console stayed lossless for 3 h" | showed no detected loss for 3 h |
| "The CAN side never lost a read in any run, so none of this affects the library's evidence" | The S2's cumulative counters report every read successful; console loss affects the completeness of the retained record, not those CAN outcomes |
