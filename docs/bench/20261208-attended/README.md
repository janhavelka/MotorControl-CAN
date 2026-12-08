# S19 stop interval and standstill acknowledgement on the S2 fixture (2026-12-08)

The fixture uses the ESP32-S2 bench board on COM15, ESP-Prog2 serial `94A990398B40` and two Lichuan CL86-C drives,
nodes 1 and 2, on 1 Mbit/s Classical CAN, with the host UART at 2,000,000 baud. No external I/O is wired. Image K
was still running from 2026-12-07 (uptime about 66,000 s); nothing was flashed or reset. The runs were started under
the owner's written instruction "Select the best engineering simple options for s19 and s45 and run the fix on hw",
recorded as the waiver in each request. Nobody watched the shaft: positions, velocities and states below are drive
reports. Only node 1 was used; node 2 stayed released at `8031`/`0011` in mode 3.

| Image | Base commit | ELF SHA-256 (prefix) | Runs |
| --- | --- | --- | --- |
| K | `65cc7e97` | `03240888` | `c1208` 001 to 026 (flashed on 2026-12-07) |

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

Final state: node 1 released `C050`/`0015` in mode 1, node 2 released `8031`/`0011` in mode 3. No parameter was
saved and the MCU was not reset.
Backlog rows S19, S45 and S52 hold the follow-up.

`runs.zip` also holds the campaign helper `b.py` and its `state.json`. SHA-256:

- `runs.zip`: `faa8469feadd1f8b2f2a750e8d92e03264ceff8929d1869662f227e059a24c6f`
