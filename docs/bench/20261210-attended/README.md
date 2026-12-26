# Saves, node and bitrate changes, factory restore and checked startup on the S2 fixture (2026-12-10 to 2026-12-16)

The fixture is the ESP32-S2 bench board on COM15 (ESP-Prog2 serial `94A990398B40`, chip ESP32-S2FH4 revision
v1.0, MAC `dc:b4:d9:b5:a6:ce`, host UART 2,000,000 baud, flashing at 115200 baud). It drives two Lichuan CL86-C
drives, nodes 1 and 2, on 1 Mbit/s Classical CAN (500 kbit/s during part of B13). Run numbers are the
`.build/c1210` directories and the item names (A1 to A6, B0 to B15, PC0 to PC8) are those of the campaign
runbook. The owner was at the bench on both days. Their message of 2026-12-10, recorded in every campaign
request, is the authorization: "You have my YES/OK for running saves/communication changes and others. Im
present at the bench, i can do dip switches and power cycles too ... Test the rest of the release cases too.
Simply said - do all the rest of the testing needed". The same message asked "Ramp change - isnt that
changeable?" and replaced the 8 h soak with a 4 h soak. Flashes L to O carry the owner's statement "im at the
bench, accept reflashing mcu"; the reset at `20261211T140134Z` carries "I am at the bench and accept this MCU
restart". On 2026-12-14 the lead ran the remaining image R checks and image S under the same authorization; the
planned owner unplug (S59) did not happen.

**The owner made every power cycle, DIP change and unplug.** No run records these actions directly; the runs
before and after bracket them. Shaft observations come from the camera tracker (node 1 turns the left shaft,
node 2 the right); positions, velocities and states otherwise come from drive reports.

| Image | Base commit | ELF SHA-256 (prefix) | Runs |
| --- | --- | --- | --- |
| K | `65cc7e97` | `03240888` | `c1210` 001 to 247; seven guarded resets, not flashed: `20261210T100240Z` (after 110), `101150Z` (after 150), `101316Z` (after 159), `101558Z` (after 176), `101728Z` (after 184), `101839Z` (after 192), `102230Z` (after 208) |
| L | `a56fd56a` | `128cfd39` | 248 to 282; flashed `20261210T112734Z` |
| M | `d1877159` | `95c1575f` | 283 to 318; flashed `20261210T122250Z` |
| N | `c0a7e7da` | `cecb7146` | 319 to 331; flashed `20261210T130639Z` |
| O | `26de6033` | `741e9a5c` | 332 to 400; flashed `20261210T140937Z`; contains `5d099767` (`u` closes the console) and `05952933` (`reuse` and `txlifetime` pass the offline gate) |
| P | `f64dc7bc` | `486fd721` | 401 to 538; flashed `20261211T094654Z`; contains `c1d0b4a0` and `ec139e48`; guarded resets `20261211T140134Z` (owner statement, between 459 and 460) and `20261211T145957Z` (after 538) |
| R | `fdb268d5` | `a305b938` | 539 to 544 and the short soak `soak4h-imgR`; flashed `20261211T190958Z` after the 4 h soak; 541 to 544 ran on 2026-12-14; contains `4a28b614` (checked-startup axes, `SaveWork` given back) and `fdb268d5` (S59, S60) |
| S | `c72ffd33` | `c4fad89b` | 545 onward, 2026-12-14; flashed `20261214T100546Z`; contains `d12e3d11` (S67) and `c72ffd33` (S66); reset `20261214T151043Z` (owner statement, after 573) |

Every image is SDK `v5.5.5-dirty`, and every flash record reports three verified images. The guarded resets on
image K, the flash to image P (captures 399 and 400), the reset `20261211T145957Z` (captures 537 and 538) and the
flashes to image R (captures 539 and 540) and image S (545 and 546) used released-drive evidence; the others used
the owner's statements. The reset `20261214T151043Z` carries the owner's message "you have approval for all the
tests now - then tell me what to do next at the bench"; checked startup refused the evidence routes, and console
reads just before it (573) showed both drives at `8050`, mode 1. The flash and reset records are the
`docs/bench/20261210T*`, `docs/bench/20261211T*`, `docs/bench/20261214T*` and `docs/bench/20261215T*` folders.

`runs.zip` holds every run directory 001 to 835 (console output, received frames as text and binary, the plan
or request, the PC clock at start and end), the campaign helper `b.py`, the plans, the build and ping logs, the
S59 drivers `s59.py` and `s59b.py`, the link watcher `relink.py`, the S69/S70 runner logs, the image T, U, V, W and X pings, the power-cycle watches `pcx.py` and `pcx2.py` and the lead's `notes.md`. `soak.zip` holds the soak driver `soak4h/soak4h.py` and the step
records, logs and summaries of the image P soak (`soak4h-20261211`, stopped after cycle 1, and
`soak4h-20261211b`) and of the image R short soak (`soak4h-imgR`). `camera.zip` holds the tracker
`tools/cam.py`, its calibration, logs and pictures, the per-track summaries `cam/summaries`, and the tracks t1
to t7 cut to every twelfth frame (`track-tN-10fps.csv`, about 10 frames per second); the full 120 fps tracks
(386 MB) stay in the lead's `.build/c1210/cam`. The short 2026-12-15 tracks are kept at 120 fps: `track-s57a`
and `track-s57b` (S57), `track-s23` (S23) and `track-q22` (Q22 case 2), with the right camera's recalibration
of that day (`calib.json`, `calib-R.npz`, `calib-R.png`; the earlier file is `calib-before-1215.json`) and the
fit scripts `tools/fit23.py` and `tools/fitq22.py`. The power-cycle tracks `track-pcx`, `track-pcx2` and
`track-pcx2b` are cut to every twelfth frame like t1 to t7. `photos/` holds photographs of 2026-12-10: node 1's DIP
switches and LEDs, node 2's DIP switches, the drive panel's DIP table and the motor nameplate.
`campaign.jsonl` is the campaign ledger of route commands: entries 1 to 296 are the bench routes of runs 002 to
532, 297 to 590 belong to the image P soak (40 to `soak4h-20261211`, 254 to `soak4h-20261211b`), 591 to 638 to
the image R short soak, and 639 and 640 to the node 1 save of run 543. The bench reads and console steps of
image S added no entries. Rows for runs 248 to 331 follow the lead's campaign notes and were checked against
the run directories only in part. In this record "observed"
means seen in bench runs, "host-tested" means native or Python tests only, and "unresolved" means open.

## Results, 2026-12-10 (images K to O)

Every row is observed on the bench unless it says otherwise.

