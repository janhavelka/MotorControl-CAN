# Prompt 63 report: other CAN protocols on the same bus as CANopen

**Complete for the owner and the requested fixture observation, 2026-12-16.**
The owner supports shared and exclusive raw domains. The
[third mixed-frame run](#third-observation-with-statusword-reads) includes
statusword samples on both sides of the test on two CL86-C drives of one firmware.
[Owner domain contract](../can_owner.md#raw-protocol-domains)

## Starting point

- Starting revision: `fcca8db1` on `main` (equal to `origin/main`).
- Prompt: [63_mixed_protocols.md](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/archive/v2/63_mixed_protocols.md), read in full.
- Consumed artifacts: prompt 46 (Complete software scope; non-CANopen consumer fixtures), prompt 55 (Complete;
  owner restart entry point, reuse policy and presence). Both artifacts exist and their checks passed. Prompt 51
  (Partial) supplies the SYNC producer whose arming item 5 must observe; its schedule exists.
- Shared seam: [canopen_shared](../prompts/optional/canopen_shared/README.md) S9 (identifier plan, route, raw transmit) is
  this prompt; the MKS SERVO CAN set waits on its exclusive-domain part.

## Source audit (stage (a), 2026-12-02)

| Sibling | HEAD and state | Behavior adopted or rejected (path, symbol) |
| --- | --- | --- |
| MotorControl-RS | `03f9e72a` (2026-12-02), clean | RS has no multi-protocol owner on one interface; its ESS runner is single-protocol RS485. Adopted: a foreign frame is a classification distinct from a malformed frame and a device exception, never folded into either (`docs/ess_reads.md:36`; `docs/discovery_contract.md:153`, "termination on any late byte or foreign frame"). Rejected: nothing to copy for identifier plans or raw TX admission |
| FieldCore-node | `b5ab02a9` (2026-12-01), clean, unchanged since prompt 77 | Adopted: the generic RS485 owner holds no protocol grammar, dispatches only by profile-local `DeviceId` through the immutable `Rs485DeviceBinding[]`, and each permanent module owns its protocol, retries and invalidation (`docs/guidelines/rs485_devices.md:153-160, 661-664`); here the plan route hands matched frames to an application callback and the owner never parses or retries them. Rejected: RS485 separates protocols by time slot (`Rs485BusState`, `include/TunnelMonitor/contracts/Rs485Devices.h:33-39`; inter-request gap `kRs485InterRequestGapMs`); CAN separates them by identifier and frame format, so no slot scheduling is carried over |

## Evidence (identifier ranges)

| Fact | Source | Status |
| --- | --- | --- |
| Predefined set: NMT `0x000`, GFC `0x001`, SYNC `0x080`, EMCY `0x080`+node, TIME `0x100`, TPDO1-4 `0x180/0x280/0x380/0x480`+node, RPDO1-4 `0x200/0x300/0x400/0x500`+node, SDO server `0x580`+node, SDO client `0x600`+node, heartbeat `0x700`+node, LSS `0x7E4`/`0x7E5` | `experiments/canopen_service_fit/vendor/CANopenNode/301/CO_driver.h:396-414` | Protocol mechanics (CiA 301 defaults as CANopenNode encodes them), not a drive fact |
| CiA 301 restricted IDs (not for SYNC, TIME, EMCY, PDO, SDO): `0x000-0x07F`, `0x101-0x180`, `0x581-0x5FF`, `0x601-0x67F`, `0x6E0-0x6FF`, `>= 0x701` | same file `:418-427`, `CO_IS_RESTRICTED_CAN_ID` | `0x680-0x6DF` lies outside both the default and restricted ranges |
| Lichuan COB-IDs are RW: `1005` default `0x80`, `1014` `$NODEID+0x80`, `1200:01` `$NODEID+0x600`, `1200:02` `$NODEID+0x580`, `1400:01` `$NODEID+0x200`, `1800:01` `$NODEID+0x180` | `docs/reference/vendor/LC_StepDriverCAN_V1.1.eds:225-232, 252-259, 329-345, 362-369, 803-810` | Documented access; the plan must check configured values, not these defaults |
| How the CL86-C treats 29-bit frames (ignores, accepts by low bits, or errors) | Prompt 66 run 233 (2026-12-05), raw traffic in the campaign archive | Ignored on these specimens, one observation: no SDO reply, EMCY or boot-up to the 29-bit `0x18040601` (below) |

## Owner-absence limit

COMMON rule 2 forbids mixed-protocol frames during the absence ("No mixed-protocol frames (prompt 63 item 5)"; the
bench check is item 6 in the current prompt numbering). Item 6 (a 29-bit frame with `0x601`-like low bits and
11-bit frames in `0x680`-`0x6DF`, drives released) is therefore deferred to the owner's return; the COB-ID reads it
needs first are allowed but useful only with the trial. Items 1-5 are host work.

## Stage (a) assessment

Hardest class (ownership, admission order, shared fault domain), so a Fable 5.2 high agent gave a read-only
assessment (`C:\agent_loop\MotorControl-CAN\agents_63.md`). The lead checked the cited lines it relies on most:
the unmatched branch (`adapters/owner/CanBusOwner.cpp:1076-1083`), `observeSync` consuming any 11-bit `0x080` data
frame (`:1427-1436`), `TxReport` carrying no time (`adapters/owner/CanBusTypes.h:488-494`), TWAI `retire` refusing
only an ACTIVE slot (`adapters/twai/TwaiAdapter.cpp:113-122`) and the four TX kinds SDO, NMT, SYNC, RPDO
(`CanBusTypes.h:254-261`). Its findings, agreed:

- The configured identifiers exist only in the owner and the CanopenNode adapters, so the plan and its validator
  live in `adapters/owner`, not the installed core. Today only `src/canopen/Sync.cpp:13-18` applies the CiA 301
  restricted ranges; `syncRoutesCompatible` (`CanBusOwner.cpp:1277-1289`) is the existing scan of SDO pairs,
  heartbeat/EMCY and PDO COB-IDs to reuse.
- RX: one branch where a frame is not accepted by CANopen (`:1081-1083`) hands plan-matched frames to the domain
  callback under the bounded-copy contract of `observe`; CANopen dispatch runs first, so it is not delayed. An
  exclusive domain must bypass `observeSync`, which would treat an MKS `0x080` frame as SYNC and latch a conflict.
- Raw TX follows the one-shot RPDO path (`CanBusTypes.h:224-250`, `CanBusOwner.cpp:1501-1557`): hand-off after
  the RPDO turn and before the SDO scan, with the existing hold, `settle` and `retire`. The completion time is a
  bound (submission to report processing) because `TxReport` has no time. Held and retired proves unsent; an ACTIVE
  slot means a later transmission is not excluded.
- Restart and bus-off reach the domain from the same three owner points CANopen already uses: `reportController`,
  `recover` and `closeRecovery`.
- Exclusive activation is one atomic scan of reservations, health bindings, slot `channel`/`node`/`pdo`, the SYNC,
  NMT and RPDO occupancy flags, `syncArmed_`, every `ExternalTx` and the queue. Routes are configured on `SdoClient`
  outside the owner, so the reverse order (CANopen configuration after activation) needs a lock there plus explicit
  refusals at `admitNmt` and `armSync`. No periodic CANopen TX other than SYNC exists today.

Stale prompt citations, recorded and not acted on: `CanBusOwner.cpp:625-666` (the observe path is now at
`:1058-1110`) and "the owner admits only SDO and NMT kinds" (four kinds exist). COMMON rule 2 still says "item 5" for
the bench check that is item 6 now.

## Lead decisions (stage (a))

1. `adapters/owner/IdentifierPlan.h`: a fixed array of at most 8 ranges (11-bit or 29-bit, inclusive bounds, a
   broadcast flag) plus a format-blind flag for the whole foreign domain. Validation refuses overlap between ranges,
   any 11-bit range touching the restricted set or a claimed CANopen identifier, and a format-blind domain on a
   shared interface (the 11-bit image of its 29-bit space cannot be excluded). 29-bit ranges never collide with
   11-bit CANopen identifiers.
2. Claimed CANopen identifiers: fixed NMT `0x000`, SYNC `0x080`, TIME `0x100`, LSS `0x7E4/0x7E5`, plus each
   configured node's routes and COB-IDs as the owner and adapters hold them. A configured node for which the caller
   has not declared its read COB-IDs (`1005`, `1014`, `1200:01/02`, `1400`-`1403:01`, `1800`-`1803:01`) reserves its
   whole predefined set, so a drive's unconfigured default RPDO cannot consume a foreign frame; default-range
   separation alone never admits a plan.
3. One foreign domain per interface, delivered by an application callback after CANopen dispatch of the same frame
   (the prompt asks for a callback; no owner FIFO).
4. Raw TX ranks below every CANopen stop and above ordinary SDO on a shared interface. In an exclusive domain the
   caller marks a raw frame as a stop; a raw stop goes ahead of queued raw frames and retires superseded ones first,
   reporting each as retired-unsent or possibly transmitted. A small fixed raw slot count, set in stage (b).
5. The owner still needs a `SdoClient`, so an MKS-only interface links CanopenNode; recorded as a known limit, not
   solved here.

## Check commands

Focused (stage (b)): `python scripts/verify.py --mode quick` with the owner, service and bus-consumer suites
(`ctest -R "owner|bus_consumer|service"` in the quick build), `python scripts/check_promptset.py`, `git diff --check`.
Final (stage (d)): `python scripts/verify.py --mode full`, `doxygen Doxyfile` (1.13.2, outside `.build`),
`python scripts/check_firmware.py --target idf` and `--target arduino` when the firmware owner or console changes,
`--target component` when the portable core changes, and CI (`verify.yml`) on the exact pushed commit (a major,
cross-module owner change). Verbose output goes to `C:\agent_loop\MotorControl-CAN\p63\logs\`.

## Integrated owner boundary

Implementation started from `560de75a` on `main`. MotorControl-RS had reached
`2e136eeee2dd9068de7ad9c43d49159f482aff5d` with a clean tree. Its owner and
foreign-frame guidance in the stage (a) audit are unchanged across that delta.
FieldCore-node's HEAD, clean state and audited RS485 seam are unchanged since
the stage (a) audit.

- `IdentifierPlan.h` checks format, inclusive ranges, overlap and fixed or
  restricted CANopen standard identifiers against the pinned CANopenNode
  rule. The owner also checks local CANopen claims and additional reviewed
  fixture ranges in each wire format. The review is the application's
  responsibility and must cover every connected device and its broadcasts.
- Shared activation freezes local route changes. Exclusive activation checks
  the owner and service store for CANopen configuration, production and TX
  ownership. An empty service store can accept an exclusive whole-standard
  plan. An active exclusive domain refuses reverse-order CANopen setup.
  The existing `SdoClient` remains the owner's borrowed service store.
- Shared admission refuses NMT reset, standard communication route writes
  and Lichuan `2203` and `2300` writes. An accepted CANopen boot-up or controller
  incident withdraws the fixture review before further raw dispatch or TX.
  The owner settles pending raw work and keeps existing handoff uncertainty.
  Reactivation requires releasing retired raw results and submitting a new
  reviewed plan.
- Raw receive consumes the same bounded input path with capture evidence.
  Each domain receives controller events and handles its own invalidation.
  The four owner slots reserve one for an exclusive stop. Handed-off work
  without retirement proof retains its uncertainty and storage. Later TX
  reports can refine that evidence. Native controller confirmation establishes
  transmission only.
- The plan declarations ship in the optional bus package. The core stays
  independent of application ownership and device-specific raw semantics.
  The [native mixed-protocol suite](../../test/mixed_protocol_test.cpp) tests
  separation, ordering and retained evidence through a fake transport.

## Integrated checks

The focused Windows C++11 suite passed all eight mixed-domain, TWAI, SDO,
NMT, SYNC, owner and recovery tests. The TWAI regression fills all three
ordinary raw slots behind an earlier SDO and checks the SDK submission order.
The adapter preserves all `CHANNELS + 2` CANopen software slots and reserves
four separate raw slots. Strict Doxygen 1.13.2, the repository checker, prompt
integrity and the optional bus ZIP inventory passed locally.

## Physical remainder

Both parts ran unattended on 2026-12-05 under the owner's return statement, in the
[prompt 66 campaign](prompt_66.md) on the S2 bench (two CL86-C drives, nodes 1 and 2,
`100A=20`, 1 Mbit/s).

**COB-ID reads: run 2026-12-05** (prompt 66 run 041, image `76fa63b3`, both drives released;
[plan](../bench/20261205-p66/plans/p63-cobid.json)). 95 of 95 uploads per node succeeded, with no
aborts.

| Object | Node 1 | Node 2 |
| --- | --- | --- |
| `1005` SYNC, `1014` EMCY, `1017` heartbeat | `0x80`, `0x81`, 0 ms | `0x80`, `0x82`, 1000 ms |
| `1200:01`/`:02` | `0x601`/`0x581` | `0x602`/`0x582` |
| TPDO1..4 `1800..1803:01` | `0x181`, `0x281`, `0x381`, `0x481` | `0x182`, `0x282`, `0x382`, `0x482` |
| RPDO1..4 `1400..1403:01` | `0x201`, `0x301`, `0x401`, `0x501` | `0x202`, `0x302`, `0x402`, `0x502` |

- Bits 31 and 30 are clear on every PDO, EMCY and SDO COB-ID. All eight PDOs per node are valid,
  including those with empty maps (`1A01..1A03`, `1601..1603`).
- TPDOs: type `FF`, `:03=0x64`, `:05=0`. RPDOs: type `FF`, `:05=0x3E8`.
- `1A00` maps `6041`, `6061`, `6064`. `1600` maps `6040`, `6060`, `6098`, `607A`.
- `2203=0` on both nodes.
- Live values that differ from the EDS: TPDO `:03`/`:05` appear swapped, `1600:00` (4 live, 3 EDS)
  and `1601:00` (0 live, 2 EDS). These need ledger review against the EDS lines and the manual page
  (backlog D15). Whether they are the power-on state is not established.

The two nodes use these standard IDs:

- `0x080` for SYNC;
- `0x081`/`0x082` for EMCY;
- `0x181..0x482` for TPDOs, in steps of `0x100` per PDO;
- `0x201..0x502` for RPDOs;
- `0x581`/`0x582` and `0x601`/`0x602` for SDO;
- `0x701`/`0x702` for heartbeats.

None of them lies in `0x680..0x6DF`.

**Item 6, mixed frames: run 2026-12-05** (prompt 66 run 233, image `dcd228cd`, both drives released
and Pre-operational). One run sent five frames once each, 200 ms apart, with no retry, through one
shared raw domain that it deactivated at the end:

- a 29-bit frame `0x18040601`, whose low 11 bits are `0x601`, carrying the read-shaped payload
  `40 00 10 00 00 00 00 00` (an SDO upload request for `1000:00`);
- standard frames `0x680`, `0x681`, `0x682` and `0x6DF`, with the same payload. No frame carried an
  NMT-looking payload.

Result:

- All five were transmitted (`local-tx`, `transmitted=5`).
- In each 200 ms window neither node sent an SDO reply, EMCY or boot-up. Heartbeats continued.
- The bus stayed active with TEC 0 and REC 0, no bus errors and no arbitration losses.
- Both nodes stayed `nmt=127` with `bootUps=0` and `emcy=0`.
- Verdict `observed`: on these specimens and this firmware, the CL86-C ignored a 29-bit frame whose
  low bits equal its SDO request ID, and ignored the unused standard IDs.

This is one observation, not a qualification of every firmware. The run reads no statusword before
or after the frames, and no independent listen-only observer was attached, so what else reached the
wire is not established.

## Second observation and COB-ID reads (2026-12-09)

The [2026-12-09 camera campaign](../bench/20261209-attended/README.md) repeated the mixed-identifier run on image K with the same result: 5 frames, no replies, no EMCY, no
boot-ups, TEC/REC 0/0 before and after. Item 6's first part, the configured COB-ID reads (95 typed uploads per
node, no write), found the predefined 11-bit set on both nodes: SYNC `080`, EMCY `080`+node, SDO `600`/`580`+node,
TPDO1 to 4 and RPDO1 to 4 at their defaults, with only TPDO1 (`6041`, `6061`, `6064`) and RPDO1 (`6040`, `6060`,
`6098`, `607A`) mapped. The read was refused (`reserved`) while bench axis sessions were held and admitted after
`close-sessions`.

## Third observation with statusword reads

The [2026-12-10 campaign](../bench/20261210-attended/README.md) on image K
includes the following evidence in [runs.zip](../bench/20261210-attended/runs.zip).

| Runs | Observation |
| --- | --- |
| 044–053 | The `6041` replies read `8050` on node 2 and `C031` on node 1. |
| 056 | Both nodes completed 95 communication uploads each, including the configured PDO, SYNC, EMCY and SDO identifiers. |
| 058 | The five test frames were transmitted once each. No replies, EMCYs or boot-ups were recorded. TEC and REC were zero before and after the test. |
| 059–061 | Both statuswords matched their earlier values. The controller remained active with zero TEC and REC. |

These are samples taken before and after the test. They cannot exclude a transient
between reads or establish compatibility with another protocol or firmware.

The archive review checked `CanBusOwner::activateRawDomain` and
`test/mixed_protocol_test.cpp`. MotorControl-RS at `0f2aed1` had two untracked
example manifests. Its `examples/common/RtuRunner.h::Runner` keeps a foreign
frame distinct from a settled transaction. CAN preserves that distinction and
routes by identifier and format. FieldCore-node at `6cdcfb66` was clean. Its
`src/rs485/Rs485Task.cpp::bindingIndex` dispatches by local device identity.
The CAN owner likewise leaves protocol interpretation to the bound service.
