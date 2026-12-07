# Attended bench session on the two-node S2 fixture (2026-12-07)

The fixture uses the ESP32-S2 bench board on COM15, ESP-Prog2 serial `94A990398B40` and two Lichuan CL86-C drives,
nodes 1 and 2, on 1 Mbit/s Classical CAN. No external I/O is wired. The owner was at the bench from the morning to
about 14:51 local time (UTC+1); they unplugged and replugged node 2's RJ45 and power cycled both drives. Shaft
observations for the attended motion are still owed by the owner; positions and velocities below are drive reports.
The host UART ran at 3,000,000 baud on image G and at 2,000,000 baud from image H on (S45).

| Image | Base commit | ELF SHA-256 (prefix) | Runs |
| --- | --- | --- | --- |
| G | `d05b3787` | `4cf80da5` | `c1207` 001 to 010 (flashed on 2026-12-05) |
| H | `295a9cb8` | `8f73ac76` | `c1207h` 001 to 036 |
| I | `247cb25a` | `6e9bf049` | `c1207i` 001 to 035 |
| J | `89cad59b` | `efa2a694` | built, not flashed (S35) |

| Capture | Observation |
| --- | --- |
| `runs.zip`: `c1207` 001 to 006 | Repair status, console watches (`w1.py`, `watch.py`) over node 2's unplug and replug and a power cycle of both drives. After the power cycle both drives report `8037`/`0001` (holding torque, mode 0), the startup ends `config_mismatch` and `1017=0` (no heartbeat). 002 stopped on the watch's own `repair event 0` (`event_out_of_range`) |
| `runs.zip`: `c1207` 007a to 009 | S50: with node 2 unplugged, a state read ended `SERVICE_TIMEOUT` uncertain (007, chunk 06), the marker timed out and the node was Degraded (`kind=degraded cause=no-response`, 008); every later read was refused before transmission, so no probe ran and the node stayed Degraded after the replug. `recover` is refused on the bench image (009) |
| `runs.zip`: `c1207h` 001 to 014 | Image H: readiness, limits, motion readiness and the `1003` history read on both nodes (trials 201 to 205); the session fences closed with `x` |
| `runs.zip`: `c1207h` 015 to 025 | Node 1 attended position: mode 1, enable, then `+10000` pulses (trial 212). The first try (017) was refused before sending: 132 terminals over the 128-terminal record. 021 ran; its capture ended before the terminal (`no_end`). The record still held trial 212, so 022 and 023 were refused (`reason=record`) and dumped it: `6064` went from 0 (`TRIAL_CHECK`) to 10000 (`TRIAL_LAST`, `6041=9437`). Stop and release (024, 025) |
| `runs.zip`: `c1207h` 026 to 036 | S19 on hardware: mode 3, then velocity +30 rpm for 12000 ms at 4000 ms, deadline 17000 ms. Refused before sending: no stop interval (027, the quick stop's checks do not fit in 5000 ms) and 500 ms (030, 176 terminals). Trial 224 at `--stop-interval-ms 1700` (033) raised `6064`; the run's own quick stop was confirmed by two checks 1.74 s apart before the deadline (dumped in 034, 035). Mode 1 restored (036) |
| `runs.zip`: `c1207i` 001 to 010 | Image I flashed at 14:50; `watch3.py` ran 60 chunks of about 72 s to 16:03 with node 2 plugged in. No unplug happened in that window, so the S50 fix is host-tested only |
| `runs.zip`: `c1207i` 021 to 024 | S33 SYNC setup: the TPDO1 type change ended `DEADLINE` with nothing sent (023) because neither drive sends a heartbeat after the power cycle, so no Pre-operational observation qualified the change. `plans/s33-sync-setup.json` now commissions `H1,1000` and `H2,1000` first |
| `runs.zip`: `c1207i` 025 to 033 | S49: `s` panicked the MCU once CAN ran (`MCU reset reason=panic raw=4`; 025, 031). 026 to 028 found the board restarted (`COMM refused reason=state`, `running=0`). 030 and 031 reproduced it with `plans/repro-pdo-release.json`; 032 holds the raw panic bytes. The cause is `names[6]` read past the array in `formatTiming`, fixed in `9c787b73` and `89cad59b` (image J) |
| `runs.zip`: `c1207i` 034, 035 | Released-and-still reads before flashing image J: node 1 `C050`/`0015`, node 2 still `8037`/`0001` from the power cycle. `s2_flash.py` refused the flash, as rule 4 requires (S35) |
| `runs.zip`: `flash/` | Build and flash records of images H and I, and image J's build record |
| `campaign.jsonl` | Campaign ledger of the motion and settings routes of `c1207h` (trials 206 to 227). Reads, console, PDO plan and watch runs write no row |
| `plans/` | `s2_pdo.py` plans: S33 SYNC setup with heartbeat commissioning, restore to type 255 in Pre-operational, and the S49 reproduction |

S45: at 2,000,000 baud, 2.86 MB of console output over 70 minutes (about 0.7 KB/s) had no damaged line, and the first
ping after image I's flash lost 13 bytes. That load is too low to compare with run 365 of 2026-12-05 (16 bytes lost in
3.9 MB at about 2.2 KB/s).

The application sent no automatic enable, fault clear or motion repeat. No parameter was saved. Node 1 ended released
in mode 1; node 2 holds its power-up `8037` until the attended `motor-release` or its next power cycle. Both drives
have `1017=0`. Backlog rows S19, S29, S33, S35, S44, S45, S49 to S53 hold the follow-up.

`runs.zip` also holds the campaign helper and watch scripts. SHA-256:

- `runs.zip`: `b4d985ec52ae2202d913f522ebab5243ed84ecd40f53164af4ed03d5d4f1f866`
