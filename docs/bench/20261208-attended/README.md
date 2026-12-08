# S19 stop interval, probe firmware update and 10 ms SYNC on the S2 fixture (2026-12-08)

The fixture uses the ESP32-S2 bench board on COM15, ESP-Prog2 serial `94A990398B40` and two Lichuan CL86-C drives,
nodes 1 and 2, on 1 Mbit/s Classical CAN, with the host UART at 2,000,000 baud. No external I/O is wired. Image K
was still running from 2026-12-07 (uptime about 66,000 s); the MCU was not flashed. The runs were started under
the owner's written instruction "Select the best engineering simple options for s19 and s45 and run the fix on hw",
recorded as the waiver in each request. Nobody watched the shaft: positions, velocities and states below are drive
reports. Runs 001 to 026 used only node 1; node 2 stayed released at `8031`/`0011` in mode 3. Runs 027 and later
cover the probe firmware update for S45 and a 10 ms SYNC run through the updated probe (both nodes).

| Image | Base commit | ELF SHA-256 (prefix) | Runs |
| --- | --- | --- | --- |
| K | `65cc7e97` | `03240888` | `c1208` 001 to 033 (flashed on 2026-12-07) |

| Capture | Observation |
| --- | --- |
| `runs.zip`: `c1208` 001 to 007 | Ping, then velocity refusals before any write: node 1 was in mode 1 (`why=mode`, trial 273); the `mode3` route then found trial 273's record still held (`trial_record_held`) until `T!r1,273` released it (005). `mode3` completed (trial 275, released `C050`/`0015`, `6064` 15612). The next velocity try (trial 276) was refused with "fresh DI assignments and effective levels required" |
| `runs.zip`: `c1208` 008 to 018 | Limits snapshot (trial 277; its 4 s capture ended `no_end`, so later snapshots use 12 s), motion readiness refused while the snapshot's record was held (`reason=active`, 009) and while a session was held (012), `close-sessions` (013, fences kept), motion readiness (014), two refusals with the raw record still held (`reason=state`, trials 278 and 279), `--command release` (017) and a fresh snapshot (trial 280) |
| `runs.zip`: `c1208` 019 | Trial 281: QUICK velocity +30 rpm, 12000 ms at 4000 ms, deadline 20000 ms, `--stop-interval-ms 4500`. `606C` read 28 to 30; the run's own quick stop was confirmed by two checks (`TRIAL_STOP outcome=1 observations=2`) 4.6 s after due, before the deadline, and left no fence |
| `runs.zip`: `c1208` 020 to 022 | Deliberate S19 reproduction at 2000 rpm (`--range-probe`). Refused before sending: 6000 ms duration does not cover the 7.42 s setup and enable window (020); interval 3000 ms needed 134 terminals over the record's 128 (021). Trial 284 (9000 ms at 4000 ms, deadline 17000 ms, stop interval 4500 ms) read `606C` 1983; the quick stop had two observations but no confirming check before the deadline, so it ended `DEADLINE` uncertain (`TRIAL_STOP outcome=6 completion=0 uncertain=1`, failure 10) with the velocity needs-stop fence set. The record's last read was `C050`/`0015`, `606C` 0 |
| `runs.zip`: `c1208` 023, 024 | Ping (`running=1`, no reset), then trial 285, `Tk1,285,1` (`acknowledge-standstill`): 18 SDO uploads and no download; `2100=0015`, `6041=C050`, `606C` 0 and `6064` 297004 on the first, check and last reads; `TRIAL_STANDSTILL before=02 acknowledged=1 after=00` |
| `runs.zip`: `c1208` 025 | Trial 286: the trial 281 plan again on the same image without an MCU reset. It ran and stopped normally (`outcome=1 observations=2`, no fence) |
| `runs.zip`: `c1208` 026 | Trial 287: `mode1` restored node 1, released `C050`/`0015`, `6064` 302608 |

Memory: with the console open, free heap during velocity was 17404 bytes (largest block 7680); between routes it was
26824 (largest 13312). Image H's trial 224 on 2026-12-07 reported 52680 free; how much of the
difference the open console accounts for has not been measured.

## Probe firmware update (S45)

With the owner's permission, both ESP-Prog-2 probes were reflashed from the esp-usb-bridge `master` commit `09a1604`
(not in a release). The factory image on both was `v1.1.0-5-g6e89bbb-dirty` (project `bridge_test`, built
2025-05-22 with ESP-IDF v5.5-dev). It has the same four drop paths as the v1.2.1 source reviewed in backlog S45:
a 64-byte CDC TX FIFO, `usb_wait_for_tx(50)` followed by `tud_cdc_write_clear`, a 10 ms ringbuffer send that drops
the chunk, and a 10 ms delay per UART event pass.

| Probe | USB serial | Port after update | Flash backup SHA-256 |
| --- | --- | --- | --- |
| Bench (S2 fixture) | `94A990398B40` | COM15 | `87191f24265338e29a2f084470b71d7b0bc3e5f640b76489a1749ca187c0669a` |
| Second (not on the fixture) | `94A990399090` | COM4 | the same (identical factory images) |

