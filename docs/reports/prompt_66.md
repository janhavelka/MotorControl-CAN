# Prompt 66: regular operation on the two-drive S2 bench

State: **Partial.** One unattended campaign on 2026-12-05 covered:

- the short regression;
- each prompt's focused checks on the combined images;
- two soak segments that total 8 h 16 min but ran on two different images and configurations;
- the absence-blocked trials of prompts 63, 70 and 73.

Bench work fixed seven defects and part of an eighth (Item 4). This campaign did not run prompt 74's policy segment (item 5).
[Later unplug trials](prompt_74.md) covered individual transitions. The combined policy soak remains open. See [Remaining](#remaining) for the open items.

## Scope

[Prompt 66](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/v2/66_hardware_regular_operation.md) ran under the owner's return statement of 2026-12-05
([COMMON](../prompts/COMMON.md)): "I'm back, first do all unintended tests (not needing my presence). You have my
ok to do all the blocked absense parts now too. You could combine all of it with the 8h soak". The bench was
unattended.

COMMON rule 4 applies: "Reset or flash the MCU only with both axes released and still". Since `dcd228cd` the
bench enforces it (backlog S35). Steps that can leave a state only a power cycle clears ran last, or are still
pending.

## Source audit

| Repository | HEAD and state (2026-12-05, evening) | Seam, behavior adopted or rejected |
| --- | --- | --- |
| MotorControl-RS | `4d5da48` (morning `396128e`), clean | Hardware campaign conventions. `docs/reports/2026-12-05_owner_session_2.md` (T12) and `scripts/bench_tuning.py::runaway_stop`/`t12_release` (`44f7417`): after a failed stop, keep that operation and use the qualified release instead of a plain release, which the host conflict refuses. Adopted as the direction of backlog S34. Here, `c42dcc24` refuses a sessions close that would drop the history a checked stop needs. Per-run raw traffic, exact revision and per-step identities are retained as in RS |
| FieldCore-node | `a23d833a` (morning `82866a92`), clean | No CAN ownership or integration change since prompt 73. The only change is an LDC161x open-questions line |

## Fixture and images

| Item | Value |
| --- | --- |
| Board | S2 bench (ESP32-S2, MAC dc:b4:d9:b5:a6:ce), ESP-Prog2 serial `94A990398B40` on COM15, 3,000,000-baud host UART |
| Drives | Two Lichuan CL86-C, nodes 1 and 2, 1 Mbit/s Classical CAN. Identity matched on both nodes in runs 002, 006, 083, 085, 126, 128, 152 and 154: `1000=00040192`, `1009=0C`, `100A=20`, `1018:00..03` = 5 / `0x1000` / 1 / 0, `2000=0400`, `2001=0200` |
| External I/O | None wired. Since `f1970e7c`, a console velocity needs each DI declared (`io wiring K unconnected`, K = 0..6). That is a stated fixture fact matching `FIXTURE_WIRING`, not a disabled guard |
| Build | ESP-IDF v5.5.5 from `C:\esp\v5.5.5\esp-idf` (PONG `sdk=v5.5.5-dirty`), gcc `esp-14.2.0_20260121`, 240 MHz, 16 KB instruction cache, task watchdog on without panic |
| Drive state at start | Node 1 `8037` (operation enabled), mode 0, `2100=0001`, `1017=0`. Node 2 `8050`/`0011`, mode 1, `6064=607A=4000`, `1017=1000` (runs 023, 025, 041) |

| Image | Base commit | ELF SHA-256 (prefix) | Runs (UTC) |
| --- | --- | --- | --- |
| A | `76fa63b3` | `85261365` | 001 to 123 (08:43 to 09:14) |
| B | `736ce271` | `ecd00c2d` | 124 to 163, first soak attempt, soak segment A (09:14 to 14:34) |
| C | `6af33075` | `11c3167e` | afternoon f-series, runs 164 to 198 |
| D | `fbb506ac` | `8a6650ea` | runs 199 to 228, soak segment B (to 18:35) |
| E | `dcd228cd` | `638a2628` | runs 229 to 242 (18:36 to 18:40), then the S33 bisect images |
| F | `4dbad890` | `441c30c4` | runs 243 to 324 (19:50 on) |
| G | `d05b3787` | `4cf80da5` | runs 325 to 402 (night) |

## Evidence

The raw runs are archived in [`docs/bench/20261205-p66/`](../bench/20261205-p66/README.md). That directory's
README gives the archive hashes:

- `runs.zip` holds every run directory `NNN-name` plus the f-, g- and h-series, the flash records and the
  campaign helper scripts;
- `soak.zip` holds the first soak attempt and segments A and B;
- `bisect.zip` holds the S33 bisect;
- `campaign.jsonl` and `plans/` are kept unpacked.

Run numbers below refer to the directories in `runs.zip`. Runs 001 to 041 and 108 to 163 have no ledger row.
Trials 1 to 5, 7, 17 to 19, 24, 25, 27, 29 and 33 have none either; most of them were refused, but trials
1 to 5 and 29 completed.

## Item 1: short regression (image A, runs 001 to 077)

| Runs (trial) | Check | Result |
| --- | --- | --- |
| 001, 004 | Start, link | `CAN ready bitrate=1000000`, bus active, TEC 0, REC 0 |
| 002, 006 | Identity, both nodes | Matched (003 refused while 002's record was held) |
| 008 (1), 012 (3) | Readiness actions | Complete |
| 010, 016, 017 | Limit snapshots | `soft=1 guard=0` |
| 023, 025 | Readiness reads | Both nodes `2201=1000`, `2500=2`, `2501=4000`, DI `2400:01..04` = 0, 1, 2, 3, `605D=1` |
| 027 to 029 | Console `driver read` | **Refused**: Q20, a read plan object outside DEC-1 |
| 042 (6) | Node 1 mode 0 to 1 | Done |
| 043, 044 (8) | Node 1 enable | 043 refused for capacity (187 terminals over 128). 044 started from `8437` and ended enabled |
| 045 (9) | Node 1 position 0 to 1000, 30 rpm | `9437`, `6064=1000` |
| 047 (10), 051 (14) | Node 1 quick stop | Completed, outcome 1 |
| 048, 050 | Node 1 enable from `8050`/`0011` and `8031`/`0011` | Done |
| 049 (12) | Node 1 release, word `0006` | Done |
| 052, 053, 057 to 060 | Node 2 enable, position 4000 to 3000, release, enable, quick stop | Done |

- Service gaps were 5418 to 7676 us.
- Free heap was 51228 bytes (largest block 36864) with no console. With the console open it was 10892 (largest
  4352).
- No EMCY, boot-up or SDO abort appeared in these runs.
- While enabling, `6064` read at `8033` was briefly not the final position (4290 in 052, 3290 in 059,
  6606 in 101). The [word-7 finding](#prompt-58-records-from-the-console) explains it.

### Velocity and the `2100` latch (runs 061 to 107)

- **Trial 30 (068)**, node 1, mode 3, 30 rpm:
  - The run reached `C437`/`0004` with `606C=30`. Its own capture read `2201=03E8` (1000).
  - The quick stop `000B` was confirmed. The trial then ended `DEADLINE`: the plan's 5000 ms interval leaves room
    for one release check, and mode 3 needs two in a row (`src/profiles/lichuan_c/Actions.cpp`, release
    completion and check scheduling).
  - This was a plan error. The procedure now gives 4000 ms / 17000 ms (`5e1ad793`, backlog S22).
- **Rate:** `6064` rose 1104 to 6120 in 10.11 s, about 496 counts/s ±0.5 %. That agrees with prompt 59's
  0.99201 x 500.
- **Fence (071 to 080):**
  - Closing the sessions dropped the acknowledged controlwords.
  - From then on, motion was refused ("an earlier motion operation needs a checked stop"), and so was the
    regular stop ("stop needs acknowledged controlword history").
  - Only an MCU restart (080) cleared it. Fixed in `c42dcc24` (backlog S34; see
    [S34 on hardware](#s34-sessions-close-refused-while-it-would-drop-stop-evidence-277-to-282-image-f)).
- **Latch repair (100 to 107):**
  - An enable from `C050`/`0015` cleared the `2100` latch.
  - After the sessions were closed, the regular stop was refused. The best-effort route (107) sent `000B`. The
    drive's normal `581` reply was kept with `ok=0` and outcome `UNCONFIRMED_SENT`, as DEC-2 specifies.
- **Rule 4 violation (115):**
  - The MCU restarted at run 115 (`reset=false` requested, power-on reason). At about 09:14 it was flashed.
  - Node 1's last read (103) showed it enabled, and 107's stop was unconfirmed.
  - Run 130 on image B read node 1 at `8050`/`0011` with `6064=6600`, so the position did not change. What took
    the drive from `8437` to `8050` is not established.
  - Since `dcd228cd`, `s2_flash.py --reset/--flash` refuses unless fresh readiness-actions records show both
    nodes released and still (backlog S35). Every later reset and flash in this campaign went through that check.

## Item 1: focused checks on the combined images

### Prompt 63: COB-IDs and item 6 (runs 041 and 233)

**COB-ID reads (041, image A): measured.** 95 of 95 uploads per node, no aborts
([plan](../bench/20261205-p66/plans/p63-cobid.json)).

| Object | Node 1 | Node 2 |
| --- | --- | --- |
| SYNC `1005`, EMCY `1014`, heartbeat `1017` | `80`, `81`, 0 | `80`, `82`, 1000 |
| SDO `1200:01`/`:02` | `601`/`581` | `602`/`582` |
| `2203` (software node ID) | 0 | 0 |
| TPDO1..4 `1800..1803` | COB-IDs `18N`/`28N`/`38N`/`48N`, type `FF`, `:03=0x64`, `:05=0` | same |
| TPDO maps | `1A00` = `6041`, `6061`, `6064`; `1A01..1A03` empty | same |
| RPDO1..4 `1400..1403` | COB-IDs `20N`/`30N`/`40N`/`50N`, type `FF`, `:05=0x3E8` | same |
| RPDO maps | `1600` = `6040`, `6060`, `6098`, `607A`; `1601..1603` empty | same |

Bits 31 and 30 are clear on every COB-ID. The live values differ from
`docs/reference/vendor/LC_StepDriverCAN_V1.1.eds`:

- TPDO `:03`/`:05` appear swapped (EDS lines 821 and 839);
- `1600:00` is 4 live against 3 in the EDS;
- `1601:00` is 0 live against 2 in the EDS.

These are added to backlog D15. Whether they are the power-on state is not established.

**Item 6, mixed frames (233, image E): measured, observation only.** One run sent five frames once each, 200 ms
apart, with both drives released and Pre-operational:

- a 29-bit frame `0x18040601`, whose low 11 bits are `0x601`, carrying a read-shaped payload
  `40 00 10 00 00 00 00 00` (an SDO upload request for `1000:00`);
- standard frames `0x680`, `0x681`, `0x682` and `0x6DF`, with the same payload.

All five were transmitted (`local-tx`, `transmitted=5`). In each 200 ms window neither node sent an SDO reply,
EMCY or boot-up. Heartbeats continued. The bus stayed active with TEC 0 and REC 0. Both nodes stayed `nmt=127`
with `bootUps=0`. Verdict `observed`: on these specimens and this firmware, the CL86-C ignored a 29-bit frame
whose low bits equal its SDO request ID, and ignored the unused standard IDs. This is one observation, not a
qualification of every firmware.

### Prompt 54: SYNC (runs 078 to 099, f13, g07)

- Image A, setup in 090 ([plans](../bench/20261205-p66/plans/)):
  - node 1 `1017=1000`, volatile;
  - both TPDO1 at type 1;
  - both nodes Operational.
- **10 ms:** `MISSED_DEADLINE` at slot 0 (091, 095). The owner's report was complete about 9.73 ms after the
  origin. The helper consumed it about 2.04 ms later, after the cutoff (`src/canopen/Sync.cpp`, slot cutoff).
  Image `d89fddd4` passed 180,000 slots on 2026-11-19. On image C the run missed after 149 confirmed slots (f13).
  On image D it missed after 11 (g07). The cause is the per-pass regression, backlog S33 (see
  [below](#per-pass-regression-s33)).
- **20 ms short (098):** 250 of 250 `LOCAL_TX`, worst lateness 6.94 ms (4.78 ms on 2026-11-16).
- **Restore (099, f14/f15, g08 to g15):** type 255 in Pre-operational. Node 1 keeps `1017=1000` until its next
  power cycle; its power-on value read 0 (041).
- **Tool findings:**
  - A SYNC watch leaves the console open. Its retained result must be released (`@540100 release 1`), and `J` is
    then refused until an MCU reset (backlog S40).
  - `s2_pdo` left a confirmed `J1` record unreleased as `pdo_terminal_unparsed` (backlog S39).
- **Repeat on image G:** 10 ms still missed; 20 ms ran 30 minutes on the board. See
  [SYNC repeat](#sync-repeat-359-to-372).

### Prompt 55: self-repair primitives (runs 157 to 163, f05, g16, f20 to f22)

| Run, image | Request | Result |
| --- | --- | --- |
| 160, B | Response budget 3000 us | 853 failures in 20 s, all `QUEUE_EXPIRED`, never sent |
| 161, 162, B | 6000 us, 4500 us | 3 sent reply timeouts each; read mean 6.5 to 6.7 ms |
| f05, C | 1000 us, node 1, 90 s | 1886 reply timeouts, 1886 owner markers, 1886 reopenings, 0 failed, 0 aborts, 0 `QUEUE_EXPIRED`; 9 local ends |
| g16, D | 1000 us, node 1, 90 s | 1873 / 1873 / 1873, 0 failed, 0 `QUEUE_EXPIRED`; 14 local ends; read mean 4367 us |
| 167 (trial 334), C | Forced 1 ms trigger timeout on a move | `failure=3 why=uncertain`; the move completed (`6064` 24400 to 24450) and was not replayed |
| 168 to 170 (335 to 337), C | Quick stop, stop after a best-effort stop, stop on a released drive | One `000B`; `reason=session` after the best-effort stop (documented); failure 11 with nothing sent on the released drive |

- The short-budget `QUEUE_EXPIRED` ends (A6) are fixed in `6af33075` (same-pass dispatch). On hardware, f05 and
  g16 show 0 of them.
- The run checker still says `not_exercised` because of 9 to 14 local ends per run: service timeouts before the
  SDK handoff, about 1 s apart. Their cause is not established. Hypothesis: the one-frame SDK queue defers the
  handoff to a turn whose deadline check runs first. Backlog S41.
- The marker resync ran on every reply timeout.
- The idle-dispatch turns that `6af33075` added are skipped since `fbb506ac` (g04/g05: 0 per window, was 5111).

### Prompt 58: records from the console

**Load and bind: measured (287, image F, node 1).** The three reviewed records loaded and were bound from the
console:

- `lichuan_c_enable_mode1` (`6d0dbae2`);
- `lichuan_c_position_relative` (`b8199330`);
- `lichuan_c_velocity_forward` (`2486a28e`).

Nothing was saved (`record save` was not sent).

**Console enable: failed with `OBSERVATION_SCOPE`.** This is a library defect, now fixed.

- The bound enable (`@108 enable 1`) from `8050`/`0011` ended `INVALID_CONFIG` detail 3, outcome
  `OBSERVATION_SCOPE`, `uncertain=true`. Node 1 was then read at `8031`/`0011` (released by the procedure);
  motor-release 288 confirmed it.
- Raw traces of route enables show the cause:
  - Trial 1313 (278): `6064` read 41241 about 47 ms after word 7 (`8033`), against 41170 before. At the next
    check 1.54 s later it read 41160.
  - Trial 1341 (319, 750 ms interval): `6064` read 41241, about 42 ms after word 7, against 41160. It read
    41160 again 839 ms after word 7, and stayed there.
- So word 7 moves the reported position by +71 to +81 counts for less than about 0.84 s. Whether the shaft moves
  is not established.
- The library's enable waits after word 7 for two consecutive cycles with the same `6064`, and then requires
  `6064` to stay at that value. At the console's 10 ms interval, both cycles can fall inside the transient. The
  settled value then differs, and the operation ends `OBSERVATION_SCOPE`.
- The route at 300 ms and 350 ms intervals was refused at admission (1339, 1340). At 750 ms with a 5250 ms
  deadline it succeeded (1341). The quick stop (1342, `000B`) and the read (1343, `8050`/`0011`, `6064=41160`)
  followed.
- **Fix:** `427716ab`, rerun on image G; see [prompt 58 steps B to D](#prompt-58-steps-b-to-d-329-to-345).

**Prompt 58 steps B to D on the fixed image:** measured; see
[prompt 58 steps B to D](#prompt-58-steps-b-to-d-329-to-345).

### Prompt 70: console startup and Reset Node

**Image A (030 to 040): the startup never left the pending state.**

- `startup show` answered `busy`, `pending`, `heard=false` for 138 s, and again for 40 s after an MCU reset.
- Nothing was sent. Node 2's heartbeat arrived about once a second.
- The cause is not established (backlog S31).

**Image B (135 to 151): measured.**

- `useaddr 1` first, then `config_mismatch` with four fields per axis.
- `config set accel_ms` was refused (`invalid_axis_setting`): the editor accepts only `accel`/`decel`, while
  `config show` prints `accel_ms` (S36).
- After the edits the check passed (ready, `motion_allowed`).
- Saves made about 20 s or more after startup were refused; saves made 4 s after a fresh startup succeeded
  (142: slot 0, generation 1). This matches the release-witness age cap (S31).
- The configuration survived an MCU reset (144). `log show` then listed only the new boot, because it reads RAM
  and the NVS copy has no reader (S30).
- Software reset reason `software`, raw 3 (145, 147).
- The task-watchdog reset test is unavailable because the image does not set `CONFIG_ESP_TASK_WDT_PANIC` (148,
  S32).
- Once the console's startup is engaged, the bench `start` is refused (149).

**NMT Reset Node of node 2 (289 to 324, image F): measured.**

| Step | Result |
| --- | --- |
| Before (289, 293) | Node 2 released and still, `8050`/`0011`. The K2 communication group read |
| First attempt (294) | Refused before TX: the runner sent `N2,r` while the `n` network dump was still printing (`networkDump`). Attempt 2 waits for `END network` ([plan](../bench/20261205-p66/plans/p70-reset-node2-b.json)). 295 and 297 were refused `watch_running` until the 60 s PDO watch ended |
| Reset (299) | `N2,r` (COB-ID `0x000`, `81 02`) sent once, TX confirmed. The boot-up frame `0x702 00` arrived within about 3 ms of admission, and the first heartbeat (`7F`, Pre-operational) 1.0 s later. Node 2's network epoch went 1 to 3 |
| Routes after the boot-up (300 to 311) | Refused: `COMM reason=unresolved` (306) until the explicit marker `z` (308), and route `reason=session` (300, 305, 310). Cause below |
| Raw read (312) | Node 2 `C050`/`0015`, mode 1. `6064`, `6081`, `6083`, `6084`, `607A`, `60FF` and `2201` unchanged |
| K2 after (314) | The communication group was identical to 293 |
| Recovery (322 to 324) | `L`: node 2 `unresolved=0`, `bootUps=1`. `x` closed both sessions (nothing sent). The node 2 readiness route (trial 1344) was admitted: `C050`/`0015`, mode 1, `6064=29930` |

- On these specimens a Reset Node keeps the RAM motion values and communication settings, and the drive comes
  back Pre-operational and released. This is consistent with 2026-11-13, where an NMT reset did not clear
  `FF05`.
- The `reason=session` refusals come from the bench, not the library.
  - The boot-up marks the SDO route unresolved, as the library intends.
  - A bench route on an unresolved node opened an `AxisSession` without a reservation, refused `session`, and
    left that session open.
  - The `x` at 304 came before the marker, so the next refused route reopened the session.
  - After `z`, the route stayed refused until a further `x`.
  - Reproduced on host through the real bench route, owner, SDO client, session and console. Fixed in `d05b3787`
    (backlog S42): routes refuse `unresolved` before opening anything and never leave a session without a
    reservation; confirmed on the bench in runs 346 to 354.
- The 70 remainder is unchanged: the task-watchdog reason (S32), a natural drive power cycle, and the image A
  stall (S31).

### Prompt 73: HM5, two velocity armings (runs 234 to 276, images E and F)

1. Both nodes went to mode 3 (234 to 237).
2. **Heap:** two velocity armings fit again after `f1970e7c` (image E, 242). Free heap after the console opened:
   27312. After arming 1: 15340. After arming 2: 3368, with a largest block of 1280.
3. **Admission:** the console velocity was refused with "DI1 input admission refused" (242, and 249 on image F)
   until every DI was declared `io wiring K unconnected` on each host (`f1970e7c`'s fixture-wiring check).
4. **HM5 (261, image F):** trials 1204 and 1205 armed both nodes. Then `velocity 30 rpm motor 12000 configured
   fast` ran on host 0 (node 1) and host 1 (node 2) concurrently.
   - Both ended `OBSERVED`, `uncertain=false`, `execution_code=1`.
   - Node 1 moved 35641 to 41170 (5529 counts), node 2 24399 to 29930 (5531 counts).
   - Both were left at `C050`/`0015`, released and still.
   - The console `result 161` afterwards answered `unknown_operation`, because the terminal had already been
     retired.
5. **Restore (269 to 276):** mode 1 on both. The settings read back unchanged. No save.

Prompt 73's HM5 is done.

### S34: sessions close refused while it would drop stop evidence (277 to 282, image F)

| Run | Request | Result |
| --- | --- | --- |
| 278 (trial 1313) | Node 1 route enable | Enabled (`8437`) |
| 279 | `x` | `SESSIONS refused reason=stop`, nothing sent or changed |
| 280 (1314) | Quick stop | `000B` once, outcome 1, `documented=1` |
| 281 | `x` | `SESSIONS closed`; fences, trials and caps kept |
| 282 (1315) | Read | `8050`/`0011`, `6064=41160` |

The trial 30 fence can no longer form: closing the sessions is refused while a checked stop still needs the
history. S34 is confirmed on hardware.

### Prompt 61 S0, prompt 60 exit step, prompt 57 release trials

- **Prompt 61 S0:** `2203` read 0 on both nodes (041). Passive watches ran in 299 and the soaks.
  - The bench has no read-only route for `2300`; it is read only inside the save route.
  - The `2300` read stays open: it needs a reviewed read-only route.
- **Prompt 60 exit step** (one move and one velocity run in user units, compared with the drive): not run.
  - HM5 and the soaks used `rpm motor` with configured ramps, which is not a user-unit move.
- **Prompt 57 release and re-enable:**
  - Regular enable from `8050`/`0011`, `8031`/`0011` and `C050`/`0015`, and motor-release, ran 44 times per node
    across the two soak segments.
  - The `1017` save proof stays with the owner.

## Item 2: sustained mixed soak

| Segment | Image | UTC | Duration | Console | SDO soak | Velocity | Absent node |
| --- | --- | --- | --- | --- | --- | --- | --- |
| First attempt | B | 09:21:42 to 09:29:51 | 8 min | refused for memory | 1000 us budget, all `QUEUE_EXPIRED` | no | not declared |
| A | B | 09:33:18 to 14:33:53 | 5 h 0 min 35 s | no | 15 x 240 s | cycles 4, 8, 12 | not declared |
| B | D | 15:19:48 to 18:35:29 | 3 h 15 min 41 s | open | no | cycles 4, 8 | declared, read in cycle 1 |

**Together, A and B ran 8 h 16 min. They are not one 8 h soak on one image:**

- they ran on different images;
- B had the console open and no SDO soak;
- A had no console.

SYNC was off in both (`--no-sync`). Records were not loaded during either segment. An SDO soak and the console
could not run together on these images (heap, S29). So item 2 as written (console, records, PDO and SDO traffic
and an absent node at once, for 8 h on one image) remains **not met**. Re-running it needs the heap fix plus a
records-capable console cycle in `mixed.py`.

### Segment A (image B, no console)

- 15 cycles of 20 min, 499 steps, 0 host timeouts. 195 route trials (t57 to t252), each ID used once:

  | Route | Node 1 | Node 2 |
  | --- | --- | --- |
  | readiness-actions | 37/37 | 34/35 (t155 exit 2, corrupted PONG) |
  | enable | 12/12 | 12/12 |
  | position ±1000 at 30 rpm | 12/12 | 12/12 |
  | quick stop | 12/13 | 12/14 |
  | motor-release | 13/13 | 14/14 |
  | velocity 30 rpm for 12 s | 3/3 | 2/2 |

  The failed stops (t156, t247, t249) found their drive already released (failure 11). A release followed each
  one and exited 0 (S37).
- **SDO soak** (8 runs at a 4500 us budget, 7 at 100000 us):
  - 82330 operations;
  - 359 sent reply timeouts and 1 local end, all in the 4500 us runs (0.85 to 0.93 %);
  - 0 aborts, refusals, bus-off ends, reboots or invalidations;
  - latency 6383 to 10785 us.
- **Link:** 8 markers and 8 reopened routes, 0 failed. 0 TX lifetime expiries, 0 recoveries, 0 bus errors.
  0 boot-ups and 0 MCU restarts.
- **Uncertainty:** no route record had `uncertain=1`. The ledger holds 119 sends and 119 results; no trial was
  sent twice.
- **Resources:** heap flat at 39772 (largest block 26624). CanTask stack minimum 10076. `ownerGap` up to 7502 us.
  About 499 passes/s idle and 282 to 301/s active.
- **End:** both nodes `8050`/`0011`, mode 1, still; node 1 `6064=607A=24400`, node 2 13200.
- **Anomalies:**
  - Cycle 8: a corrupted PONG excluded node 2, and the lead re-included it after a manual mode 1. Fixed in
    `76c8aa1b`: a PONG with lost bytes is refused as malformed.
  - The cycle 12 soak lost two UART lines.
  - `traceOverwritten` rose about 2/s, from unread heartbeats.
  - `conRej` rose by 65 to 69 per stats read.

### Segment B (image D, console open)

- 10 cycles of 20 min, 332 steps, 0 host timeouts. 134 route trials (t400 to t533), each ID used once, all
  released by `T!r`:

  | Route | Node 1 | Node 2 |
  | --- | --- | --- |
  | readiness-actions | 25/25 | 25/25 |
  | enable | 8/8 | 8/8 |
  | position | 8/8 | 8/8 |
  | quick stop | 8/9 | 8/9 (end stops on released drives) |
  | motor-release | 9/9 | 9/9 |
  | velocity | 2/2 | 2/2 |

- **SDO:** 4606 route results, all outcome 0. `repair status` was OK for both slots in every cycle, with
  `success` equal to LINK `answered`.
- **Absent node 3:** declared with `@750000 nodes add 3 controlled`.
  - The cycle 1 read ended as documented: `INVALID_CONFIG` detail 5 (`DEADLINE`), uncertain, value records
    `current:false`.
  - Cycles 2 to 10 were refused "release retained read before selection" and did not reach the bus. `mixed.py`
    never releases the retained read, and it counted the refusal as the expected result (S43).
- **Link:** 1 marker (after the node 3 deadline). 0 TX lifetime expiries, 0 bus errors, 0 boot-ups, 0 MCU
  restarts.
- **Uncertainty:** none on any route. 80 sends and 80 results; nothing replayed.
- **Resources:** heap flat at 15756 (largest block 7680). Stack minimum 8108. `ownerGap` 8951 us. 332 passes/s
  idle, 99.1 % of passes over 2 ms.
- **End:** both `8050`/`0011`, mode 1, still; node 1 `6064` 35641, node 2 24399.
- **Anomalies:**
  - The CAN event queue (capacity 8) was full from cycle 1, and its overflow count rose by 3 per active window
    (S44).
  - All four velocity records ended `tail=32 tailLost=1`.
  - `6064` fell 7 to 10 counts at 5 of 16 enables. This matches the word-7 transient settling below the
    starting value.
  - One PONG lost 32 bytes; its release was still confirmed.

Opening the console cost 24016 bytes of heap and a third of the pass rate. The same image without the console
read like segment A (g05, g17).

## Item 3: pending trials from prompts 59, 61 and 62

- Prompt 59: the `2201=25600` bisection ran last; see [Prompt 59 (last)](#prompt-59-last).
- Prompt 61: everything beyond S0 belongs to the owner: saves, power cycles, DIP switches and RPDO maps.
- Prompt 62: the stop line is not wired, so it does not apply.

## Item 4: anomalies, causes and dispositions

| # | Anomaly | Cause | Disposition |
| --- | --- | --- | --- |
| A1 | Trial 30 ended `DEADLINE` after a confirmed `000B` | Established: the plan's 5000 ms interval leaves one check where mode 3 needs two | Plan fixed (`5e1ad793`), S22 |
| A2 | Closing sessions stranded a fenced motion operation until an MCU restart | Established | Fixed `c42dcc24`, native test, hardware-confirmed (277 to 282), S34 done |
| A3 | `UNCONFIRMED_SENT` with a normal `581` reply | By design (DEC-2) | None |
| A4 | MCU restarted and flashed while node 1's last read showed it enabled | Procedure | `dcd228cd`: reset and flash need fresh released-and-still evidence from both nodes, S35. The power-on restarts at 080 and 115 without a reset request remain unexplained (port-open hypothesis) |
| A5 | Short-budget SDO reads ended `QUEUE_EXPIRED` unsent | Established | Fixed `6af33075`, hardware f05/g16. Residual local ends: S41 |
| A6 | Console and soak cannot share the heap; two velocity armings no longer fit | Established (static DRAM +10016 B since `868a5c47`, RouteWork 9408 B) | `f1970e7c` and `4dbad890` (RouteWork freed when unused): two armings fit (242, 261). Console plus soak still do not fit: S29 |
| A7 | Per-pass work regression; 10 ms SYNC misses | Partly established (below) | `868f6384`, S33 open |
| A8 | Startup stall on image A; passive window shorter than the 1000 ms heartbeat; saves refused by witness age | Partly established | S31 |
| A9 | `log show` count 1 after a reset | By design; documentation gap | S30 |
| A10 | Task-watchdog reset test unavailable | Established | S32 |
| A11 | `config set accel_ms` refused | Established | S36 |
| A12 | End-sequence stops on released drives counted as failures | Runner | S37 |
| A13 | Corrupted PONG ended a readiness trial and excluded a node | UART byte loss | `76c8aa1b` (PONG with lost bytes is malformed); byte loss itself: S45 |
| A14 | Console enable ends `OBSERVATION_SCOPE` | Established (word-7 transient, 10 ms interval) | Fixed `427716ab` (1 s word 7 settle), native test; hardware-confirmed (330, 343) |
| A15 | Routes refused `reason=session` after a drive boot-up | Established (bench route leaves a session without a reservation) | Fixed `d05b3787`, native test; hardware-confirmed (346 to 354), S42 closed |
| A16 | `s2_pdo` left a `J1` record unreleased; a SYNC watch leaves the console open | Tool | S39, S40 |
| A17 | Absent-node read blocked after cycle 1 | `mixed.py` never releases the retained read | S43 |
| A18 | CAN event queue full with the console open | Not established | S44 |
| A19 | NMT refused while the network dump prints; the plan runner did not wait | Runner plan | Plan attempt 2 waits for `END network`; S46 makes the runner check it |
| A20 | Live PDO parameters differ from the EDS | Observed | D15 |
| A21 | CI gcc ASan build at 505 to 600 s against a 600 s step bound | Build growth | CI step timeout on `868f6384`; S47 |
| A22 | The 30-minute 20 ms SYNC watch stopped at about 740 s | One corrupted compact line (UART byte loss); the board's schedule completed | S45 |
| A23 | 4250 rpm run ended `DEADLINE` after its drive had stopped and released | Established: the first stop check came 6 ms after `000B`, mid-deceleration, and the record fits only two | S19 |
| A24 | A needs-stop fence on a released, still drive needs an MCU reset on the bench | The bench route does not reach `acknowledgeStandstill` | S19 |

### Per-pass regression (S33)

Each bisect step ran a 60 s state-read soak on node 1 at 20 ms, with rule 4 reads before every flash
(`bisect.zip`).

| Image | SDO step mean (us) | Pass work mean (us) | Passes per 62 s |
| --- | --- | --- | --- |
| `f84c8dbd` | 4241 | 1530 | 33575 |
| `5fdf7b82` | 4344 | 1803 | 26572 |
| `0a95ed28` | 4326 | 1763 | 26582 |
| `3ada5d1e` | 4317 | 1784 | 26539 |
| `d1866a11` | 6305 | 2535 | 20852 |
| `736ce271` | 6442 | 2691 | 19920 |
| `dcd228cd` | 4439 | 3437 | about 14300 |
| `dcd228cd` + stack mark per 100 ms (`868f6384`) | 3838 | 2634 | about 17700 |

- The step change (about 4.3 ms to 6.3 ms) is at `d1866a11`, "Run console and headless axis jobs through
  bounded CAN task ingress". A soak step then spanned two owner passes; `6af33075` brought it back to one.
- `d1866a11` also added end-of-pass work. That work included `uxTaskGetStackHighWaterMark`, which scans unused
  stack byte by byte. Sampling it once per 100 ms (`868f6384`) cut the pass work mean from 3437 to 2634 us.
- **Remaining:** the rest of the growth against `3ada5d1e` (1784 us). The cause is not established; code size and
  the instruction cache are a hypothesis. The 10 ms SYNC repeat on image G (with `868f6384`) still missed after
  11 slots (361).

## Item 5: policy segment

Not run in this campaign. No presence, retry, reconciliation,
restart-schedule or fault-clear coverage is claimed.

## Primitive coverage on 2026-12-05

| Area | Status |
| --- | --- |
| Identity, readiness, mode, enable, position, quick stop, release (both nodes) | Measured: image A once each; segments A and B (44 enables per node) |
| Velocity mode 3 at 30 rpm | Measured: 4 runs per node in the soaks, plus HM5 on both nodes concurrently |
| Best-effort stop | `UNCONFIRMED_SENT` as designed (107) |
| SDO reply timeout and marker resync | Measured: f05, g16, segment A |
| TX lifetime expiry, controller restart | Not exercised (0 expiries) |
| Absent node | One read (segment B cycle 1); the rest blocked (S43) |
| SYNC | 20 ms passed, 30 minutes on the board (365); 10 ms fails (S33) |
| Records from the console | Measured on `d05b3787`: load, bind, enable, relative move, velocity refusal before TX, release, show, drop (330 to 345) |
| Mixed 29-bit and unused standard IDs | Observed ignored (233) |
| NMT Reset Node | Measured (299, 347) |
| Console startup, save/load, software reset reason | Measured on image B |
| Policy (prompt 74) | Not run |

## Night on image G (runs 325 to 402)

Two fixes went into one image: `427716ab` (A14, word 7 settle) and `d05b3787` (A15, S42). Image G was flashed from
`d05b3787` (ELF `4cf80da5d859e0e700d21c668f86fbd957809fb1d01cc0edb38eae667a2e605a`) after released-and-still reads of
both nodes (325 to 328). Every later MCU reset was guarded the same way: 334 to 337, 355 to 358, 368 to 371, 382 to
385 and 395 to 398.

### Prompt 58 steps B to D (329 to 345)

Measured on node 1; details are in the [prompt 58 report](prompt_58.md#remaining).

- The console enable under the bound record ended `OK`, outcome `OBSERVED`, `uncertain=false`, about 1.4 s after
  admission, from `8050`/`0011` (330 and 343). The drive then read `8437`/`0001` with `6064` unchanged at 41160.
- A relative move of 1000 counts under the bound relative record ended `OBSERVED` with endpoint 42160 (344); the
  released read gave `6064` 42160 (345).
- A velocity request was refused before any TX (`arming_reads_replaced_arm_again`). The velocity record's `BASIS`
  refusal cannot be reached on this image and stays host-tested.
- Release, `record show` and `record drop` behaved as documented (333, 345). Nothing was saved.
- Bench prerequisites, not defects:
  - The console move needs a limits snapshot (`Ti`) of the node taken in the same boot before the arming; without
    it the move is refused with nothing sent (332). After the arming's placement the heap no longer fits `Ti`, so it
    goes before `o`.
  - The enable record's starts exclude `8031`, the regular release's end state. A `controlword 0x0000` route
    returned node 1 to `8050`/`0011` (340).

### S42 on hardware (346 to 354)

After `x` and node 2's NMT Reset Node (boot-up `702 00`, epoch 1 to 3), a node 2 route was refused `unresolved` with
nothing sent. After one `z` (`reopened=1`) the next route was admitted without a further `x`: `C050`/`0015`, `6064`
29930. S42 is closed.

### SYNC repeat (359 to 372)

Setup as in 090 but without the heartbeat step ([plan](../bench/20261205-p66/plans/p54-sync-setup-b.json)): node 1's
`1017` still read 1000 from the morning, and the first plan's precondition refused it (359).

| Run | Period, length | Result |
| --- | --- | --- |
| 361 | 10 ms, 1000 slots | `MISSED_DEADLINE` after 11 slots, handoff delay 3381 to 6147 us. The 30-minute 10 ms run was not started; S33 stays open |
| 363 | 20 ms, 500 slots | 500 of 500 `LOCAL_TX`, worst handoff delay 6181 us |
| 365 | 20 ms, 30 minutes | Board: 90000 of 90000 `LOCAL_TX`, all confirmed and handed off, delay 5021 to 6723 us, no controller drops or errors (`365-sync30-terminal`: `result 3`, `sync timing`). Host: the watch stopped at about 740 s on one corrupted compact line (UART byte loss, S45), so the wire capture covers about 37000 slots per TPDO, gaps 15.3 to 24.3 ms |

The retained result was released and SYNC disarmed (367). A guarded MCU reset (368 to 371, S40) let the restore plan
run: both TPDO1 at type 255, both nodes Pre-operational (372).

### Prompt 59 (last)

Node 1, `2201=25600`, mode 3, 2000 ms ramps, quick stop. This is the bisection the 2026-11-13 grid left open there
(no reported FF05 through 4000 rpm, FF05 at 4500; [report](2026-11-13_velocity_limits_and_fault_recovery.md)). Drive reports only;
nobody watched the shaft.

| Run (trial) | Step | Result |
| --- | --- | --- |
| 373 (1366) | `2201` 1000 to 25600, volatile | Acknowledged, read back 25600; `2200` unchanged |
| 374 (1367) | Mode 3 | `6061=3`, released |
| 375 (1368) | 4250 rpm | Refused before TX: no limits snapshot in this boot after the MCU reset; 376 took it |
| 377 (1370) | 4250 rpm, 12000 / 4000 / 17000 ms | Cruise sample `C437`/`0004`, `606C` 4215 (0.992 of the command), no EMCY. The quick stop's first check, 6 ms after `000B`, read `C050`/`0014` with `606C` 3616; the next, 4.05 s later, `C050`/`0015` with `606C` 0. A third check did not fit, so the run ended `DEADLINE`, `uncertain=1` (S19). 379 read `C050`/`0015`, `606C` 0, no error |
| 380, 381 (1374) | 4375 rpm | 380: a 21500 ms deadline was over the record's 128 terminals, nothing sent. 381: refused before TX, `earlier uncertain work fences this axis`. The bench route cannot retire that fence on a released, still drive, so a guarded MCU reset followed (382 to 385) |
| 387 (1378) | 4375 rpm, 12000 / 5000 / 22500 ms | EMCY `81#05FF81` (FF05) 2.58 s after word 15's acknowledgement, about 0.6 s after the ramp should have reached the speed, as on 2026-11-13. No stop left (`needs=1`); the runner alerted. 388 read `C018`/`001D`, `606C` 0 |
| 390 (1381) | Alarm clear, controlword | `0080`, `0000`, observed; before it `1001=81`, `603F=FF05`. 391 and 392 read `8050`/`0011`, mode 3, `606C` 0, no error |
| 393 (1384) | `2201` back to 1000 | Read back 1000 |
| 394, 399 (1385, 1388) | Mode 1 | 394 refused before TX (the FF05 run's needs-stop fence); after a guarded reset (395 to 398), 399 confirmed `6061=1` |
| 400 (1389) | Released enable, the S21 check | Clean: word 7 `8033` with `606C` 0, word 15 `8437`, enable-fault signal 0 |
| 401 (1390), 402 | Quick stop, final read | `000B` documented; `8050`/`0011`, mode 1, `6064` 21018818 |

- **Observed range.** Node 1 reported 4215 rpm at a request of 4250 rpm and `2201=25600`
  (nominal 1.81 MHz). The stop timed out. The 4375 rpm request (1.87 MHz) gave FF05 once.
  Similar observations at subdivisions 4000 and 10000 suggest a speed dependence. These
  points cannot identify a physical limit or distinguish the fault mechanisms.
- Run 390 cleared FF05. After `2201` returned to 1000 and mode 1 was confirmed, run 400
  reported zero speed at word 7 and no enable-fault signal. The earlier 1.87 MHz request
  was below the project's 2.5 MHz admission margin.
- 6064 read 21019061 in the fault and 21018818 after the clear.

### Final state

These readings are from the end of the 5 December campaign.

- Node 1: `8050`/`0011`, mode 1, `2201=1000`, `6064` 21018818, `1017=1000` until its next power cycle.
- Node 2: `C050`/`0015`, mode 1, `6064` 29930.
- Both nodes Pre-operational with TPDO1 at type 255. Nothing was saved and no drive was power cycled.
- Image G was running. Its last reset was the guarded one at 395 to 398.

## Remaining

- The combined eight-hour mixed soak on one image with the console open
  was not demonstrated here. Two shorter segments on different images
  cannot establish it. The policy exercise on a disconnected node has
  [separate follow-up](prompt_74.md#s2-fixture).
- [8 December run 033](../bench/20261208-attended/README.md) subsequently
  completed 30 minutes at 10 ms after the capture setup changed. See
  [prompt 51](prompt_51.md) for what the counters establish. The 5 December
  misses and console corruption remain observations on those images.
- The [attended speed sweep](../bench/20261210-attended/README.md)
  included further FF05 results at 4375 rpm. [Prompt 61](prompt_61.md)
  records the later `2300` read. [Prompt 70](prompt_70.md) records restart
  tests. These do not demonstrate task-watchdog reset handling.
- Follow the [backlog](../backlog.md) for individual S items and
  [P2](P2.md) for the open user-unit trial. The shorter stop cadence
  achieved two checks in [trial 224](../bench/20261207-attended/README.md).
  Later unsuccessful stops retain their own outcomes.

## Verification, branch and commits

All work is on `main`, as the current Git instruction requires. Commits made during the campaign, each pushed:

| Commit | Change |
| --- | --- |
| `5e1ad793` | Velocity bench trials get two stop checks in the hardware procedure (A1) |
| `6af33075` | Probe work admitted after the owner turn is handed off in the same pass (A5) |
| `76c8aa1b` | A PONG with lost bytes is malformed, not a running soak (A13) |
| `fbb506ac` | The same-pass dispatch turn is skipped when nothing new was admitted |
| `b5196aa1` | S2 bench mixed-frame run for prompt 63 item 6 |
| `f1970e7c`, `4dbad890` | Two velocity armings fit the S2 heap again; RouteWork is freed when unused (A6) |
| `c42dcc24` | The sessions close is refused while it would drop stop evidence (A2, S34) |
| `dcd228cd` | MCU reset and flash need released-and-still evidence of both nodes (A4, S35) |
| `868f6384` | The CAN task stack high-water mark is sampled once per 100 ms (A7, part of S33) |
| `427716ab` | A released enable waits out word 7's position settle before word 15 (A14) |
| `d05b3787` | Bench routes refuse an unresolved node before opening a session (A15, S42) |

- CI passed on the pushed heads `5e1ad793`, `6af33075`, `76c8aa1b`, `fbb506ac`, `dcd228cd`, `4dbad890` and
  `d05b3787` (the last one also covers `427716ab`). On `868f6384` it failed only on the ASan build step bound
  (S47); `4dbad890` passed.
- This report, the reports it updates and the evidence archive are checked with `scripts/check_promptset.py`,
  `scripts/check_promptset_test.py`, `test/package_test.py`, `git diff --check` and `--check-git-ref INDEX` for
  `docs/bench`.