| Topic (prompt, gate) | Runs | Observation |
| --- | --- | --- |
| Bare `6083` (Q22, case 2) | 010, 014 | Node 2, +1,500 counts at 30 rpm with `6083` 2000 ms. In 010 the change was due before the drive was running, so nothing was written (`failure=8 why=not-running`). In 014 `6083`=500 was written at `606C` 11 rpm; 0.58 s later `606C` read 18 and 30 rpm came 1.24 s after the write, as the 2000 ms ramp predicts (a 500 ms ramp would need about 0.3 s). The move landed at its target (`6064` 362640). This bare write showed no change to the running ramp. Runs 714 and 717 below tested a new set-point |
| Release after a quick stop (57, S57), node 2 | 018 to 025 | Quick stop mid-move gave `4050`/`0014`. Enable went through `0033` to `0037`/`0000`; the retained `607A` was not resumed. The table release refused `0037`; experiment word `0006` gave `0031`/`0010`; a new enable gave `0037` again |
| Bare `607A` (Q22, case 8) | 029 | Node 2, 364920 to 365920 at 30 rpm, bare `607A`=366420 mid-move: the move ended at 365919. Second observation after 2026-12-09 run 130 |
| Release from a mode 3 halt (57, S58) | 032 to 042 | Node 1 was still latched at `C031`/`0015` from 2026-12-09: controlword and velocity routes were refused `why=running` (032, 035) and mode 1 `why=status` (033) until PC0 (it then read `8037`/`0001`, mode 0, 081). Node 2 halted at `9437`/`0001` in mode 3: the table release refused it ("a measured row's report in another mode", 040); experiment word `0000` (041) left `8050`/`0011` with no latch (042), unlike `0006` on 2026-12-09 run 088 |
| Backup baseline (A1) | 044 to 061 | Reads of both nodes (044 to 053), communication baseline (056; 055 stopped on a relative plan path), standalone `2300` read refused under Q20 (057, node 2 skipped) and link (061) |
| Mixed identifiers (63, A6) | 058 | Third `MIXED` observation: 5 frames sent once, no replies, no EMCY, no boot-ups, TEC/REC 0/0 before and after, `verdict=observed` |
| Markers after PC0 (B0) | 062 to 094 | PC0 fell between 061 (09:25 UTC) and 062 (09:48 UTC). Markers were refused `invalid` (062, 063, 068, 072, 074, 076) until NMT Pre-operational for node 1 (073) and node 2 (075) and the unlock plans (077 to 079). Power-up reads 081 to 094: node 1 `8037`/`0001`, mode 0, `6064` 0. See finding (d) |
| First save on node 1 (B2) | 095 to 116 | Mode 1, release, `2201`=4000, enable, relative 1000 counts at 60 rpm with ramps 200/100 ms. 103 and 106 were refused for memory; guarded reset `100240Z`. 115: `2300` read 0, the save write was acknowledged, `2300` then read 2. 116: watch, 0 frames (no boot-up) |
| Word 7 guard at enable | 124, 127, 212 | Node 2 (124): `8031` to `8033` to `8437`, position 0, guard idle. Node 1 (127): word 7 moved `6064` 998 to 960; camera -3.3 degrees. Node 2 at `2201`=51200 (212): word 6 `8031`, word 7 then `606C` 258 and a `6064` transient of -198,440; the guard wrote `0x0000` 65.7 ms after word 7; no EMCY, no FF05; `TRIAL_ENABLE_FAULT signal=1`. `TRIAL_ENABLE` operation 17 ended `outcome=8 uncertain=1`. `TRIAL_GUARD` recorded operation 19 with `releaseOutcome=1 releaseExec=1 uncertain=0`. Run 213 read `8050`/`0011` and zero speed. Camera -15.5 degrees (-0.043 turn) over 0.21 s, peak -29 rpm, with no equivalent camera measurement for the unguarded November attempts |
| Quick stop after the move | 128, 129 | Node 1, 960 to 3960: the move ended at its target (`9437`/`0001`) before the planned quick stop, which left `8050`/`0011` (129), not the S57 state |
| Release after a quick stop (57, S57), node 1 | 133 to 142 | Quick stop at 13021 gave `4050`/`0014`; enable gave `0037`/`0000` and did not resume the retained target. The table release refused it; `0006` gave `0031`/`0010`. New: a relative +1000 from `0037` completed (13040 to 14040, camera +0.254 turn, peak 62 rpm) and the drive returned to `9437`/`0001`; release row 1 then gave `8031`/`0011` |
| Console heap (A2) | 148 to 157 | 148: `o` refused `reason=memory` (free 44,244, largest 26,624). After reset `101150Z`: free 62,092/largest 47,104; after `o` 26,824/13,312; after one arming 14,804/7,680; after two 2,784/1,280. With the console open in these trials the largest block was below 15,728 bytes; `rpdo send` was refused before transmission; `release-all` and `x` did not return console memory |
| Velocity above 3000 rpm (A3), node 1 at `2201`=25600 | 160 to 194, 284 to 291 | FF05 at 4375 rpm (169, 179) and 4310 rpm (187); the climb stopped. On image K each FF05 fenced the axis and needed a guarded MCU reset (`101558Z`, `101728Z`, `101839Z`). On image M (284 to 291) acknowledge-fault cleared the fence in the same boot and a 1000 rpm velocity ran (camera +180.886 turns in 11.65 s, peak 1065 rpm). 194 set `2201` back to 4000 |
| S21 on node 2 (B7) | 195 to 213 | `2201`=51200. 3000 rpm with a 500 ms ramp ran clean (`606C` 2976, 200); 3300 rpm with 1000 ms gave FF05 (202). Run 212 later recorded the S21 word-seven response without another FF05. Clear gave `C018` then `8050` (204); guarded reset `102230Z` |
| PC1 | 214 to 229 | Boot-ups `0x701` at 481.216 s and `0x702` at 482.914 s of the watch. Run 217 read `8031`/`0011`, mode 1 and `6083` 200 on node 1. This observation alone cannot establish that the save stored the release state. The [first cold read of 2201](../../reports/P3.md#field-comparison) was in 234, operation 51 (4000), before operation 53 wrote 1000. Every node 2 bench route was refused `reason=reservation` |
| Scale and heartbeat save (B9, S3/S4) | 230 to 247 | Node 1, `2201`=1000: position 0 to 5000 at 60 rpm, camera +5.000 turns (241). `1017` 0 to 1000, readback matched (244). Second save: `2300` 0 then 2 (246). Heartbeat `0x701` every 1000.8 ms (247) |
| RPDO4 configure (B5) | 257, 307 | `rpdo configure 4` on node 1 matched readback in 257. No save followed. After PC2 the map read empty in 307. Retention with a save remains unknown. |
| PC2 | 294 to 307 | Node 1 `8031`/`0011` mode 1, `1017` 1000, `607A` 5000, `6081` 60, `6083` 100, `6084` 100, `2201` 1000: the second save held. Node 2 `8037`/`0001`, mode 0, `1017` 0 |
| RPDO `000B` (B6) | 310 to 322, 338 to 342 | M: the frame was sent but the console dropped the `accepted` reply and the runner stalled (fixed in N). N (322): `accepted` printed; node 1 at `8050` stayed `8050` mode 3 at 0.5 s and 5.5 s. O, enabled (338 to 342): `mode 1 1` and enable observed (`8437`), then `000B` gave `8050` within 0.6 s, a quick stop to switch on disabled |
| S21 regression on node 2 (B8) | 324 to 329 | Mode 1, enable, +1000 counts: camera +1.000 turn; released to `8031`/`0011` |
| Unplug node 2 (B11) | 330, 331, 346, 348 | N: a read timed out, node 2 went Degraded, then Offline with `reuseStopped` after the fifth miss; `reuse accept` was refused `node_unavailable`. O: node 2 never answered after the flash; a 25 min watch (346) kept `bootUps` 0 and `reuseStopped`. 348: `reuse accept` brought node 2 Online in under 6 s and `read state` returned `8031`, mode 1. This is the bench check of `05952933` |
| Console close (`u`) | 336, 346, 350, 352 | `u` returned free 62,092/largest 47,104 with `console=closed` (336, 346, 352). While a console result from 348 was still held it answered `console=kept:console` with 26,600/13,312 (350); after `release 1` it closed (351, 352) |
| Node setting with the DIP at node 1 (61, B4) | 353 to 361 | 356: `node-setting set 5` gave `NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN` (baseline 0) and `confirm before` gave `NODE_ANSWERED_ON_BEFORE`: the drive kept node 1. PC3 (359): boot-up `0x701`. 361: `2203` read 0, so the unsaved 5 was lost at the power cycle |
| Node setting with the DIP all OFF (61, B12) | 361 to 383 | With the DIP all OFF and `2203`=0 the drive booted as node 1 (361). 373: `node-setting set 5` gave `NODE_SETTING_FAILED`, `INVALID_CONFIG`, detail 8 (`SERVICE_TIMEOUT`), `uncertain=true`. Node 1 then missed five responses and was stopped (380). A 30 s watch saw heartbeat `0x705` (state `7F`) and no boot-up (381). `useaddr 5` was refused `unknown_or_disabled_node` (382). A 300 s watch saw only `0x705` (383) |

## Results, 2026-12-11 (images O and P)

| Topic (prompt, gate) | Runs | Observation |
| --- | --- | --- |
| PC4 and a silent bus | 384 to 392 | 384 (09:02 UTC): `0x705` still present. 386: `0x705` for 44 s, then about 256 s of silence and no boot-up frame. 387: a node 2 read timed out, uncertain. 389: `offline`, `noListener=1`, TEC 128 (error passive), 103,530 bus errors; node 1 `bootUps` stayed 1, so the PC4 boot-up was missed. 390: `available`, TEC 134. 391: heartbeat `0x701`. 392: `reuse accept` on node 1, then `reuseStopped` false and `read state` succeeded. The lead attributes the silence to a loose RJ45 plug; no run shows the cable |
| Node setting after PC4 (61) | 393 to 398 | 393: node 1 answered at node 1 with `2203` 0 and `1017` 1000. 396: `node-setting restore 0` was stored and `confirm before` answered. 398: `u` answered `console=kept:baseline` (21,436/13,312) |
| Checked startup (B15, S31) | 401 to 414 | 401: startup finished in about 2 s. Node 2 (heartbeat 0) reported `heard=false`, `answered=true`: S31 not reproduced. `config_mismatch` on `6083`/`6084` (both axes) and `1017` (axis 1). 403: finding (c). PC8: the S2 log shows `drive_reboot` on channel 1 at 4065.441 s. 409, 410: finding (a). 411: after `release 1` the recheck ran: `6061` expected 1, observed 0. 413: `config set 1 expect_mode 0`, `startup ack 1`, then both axes ready with node 2 at `8037`, mode 0. 412, 414: finding (b) |
| Bitrate change (B13) | 415 to 459 | First attempt: `bitrate reopen 500000` (416) left the controller `offline`, `noListener`, TEC 128 (417 to 419). Scans at 1 Mbit/s, 250 kbit/s and 125 kbit/s (420 to 431) and waits at 250 and 500 kbit/s (432 to 442, to 12:11 UTC) heard nothing. `docs/commissioning.md` attributes this to a loose RJ45 plug and DIP switches not fully seated. Second attempt at 500 kbit/s from 443 (13:43 UTC): `available`, TEC 0; startup asked for acknowledgements (445), identity reads succeeded on both nodes (446, 447), boot-ups were counted (448), both axes ready (449), `discover probe` found both (450). Back to 1 Mbit/s: reopen (452) before the drives were cycled left the recheck read pending, error passive (453, finding (e)); after PC6 `available`, TEC 19 then 1, identity on both nodes (455 to 459) |
| Node setting on image P (61) | 473 to 480 | 478: `node-setting set 5` with the DIP at node 1 gave `NODE_STORED_ACTIVATION_AND_SAVE_UNKNOWN`; `confirm before` answered on node 1. 479: `restore 0` stored (baseline read 5) and answered. 480: `u` answered `console=closed` with 62,092/47,104. On image O the same sequence left `kept:baseline` (398). This is the bench check of `ec139e48` |
| Factory restore on node 1 (B14) | 481 to 532 | See finding (f). Before: node 1 `8050`/`0011`, `1017` 1000 (481 to 488). 489: 20 backup fields printed (`groups=008f`), the `2300`=1 write acknowledged, `2300` read 0 before and after. `1017` read 0 at once (495) and watches saw no frames (490, 492, 496). PC7 between 496 and 497. 510: compare, 20 fields unchanged. 511: `8037`/`0001`, mode 0, `1017` 0. 517 to 522: mode 1, release, `1017` 0 to 1000 (readback matched), save (`2300` 0 then 2), `8031`/`0011`. After the next power cycle node 1 counted a boot-up and sent its heartbeat (523), and 530 read `8031`/`0011`, mode 1, `1017` 1000. Node 2: power-up `8037`/`0001` mode 0, then mode 1 and release (531, 532) |
| Readiness before the soak | 533 to 538 | 537, 538: both nodes `8050`/`0011`, `6064` 0, `606C` 0; these are the captures for the reset `20261211T145957Z` |

Plans refused or stopped before any transmission: host argument and path checks (031, 055, 358, 487), memory
(103, 106, 148, 269 to 276, 502), `reason=reservation` (222 to 229, 363, 365, 528), the externally reviewed
plan guard (354, 355), a missing held node setting (360), `reason=console` without an open console (473, 476),
`reason=record` (477), `reason=reserved` (493), `reason=unresolved` (501), a step the console runner does not
send (444) and a plan step for the wrong tool (526).

## Findings

| Finding | Runs | Status and evidence |
| --- | --- | --- |
| (a) A retained console read blocks the reboot recheck | 409 to 411 | Observed. After PC8, axis 1 showed `busy=true`, `outcome=unavailable` for minutes: the recheck waits for an empty read context (`StartupChecks.cpp:555`) and the console read op 1 from 407 held it. Nothing reported the reason. After `release 1` the recheck ran in about 3 s. No fix is bench-verified here |
| (b) No release path in checked-startup mode | 412, 414 | Observed. The bench route was refused `startup-policy` (412) and the console `motor-release 2` was refused `runtime_axis_lane_unavailable` (414). Node 2 was not released. The next bench routes (460 onward) followed the guarded reset `20261211T140134Z` with the owner's statement. Partly fixed in `4a28b614`, observed on image S (563 to 572): the startup axis attaches with nothing sent and `motor-release 2` passed without an arming or an MCU reset, but `mode` on a startup axis was refused (backlog S69: `startup start` caps the evidence age at 500 ms, and the refusals came 514 to 901 ms after a heartbeat), and `u`, `M` and every `T` route stay refused `startup-policy` until the next MCU boot (S70). Fixed in `bd1ca4ac`, observed on image T (650 to 659): `mode` on both startup axes passed across the heartbeat period, and `startup end` gave back the bench without a reset; the console then stays open until the next boot (S71). S71 fixed in `5cd2a111`, observed on image U (667, 668): `u` answered `console=closed` after `startup end` |
| (c) Node table drift aligned | 401, 403 | Observed. The S2 node table expected `6083`/`6084` 200 (axis 0) and 500 (axis 1) and `1017` 1000 (axis 1); the drives held 100, 100 and 0. `config set` to the drives' values and `config save` (slot 1, generation 2) made both axes pass. The drives were not written |
| (d) Markers refused `invalid` after a boot-up without heartbeat | 062 to 079, 214 to 216, 497 to 509, 523 to 527 | Observed. After PC0, PC1 and PC7 the markers were refused until NMT Pre-operational and a marker reopen (073, 075, 215, 216, 508, 509). After the last power cycle node 1, now with a 1000 ms heartbeat, admitted its marker (525); node 2, without heartbeat, needed the unlock (527). Inference: the missing heartbeat is the condition. Unresolved |
| (e) `bitrate reopen` with no listener | 416, 417, 452 to 459 | Observed. The reboot recheck read stays unacknowledged, TEC 128 and error passive, until the drives power up at that bitrate. Documented in `docs/commissioning.md` |
| (f) Factory restore effects | 481 to 532 | Observed on node 1, one specimen and firmware. Immediately: heartbeat stopped (`1017` 0); the 20 backup fields and other read objects unchanged. After PC7, compared with before: `1017` 1000 to 0, `2100` `0x0011` to `0x0001`, `6041` `8050` to `8037`, `6061` 1 to 0; PDO records and maps unchanged (as recorded in `docs/commissioning.md`). The complete factory set stays unknown |
| (g) `s2_evidence` and the restore's backup lines | 489 | The bench route itself completed (`TRIAL_RESTORE ack=1`), but the evidence check classed run 489 `inconsistent failure: NONE` because it did not accept the printed backup values. Fixed in `6e1d19dd`: host-tested only |
| (h) `planning_validator_contract` ctest timeout | none | Host-side, not part of the bench runs; not checked in this record. `test/CMakeLists.txt` sets the test's timeout to 240 s |
| (i) Save work never freed | 115, 128, 148, 481 to 503 | Heap observed: 62,092/47,104 before the restore (481 to 484), 39,988 during it (489), 44,244/26,624 after it (491, 503), `o` refused `reason=memory` (502), heap minimum 7,104 (503). On image K the first save (115) was followed by the same figures: route heap 44,244 with minimum 39,988 (128) and `o` refused at 44,244/26,624 (148). Inference: the `SaveWork` taken by a save or restore route is not returned. Fixed in `4a28b614`; observed on image R (541 to 544): after a node 1 save `M` read 61,156/47,104 and `o` was admitted |
| (j) Another node's SDO frames flagged `wrong_channel` | none up to 538 | Raised by evidence records after run 538. Fixed in `63440e29` (reported as the warning `foreign_channel_traffic` outside the record's own exchanges): host-tested only |
| (k) Two console armings and memory | 154, 155, 350, 353, 478 | Observed figures: on image K one arming took 12,020 bytes and two fitted (26,824 to 14,804 to 2,784). On images O and P `o` leaves 26,600/13,312 (350) and one arming leaves 14,572/7,680 (353, 478). The refusal that raised the finding falls after run 538. Image S (550): `o` leaves 25,608/13,312 and one arming 13,580/7,680. Unresolved (backlog S65) |

