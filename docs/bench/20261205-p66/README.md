# Prompt 66 campaign on the two-node S2 fixture (2026-12-05)

The fixture uses the ESP32-S2 bench board on COM15 (MAC dc:b4:d9:b5:a6:ce), ESP-Prog2 serial `94A990398B40`, a
3,000,000-baud host UART and two Lichuan CL86-C drives, nodes 1 and 2, on 1 Mbit/s Classical CAN. No external I/O is
wired. The campaign ran unattended under the owner's return statement of 2026-12-05, passed verbatim as
`--unattended-waiver`. Positions and velocities below are drive reports; nobody watched the shafts.

| Image | Base commit | ELF SHA-256 (prefix) | Runs |
| --- | --- | --- | --- |
| A | `76fa63b3` | `85261365` | 001 to 123 |
| B | `736ce271` | `ecd00c2d` | 124 to 163, first soak attempt, soak segment A |
| C | `6af33075` | `11c3167e` | 164 to 198, f-series |
| D | `fbb506ac` | `8a6650ea` | 199 to 228, g-series, soak segment B |
| E | `dcd228cd` | `638a2628` | 229 to 242, then the S33 bisect images |
| F | `4dbad890` | `441c30c4` | 243 to 324 |
| G | `d05b3787` | `4cf80da5` | 325 to 402 |

| Capture | Observation |
| --- | --- |
| `runs.zip`: 001 to 077 | Short regression on image A: identity on both nodes, readiness, mode, enable, position, quick stop and release; prompt 70's startup stayed pending (030 to 040, S31) |
| `runs.zip`: 061 to 107 | Velocity at 30 rpm and the `2100` latch. Trial 30 (068) read `2201=1000` in its own capture and ended `DEADLINE` after a confirmed `000B` because its 5000 ms interval leaves one stop check (S22) |
| `runs.zip`: 078 to 099, f08, f13, g07 | SYNC on images A, C and D: 10 ms missed at slot 0 (091, 095), after 149 slots (f13) and after 11 (g07); 20 ms passed short (098); restore to type 255 in Pre-operational |
| `runs.zip`: 041, 233 | Prompt 63 COB-IDs and item 6: mixed 29-bit and unused standard identifiers were ignored |
| `runs.zip`: 135 to 151 | Prompt 70 on image B: `config_mismatch`, edits, saves 4 s after startup, configuration kept over an MCU reset, software reset reason 3 |
| `runs.zip`: 157 to 170, f05, g16, f20 to f22 | Prompt 55: short response budgets, reply timeouts with marker resync, forced trigger timeout (`failure=3 why=uncertain`, the move completed and was not replayed) |
| `runs.zip`: 234 to 276 | Prompt 73 on images E and F: mode 3 on both nodes, two velocity armings, HM5 at 30 rpm on both hosts concurrently (261, both `OBSERVED`), restore to mode 1 |
| `runs.zip`: 277 to 282 | S34: `x` refused `reason=stop` while a checked stop needs the history; the stop then completed and `x` closed the sessions |
| `runs.zip`: 287 to 324 | Prompt 58 record load and bind (287), console enable `OBSERVATION_SCOPE` (A14); NMT Reset Node of node 2 (299): RAM motion values and communication settings kept, routes refused `reason=session` afterwards (S42) |
| `runs.zip`: 325 to 345 | Image G flashed with released-and-still reads of both nodes. Prompt 58 under the bound records: enable `OBSERVED` in about 1.4 s (330, 343), relative move of 1000 counts `OBSERVED` (344, endpoint 42160), velocity refused before TX, release, show and drop (333, 345). Nothing saved |
| `runs.zip`: 346 to 354 | S42 on hardware: after node 2's NMT Reset Node a route was refused `unresolved` with nothing sent; after one `z` the next route was admitted without `x` |
| `runs.zip`: 355 to 372 | Guarded MCU reset and SYNC setup. 10 ms short: `MISSED_DEADLINE` after 11 of 1000 slots (361). 20 ms short: 500 of 500 (363). 20 ms for 30 minutes (365): the board completed 90000 of 90000 `LOCAL_TX` (`365-sync30-terminal`), while the host watch stopped at about 740 s on UART byte loss. Release, guarded reset and restore to type 255 in Pre-operational (367 to 372) |
| `runs.zip`: 373 to 402 | Prompt 59 on node 1 at `2201=25600`: 4250 rpm clean (`606C` 4215, run 377), 4375 rpm FF05 about 0.6 s after the ramp (387), controlword clear to `8050`/`0011` (390), `2201=1000` and mode 1 restored (393, 399), a clean released enable showing no S21 state (400), quick stop and final read (401, 402). Guarded MCU resets at 382 to 385 and 395 to 398 retired the bench session fences |
| `soak.zip`: `soak8h` | First soak attempt on image B (8 min): console refused for memory, SDO soak at 1000 us all `QUEUE_EXPIRED` |
| `soak.zip`: `soakA` | Segment A, image B, 5 h 0 min 35 s, no console: 15 SDO soak windows of 240 s, velocity in cycles 4, 8 and 12 |
| `soak.zip`: `soakB` | Segment B, image D, 3 h 15 min 41 s, console open: absent node 3 read once (S43), CAN event queue full (S44). Segments A and B together ran 44 enables per node |
| `bisect.zip` | S33 bisect, 60 s state-read soak on node 1 at 20 ms per image, rule 4 reads before every flash; boundary `d1866a11` |
| `campaign.jsonl` | Campaign ledger of the motion and settings routes. Runs 001 to 041 and 108 to 163 have no row; console, PDO plan and SYNC watch runs write none |
| `plans/` | `s2_pdo.py` plans for SYNC setup and restore, COB-IDs and Reset Node |

The application sent no automatic enable, fault clear or motion repeat. No parameter was saved and no drive was power
cycled. Node 1 keeps `1017=1000` until its next power cycle. Both nodes ended released in mode 1, Pre-operational, with TPDO1 at type 255. [Stage report](../../reports/prompt_66.md)

`runs.zip` also holds the flash and reset records and the campaign helper scripts. SHA-256:

- `runs.zip`: `b9142ed2ac4a7767f01d5afa38aae0a388265800b05fc9dc0574c4a034c7b35f`
- `soak.zip`: `ff0fead5b0a57d4a4ad61036fe3e4adb29a8e4732742928791ae5a0f51bf9b23`
- `bisect.zip`: `591db24cdcb84c80049d47aeb303e099e5c9a2617bcedc8154eba8def3e392a3`
