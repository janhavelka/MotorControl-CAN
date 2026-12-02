# Prompt 63 report: other CAN protocols on the same bus as CANopen

State: In progress (stage (a), 2026-12-02). Run by the unattended Claude loop of 2026-11-23
([COMMON "Owner absence", Schedule](../prompts/COMMON.md#owner-absence-20-november-to-about-4-december-2026)).

## Starting point

- Starting revision: `fcca8db1` on `main` (equal to `origin/main`).
- Prompt: [63_mixed_protocols.md](../prompts/63_mixed_protocols.md), read in full.
- Consumed artifacts: prompt 46 (Complete software scope; non-CANopen consumer fixtures), prompt 55 (Complete;
  owner restart entry point, reuse policy and presence). Both artifacts exist and their checks passed. Prompt 51
  (Partial) supplies the SYNC producer whose arming item 5 must observe; its schedule exists.
- Shared seam: [canopen_shared](../prompts/canopen_shared/README.md) S9 (identifier plan, route, raw transmit) is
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
| How the CL86-C treats 29-bit frames (ignores, accepts by low bits, or errors) | none | Unknown; item 6 measures it after the owner's return |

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

## Remaining

- Stage (b): items 1-5 in the order of the lead decisions, starting with the plan type and validator (item 1) and
  their host tests; then the RX branch, raw TX kind, notifications and exclusive activation.
- Stages (c)-(d).
- Item 6 bench: deferred, owner away (see above); README deferred table row to be added with the trial.
