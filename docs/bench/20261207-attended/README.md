# Attended bench session on the two-node S2 fixture (2026-12-07)

The fixture uses the ESP32-S2 bench board on COM15, ESP-Prog2 serial `94A990398B40` and two Lichuan CL86-C drives,
nodes 1 and 2, on 1 Mbit/s Classical CAN. No external I/O is wired. The owner was at the bench from the morning to
about 14:51 local time (UTC+1); they unplugged and replugged node 2's RJ45 and power cycled both drives. The owner
did not observe the shaft during the attended motion: the turns, direction and end mark of the `+10000` move, the
velocity direction, the holding or free feel after the stop, and the fault LED at 14:35:49 are unknown. Positions and
velocities below are drive reports.
The host UART ran at 3,000,000 baud on image G and at 2,000,000 baud from image H on (S45).

| Image | Base commit | ELF SHA-256 (prefix) | Runs |
| --- | --- | --- | --- |
| G | `d05b3787` | `4cf80da5` | `c1207` 001 to 010 (flashed on 2026-12-05) |
| H | `295a9cb8` | `8f73ac76` | `c1207h` 001 to 036 |
| I | `247cb25a` | `6e9bf049` | `c1207i` 001 to 035 |
| J | `89cad59b` | `efa2a694` | `c1207j` 001 to 047 (flashed at 16:35 under the owner's written waiver) |
| K | `65cc7e97` | `03240888` | `c1207k` 001 to 012 (flashed at 17:56 under the same waiver) |

| Capture | Observation |
| --- | --- |
| `runs.zip`: `c1207` 001 to 006 | Repair status, console watches (`w1.py`, `watch.py`) over node 2's unplug and replug and a power cycle of both drives. After the power cycle both drives report `8037`/`0001` (mode 0, no torque measurement), the startup ends `config_mismatch` and `1017=0` (no heartbeat). 002 stopped on the watch's own `repair event 0` (`event_out_of_range`) |
| `runs.zip`: `c1207` 007a to 009 | S50: with node 2 unplugged, a state read ended `SERVICE_TIMEOUT` uncertain (007, chunk 06), the marker timed out and the node was Degraded (`kind=degraded cause=no-response`, 008); every later read was refused before transmission, so no probe ran and the node stayed Degraded after the replug. `recover` is refused on the bench image (009) |
| `runs.zip`: `c1207h` 001 to 014 | Image H: readiness, limits, motion readiness and the `1003` history read on both nodes (trials 201 to 205); the session fences closed with `x` |
| `runs.zip`: `c1207h` 015 to 025 | Node 1 attended position: mode 1, enable, then `+10000` pulses (trial 212). The first try (017) was refused before sending: 132 terminals over the 128-terminal record. 021 ran; its capture ended before the terminal (`no_end`). The record still held trial 212, so 022 and 023 were refused (`reason=record`) and dumped it: `6064` went from 0 (`TRIAL_CHECK`) to 10000 (`TRIAL_LAST`, `6041=9437`). Stop and release (024, 025) |
| `runs.zip`: `c1207h` 026 to 036 | S19 on hardware: mode 3, then velocity +30 rpm for 12000 ms at 4000 ms, deadline 17000 ms. Refused before sending: no stop interval (027, the quick stop's checks do not fit in 5000 ms) and 500 ms (030, 176 terminals). Trial 224 at `--stop-interval-ms 1700` (033) raised `6064`; the run's own quick stop was confirmed by two checks 1.74 s apart before the deadline (dumped in 034, 035). Mode 1 restored (036) |
| `runs.zip`: `c1207i` 001 to 010 | Image I flashed at 14:50; `watch3.py` ran 60 chunks of about 72 s to 16:03 with node 2 plugged in. No unplug happened in that window, so this run did not exercise the S50 fix. The [later unplug campaign](../20261210-attended/README.md) recorded node 2 Offline in run 330 and Online after explicit reuse acceptance in run 348 on a different image |
| `runs.zip`: `c1207i` 021 to 024 | S33 SYNC setup: the TPDO1 type change ended `DEADLINE` with nothing sent (023) because neither drive sends a heartbeat after the power cycle, so no Pre-operational observation qualified the change. `plans/s33-sync-setup.json` now commissions `H1,1000` and `H2,1000` first |
| `runs.zip`: `c1207i` 025 to 033 | S49: `s` panicked the MCU once CAN ran (`MCU reset reason=panic raw=4`; 025, 031). 026 to 028 found the board restarted (`COMM refused reason=state`, `running=0`). 030 and 031 reproduced it with `plans/repro-pdo-release.json`; 032 holds the raw panic bytes. The cause is `names[6]` read past the array in `formatTiming`, fixed in `9c787b73` and `89cad59b` (image J) |
| `runs.zip`: `c1207i` 034, 035 | Released-and-still reads before flashing image J: node 1 `C050`/`0015`, node 2 still `8037`/`0001` from the power cycle. `s2_flash.py` refused the flash, as rule 4 requires (S35) |
| `runs.zip`: `flash/` | Build and flash records of images H and I, and image J's build record |
| `runs-j.zip`: `c1207j` 001 to 008 | Node 2's power-up `8037`/`0001` (mode 0) refused `motor-release` (002, "a measured row's report in another mode"). Under the owner's written waiver (quoted in each run's request) a `mode1` route (6060=1, no motion, 003) and `motor-release` (004) released it to `8031`/`0011`. Released-and-still reads (005, 006), then image J flashed with `s2_flash.py --released-evidence`; 007 confirms ELF `efa2a694` |
| `runs-j.zip`: `c1207j` 009 | S49 fixed: `s` with CAN running printed all 11 rows without a panic. S44 at idle: every CAN queue has `overflow=0`; the event queue has capacity 8, high-water 0 |
| `runs-j.zip`: `c1207j` 010 to 024 | S33 on image J. Setup with heartbeat commissioning (010), then two-node SYNC at 10 ms: 011 sent 1000 of 1000 in 10 s; 012 (30 min) ended `MISSED_DEADLINE` after 996 slots; 015 (40 s) ended `MISSED_DEADLINE` after 2287 slots; 016 (40 s) sent 4000 of 4000 (`LOCAL_TX`), but the host could not judge it because the terminal line arrived damaged (S45). 014 read the generation-4 timing back: 4000 handoffs, consume delay at most 1570 us, slot age at most 9846 us, handoff to TX-done 2049 to 7413 us. 013 and 015-s33restore were refused before work (a retained failed result; the console was open). 011, 012 and 013-syncrel released retained results. 024 restored TPDO1 type 255 after a guarded MCU reset |
| `runs-j.zip`: `c1207j` 025 to 043 | S29 memory on image J. With the console open, free heap was 26848 bytes; arming TB1 left 14828 and TB2 left 2808 (largest block 1280), so both armings fit (028a, 029b). The soak was refused `busy` while the console held owner resources (027, 028-s29-soak); after a reset, soak 261 (120 s, both nodes) started with free heap 62100 and minimum 57660, ran 48 of 48 operations per node, and refused `o` with `reason=active` (033). The soak and the console exclude each other by admission rules, not by memory |
| `runs-j.zip`: `c1207j` 044 to 047 | Final state: node 1 `mode1` completed, released `C050`/`0015` in mode 1. Node 2's `mode1` route was refused before any write (`PREREQUISITE`, `why=status`, at `8031`), so node 2 stays released at `8031`/`0011` in mode 3 from the S29 setup. Both drives send heartbeats at 1000 ms (volatile `1017`, commissioned in 010) |
| `runs-j.zip`: `flash/` | Image J build, flash and the two guarded reset records |
| `runs-k.zip`: `c1207k` 001 to 005 | Image K (the S33 completion-time fix): released-and-still reads (node 1 `C050`/`0015` mode 1, node 2 `8031`/`0011` mode 3), flash, ping check, CAN start, then `plans/s33-sync-setup-k.json` (no heartbeat commissioning: both drives kept `1017=1000`; TPDO1 type 1 on both nodes, NMT Start) |
| `runs-k.zip`: `c1207k` 006 to 008 | S33 on image K: `006-sync10-short` sent 1000 of 1000 at 10 ms. `007-sync10-30min`: the host capture ended after 80 s (`invalid/duplicate watch field`: a `PDOW_ID` line lost 16 bytes and merged the next `PC` line, S45) before the runner's cleanup, so the board's schedule ran on. `006-syncread` read it back at 18:28: `result 2` `LOCAL_TX` 180000 of 180000, `sync timing` 180000 terminals, confirmations and handoffs, handoff gaps 8332 to 11729 us, handoff to TX-done 2236 to 7641 us; `sync latency` consume delay at most 1588 us, slot age at most 10756 us with 30 slots at or past the 10 ms cutoff. `008-syncrel` released the result and disarmed SYNC (`007-syncrel` was stopped locally on an unsupported `P0` step, nothing sent). STATS: no drop, error, TX rejection or RX loss |
| `runs-k.zip`: `c1207k` 009 to 012 | Released-and-still reads, guarded MCU reset (closes the console), CAN start, and `plans/s33-sync-restore.json`: TPDO1 type 255 on both nodes, both Pre-operational |
| `runs-k.zip`: `flash/` | Image K build, flash and guarded reset records |
| `campaign.jsonl` | Campaign ledger of the motion and settings routes of `c1207h` (trials 206 to 227) and `c1207j` (trials 243 to 266). Reads, console, PDO plan and watch runs write no row |
| `plans/` | `s2_pdo.py` plans: S33 SYNC setup with heartbeat commissioning, the image K setup without it, restore to type 255 in Pre-operational, and the S49 reproduction |

S45: at 2,000,000 baud, 2.86 MB of console output over 70 minutes (about 0.7 KB/s) had no damaged line, and the first
ping after image I's flash lost 13 bytes. That load is too low to compare with run 365 of 2026-12-05 (16 bytes lost in
3.9 MB at about 2.2 KB/s).

The application sent no automatic enable, fault clear or motion repeat. No parameter was saved. Node 1 ended released
in mode 1 and node 2 released in mode 3, both in Pre-operational with TPDO1 type 255 and heartbeats at 1000 ms
(volatile `1017`). Backlog rows S19, S29, S33, S35, S44, S45, S49 to S53 hold the follow-up.

`runs.zip`, `runs-j.zip` and `runs-k.zip` also hold the campaign helpers, watch scripts and `sendline.py`. SHA-256:

- `runs.zip`: `b4d985ec52ae2202d913f522ebab5243ed84ecd40f53164af4ed03d5d4f1f866`
- `runs-j.zip`: `f1f4848171a04ca9fc23790aa39de50663525965c9c30cc6f99f0009e84c3ef5`
- `runs-k.zip`: `7f9b4cbd1ec48c9da8e49cc3c8f3d9243c4da49f75fd594820d3aff42f210e2b`
