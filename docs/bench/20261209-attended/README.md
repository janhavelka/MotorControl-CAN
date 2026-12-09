# Camera-observed releases, scale, direction and running changes on the S2 fixture (2026-12-09)

The fixture is the ESP32-S2 bench board on COM15 (ESP-Prog2 serial `94A990398B40`, host UART 2,000,000 baud). It
drives two Lichuan CL86-C drives, nodes 1 and 2, on 1 Mbit/s Classical CAN; no external I/O is wired. Image K
was running from 2026-12-07. After about 26 h of uptime a limits snapshot was refused for memory (run 007), so
the MCU was reset, not flashed (run 019, `s2_flash.py --reset`, with both drives released and still), and CAN
was started from the console. The owner was at the bench but asked for the tests to run without them ("can you
do the testing now? ... there are also the 2 lights. Run all unintended testing"); that instruction is the waiver
recorded in each request.

**Nobody watched the shafts.** Every shaft observation below comes from a camera and a tracking script; positions,
velocities and states otherwise come from drive reports.

| Image | Base commit | ELF SHA-256 (prefix) | Runs |
| --- | --- | --- | --- |
| K | `65cc7e97` | `03240888` | `c1209` 001 to 141 (reset at 019, not flashed) |

`runs.zip` holds every run directory (`request.json`, `rx.txt`, `rx.bin`, `host-stdout.txt`, `pc-times.json`
with the PC clock at start and end), the campaign helper `b.py`, the position-change helper `pc.sh` and the
counters. `campaign.jsonl` is the campaign ledger. `camera.zip` holds the tracking tools, the calibration and
every track CSV.

## Camera method

A mono global-shutter USB camera (OpenCV index 1, MJPG 1280x800, measured 120.6 fps, 0 lost frames over
1191 s) sees both shafts end-on and both drives' status LEDs. The owner fitted a red arrow to each shaft. In
the image the drive labelled "2" is on the left and "1" on the right; **node 1 turns the left shaft and node 2
the right shaft** (established by commanding each node alone).

- Calibration (`cam.py calib`): during a 10,000-pulse sweep, frames are kept after the first 90 (exposure
  settling). Moving frames are those whose difference exceeds (p10+p95)/2; their per-pixel median is the
  background, their 98th percentile the swept area. An ellipse is fitted to the swept area's contour.
- Tracking (`cam.py track`): four rings at 0.78 to 0.93 of the ellipse are sampled at 1 degree. The signal is
  the largest ring excess over the background. The angle is a 15-bin smoothed peak refined by a +-20-bin
  centroid, unwrapped to cumulative turns, counterclockwise positive as seen facing the shaft end. A frame
  is lost when the peak is under 25.
- Accuracy: whole turns are exact. An offline replay of both 10,000-pulse sweeps gives +10.000 turns and 0
  lost frames, and the 100,000-pulse moves end within 0.1 degree of their start angle. Within one turn the
  angle has a position-dependent error up to about 11 degrees, from the ellipse model: 1,500-pulse moves read
  +1.471 or +1.529 turns depending on the start angle. Standstill peak-to-peak is at most 2 degrees.
- Speed (`ramp.py`): a +-3-frame central difference, then a 7-sample moving average. 20 to 80 % transition
  times need 12 sustained samples; the full-ramp figure is that time divided by 0.6. Ramp times carry about
  +-150 ms from the smoothing; quick stops shorter than about 100 ms are not resolved.
- LEDs: both saturate at 254 counts, so the camera sees on/off only, not colour. Both stayed steady on
  throughout every run.

## Results

| Topic (prompt, gate) | Runs | Observation |
| --- | --- | --- |
| Mixed identifiers (63) | 009 to 011 | Second `MIXED` observation: 5 frames (`18040601` extended, `680`, `681`, `682`, `6DF`), no replies, no EMCY, no boot-ups, TEC/REC 0/0 before and after; both link reads clean |
| COB-ID reads (63 item 6, first part) | 008, 135, 136, 138, 139 | Refused `COMM reason=reserved` while the bench axis sessions were held (008, 136), admitted after `close-sessions` (138). Both nodes, 18 groups, 95 typed uploads each, no write: SYNC `080`, EMCY `080`+node, SDO `600`/`580`+node, TPDO1 to 4 at `180`/`280`/`380`/`480`+node (type 255, inhibit 100), RPDO1 to 4 at `200` to `500`+node (field 5 reads 1000). Only TPDO1 (`6041`, `6061`, `6064`) and RPDO1 (`6040`, `6060`, `6098`, `607A`) are mapped |
| Fault history `1003` | 012, 013 | Count 0 on both nodes |
| Release table (57) | 014 to 016 | Power-up report `8037`/`0001` in mode 0 matched no row (014 refused, nothing sent). Experiment word `0006` on node 1: `8037` to `8031`/`0011`. Experiment word `0000` on node 2: `8037` to `8050`/`0011`. Camera: no shaft motion |
| Release table (57) | 034, 036, 039, 088 | Row 1 from mode 1 idle `8437`/`0001` sends `0006` and settles at `8031`/`0011` on both nodes (036, 039). After a quick stop at a mode 1 standstill the drive is already `8050`/`0011`, so nothing is sent (034, row 4). From a mode 3 halt (`9437`/`0001`, 088) experiment word `0006` reached `C031`/`0015` in one cycle with `606C` 0, but the route ended `failure=10`, uncertain: 2100's running bit appeared where the admission read it clear, which the release scope forbids. Camera: no motion at any release (at most 0.4 degree peak-to-peak) |
| Direction and scale (Q04; 20, 33, 59, 60) | 032, 064 and the sweeps | Node 1, +100,000 pulses at 300 rpm (`2201`=1000): camera +100.000 turns, `6064` +100,000, back at the start angle. Node 2, +100,000 pulses (064): camera +100.03 turns with the earlier estimator (9 degree standstill jitter, since fixed), `6064` +100,000. A positive target turns the shaft counterclockwise seen from the shaft end (the image is not mirrored). The camera cruise rate, a linear fit over the middle 80 % of the move's fast part (about 1,870 frames), is 297.60 rpm on node 1 and 297.58 rpm on node 2, against 300 commanded (0.9920 and 0.9919). The drives' own `6064` reads give 297.6 rpm. So at `2201`=1000 one count is exactly 1/1000 turn, and the 0.992 factor of the [prompt 60 ramp analysis](../20261127-p60-ramp-analysis/README.md) is the actual shaft rate, not a position scale or a reporting effect. The cause (drive timebase or its rpm-to-pulse-rate conversion) is unknown |
| Word 7 at enable | 031 to 070, 095, 104 and later | From `8031` or `8050` starts: no shaft motion (at most 0.5 degree) and `6064` unchanged through words 6, 7 and 15 |
| Word 7 after a quick stop | 098 | Start `4050`/`0014` (node 2, mode 1, after run 096's quick stop at 30 rpm; retained `607A` 351800, `6064` 351630). At word 7 `6064` went to 351640, and the camera saw the shaft move +4.4 degrees (+0.012 turns, peak 8 rpm) at that moment. The drive then reported `0033`/`0000` after word 7 and `0037`/`0000` after word 15, not `8437`/`0001`. The route reported complete: by design it does not compare `6064` during word 7's cycles. The next position-change was refused before any write because `6064` no longer matched (101) |
| Counter zero `2302` | 067, 070 | `6064` 110,000 to 0 on node 1; camera: no motion. The next enable (070, retained target 10,000) caused no pull (0.5 degree) |
| Velocity change (Q25, Q26; mode 3, node 1) | 078 to 084 | `6083` = `6084` = 1000 ms. 0 to 30 rpm took 0.94 to 1.10 s, 30 to 45 rpm 1.17 s (082) and 30 to 60 rpm 1.14 s (084): `6083` behaves as time per change, not time from zero (333 or 500 ms) or a fixed slope (0.5 or 1.0 s). The drive reported 43 rpm after the 45 rpm change. Each run's own quick stop took under about 100 ms (50 to 83 ms, smoothing-limited) and was confirmed with three observations |
| S19 class (velocity stop) | 078, 079, 082 | At 45 rpm with an 8 s window, the first stop poll 30 ms after `000B` read `606C` -1, and only two polls fit, so the stop ended unconfirmed (outcome 6, fenced). The drive had stopped (`C050`/`0015`, `606C` 0) and the camera saw the shaft still. `acknowledge-standstill` (079) cleared the fence; the rerun with a 10 s window confirmed with three observations (082) |
| Halt (mode 3) | 086 | `6083` = `6084` = 500 ms: 0 to 30 rpm in about 540 ms, halt 30 to 0 in about 534 ms. `TRIAL_STOP kind=1 outcome=1` |
| Bare `6084` (Q22, case 3) | 096, 102 | 096 ended in its planned quick stop before the move finished (about 54 ms), so it tested nothing. In 102 (1,000 pulses at 30 rpm, ramps 500 ms) a bare `6084`=2000 written mid-move left the end deceleration at about 462 ms; camera +1.000 turn, `6064` +999 |
| Bare `6081` (Q22, case 1) | 106 | A bare `6081`=45 rpm mid-move left the speed at 30 rpm (camera plateaus 28.9, 31.0, 26.0); `6064` +1,501 |
| Bit 4 falling (Q22, case 4) | 134 | `000F` mid-move did not stop the move: `6064` +1,000, camera +1.000 turn |
| Bare `607A` (Q22, case 8) | 130 | A bare `607A`=+1,500 mid-move did not change the running move: it ended at +1,000 (camera +1.000 turn) |
| Immediate speed (Q23, case 5) | 110 | `6081`=45 with `003F` (607A unchanged): 30 to about 47 rpm in about 0.5 s, about 0.6 s at 45 to 50, then an end deceleration of about 1.5 s with `6084` still 500. The move landed at exactly +2,000 (camera +2.000 turns). The 1.5 s deceleration is unexplained |
| Immediate target (Q23, case 6) | 122 | Target +1,000 replaced by +1,500 with `003F` during the move: one continuous 3.5 s move to +1,500 without stopping at +1,000 |
| Buffered target (Q24, case 7) | 126 | Target +1,000 with +1,500 sent as `001F` during the move: the drive finished at +1,000 (camera +0.998 turns), then started a second 0.47-turn move immediately, ending at +1,500. One outstanding set-point only; queue depth not tested |

Plans refused before any transmission: capacity (081, 099, 100: the 128-terminal record), host argument checks
(090, 092, 114, 118), `reason=control` without a fresh enable (046, 093) and the start-position check (101).

## End state

Node 1: `C031`/`0015`, mode 3, `6064` 22004, `606C` 0. Node 2: `8050`/`0011`, mode 1, `6064` 361140, `606C` 0.
Both released and still (140, 141; camera still). The camera tracker was stopped.

## Not run

- Persistent or communication-changing items that need the owner's explicit yes: save `2300`=2, factory restore,
  DIP node or bitrate changes, RPDO reconfiguration, S21/FF05 reproduction, power cycles and unplugs.
- Case 2 (bare `6083`): the acceleration ends before the change cycle in this geometry, so it would show nothing.
- Prompt 66 item 2 (8 h mixed soak): it needs both axes moving through the console with injected faults, which
  the read-only soak runner does not do.
- Prompt 60 user-unit console moves and prompt 54 HM6.