- Build: ESP-IDF 5.4.4, `SDKCONFIG_DEFAULTS="sdkconfig.defaults.esp_prog2;sdkconfig.defaults.esp32s3"`,
  `idf.py set-target esp32s3 build`, then `idf.py merge-bin -o esp-prog2.bin` (342,944 bytes, SHA-256
  `4f804710e8800130e34a428e54b7781299eca2bd1452a5781b3c8ffd77cc0f80`). This mirrors the upstream CI. The
  esp-serial-flasher 1.11.0 registry archive could not be unpacked on this Windows host (path length limit), so
  the local build pointed `override_path` at a copy of that archive without its `test/` directory. No source
  file was changed.
- Flash: the owner held the BOOT button nearest the ESP32-S3 module while plugging each probe in. In ROM
  download mode a probe enumerates as `303A:1001` with its MAC as serial (`94:A9:90:39:8B:40`). The full 4 MB
  flash was read back first, then `write_flash 0x0` was verified by hash. The hard reset that follows
  `write_flash` left both probes in download mode; `esptool --before no_reset --after watchdog_reset chip_id`
  started the bridge. The flash logs and backups are kept outside the repository in `C:\esp\build\eub-flash`.
- `09a1604` retries instead of dropping, but still discards data after a 100 ms host stall or after ten 10 ms
  attempts against a full ringbuffer. It bounds the loss; it does not remove it.
- `09a1604` enters its own download mode when the host opens the CDC port at 1200 baud and closes it. Never open
  COM15 at 1200 baud.
- Replugging the bench probe restarts the S2, because the probe powers it. The released reads before the probe
  was unplugged (027, 028) were 19 minutes old when the S2 restarted at about 15:51. No command was sent in between.

| Capture | Observation |
| --- | --- |
| `runs.zip`: `c1208` 027, 028 | Released reads before the probe update: trial 288, node 1 `C050`/`0015` mode 1, `6064` 302608, `606C` 0; trial 289, node 2 `8031`/`0011` mode 3, `606C` 0 |
| `runs.zip`: `c1208` 029, 030 | After the update: ping through the new bridge (`running=0`, the S2 had restarted), then CAN start (`CAN ready bitrate=1000000`, no errors or drops) |
| `runs.zip`: `c1208` 031 | S33 SYNC setup plan `s33-sync-setup-k.json` (heartbeats, TPDO1 type 1, Operational) completed |
| `runs.zip`: `c1208` 032 | 10 ms two-node SYNC, 10 s: 1000 slots, `LOCAL_TX` complete, no capture gaps |
| `runs.zip` and `sync-033.zip`: `c1208` 033 | 10 ms two-node SYNC for 30 minutes (`sync_watch.py --duration-s 1800 --period-ms 10`), with the host capturing every received frame through the updated probe. The board completed 180000 of 180000 `LOCAL_TX`, all confirmed and handed off (`sync timing`: handoff gaps 8166 to 11752 us, handoff to TX-done 2235 to 8108 us). The host received 18,621,214 bytes in 1801 s (about 10.3 KB/s, the load of image K's run `c1207k` 007, which lost 16 bytes after 80 s on the old firmware): `PDOW_END` reports 363598 frames, 363598 printed, none unprinted or dropped at the tap, and the watch found no damaged line, missing record, lost frame or sequence jump (`capture_gaps 0`). TPDO1 `181` and `182` arrived 180000 times each, gaps 7218 to 15128 us, mean 9999 us. `STATS`: no controller drop, error, TX rejection or RX loss; the console refused 2,894 submissions during the run, which their writers retried on the next turn, so no line was lost. The last `TIMING pass` line read a work mean of 3800 us at about 235 passes/s |
| `runs.zip`: `c1208` 034 to 038 | Cleanup: `release 2` answered `unknown_operation` because the watch had already released the schedule (034); `sync disarm` and `sync inspect` (`armed=false`, 035); restore plan `s33-sync-restore.json` set TPDO1 type 255 on both nodes in Pre-operational (036); released reads, trial 290 node 1 `C050`/`0015` mode 1, `6064` 302608, and trial 291 node 2 `8031`/`0011` mode 3 (037, 038) |

Final state: node 1 released `C050`/`0015` in mode 1, node 2 released `8031`/`0011` in mode 3. No parameter was
saved. The MCU restarted once, when the bench probe was replugged for its update.
Backlog rows S19, S33, S45 and S52 hold the follow-up.

`runs.zip` also holds the campaign helper `b.py`, its `state.json` and, under `probe-flash/`, the probe update's
watcher log and esptool logs. The watcher marked the second probe failed only because it did not re-enumerate within
30 s, still in download mode after the hard reset; its watchdog reset then started the bridge. `sync-033.zip` holds
run 033's raw host capture. SHA-256:

- `runs.zip`: `ff98331fe58df3d9012b6c43defd2817020795a2ef8be708a3e5ecaa0e4d99c8`
- `sync-033.zip`: `4b999a8c1119b2e29ac40894609145c130c3793e8398aa5a57136cd2b7849abc`