## End state before the soak

Node 1 and node 2 at `8050`/`0011`, mode 1, `6064` 0, `606C` 0 (537, 538). Node 1 stores `1017` 1000 and mode 1
(530); node 2 has no heartbeat. `2203` read 0 on both nodes after the factory restore (517), and both answer at
nodes 1 and 2 at 1 Mbit/s. The MCU was reset at `20261211T145957Z`.

## Open items

- With SW1–5 OFF, the `2203=5` request timed out with execution uncertain (373).
  Watches 381 and 383 saw heartbeat `705 7F`. The console refused `useaddr 5`
  locally (382). No recorded SDO reply identified the drive at 5. The earlier
  claim of immediate activation without boot-up exceeded the capture. A
  boot-up could have been missed. Node 1 answered with `2203=0` after PC4 (393).
- With DIP node 1, the setting read back as 5 while the drive answered at 1
  (356, 478–479). After PC3 it read 0 (361). No save followed these address writes.
- At `2201=25600` node 1 reported 4215 rpm for a 4250 rpm request on 5 December
  ([run 377](../../reports/prompt_66.md), stop uncertain). A 4310 rpm request gave FF05 in run 187.
  At `2201=51200` node 2 reported 2976 rpm for a 3000 rpm request in run 200 and FF05
  at 3300 rpm in run 202. The observations do not locate a repeatable threshold or its cause.
- [Runs 714 and 717](../../reports/prompt_52.md#ramp-changes-with-a-new-set-point) on 15 December
  tested a new set-point with changed `6083` or `6084` (Q22). Both trajectories fit the old ramps.
- The cable faults of 2026-12-11 (386 to 392, 416 to 442) are known only from their symptoms and the owner's
  account.
- Findings (a), (d) and (k) need fixes and bench checks; (b)'s S69 and S70 passed on image T (650 to 659), S71 on image U (667, 668) and S72 on image V (675 to 681); (g) and (j) are host-tested only.
- The bus went silent 2.4 s after the S59 replug (2026-12-14, 592 onward), like the loose connector of
  2026-12-11. Reseating the S2 CAN connector brought it back with no boot-up and no `recover` (636).

## 4 h soak

The run is `.build/c1210/soak4h-20261211b` (driver `.build/c1210/soak4h/soak4h.py`, layout `close`) on image P,
2026-12-11 15:00:31Z to 19:09:20Z: 13 cycles of 20 min over 4.12 h with both axes, a console phase (cycles 1 to 6)
and a soak phase (7 to 13). It used trials 757 to 1068; the ledger entries after 296 are its route commands. The
driver was stopped and resumed six times (`resume001` to `resume006`), and `state.json` `lead_notes` records each
intervention. Once the first driver process survived its stop and overwrote `state.json`
(`state.clobbered-by-orphan.json`); the state was rebuilt from the step records, which stay authoritative.

Totals from `summary.json`: 944 steps, 40 with a nonzero exit, no step timeout, no MCU restart or guarded reset, no
loss episode and no fatal end. Nodes 1 and 2 answered 75,879 and 75,820 requests with no `noResponse`. TEC and REC
stayed 0 outside the unplugs, the owner service gap peaked at 11,837 us, the heap minimum was 9,408 bytes, and no
command, result, event, TX or RX queue overflowed (the bounded trace queue did). 37 moves ended with position
error 0: 7 console moves (node 1 four, node 2 three) and 30 route moves.

Injected faults:

- SDO soak in cycles 7, 9, 11 and 13: 240 s of state reads on nodes 1, 2 and the absent node 3 with a 1 ms response
  budget. Every read timed out (about 5,700 per node and run) and each node reopened its route with a marker
  (22,857 and 22,869 in all); each run ends `failed-evidence`, exit 3, as planned. Cycles 8, 10 and 12 read the full
  set with exit 0.
- Node 3 declared in the console (slot 2, absent) and read once per console cycle: one read ended unanswered
  (cycle 1), four were refused and one was gated `node_unavailable`.
- Three owner unplugs of the S2 connector in cycle 3, at 15:38Z, 15:44Z and 15:56Z. The first and third each caused
  one controller restart on a TX-lifetime expiry, and both nodes resynced; the second showed no loss, and whether the
  connector was pulled then is unknown.
- At the end, one forced-timeout position move per node (1 rpm, 100 counts, 1 ms trigger budget). Both ended
  uncertain, were not resent and moved once, by 100 counts. The quick stop after each was refused before anything
  was sent ("stop needs acknowledged controlword history": the session close before it dropped that history); the
  drives were already at target, and `motor-release` released both. End state: both `8031`/`0011`, mode 1, `6064`
  1100 (node 1) and 100 (node 2).

What went wrong:

- Backlog S59: after the first unplug the TX expiry stayed latched while automatic repair was off, so `u` answered
  `console=kept:runtime` (11 times in cycles 3 and 4) and the runtime never became idle. An explicit `recover` at
  16:14Z retired it. Fixed in `fdb268d5`, host-tested.
- S62: the cycle 4 console moves were refused "fresh DI assignments and effective levels required", unsent, because
  the per-boot limits snapshot predated the unplug's resync. Retaking it at a resume fixed the cycle 6 moves.
- S61: after that `recover`, node 2's console axis kept a loaded record that `record drop` refused, and `u` answered
  `kept:axis` (cycle 5). A TX2 witness arming that sends nothing (`pause005/s61-arm`) retargeted the axis; the
  records then dropped and `u` closed the console.
- S60: the SYNC watch never ran. In cycle 1 TPDO1 type 1 failed at preparation (the killed first driver had left
  type 1 set); in cycle 2 the declared absent node 3 made `sync arm` refuse `node_unavailable`; in cycles 3 to 5
  `nodes remove 3` was refused `node_busy`, because the uncertain read of node 3 had fenced lane 2. Fixed in
  `fdb268d5`; the SYNC watch passed on image R (see below).
- The replay check reports one violation: "node 1: 35 enable/move/mode commands after uncertain enable 776". The
  evidence check had classed enable 776 (cycle 1) uncertain through the foreign-channel false positive fixed in
  `63440e29` (finding (j)); the lead cleared node 1's exclusion at the 15:09Z resume after reading the drive. The
  35 later commands are the soak's own planned commands, not replays.

The phase switch at cycle 7 (17:01Z) closed the console with `u` (`console=closed free=56928 largest=47104`), with
no MCU reset, and set TPDO1 back to type 255 on both nodes.

Camera track t7 (15:00:36Z to 19:50:36Z, the soak and the image R flash, 2,094,421 frames at 120 fps): the left
shaft (node 1) shows 19 moves, most of about one turn at 34 to 35 rpm, and a net +2.10 turns; the right shaft's
track is too noisy to count moves (6,553 segments, net -3.00 turns). The track was not compared with the ledger.

## Image R short soak

The run is `.build/c1210/soak4h-imgR` (same driver, layout `close`; the node 3 removal now settles its route
when the removal is refused `node_busy_or_route_conflict`) on image R, 2026-12-11 19:12:23Z to 20:32:11Z: 4
cycles over 1.31 h, a console phase (cycles 1 and 2) and a soak phase (3 and 4), trials 1071 to 1129.

Totals from `summary.json`: 213 steps, 11 with a nonzero exit, no step timeout, no MCU restart or guarded reset,
no loss episode and no fatal end. Nodes 1 and 2 answered 22,181 and 22,717 requests with no `noResponse`, TEC
and REC stayed 0, the owner service gap peaked at 9,462 us, the heap minimum was 13,580 bytes, and only the
bounded trace queue overflowed. The replay check found no violation.

- S60 passed: the absent node 3 read ended unanswered in both cycles; in cycle 2 `nodes remove 3` was refused
  `node_busy_or_route_conflict`, `useaddr 3`, `reuse nomarker` and `reuse accept` (nothing sent) settled the
  route, and the removal passed. The 120 s SYNC watch at 20 ms passed twice (`c001/0076`, `c002/0138`, no
  capture gaps).
- No console move ran. Node 1's `host 0` was refused "command binding or lifecycle changed before dispatch"
  (S66) and node 2's `move relative -1000` was refused for a limits snapshot older than the TPDO1
  preparation's configuration epoch (S62); route blocks ran instead (29 motion commands, 3 position moves).
- Enables 1101 (node 1, cycle 1) and 1121 (node 2, cycle 2) reached `8437` but the record checker judged their
  captures inconsistent (S67, fixed in `d12e3d11`). The driver marked each uncertain, never resent it,
  excluded the node, and stopped and released it to `8050`.
- The phase switch at cycle 3 (19:53:42Z) closed the console (`free=61156 largest=47104`) without an MCU reset
  and set TPDO1 back to type 255. Five console closes: four closed, one found no console, none kept.
- The owner unplug window of cycle 3 (20:56:32 to 20:57:32 local) passed with `restarts 0`, `expired 0`: no
  unplug, so S59 was not checked.
- End state: both nodes `8050`/`0011`, mode 1, released, no latch; `6064` 2100 (node 1) and 100 (node 2).

## Results, 2026-12-14 (images R and S)

| Topic (backlog) | Runs | Observation |
| --- | --- | --- |
| `SaveWork` given back (finding (i)) | 541 to 544 | Image R. 541: `M` 61,156/47,104, no console. 543: node 1 save route, trial 1130: `2300` read 0, the write was acknowledged, `2300` read 2; route heap 39,996, largest 27,648. The save stored node 1's RAM set: `1017` 1000, `6081` 30, `6083` 500, `6084` 500 (the save of 522, read after the power cycle in 530, held 60, 100, 100). 544: `M` 61,156/47,104, `o` admitted (25,608/13,312), `u` closed the console back to 61,156/47,104 |
| Flash to image S | 545, 546 | Released reads: node 1 `8050`/`0011` mode 1, `6064` 2100; node 2 `8050` mode 1, `6064` 100. Flash `20261214T100546Z`, released evidence; both pings matched the record |
| `host`/`useaddr` after the TPDO1 preparation (S66) | 547 to 553 | 548: TPDO1 type 1 confirmed on both nodes. 550: `TX1` witness arming of node 1, then `host 0`, `host 1`, `useaddr 1`, `useaddr 2` and `host 0` all ok (image R refused `host 0` here); `u` freed node 1 and closed the console. 551: the TPDO1 restore was refused "no work" while node 1's session stayed open; after `close-sessions` (552) both went back to type 255 (553). Passed |
| Unplug and `u` (S59) | 554 to 562 | Released reads (555, 556), then a link watch with an owner unplug window (558): `restarts 0`, `expired 0`, TEC 0, so no unplug. 562: `@1 repair controller` showed no episode and `u` closed the console. Not checked |
| Checked-startup axes (finding (b)) | 563 to 573 | 563: `startup start continue`; node 1's axis attached on lane 0 (`motion_allowed=0`, nothing sent); node 2's was refused `reason=memory`; both axes `config_mismatch` (`6083`/`6084` expected 100, observed 500 on both nodes; node 2 `1017` expected 0, observed 1000), `released=true`; `M` refused `startup-policy`. 564: `memory` 8,128 free, largest 6,144; `useaddr 2` detached node 1's axis and attached node 2's. 565: `mode 2 1` accepted, then `INVALID_CONFIG` detail 3 "the owner refused a prerequisite read", nothing written. 567: `motor-release 2` OBSERVED, completion 1. 569: node 2 `6041` `8050`, mode 1. 570, 571: `mode 2 1` on node 2 and, after `useaddr 1`, `mode 1 1` on node 1 were refused the same way (S69: about 607, 901 and 514 ms after a heartbeat, past the 500 ms evidence-age cap; the release came 70 to 180 ms after one). 572: `u` refused `startup-policy`. 573: console reads, both `8050`, mode 1, before the owner-stated reset |
| Reset and regression | 574 to 577 | After the reset `20261214T151043Z` the ping matched image S, CAN started at 1 Mbit/s, both nodes read `8050`/`0011`, mode 1, still (`6064` 2100 and 100), and `o`/`u` went 61,156 to 25,608 to 61,156 |
| Two console armings (S65) | 578 to 580 | One `TX1` arming left 13,580/7,680; `TX2` was then refused `reason=memory`; `u` freed node 1 and closed the console |
| Unplug and `u` (S59) | 581 to 594 | Released reads (582, 583), then 120 s link watches beside a state soak until one saw the owner's unplug: round 3 (589), pulled at 443.2 s device time and back at 458.2 s, `restarts 1`, `expired 3`, `causes 4`, `resynced 1,1`. 593: `@1 repair controller` showed `episode=true`, and `u` answered `console=closed` (61,156/47,104) without `recover`. Passed. About 2.4 s after the replug the bus went silent again: interface offline, TEC 134, error passive, bus errors rising, no heartbeat after 458.4 s (592, 594 and the reads that followed) |
| Reseat and released reads | 595 to 639 | 595 to 635: link reads every 30 s, all silent. The owner reseated the S2 CAN connector; 636: interface `available`, `expiredPending=0`, heartbeats from both nodes, no boot-up, node 2's route resolved by its marker (`unresolved=0`). 637: no new bus errors in 10 s; TEC 148, error passive, with nothing transmitted since. 638, 639 (trials 1142, 1143): both `8050`/`0011`, mode 1, `1001` 00, `603F` 0000, `6064` 2100 and 100, released |
| Flash to image T | 640 to 645 | 640, 641 (trials 1144, 1145): both `8050`/`0011`, mode 1, `6064` 2100 and 100. Flash `20261214T175846Z` (`bd1ca4ac`), released evidence; the ping matched the record. 642: CAN at 1 Mbit/s. 643, 644 (1146, 1147): the same released reads. 645: `M` 61,156/47,104, `o` 25,608/13,312, `u` `console=closed` back to 61,156/47,104 |
| Runner mistakes | 646 to 649 | Nothing reached the drives: 646 and 647 were refused by the runner (`pause 0` is not a step). 648: `o`, `useaddr 1`, `startup start continue`; node 1's axis attached, node 2's was refused `reason=memory` (one startup axis fits beside the open console, as on image S); `mode 1 1` ended `OBSERVED`, and the runner stopped at `release 10`, because `release` takes the operation ID (1). 649: `mode` under request ID 10 was refused `duplicate_id` while operation 1 was retained |
| Startup `mode` across the heartbeat (S69) | 650 | `release 1`, then six `mode 1 1` on node 1, `useaddr 2` (node 1's axis detached for node 2's, `reason=memory`, nothing sent) and six `mode 2 1` on node 2, each released, with pauses of 50 to 777 ms. All twelve ended `OBSERVED`; their request times spread over 30 to 970 ms of the 1 s period. `startup show`: `age_source` `auto-heartbeat`, `age_cap_us` 1,500,000 on both lanes. `M` was still refused `startup-policy`. Passed |
| `startup end` (S70) | 651 to 659 | 651: `startup end` refused `release_unproven`. 652: `startup start continue`, both lanes `released=true` after 5 s, `startup end` ok, `CONSOLE startup ended; node=2 detached, nothing sent`, `engaged=false`; `M` admitted (20,108/7,680); `u` answered `console=kept:startup` (S71). 653, 654 (1148, 1149): `readiness-actions` passed on both nodes, `8050`/`0011`, mode 1, `6064` 2100 and 100 (`motion=13` counts the boot's thirteen `mode` admissions). 655: a second start, `startup age 0 2500` (`set`, 2,500,000), `startup age 0 auto` (`auto-heartbeat`, 1,500,000) and a second end; after it the cap reads `none`. 656: `TX1,1150` without its fields was refused `parse`. 657: `TX1,1150,1,2100` passed (`8050`, `6064` 2100), heap 8,080/6,144; an `M` sent while it ran was refused `active`. 658: `r` released the record. 659: `u` freed node 1, console kept, 20,108/7,680. Passed |
| Flash to image U | 660 to 665 | 660, 661 (trials 1151, 1152): both `8050`/`0011`, mode 1, `6064` 2100 and 100. Flash `20261215T104710Z` (`5cd2a111`), released evidence; the ping (`pingU`) matched the record. 662: CAN at 1 Mbit/s. 663, 664 (1153, 1154): the same released reads. 665: `M` 61,148/47,104, `o` 25,592/13,312, `u` `console=closed` back to 61,148/47,104 |
| Console close after `startup end` (S71) | 666 to 670 | 666: the runner refused the unquoted steps before opening the port; nothing sent. 667: `o`, `startup start continue`; node 1's axis attached and node 2's was refused `reason=memory` as on image T; after 5 s both lanes `released=true` (`config_mismatch`, 2 and 3 mismatches, the open 100 against 500 decision). `startup end` ok (`node=1 detached, nothing sent`); `startup show 0` still answered after it (`engaged=false`, cap `none`); `M` 20,092/7,680; `u` answered `console=closed` with 61,148/47,104. 668: `o`; `startup show 0` placed a new recipe (`pending`, nothing heard, mismatches 0); after `config set 0 rpm 100` `u` answered `console=kept:config`; `config load` (slot 1, A and B ok) dropped the edit and `u` answered `console=closed` (61,148/47,104). 669, 670 (1155, 1156): both `8050`/`0011`, mode 1, `6064` 2100 and 100. Passed |
| Flash to image V | 671 to 674 | 671, 672 (trials 1157, 1158): both `8050`/`0011`, mode 1, `6064` 2100 and 100. Flash `20261215T144209Z` (`69d6bbf8`), released evidence; the ping (`pingV`) matched the record. 673: CAN at 1 Mbit/s. 674: `M` 61,148/47,104, `o` 25,592/13,312, `u` `console=closed` back to 61,148/47,104, as on image U |
| Startup expectation policies (S72) | 675 to 683 | 675: the stored schema 2 table (slot 1, generation 2) loaded with every policy `exact` and both map masks 15 on both lanes. 676, 677: `startup start continue`; lane 0 `config_mismatch` with `mismatch_count` 2 and `blocking_count` 2 (`6083`, `6084`: `exact`, expected 100, observed 500), lane 1 with 3 and 3 (`1017` expected 0, observed 1000, and the same ramps); node 2's axis refused `reason=memory` as before. A raw `M` was refused `reason=startup-policy` while startup was engaged (existing policy; the runner waited for it). 678: the twelve `config set L expect_* report` edits were accepted, but `config save` was refused, and 679's `startup end` was refused `release_unproven`: the release evidence was older than the 10 s per-axis budget (documented guard). 680: a new `startup start continue` refreshed it; `config save` ok (slot 0, generation 3); both lanes `passed`, `motion_allowed=true`, `mismatch_count` 2 and 3, `blocking_count` 0, every entry `policy=report`; `startup end` ok (`node=1 detached, nothing sent`). 681, unsaved: lane 0 `expect_ramps range` with `accel_min_ms 600`, `accel_max_ms 2000` gave `config_mismatch` with one blocking entry (`6083` `range` 600..2000, observed 500; `6084` within its default range was not listed); `accel_min_ms 100` gave `passed` with no entry; `startup end` ok, `config load` restored the saved `report` table (slot 0, generation 3), `u` answered `console=closed` with 61,148/47,104. Heap low-water since the flash 2,968 bytes after four startup runs (3,544 on image U after one; S65). 682, 683 (1159, 1160): both `8050`/`0011`, mode 1, `6064` 2100 and 100. Passed |
| Two console armings (S65) | 684 to 688 | 684: the runner did not substitute `TRIAL` inside `TX1,TRIAL,...`; nothing was sent. 685: `M` 61,148/47,104; `o` 25,592/13,312; `TX1,1161,1,2100` was admitted and an `M` during it was refused `reason=active`. 686: `M` 13,564/7,680 with node 1 armed; `TX2,1162,1,100` was refused `reason=memory`, no work. 688: `u` freed node 1 and closed the console, 61,148/47,104, heap minimum 2,948. Same limit as image K (2026-12-10 runs 148 to 157); recorded, not fixed (backlog S65) |
| Enable after a quick stop (57, S57), node 2, camera | 689 to 698 | 689: enable from `8050` gave `8437`/`0001` at 100. 690: 16 polls were refused for record capacity before the port opened. 691: 100 to 2100 at 30 rpm, ramps 500 ms, ended `9437` at 2099; it calibrated the right shaft. 692: the next position was refused `reason=control` (latest word `001F`); 693: rearm. 694: 2099 to 5099 at 30 rpm with a quick stop after cycle 4: last running read `5037`/`0004`, 2729, 30 rpm; after the stop `4050`/`0014` at 2738 (camera +0.616 turn in 1.60 s, peak 34 rpm). 695: release sent nothing for `4050`. 696: enable from `4050`: word 6 `4031`/`0014` at 2738, word 7 `0033`/`0000` at 2740, word 15 `0037`/`0000` at 2740; the camera saw +0.8 degrees, inside its 1.3 degree standstill noise. The retained `607A` 5099 was not resumed. 697: the table release refused `0037`; 698: experiment word `0000` gave `0050` at 2740. So S57 repeats in kind: +2 counts at word 7 (run 098 of 2026-12-09: +10 counts and +4.4 degrees) |
| Moves shorter than their ramps (S23), node 2, camera | 699 to 705 | 699: enable from `0050`: `0031`, word 7 `0033` with one `6064` read of 2745, then 2740; word 15 `0037`/`0000` at 2740; camera +0.3 degrees. 700: 2740 to 3740 at 120 rpm, `6083`/`6084` 1000 ms (full trapezoid 2000 counts): `606C` rose about 15 rpm per 130 ms poll to a sampled 78 rpm and fell at the same rate; `9437` at 3740. Camera +1.000 turn in 1.48 s, peak 82 rpm. 702: 3740 to 4240 at 60 rpm, ramps 2000/500 ms (full trapezoid 1250 counts): up at about 30 rpm/s to a sampled 37 rpm at 1.26 s, down at about 120 rpm/s; the last poll read 4238, `5037`; 703's rearm read 4240. Camera +0.518 turn in 1.56 s, peak 40 rpm. 704: 4240 to 2740 at 30 rpm, ramps 500 ms (a full trapezoid; it put `6083`/`6084` back at 500): `9437` at 2741, camera -1.519 turns in 3.54 s. Every `6064` poll of 700, 702 and 704 lay within 1.5, 1.1 and 2.8 counts RMS of a constant-acceleration law with acceleration = commanded speed / ramp time, a triangle below the trapezoid distance (predicted peaks 84.9 and 37.9 rpm, durations 1.414 and 1.581 s), with a fitted 19 to 28 ms trigger latency. In 702 the end deceleration followed `6084`, not `6083`. 705: release row gave `8031` at 2741 |
| Flash to image W | 706 to 708 | 706, 707 (trials 1180, 1181): node 1 `8050`/`0011` at 2100, node 2 `8031`/`0011` at 2741, both mode 1. Flash `20261215T161606Z` (`e313254b`), released evidence; the ping (`pingW`) matched the record. 708: CAN at 1 Mbit/s |
| Named save refusals and lane waits (S31, S63) | 709 to 712 | 709: `o`, `startup start continue`; `startup show 0 wait` and `1 wait` read `wait=passive` (59 and 186 ms, `passive_ms` 500); 1.5 s later both read `wait=none`, `outcome=passed`, lane 0 `heard=false`, lane 1 `heard=true`. Node 2's axis was refused `reason=memory` as on image T. After 13 s `config save` answered `release_stale` with `axis` 0, `age_ms` 13484 and `budget_ms` 10000; the runner stops at a refused step. 710: `log save` the same (`age_ms` 21726); 711: `startup end` the same (22019). 712: a new `startup start continue`, then `startup end` passed after 3 s and `u` closed the console (61,148/47,104, heap minimum 2,952). Passed; the `read_context` wait needs a drive reboot (S63) |
| Ramp change on a new set-point (Q22 case 2), node 2, camera | 713 to 720 | 713: enable from `8031` gave `8437` at 2741, no movement (camera -0.1 degrees). 714, case 9: 2741 to 4241 at 30 rpm with `6083`/`6084` 2000/500 ms; after cycle 2 (1.36 s) `6083`=500, the same `607A` and `003F`. Statusword bit 12 cleared at `000F` and returned after `003F`, so the set-point was acknowledged, but the move kept the 2000 ms acceleration: `6064` fits the old ramp within 2.1 counts RMS and the new one only within 17.1 (at 1.97 s 3216 read, 3218 old, 3248 new). `9437` at 4240; the due stop left `8050`. Camera +1.519 turns. 715: enable gave `8437` at 4240. 716: 12 polls were refused for record capacity (148 over 128) before sending. 717, case 10: 4240 to 6240 at 30 rpm, ramps 500/500 ms; at 1.46 s `6084`=2000, the same `607A` and `003F`: the end deceleration kept 500 ms (old 3.7, new 27.1 counts RMS); `9437` at 6239 at 4.92 s. Camera +1.999 turns in 4.50 s (old plan 4.50 s, new 5.25 s). 718, 719: enable, then 6239 to 2741 at 60 rpm with 500/500 ms; the read before it showed `6083` 500 and `6084` 2000, so the change write had stuck in the object; it ended `9437` at 2742 (camera -3.515 turns). 720: release gave `8031` at 2742 |
| Flash to image X | 721 to 726 | 721, 722 (trials 1190, 1191): node 1 `8050`/`0011` at 2100, node 2 `8031`/`0011` at 2742, both mode 1. Flash `20261215T162801Z` (`24b144bb`, with the S64 change `4c5c21bf`), released evidence; the ping (`pingX`) matched the record. 723: CAN at 1 Mbit/s. 725, 726: `n`: both nodes `state=127 qualified=1`, and node 2 sent a 1000 ms heartbeat (RAM `1017`; its saved value is 0). 724: a runner usage error, nothing sent |
| Node 2 power cycle 1 (S31, S63, S64), camera | 727 to 733 | `pcx.py`. 727: node 2's heartbeat stopped (off); `startup start continue` with node 2 silent: lane 1 waited `passive`, then ended `unresolved` with `heard` and `answered` false, within the 10 s budget. Lane 0 (node 1, powered, heartbeat 1000 ms) ended `unavailable`, `answered=false`, `unresolved=true` (S74); a `read state` of node 1 was then refused `owner cannot reserve the selected binding`, so no read was retained. The script's `n` polls were refused `startup-policy` while startup was engaged, so it missed the boot-up. 728: after node 2's power-on both lanes read `ack_required`; lane 1 `heard`, `answered`, `heartbeat_known`, heartbeat 0, one mismatch, none blocking: the recheck drained node 2's route and read the node after a boot-up with no heartbeat and no NMT command (S64, through the startup marker). 729: S2 log `drive_reboot` channel 0 at 787.6 s with `self_repair` channel 0 at 787.6 and 788.5 s, then `drive_reboot` channel 1 at 789.95 s and `self_repair` channel 1. Node 1 had not rebooted (732: `8050`, mode 1, `6064` 2100); the channel 0 entry is lane 0 answering again after its failed check (S74). 732: node 2 `8037`, mode 0, `6064` 0, its power-up state. 733: with both nodes powered both lanes finished within about 1.2 s (`ack_required`) |
| Repeated checked startup, both nodes powered | 734 | `pcx2.py` phase A: 165 consecutive `startup start continue` runs, all `ack_required` on both lanes, each finished within about 2.3 s (polled every 0.5 s). Lane 0 counted node 1 as `heard` in 104 of 165 (a 1000 ms heartbeat against the 500 ms passive window, S31); lane 1 never (`1017` 0) |
| Node 2 power cycle 2 (S63, S64), camera | 735 to 742 | 735 (`pcx2.py`): run 13 started with node 2 off: lane 1 `unavailable`, `answered=false`, `unresolved=true` (S2 log `presence_lost` channel 1); lane 0 `ack_required`. A `read state` of node 1 was retained (operation 6). After node 2's boot-up lane 1 waited `read_context` with `wait_ms` 871, 4192 and 8649 (S63). After `release 6`, about 9.4 s after the boot-up, the recheck waited `step` for the whole 10 s budget and ended `unresolved`, `answered=false`. 739: a new `startup start continue` waited `step` again and ended `unresolved`. 740: `startup end` refused `release_unresolved` (axis 1); 738: `marker2` refused `startup-policy`; 742: `nodes enable 2 off` refused `node_busy_or_route_conflict`; 737: the console runner does not pass `z`. Node 2's route stays unresolved and checked startup cannot be left (S73). Camera (`track-pcx`, `track-pcx2b`): no shaft movement at either power-up; both shafts moved together by at most 2 degrees, the camera's own shake |
| Flash to image Y (owner statement) | 743 to 754 | Node 2 was enabled at its power-up `8037`/`0001`, mode 0, with its route unresolved under checked startup (S73), so there was no released evidence for an MCU restart; the owner, at the bench, accepted the restart and flash in writing (2026-12-15, `owner-flash-statement-Y.txt` in `runs.zip`). Flash `20261215T180458Z` (`8ff475a3`, with the S73 fix); the ping (`pingY`) matched the record. 743: CAN at 1 Mbit/s, `reuse=marker`. 744, 745: node 1 `8050`, mode 1; node 2 `8037`, mode 0, answering SDO with no heartbeat (`1017` 0). 746: `motor-release 2` refused (no startup axis). 747, 750: console `nmt` refused `nmt_admission_rejected` on both nodes: the runner had not sent the `o` premise after the flash, so the host interface facts were unset (753: `config` `interface` and `bitrate_bits_per_second` null) and `ProbeDevice::requestNmt` refuses without a bitrate. 751: the runner did not find its plan file; nothing was sent (the empty directory was removed). 752: the raw `N1,p` to node 1, already Pre-operational, was admitted and transmitted. 754: `o`; `config` then named interface 0 at 1,000,000; slot 1 `offline-after` 5, `probe-interval-us` 5,000,000, `response-timeout-us` 100,000 |
| First startup after the flash with node 2 silent (S74) | 755, 756 | Slot 1 `offline-after` set to 50 (RAM) so that node 2 stays `degraded`, not `offline`, and a console `nmt` stays admitted while it misses; restored at 785. `nmt stop addressed` to node 2 (enabled and still; NMT Stop has no motion effect on this drive, M14) made it silent to SDO. 755: `startup start continue` refused `startup_refused` while the NMT result was retained. 756: after `release 3`, lane 0 read `passive` (60 ms), `read` with `heard=true`, then `passed` within about 1.6 s (`answered=true`, `released=true`); lane 1 `passive`, `queued`, `probe`, then `unavailable`, `unresolved=true`. S74 did not recur. Node 2 was NMT-stopped, not powered off, so it still acknowledged frames |
| Markers exhausted, way back in-band (S73) | 757 to 764 | 757: node 2's supervisor slot counted 4 timeouts and no later probe for 12 s (all four marker objects held), presence `degraded`. 758: `nmt reset-node addressed` to node 2: its boot-up, with no heartbeat, ended lane 1's recheck `unresolved` with `marker_unavailable=true` by the first poll 150 ms later, unchanged for 3 s (image X waited `step` for the 10 s budget). 759: `useaddr 2`, `reuse nomarker`, `reuse accept` (`resync_pending=true`), `reuse marker` (`accepted_correlation=true`), sending nothing; node 1's startup axis was detached for node 2's (`reason=memory`); `startup start continue`: lane 1 `ack_required`, `answered=true`, `unresolved=false`. 760: `motor-release 2` refused "a measured row's report in another mode" (mode 0, as run 040); 761: `mode 2 1` refused until `release 5`; 762: `mode 2 1` `OBSERVED`, `motor-release 2` `OBSERVED`. 763: `startup ack 1`; reads: node 2 `8031`, node 1 `8050`, both mode 1; `startup end` refused `release_unproven` axis 0 (as on image T run 651). 764: a fresh `startup start continue` passed both lanes with `released=true`; `startup end` ok, `engaged=false`. No MCU restart. S73 closed |
| Boot-up without heartbeat, startup not engaged (S64) | 765 to 769 | 765: `nmt reset-node addressed` to released node 2 (`1017` 0). The owner's own marker answered 6 ms after the boot-up (`lastResponseUs` 759,338,609 against the boot-up at 759,332,531), with no `N2,p`. The runner stopped at `release 11` (the NMT was operation 10), and 766's `z` was refused `reason=console` while that result was retained; after `release 10` (768) `z` answered `reason=resolved` (769). 767: `n` read node 2 `state=0 qualified=0` |
| Regression on both nodes, no camera | 770 to 786 | 770: `u` closed the console (61,148/47,104; heap minimum 2,952, as on images V and W). 772: node 2 `readiness-actions` refused `reason=reservation`, because its bench session predated the boot-ups; 773: `close-sessions`. 771, 774 (trials 1192, 1194): `readiness-actions` passed, node 1 `8050`/`0011` at 2100, node 2 `8031`/`0011` at 0, both mode 1. 775: enable refused `trial_record_held` (the runner had kept the readiness records); 776 released them. Node 1, trials 1196 to 1198 (777 to 779): enable `8050` to `8437` at 2100; 2100 to 3100 at 30 rpm with 500 ms ramps ended `9437` at 3100; release row 1, word `0006`, to `8031`/`0011`. Node 2, trials 1199 to 1201 (780 to 782): enable `8031` to `8437` at 0 (`607A` read 5000; no movement); 0 to 1000 ended `9437` at 1000; release to `8031`/`0011`. 784: `repair set` refused `selection_changed_outside_console_select_again` after the bench trials; 785: `useaddr 1`, slot 1 `offline-after` back to 5. 786: `u`, `console=closed` |
| Flash to image Z (released evidence) | 787 to 790 | 787, 788 (trials 1202, 1203): `readiness-actions` on both nodes (`6041` `8031`, `2100` `0011`, mode 1, `606C` 0; `6064` 3100 and 1000) gave the rule 4 evidence. Flash `20261215T184210Z` (`60ef422b`: S25, S39/S46/S68, S53, S74 item b, S30); the pings (`pingZa`, `pingZ`) matched the record. 789: CAN at 1 Mbit/s, `reuse=marker`. 790: `o` first; `config` named interface 0 at 1,000,000; both nodes read `8031`, mode 1 |
| Human-mode line on the S2 (S53) | 791 | `rawline.py` wrote the plain line `read state`: the S2 console takes only `@ID` lines, so the image treated it as single bench bytes (`RELEASE refused`, `DUMP unavailable`, `STATS`, `TIMING`, `UNKNOWN command`), all local, nothing on CAN. S53 is not bench-checkable on this fixture |
| Lane return without boot-up (S74 item b) | 792 to 797 | Slot 1 `offline-after` 50 and `probe-interval-us` 20,000,000 for the test. 792: `nmt stop addressed` to node 2, `startup start continue`: lane 1 `unavailable` within 1.5 s; `nmt preop addressed` about 1 s later; at about 17 s the next supervisor probe was answered and lane 1 was rechecked to `ack_required`. 793: log `presence_lost` (104.07 s), `presence_returned` and `self_repair` (124.08 s) on channel 1; no `drive_reboot`, no `lane_returned`. 794 to 797: the same, timed to start 2.9 s after a probe (`timed74.py`): `presence_lost` 228.32 s, Pre-operational 229.96 s, `presence_returned` and `self_repair` 248.33 s. Slot 1 counted two timeouts in each run (the lane's probe and the owner's timeout marker), the lost-twice case that gives no `lane_returned` |
| Startup end and policy restore | 798, 799 | 798: `startup ack 1`, both nodes read `8031`, mode 1; `startup end` refused `release_unproven` axis 0 (node 1's startup axis detached for memory, as on images T and Y). 799: a fresh `startup start continue` passed both lanes with `released=true`; `startup end` ok, `engaged=false`; slot 1 back to `offline-after` 5 and `probe-interval-us` 5,000,000 |
| Plan runner waits for END network (S46) | 800, 801 | `s2_pdo.py run --campaign` (plan `plansZ/s46.json`): the `n` step named no end, and `N2,p` was sent only after `END network` (line 8) and admitted; node 2 stayed Pre-operational; the ledger's 698 entries were recorded and none appended. 801: `u` closed the console (61,148/47,104; heap minimum 2,952) |

## Results, 2026-12-16 (images AA and AB)

Image AA is `5384ea0a` (S24/S26/S27 decisions, S73 boot-up pair retirement, S74 one event per outage, S25
application-held RPDO identifiers with live COB-ID reads, S57 enable position fields), ELF `771ae13a`, flash
`20261216T130140Z`. The owner's standards rule of 2026-12-16 decided the open items; nothing persistent, no
communication setting and no power cycle was used.

| Topic (backlog) | Runs | Observation |
| --- | --- | --- |
| Flash to image AA (released evidence) | 802 to 807 | 802, 803 (trials 1204, 1205): `readiness-actions` on both nodes (`6041` `8031`, `2100` `0011`, mode 1, `606C` 0; `6064` 3100 and 1000; TEC/REC 0) gave the rule 4 evidence; the flash followed within 120 s. 804: the ping matched the record. 805: CAN at 1 Mbit/s. 806: the runner refused unquoted steps, nothing sent. 807: `o`; heap free 19,308, largest 7,680 with the console open (image V in the same state: 19,516) |
| Lane return without boot-up, once per outage (S74) | 808 to 810 | Slot 1 `offline-after` 50 and `probe-interval-us` 20,000,000 for the test. `nmt stop addressed` to node 2, `startup start continue`, `nmt preop addressed`: lane 1 `unavailable`, then `ack_required`. Slot 1 counted 2 timeouts (the lost-twice case of image Z); the log held `presence_lost` (77.27 s), `presence_returned`, `self_repair` and one `lane_returned` (97.28 s), no `drive_reboot`. 809: `startup end` refused `release_unproven` (axis 0); 810: a fresh run passed both lanes, `startup end` ok, probe interval back to 5 s |
| Boot-up retires retained pairs (S73) | 811 to 815 | 811: `nmt stop addressed` to node 2 and `startup start continue`; slot 1 counted 6 timeouts, 4 consecutive. 812: `nmt reset-node addressed`: lane 1 `pending`, then `ack_required` with `marker_unavailable=false` and no `reuse` line; health counted one boot-up. 813, 814: the log read `presence_lost` (147.04 s), `drive_reboot` (171.02 s), `presence_returned`, `self_repair`, no `lane_returned`. 815: `startup ack 1`; lane 1 passed, node 2 `8031`, mode 1. A `reuse` line sent right after the boot-up was refused `command binding or lifecycle changed before dispatch`, as designed |
| Enable position fields (S57), node 1 | 815 to 819 | 815, 817: `enable 2` refused `runtime_motion_inhibited` (the fence from the uncertain NMT commands). 816, 818: `repair reconcile 1` ended `operation_not_observed`, because node 2's reads carried `accepted_correlation=true` (S75). 819: node 1 from `8031`, mode 1: `enable 1` `OBSERVED` with `enable_start_position`, `enable_word7_position` and `enable_last_position` all 3100; `8437`; `motor-release 1` gave `8031` |
| Policy restore, startup end, console close | 820 to 823 | 820: slot 1 `offline-after` 5 applied; `startup end` refused `release_unproven` (node 1 was enabled since the last run). 821: a fresh `startup start continue` passed both lanes `released=true`; `startup end` ok. 822: node 2 `health link`: `acceptedCorrelation=true`, `bootUps=1` (S75 evidence on image AA). 823: `u` closed the console, 60,956/47,104, heap minimum 2,744 (image Z: 61,148) |
| Flash to image AB (released evidence) | 824 to 828 | Image AB is `5e85ff5e` (S75 fix and the `StartupChecks::reboot` lane guard), ELF `cbe73ca0`. 824, 825 (trials 1206, 1207): `readiness-actions` on both nodes (`8031`/`0011`, mode 1, `606C` 0; `6064` 3100 and 1000; TEC/REC 0); flash `20261216T132744Z`. 826: the ping matched the record. 827: CAN at 1 Mbit/s. 828: `o`; node 2 `8031`, mode 1, `health link` `acceptedCorrelation=false`, `bootUps=0` |
| Boot-up reopens the route unmarked (S75), node 2 | 829 to 835 | 829: `nmt reset-node addressed` (`TRANSMITTED`, uncertain); 4 s later `health link` read `bootUps=1`, `acceptedCorrelation=false`; the next `read state` was refused `selected binding or operation is no longer available` (the boot-up ends the console binding). 830: after `useaddr 2`, `read state` `8031`, mode 1 with `accepted_correlation=false`. 831: `enable 2` refused `runtime_axis_lane_unavailable` (no checked-startup lane yet). 832: `startup start continue` attached node 2's axis (node 1's refused `reason=memory`); both lanes passed. 833: `enable 2` refused `runtime_motion_inhibited`. 834: `repair reconcile 1`, then `repair status 1 repair` with no error; `enable 2` `OBSERVED` (`enable_start_position`, `enable_word7_position`, `enable_last_position` 1000), `8437`; `motor-release 2` `OBSERVED`, `8031`. 835: a fresh run passed both lanes, `startup end` ok, slot 1 at its defaults (`offline-after` 5, probe 5 s), `u` closed the console at 60,956/47,104 |

## End state, 2026-12-16

Image V (`69d6bbf8`, flash `20261215T144209Z`), bench mode, CAN running at 1 Mbit/s, console closed
(61,148/47,104, 681). The S2 startup table is schema 3 (slot 0, generation 3) with every expectation `report`, so
checked startup passes both lanes and lists the ramp and heartbeat differences. The S2 CAN connector was reseated
after the S59 unplug and the bus has worked since (636). Both drives read released at `8050`/`0011`, mode 1, still,
no fault (682, 683; `6064` 2100 and 100); since the reseat only reads, markers and `mode 1` commands (already mode 1)
were sent. Node 1 stores the 2026-12-14 save (`6083`/`6084` 500,
`6081` 30); node 2's RAM `6083`/`6084` 500 and `1017` 1000 are not saved. TPDO1 type 255.

Later the same day (684 to 720) only node 2 moved. Image W (`e313254b`, flash `20261215T161606Z`) runs since 706.
The S57, S23 and Q22 runs left node 2 released at `8031`/`0011`, mode 1, `6064` 2742, `607A` 2741 and
`6083`/`6084` 500 again (719, 720). Node 1 was only read (706).
Image X (`24b144bb`, flash `20261215T162801Z`) runs since 721. Two node 2 power cycles (727, 735). At the
end (about 18:20 local) the S2 stayed in checked startup with node 2's route unresolved (S73). Node 2 is at its
power-up state `8037`/`0001`, mode 0, `6064` 0, with its saved `1017` 0 (ramps not read).
Node 1 is at `8050`/`0011`, mode 1, `6064` 2100, RAM `1017` 1000. To leave: a node 2 boot-up inside a startup
run (the first cycle passed that way) or the S73 fix. Then release node 2 from its power-up state (`mode 2 1`,
`motor-release 2`).
Image Y (`8ff475a3`, flash `20261215T180458Z`, owner statement) runs since 743. Checked startup was left in-band
(764) and is not engaged. Both drives are released at `8031`/`0011`, mode 1, still: node 1 at `6064` 3100 with
RAM `1017` 1000, node 2 at `6064` 1000 with `1017` 0 after its NMT resets (782). Supervisor policy is back to
the defaults; the console is closed (786).
Image Z (`60ef422b`, flash `20261215T184210Z`, released evidence 787/788) runs since 789. Only reads, NMT Stop and
Pre-operational to node 2, and checked startup runs were sent; no enable or motion. Both drives read `8031`/`0011`,
mode 1 (798); node 2 is Pre-operational. Startup is not engaged, supervisor policy is back to the defaults and the
console is closed (801).
Image AA (`5384ea0a`, flash `20261216T130140Z`, released evidence 802/803) runs since 804. Node 2 received NMT
Stop, Pre-operational and Reset Node and checked startup runs; node 1 one enable and release in place (`6064` 3100
throughout). Both drives read `8031`, mode 1 (815, 819): node 1 at `6064` 3100; node 2's position was not read
after its reset. The S2 runtime keeps node 2 motion-fenced after the uncertain NMT commands until a checked stop
or a reconcile, which needs the S75 fix. Startup is not engaged, supervisor policy is back to the defaults (820), and the console is closed (823).
Image AB (`5e85ff5e`, flash `20261216T132744Z`, released evidence 824/825) runs since 826. Node 2 received one
NMT Reset Node, one enable and one release in place (`6064` 1000); node 1 was only read. Both drives read `8031`,
mode 1 (824, 834): node 1 at `6064` 3100, node 2 at 1000. Node 2's motion fence was cleared by `repair reconcile`.
Startup is not engaged, supervisor policy is at the defaults, and the console is closed (835).
