# Commissioning, discovery and explicit persistence

## Commissioning order

1. Record the actual drive and motor labels, specimen identifiers, applicable
   manual/EDS revisions and raw model/firmware identity. The retained manuals
   do not identify their applicable firmware. A generic identity match does
   not resolve that gap. Preserve the original record when later observations
   differ; include the interface, node, bitrate, SDO routes, binding epochs,
   acquisition times and source/procedure records.
2. Establish the actual supply, transceiver, controller pins, CAN_H/CAN_L and
   reference connection, bus topology and end termination. Use the drive
   nameplate and applicable manufacturer confirmation for supply selection.
   The conflicting documentary ranges and the actual fixture are recorded in
   [the bench guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/hardware_bench.md#documentary-wiring-facts-not-fixture-settings).
   RS bench wiring and product listing titles supply none of these facts.
3. Treat every drive power-up or restart as a possible torque-state change.
   Record independent shaft/torque observation and fresh `2100:00` and
   `6041:00` before a command. A previous boot's observation, firmware upload,
   controller restart or communication-ready label is insufficient. Observe
   the I/O signals the chosen operation needs; an unconnected terminal can
   still have a configured limit, origin, stop or enable function.
   Re-establish the position reference before using a stored target.
   [Node 2](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector)
   retained 607A at 1000 while 6064 returned to zero after a cold restart.
4. Configure one application owner for the actual interface and explicit
   routes, then select the host binding. Perform only the requested probe,
   identity, state and configuration acquisitions below, preserving raw values
   and Q20 upload review. Selection is local. Active discovery issues uploads
   whose read effects remain unqualified.
5. Review a complete, bounded candidate against the fresh observations and
   the selected firmware's evidence. Make each configuration change explicitly
   through its supported typed path. Inspect the retained service outcome and
   fresh readback independently. Do not enable, clear a fault, start/reset NMT,
   change I/O or save parameters merely to obtain a convenient starting state.
6. Save parameters, restore factory settings or re-apply recorded configuration
   only as a separately selected intent. Retire affected queued work through
   the existing owner evidence path; invalidate dependent maps, references and
   prepared work before publishing a new configuration. Recovery never resumes
   old motion or re-enables the drive.

The OP86 file's PDF p5 says the motor locks on power-up, but that page's body
identifies CL57-C/OL57-C; applicability to CL86-C is unconfirmed. Its p9 describes
enabling after controlwords 6, 7 and 15. Neither statement proves the current
boot's physical state. Actual fixture observations remain scoped to their
specimens and sessions in [the bench guide](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/hardware_bench.md#actual-fixture-record).

## Discovery and host binding

## Slot and timeout design

The installed core supplies the implemented-profile inventory and pure probe
preparation/checking. One application scan uses the existing `ProbeApp`,
`CanBusOwner` and `SdoClient`; it adds no receive loop, service engine or node
registry. Passive findings are bounded observations, never a second authoritative
node or drive-state cache.

The adapter has fixed-capacity permanent shared node/channel storage, selected
by `AdapterCapacity::SDO_CHANNELS` (default two). Before active scanning, the
application explicitly configures each candidate route in an unused slot with
the existing fresh-session/exclusive-server premises. It supplies actual COB-IDs
and event routing; discovery guesses none. A scan accepts up to
`DiscoveryPlan::CAPACITY` already configured routes; `DISCOVERY_TARGETS` defaults
to min(channels, 2) and cannot exceed the configured channels or 28. Passive-only `configureNetwork` slots also work, with
no SDO COB-IDs or fresh-service premise. The scan reports occupied/free slots and every target's slot,
and refuses an unconfigured target or an oversized list before work. Even a
successful read does not release or rebind a channel. Absent targets can
consume all configured slots. The scan never recycles them. Changing the runtime
inventory is a [separate guarded operation](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/multi_axis.md#changing-the-inventory)
that requires an idle slot and a replacement route the owner can accept.

The scan freezes the selected protocol domain, physical-interface identity and
current bitrate, exact target set, read options, service count, per-turn work
budget and immutable overall deadline. Mismatched bitrate or interface refuses
before reservation or TX. An explicit interface change invalidates an active
scan. It never changes the controller bitrate. The caller continues ordinary
owner service; each scan turn advances at most one retained service result and
starts at most one explicit probe or identity read.

Minimal probe is exactly `1000:00`. Identity is a separate explicit nine-field
read, not an automatic continuation. DEC-1 accepts their unknown read effects;
it does not make them non-changing. Requests are uploads only. The existing
queue/response cutoffs are clamped to each operation and scan deadline;
`now >= deadlineUs` expires even for an earlier-captured reply. Service budgets
count admitted fields, including failed ones, without a retry.

A possible-TX timeout/cancellation/malformed reply leaves its route unresolved.
The scan copies terminal/raw/effect evidence into its result before releasing
owner result storage. Result release clears neither route quarantine nor the
uncertain effect. Another independent configured channel may progress. While
the scan never requests a marker, the owner's default
[route reuse policy](canopen_services.md#settling-and-reopening-a-route) can
send one automatically after local TX retirement. `NONE` keeps the route
quarantined. Reopening on accepted premises leaves Q18 unqualified. A missing
reply proves neither absence nor a harmless read.

Host selection is separate: select a current, already configured binding and
its exact channel/node epoch without traffic. Stale generations or changed
COB-IDs reject. Selection neither reserves nor probes a target; changing the
selected axis does not invalidate an unrelated node. Actual binding/configuration
changes use existing owner invalidation/epoch rules; old results remain history.

Generic identity cannot select CL86-C, motor kind, feedback or firmware support.
The supplied EDS identity defaults are metadata. A caller may supply an explicit
expected identity to distinguish contradictory identity or unsupported firmware;
without that evidence the result remains generic/unresolved. Conflicting passive
state or identity observations can flag a suspected duplicate, never prove a
collision. One valid reply and identical duplicate nodes cannot prove uniqueness.

## Implemented APIs and use

`Discovery.h` lists one implemented software family, `LICHUAN_C`, through
`discoveryProfileCount`, `getDiscoveryProfile` and `getDiscoveryCapabilities`.
The enum is not the application's numeric `Endpoint.profile`. Probe and raw
identity acquisition are implemented; exact-model, firmware and non-changing
guarantees are false. No motor kind or feedback capability is inferred, and
N5/EPOS4 fixtures do not appear in inventory. Unknown profile/domain selectors
refuse without altering output or issuing traffic.

Use this order:

1. Configure the actual controller/domain/bitrate and explicit host routes.
   `ProbeApp::select` checks the complete configured SDO channel and current node
   epoch. It performs no I/O; passive-only network slots need no SDO selection.
2. Explicitly request `requestProbe` / `prepareProbe` for `1000:00` only. Step
   the ordinary owner/read path, inspect the terminal and use `getProbe` /
   `checkProbe` for current successful presence. Failure/abort/effect history
   remains in the `ReadContext`; no failed probe becomes a successful observation.
3. Request identity separately when needed, using `requestIdentity` /
   `prepareIdentity`. Select `IdentityWidths` explicitly for established fixture
   evidence; a failed width is not permission to retry guesses. No `1018:04`
   serial-number upload is required or generated.

For a finite application scan, construct `DiscoveryScan` around the **same**
existing app, owner and native services. Supply a `DiscoveryPlan` with copied
configured targets, actual interface facts, `PASSIVE`, `PROBE` or `IDENTITY`,
nonzero evidence age, read budgets, finite service limit and owner work budgets.
`PROBE` needs one service/target; `IDENTITY` needs nine. An insufficient service
budget rejects before work; a target is never retried. Zero owner budgets retain
zero RX/TX/starts and cannot renew the deadline. `begin` only validates/copies;
`service(actualInterface, nowUs)` supplies time and progresses the ordinary owner.

`result(index)` is non-consuming and available only after the whole scan settles.
It remains unchanged until explicit `release`. Each finding retains the raw
`ReadContext`, original target/expectations, passive timestamps/map epoch,
confidence, quarantine and `bindingCurrent` at batch completion. Positive active
findings are withdrawn if their route/node epoch changes before publication;
negative identity-policy classifications remain, with `bindingCurrent=false`.
Historical raw success/failure is never rewritten. To use a retained raw value
as current data, supply current owner provenance to its checked getter again.

The optional `DiscoveryExpectation` is caller evidence: vendor/product/model
keys and, optionally, a supported revision/firmware pair. A mismatch is
`CONTRADICTORY_IDENTITY` or `UNSUPPORTED_FIRMWARE` **for that explicit policy**.
Without it, even familiar EDS defaults remain `GENERIC_IDENTITY`. Matching keys
still do not create an automatic model binding or hardware qualification.
An absent heartbeat can coexist with a successful explicit upload. A valid SDO
abort proves a responder while retaining `PROTOCOL_REJECTED`, not identity.

Passive scans consume at most four entries/turn from the existing copied
network-observation history, after normal dispatch. This history has one scan
consumer while active; the independent controller observer still gets its copy.
Node state, PDO consumers and SDO work have already received the normal frame.
`passiveHistoryDrops` reports existing history overflow during the scan; normal
routing continues. Qualified current pre-scan heartbeat/PDO cache evidence is
allowed within the age cap and retains its original timestamps. Boot-up is
recorded only in the scan's processing window. Stale-generation heartbeat
history cannot restore presence after reboot. An event processed at the deadline
cannot enter the scan, even if captured earlier; the owner still routes it.

Only configured, qualified PDO samples count, with map provenance; a PDO-looking
identifier or template does not establish presence or position. Conflicting
overlapping heartbeat observations may set `suspectedDuplicate`, but that flag
never changes service admission or proves a collision-free/duplicate bus.

Requests are uploads only; malformed/unsupported responses may require the
existing SDO engine's bounded **client abort** cleanup. That protocol termination
is neither an object download, a retry nor a successful reconciliation. Discovery
never creates a drain marker, NMT request or settings action. It cannot sweep
unconfigured nodes or change a binding. Ambiguous identities and unknown read
effects remain under Q01 and Q20.

## Native demonstration and verification

The [offline discovery preview](https://github.com/janhavelka/MotorControl-CAN/blob/main/examples/discovery_preview/README.md) uses
the same scan/owner path with fake replies and no SDK or hardware. From the root:

```sh
cmake -S . -B .build/discovery -G Ninja -DBUILD_TESTING=ON
cmake --build .build/discovery --target discovery_test discovery_scan_test discovery_preview
ctest --test-dir .build/discovery -R '^discovery(_scan|_preview)?$' --output-on-failure
```

Windows executables have the `.exe` suffix. The package gate independently builds
the preview against a relocated installed core; ordinary consumers require no
Python, source ledger, SDK, vendor documents or sibling checkout. Physical
discovery/commissioning is separate bench evidence; these tests qualify none.

## Explicit communication commissioning

The installed [Communication.h](../include/MotorControlCAN/profiles/lichuan_c/Communication.h)
adds finite typed reads and one conditional heartbeat transition. Selecting a
host binding, reading a stored setting, changing a device setting and proving
persistence are separate operations. None happens during startup or discovery.

| Row / group | Implemented public path | Remaining evidence |
| --- | --- | --- |
| `1005`, `1014`, `1017`, `1200:00..02` | Existing six-field `prepareConfig/getConfig`, also `CommunicationGroup::NETWORK` | Reads do not adopt routes. General SYNC/EMCY/SDO-route writes are unqualified; `1200` has no typed setter. |
| `2203:00` | `CommunicationGroup::NODE_SETTING`, raw U16 | Stored node setting only. No activation, acknowledgement-route, DIP precedence, save or restart procedure is established. Prompt 61 added the typed node setter (below). |
| `1400..1403`, `1800..1803`, each `:00..05` | RPDO/TPDO communication groups, 48 fields | Complete raw COB-ID flags, transmission type, inhibit, compatibility and timer words; no inferred supported mask, unit or active route. |
| `1400..1403:01`, `1800..1803:01` alone | `CommunicationGroup::RPDO_COB_ID`, `TPDO_COB_ID`, one field each (S25, 2026-12-16) | The same generated rows and one-use upload review as in the whole records; only `cobIdRaw` is published, the other communication fields stay zero. `ProbeCommissioning::startRpdo` reads all eight for its collision check. Not live routing evidence. |
| `1600..1603`, `1A00..1A03`, each `:00..04` | RPDO/TPDO mapping groups, 40 fields | All four slots are read even when count is zero. Raw readback alone certifies neither a live map nor a new sample. |
| `1017:00`, raw `0 → 1000` | Explicit `prepareCommunication` heartbeat workflow | Exact CL86-C fixture/firmware review required; broader values, reverse transition and other firmware remain unavailable. |

Every row above has **unknown restart and persistence requirements**. Standard
interpretations are labelled **CiA 301: general vendor claim, service unconfirmed**,
apart from the individually retained measurements. The vendor EDS gives no
heartbeat unit. CiA 301 and the pinned stacks use milliseconds; the retained
[node-1 experiment](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-02_nmt_pdo_checkpoint.md) observed about
1.0008 seconds after raw 1000 and raw zero after one power cycle; both specimens
repeated both observations on 2026-11-09 (see "Measured on the bench, 2026-11-09" below).
That is neither a general timing range nor a save/reset or host-loss stop guarantee.
PDO inhibit and event behavior remain independently Q17 gated. The single-word
`RPDO_COB_ID` observation also supplies the selected route's original identifier
for [safe invalidation](canopen_services.md#lichuan-rpdo-configuration-and-one-host-rpdo-frame-prompt-61).
Keep the raw word and its field provenance together throughout the reservation.

For a read, use `CommunicationReadContext`, `prepareCommunicationRead`,
`nextCommunication`, `advanceCommunication` and `getCommunication`. PDO groups
require explicit `ReadOptions::pdoNumber` 1..4; every other group requires zero.
Each complete result retains the original binding/node/configuration epochs,
per-field timing and aggregate skew. Invalid semantic values remain raw evidence;
a count of 255 does not become a loop bound. Partial, stale and wrong-kind getters
leave output unchanged. These 89 new rows remain outside DEC-1: each yielded
upload sets `requireUploadReview`, so admission requires its exact one-use
`authorizeUploadExperiment` grant **even on an already confirmed channel**.
Review acceptance does not establish harmless read effects. The
[native owner tests](https://github.com/janhavelka/MotorControl-CAN/blob/main/test/communication_test.cpp) are executable callers.

For the heartbeat transition, acquire continuous owner exclusion before a fresh
exact U16 `1017:00` upload of zero. Supply the actual CL86-C reservation, explicit
fixture/firmware/procedure/authorization records and raw candidate 1000. A known
state must be fresh Pre-operational; an isolated reviewed experiment may use
unknown exact NMT with a fresh matching service baseline. It does not infer
Operational. Known Stopped cannot be bypassed with an old successful SDO. A
boot-up leaves the exact state unknown and ends the earlier service evidence
(backlog S64). No workflow starts NMT or configures a heartbeat to obtain its own admission.

`nextCommunication` yields one download. After admission and before possible
handoff, the application withdraws effective producer confidence and dependent
maps/reference/prepared work, then calls `noteCommunicationTransmission` to
advance its actual configuration binding once. The ordinary owner retains the
ACK, abort or uncertain failure. Release the native result and establish local
TX retirement before `owner.advanceConfiguration`. That migration also needs the
adapter's node premises, which neither the granted baseline nor the write
establishes: current ordinary SDO service and no pending NMT transition, among
others. Check `SdoClient::configurationEligible` before the download is admitted;
on 2026-11-09 a probe after a Pre-operational intent gave service while the
intent's transition, unobservable at producer time 0, was still pending, and the
applied write could not be confirmed (measured: "Measured on the bench, 2026-11-09" below).
Only an acknowledged write
allows explicit `prepareCommunicationConfirmation` at the actual next-epoch
target; its single U16 readback also requires a reviewed upload grant. The
original deadline cannot be renewed. Matching raw 1000 proves stored readback,
not active timing, persistence or sample provenance. The
[heartbeat owner caller](https://github.com/janhavelka/MotorControl-CAN/blob/main/test/heartbeat_communication_test.cpp) tests this order.

An old-route timeout preserves uncertainty and channel quarantine. A failed
intent cannot resume or be rewritten by a later successful read. Never retry at
guessed nodes, COB-IDs or bitrates. Independently reviewed reconciliation requires
the existing Q18 server-order/retirement premises; a host rebind proves no device
change. Same-ID/same-DLC PDO bytes after rebind stay unqualified until prompt 17's
evidenced provenance boundary. Neither confirmation nor health reinstalls maps.

The existing `PdoConfiguration.h` remains the separate narrow TPDO1 lifecycle:
six ordered map3-to-map2 writes and nine readbacks, or its separately measured
event-timer transition. It requires its own exact baseline, qualified NMT and
review. These reads do not extend it to other maps, timers, SYNC or firmware.
General remapping remains prompt 18; persistent save/reset remains prompt 39.

SW1–5 select the documented node setting, SW6–7 bitrate, and SW8 termination.
All node switches OFF is an operator attestation; no object reports DIP state.
`2203=0` is a valid stored observation but not a unicast target. Only a response on
the explicitly configured SDO reply route establishes that route's serviceability.
Bitrate changes are physical bench work: there is no software bitrate/LSS API,
and the EDS 50-kbit/s claim supplies no documented DIP choice.

Firmware uses one explicit download dispatcher. A missing guard or unmatched
pending sequence/transfer refuses ordinary downloads before controller enqueue.
The concrete settings/PDO/motion caller supplies its required once-only notice;
trace or unrelated producers cannot authorize it. This is the owner-to-adapter
boundary, not repeated application preflight at a later deferred SDK promotion.
The existing best-effort stop exemption is unchanged. Larger write scopes remain
gated by Q16/Q17/Q18. The bench measurements below are evidence for one firmware
tuple on one fixture; they qualify none of these typed APIs.

### Measured on the bench, 2026-11-09

S2 fixture, both CL86-C specimens (nodes 1 and 2), the S2 bench lines `N`, `D`, `K`,
`H`, `P` and `n`, images `757f1cd` and `627bb42`
([round 2](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-09_bench_r2.md), [round 4](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/2026-11-09_bench_r4.md)).
Documented: EDS `[1017]` U16, RW, default 0, no unit; the millisecond unit is CiA's.
Measured: the items below. Qualified: nothing; restart, persistence, other values,
the reverse transition and any host-loss reaction remain unknown.

- **Reads, both nodes.** `K` read all 95 stored words on each node, the same values
  before and after a power cycle: `1017=0`, `2203=0`, SYNC `0x80`, EMCY `0x80`+node,
  SDO `0x600`/`0x580`+node, all four TPDOs valid at `0x180`/`0x280`/`0x380`/`0x480`+node
  with type 255 and inhibit raw 100, all four RPDOs valid with event raw 1000, TPDO1
  map `60410010 60610008 60640020`, RPDO1 map `60400010 60600008 60980008 607A0020`,
  the other maps empty. Stored words only: no active route, map, timing or read effect.
- **Commissioning, both nodes**, after the user's drive power cycle: `N<node>,p`,
  6 s, a `D` probe, `K`, then `H`: baseline raw 0, the one download
  `2B 17 10 00 E8 03 00 00` acknowledged, the owner's migration to configuration
  epoch 2, readback raw 1000 published with no uncertainty. A later `K` read
  `producer=1000`, and each node reported Pre-operational in its own heartbeats with
  the producer interval still withdrawn: a stored readback is not active timing.
- **Heartbeat period.** The S2's watch timed the 7F frames by the TWAI driver's
  receive upper bound: mean gaps 1000795 µs (node 1, 14 frames), then 1000796 µs and
  1000792 µs (nodes 1 and 2, 15 and 14 frames), every gap 1000715 to 1000875 µs. About
  1.0008 s at raw 1000 on the S2's clock, as for node 1 on 2026-11-02; the gaps
  include interrupt and FIFO latency, so this is no bus timestamp or timing range.
- **The N-then-5 s rule.** An `N` line's Pre-operational intent stays pending until
  a matching heartbeat or boot-up or its own deadline, the admission plus 5 s, and at
  producer time 0 no heartbeat ends it. On image `757f1cd`, `H` admitted inside that
  window wrote, was acknowledged, and could not be confirmed; the acknowledgements came
  1.54 s (node 1) and 1.50 s (node 2) before the windows ended. The current check
  refuses there with nothing sent (`HB refused reason=transition`, measured on node 1);
  the successful runs waited 6 s after `N`.
- **Refusal with a running producer.** Node 1 at raw 1000 read its baseline once and
  ended `failure=9` with `HB_PREP detail=2`: `prepareCommunication`'s NMT premise (a
  known state needs a heartbeat received after the reservation) refused before its
  value check (which reports `detail=6`). Nothing was written.
- **One power cycle each.** Raw 1000 written to both nodes at 11:21Z to 11:23Z was
  still in effect at 12:06Z (node 1 read it; both heartbeated) and both nodes read raw
  0 after the user's power cycle at 12:43Z, with no save. One observed cycle per node,
  not a persistence or reset guarantee.

The native suites replay these captures value for value: `communication_bench`
(`replayReads20261109`, `replayCommissioning20261109`,
`replayPendingTransition20261109`, `replayHeartbeatRefusals20261109`) and
`pdo_watch` (`testHeartbeatPeriod20261109`). The discovery scans of the same day are
replayed by `discovery_bench` (`replayDiscovery20261109`): passive found nothing at
producer 0, the probe found both nodes, identity matched the retained 2026-11-04
identity on both, and selection sent nothing.

### Changing the CAN bitrate (prompt 61)

The CL86-C has no bitrate object and no LSS (EDS `LSS_Supported=0`): its bitrate is set by DIP switches SW6 and
SW7 only (EN86/ZH86 p9), and SW8 switches the termination.

| SW6 | SW7 | Bitrate |
| --- | --- | --- |
| ON | ON | 125 kbit/s |
| OFF | ON | 250 kbit/s |
| ON | OFF | 500 kbit/s |
| OFF | OFF | 1 Mbit/s |

The EDS also sets `BaudRate_50=1`, but no DIP setting selects 50 kbit/s, so the host refuses it. No source says when a
new DIP setting takes effect; this guide assumes a drive power cycle, which is an owner step. Nothing in the
library sets a drive's bitrate.

The procedure, every step explicit:

1. Stop all service on the interface: no retained console work, no active read, settings or commissioning
   workflow. Every drive on the bus must move to the same bitrate; one physical interface carries one domain.
2. The owner sets SW6/SW7 on every drive and power cycles them.
3. Reopen the host controller at the new bitrate: `bitrate reopen 125000|250000|500000|1000000` on the probe
   console or the S2 bench console (since 2026-12-11; the bench's `o` line then prints the running bitrate).
   Any other value, 50000 included, is refused before anything is selected or opened. The console calls
   the application's `ConsoleBitrateSource` (`selectConsoleBitrate`, `FirmwareProbe::selectBitrate`, which calls
   `TwaiAdapter::selectRecoveryBitrate`) and then the owner's explicit `CanBusOwner::recover`. That recovery stops
   the TWAI driver and starts it again at the selected bitrate as a new transport epoch.
   `TwaiAdapter::start` stays once per adapter lifetime (`TwaiAdapter.h`), so no second start is made. A native
   application does the same with its own adapter and owner: select the bitrate, then recover.
4. The recovery invalidates every reservation and node freshness: bindings, bound records and queued work from
   the old epoch no longer match. Rebind (`useaddr`, `probe`), then read identity again before any other request.
   Never assume a drive changed: a drive that does not answer at the new bitrate is reported, not reconfigured.

Observed on the S2 bench (B13, 2026-12-11, image P `f64dc7bc`, both CL86-C specimens, `.build/c1210` runs
443-459): the owner set SW6 ON on both drives and power cycled them, `bitrate reopen 500000` reopened the S2,
both drives' boot-ups were counted, the reboot recheck passed with nothing changed, identity reads succeeded on
both nodes and `discover probe` found both; TEC and REC stayed 0. Back to 1 Mbit/s the same way. A reopen while no
drive listens at the new bitrate leaves the recheck read unacknowledged in the controller (error passive, TEC 128)
until the drives power up; the frame then reaches them and its reply arrives as one unmatched frame. A first
attempt found a silent bus. A loose RJ45 plug and switch seating were suspected. A
failed recovery leaves the controller inhibited; the next explicit `recover` reopens at the selected bitrate.

## Save parameters, restore factory settings and re-apply recorded configuration

These are three separate intents. The original EN86/ZH86 PDF p15 and p18,
EDS `[2300]` and their applicability limits are recorded in
[the object facts](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/audit/LICHUAN_OBJECT_FACTS.md#node-setup-electrical-facts-and-persistence-prompts-37-39-47).
The [public example](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/audit/LICHUAN_PUBLIC_IMPLEMENTATIONS.md) saves after zeroing;
this library keeps reference/fault actions separate from persistence.

| Intent | Public path and wire effect | What success establishes |
| --- | --- | --- |
| Save parameters | `prepareSave`, then one `2300:00` U16 download of 2 | Checked SDO acknowledgement only; flash completion and durability are separate unknowns |
| Restore factory settings | `prepareFactoryRestore`, then one `2300:00` U16 download of 1 | Checked SDO acknowledgement only; no known complete defaults, activation timing or post-change route |
| Re-apply recorded configuration | Explicit validated host settings writes from the retained record | Only the acknowledged/read-back fields of that sequence; partial failure remains possible |
| Inspect action word | `prepareDriverRead` with `DriverGroup::PERSISTENCE`, `nextDriver`, `advanceDriver`, `getDriver` | Raw U16 `persistenceRaw`; no flash-busy, completion or rearm interpretation |

`2300` is vendor-specific. It is NanoJ Control on Nanotec N5; maxon EPOS4
rel13740 instead documents `1010/1011` save/load signatures. Those objects are
absent in the Lichuan EDS. Neither manufacturer's command, timing, restore
precondition or reset semantics applies here.

### One explicit persistence attempt

Use [Persistence.h](../include/MotorControlCAN/profiles/lichuan_c/Persistence.h)
with the ordinary owner. Saving is a regular explicit command (prompt 57), never
implicit on startup, selection, probe or recovery. Acquire continuous axis
exclusion before acquiring the fresh identity, STATUS/MONITORS and
`MOTION_PARAMETERS` prerequisites, and supply finite queue/response budgets, an
age limit, an immutable deadline and a nonzero application-maintained attempt
ordinal. These are host admission requirements, not vendor guarantees of
physical standstill or device timing.

The review records are optional, settable guards (`PersistenceReview::guards`),
the user's policy of 2026-11-17 rather than a manufacturer statement:

| Guard | Default | Set, with its record zero |
| --- | --- | --- |
| `PERSISTENCE_GUARD_FIXTURE`, `_FIRMWARE`, `_PROCEDURE`, `_AUTHORIZATION` | Off, for both commands | Refused before TX with `UNSUPPORTED` |
| `PERSISTENCE_GUARD_BACKUP` (factory restore only) | On, because a restore is destructive | Refused before TX with `UNSUPPORTED` |

A guard that is off admits the command without its record, and
`PersistenceContext::guardsOff` names each one in the result.
`validatePersistenceReview` gives the same answer before any read. The backup
record is the caller's: it names the configuration subset the application read
back and lists what stays unknown, the complete persistent set and the factory
values, so no read dump is a complete or restorable image. It also covers the
recommissioning route plan that the deprecated `routeBackRecord` named, which
nothing consults any more. With the backup guard cleared the restore is admitted;
set or not, it keeps its own intent, its uncertain effects and no replay. The
three motion fields in this context are not a backup.

`nextPersistence` yields one command. Immediately before possible handoff,
withdraw dependent producer/map/reference/prepared-work confidence and call
`notePersistenceTransmission` against the actual binding. Deliver the exact
retained native terminal through `advancePersistence`. Keep queued/native work
until its established retirement boundary; releasing a result or incrementing
a host epoch does not prove retirement. Count every possible save attempt,
including an unconfirmed one. No command writes zero afterward, saves twice,
resets NMT, enables or produces a hidden verification read.

`restart`, `rearm` and `completeSavedSet` retain `UNKNOWN`. Homing speed,
ramps and homing mode are the manual's non-exhaustive saved-field examples;
whether `1017`, `2203` or PDO maps are saved is undocumented. Flash time,
endurance, reply ordering and reset activation are unknown. The SDO deadline
is caller policy, not a flash-completion bound. The manuals document no vendor
restart command; their alarm restart wording is undefined. Here restart means
a user drive power cycle or a separately gated NMT service with unknown
parameter-reload effects. An MCU reboot is neither.

The raw action-word read is outside DEC-1. Even on an established channel it
requires the owner's exact one-use reviewed upload grant. Reading zero, one
or two does not confirm the requested action, establish flash completion or
authorize replay.

### Reconcile without replacing the original outcome

A timeout, cancellation or transport failure after possible transmission can
leave a save or factory restore applied. Preserve the original outcome, native
error, possible effect, attempt count and channel quarantine. Do not retry the
command, try a guessed route or declare a reset because the reply vanished.
Reopening a channel requires the existing owner/Q18 retirement evidence.

Acquire independent identity, state and motion-parameter reads through the
ordinary current-route owner path. `verifyPersistence` checks their provenance,
same specimen/model/firmware, route record, timing and current epochs. Keep the
original `before` record, with its original identity/route/times, and distinguish
the desired record from current observed fields and inferred persistent state.
Live matching values establish only current readback. A separately evidenced
actual drive power cycle followed by matching fresh reads can record survival
of `6081`, `6083` and `6084` individually for SAVE. This additionally requires
the recorded post-cycle route/epochs to remain unchanged and independent evidence
excluding intervening configuration writes by every producer. A re-applied value
does not establish survival; a quiet bus or local epoch alone cannot supply this
external fact. That observation does not
prove that this save caused survival, cover any other parameter or clear an
earlier unknown execution. Factory restore never guesses defaults from EDS
metadata or claims that unchanged fields prove restoration.

For example, a lost save reply followed by matching reads remains an uncertain
save with current matching fields. A power-cycle readback with `6081` matching
and `6083` changed records survival only for matching fields; it does not mark
the full configuration persistent. A factory-restore timeout followed by silence
requires the reviewed route-back procedure and fresh observation; silence proves
neither reset nor success. None of these paths re-enables or resumes old motion.

### Re-apply a partial recorded configuration

The supported host re-application is limited to the recorded position motion
parameters `6081` profile velocity, `6083` acceleration time and `6084`
deceleration time. It reuses the existing typed `DriverSettings` path and its
fresh state, firmware and generation checks. The original record retains
model/firmware, fixture, route and acquisition provenance. Validate the whole
candidate before any download; a record is not permission to bypass current
edit-state prerequisites. Other settings need their own existing typed APIs
and evidence, independently requested.

If `6081` is acknowledged and `6083` aborts or times out, retain the completed
prefix and exact failing step. Do not send `6084`, reverse `6081`, auto-retry
`6083` or save the partial result. Reconcile current values explicitly and
choose any later write as a new reviewed intent. Re-application promises no
transaction, rollback, complete configuration restoration or durability.

`MotorControlCANExample::captureConfiguration` records the checked identity,
model, fixture/firmware, timestamps and three fields in `ConfigurationRecord`.
`prepareConfigurationRestore` requires an exact current-route review and fresh
identity/edit-state evidence, then prepares the nested `settings` context.
Use the ordinary `nextDriver`/`noteDriverTransmission`/`advanceDriver` path on
that context, including the owner handoff guard and post-retirement epoch change.
No second executor or receiver is involved. These application helpers live in
`examples/common/ConfigurationRestore.h`; they are outside the installed core.

Keep these caller-owned contexts in long-lived application storage. The pinned
S2/S3 compiler measures `PersistenceContext` at 5496 bytes and
`ConfigurationRestoreContext` at 4768 bytes; borrowed prerequisite/read contexts
are additional storage. The core uses bounded per-observation temporaries and
no heap. The strict target stack gate passes at `-Os` and `-Og`; its incomplete
call-chain bounds do not replace firmware task high-water measurements.

Host tests and Doxygen validate the software contract. No save or factory-restore
hardware qualification follows from them; actual firmware effects and complete
backup/route-back facts remain separately required for a live procedure.

### Prompt 61: counted saves, the backup record and the bench routes

What is implemented (host-tested; bench observations follow the list):

- **Saves are counted per node, outside the library.** The S2 bench counts every `Ts` save and `Tf` restore
  admission per node with the optional settable cap `RouteCaps::persistencePerNode` (4 in `RouteCaps::campaign()`).
  `scripts/s2_bench.py` sums the saves and restores of every run from its ledger, and `--motion-caps` refuses a
  fifth per node. The console counts its admitted `persistence` commands per node with
  `ProbeConsole::setPersistenceCap`, off by default; a command refused before its first read or request is not
  counted (fix round f2). The cap is project policy against unknown flash endurance, never a manufacturer limit.
  The count is keyed by node address (S27, decided 2026-12-16). The standard device identity is `1018`
  (CiA 301), and CiA 305 LSS needs all four entries, including the serial number, to tell two devices apart. The
  CL86-C EDS declares `1018:00` = 3, no serial number, so two CL86-C drives report the same identity record (and
  the DS-C servo shares its vendor ID and product code, D18). On this network the node address is the only key
  that tells the drives apart. Moving to a different address uses that address's count. An MCU restart
  clears the RAM counts. The campaign ledger keeps attempts by address across restarts. The operator
  identifies the physical drive. The bench runner requires `--persistence-specimen` on every new save
  or restore, including when caps are off. Keep the same case-sensitive fixture label across address changes.
  Use 1–64 ASCII letters, digits, dots, underscores or hyphens, starting with a letter or digit.
  The runner syncs the label in the send entry before handoff and reports the prior labelled count in
  the dry run and capture. With `--motion-caps`, both the address and the labelled
  specimen have the four-attempt campaign cap. A lost reply still consumes the attempt. Older unlabelled
  attempts stay in the address count and require manual reconciliation with the specimen's approved budget
  before switching. Never repeat a save after a lost reply.
- **`Ts` reads 2300 before its download and after an acknowledgement.** `2300=0` is never written, because no
  source documents a rearm, and nothing is retried. A nonzero before-value does not refuse the command (S26,
  decided 2026-12-16), because `2300` is not shown to be a busy flag: it read 2 after each acknowledged save
  (runs 115, 246 and 543 of the 2026-12-10 campaign), and 0 before and after an acknowledged restore (489). A
  second save in the same power session was not tried; if `2300` still reads 2 then, a refusal on nonzero would
  block it, and clearing `2300` needs the undocumented `2300=0`. As with the CiA 301 store object `1010`, the
  confirmed SDO download is the command's handshake. The reads stay record-only, and an uncertain write stays
  uncertain: a later read cannot tell a new 2 from an earlier one.
- **The backup record before a factory restore** (`PersistenceBackup`, `recordBackupGroup` in
  `examples/common/ConfigurationRestore.h`) holds the typed groups actually read back. These are DRIVER,
  SOFT_LIMITS, MOTION_PARAMETERS, IO_INPUT_CONFIGURATION and CONTROL. It lists every other group in
  `groupsUnknown`, and the complete persistent set, the factory values and every other object in `unknown`.
  `complete` is always false: it is never a complete or restorable image. Its `recordId` is what
  `PersistenceReview::backupRecord` carries, and the guard stays optional and settable (prompt 57).
- **The factory-restore bench route `Tf`** records the node's backup and reads 2300. It refuses the restore
  (`PREREQUISITE released`) unless its own MONITORS read reports 2100 released, the evidence report's S5
  condition; the console's `persistence restore` applies the same rule. Before the download it prints the
  backup's typed values (`TRIAL_BACKUP_VALUES` and one `BACKUP_FIELD` per field: index, subindex, raw bits,
  write class) and holds, at most 2 s, until the application reports them printed. It then sends one `2300=1`
  with the backup guard set, which the library refuses before TX unless every supported group was recorded, and
  reads 2300 again after an acknowledgement. The runner requires the specimen label, `--persistent` and `--backup-guard`.
- **Verify the capture before relying on the backup.** The runner and offline replay check the save or restore
  command against the captured download and terminal. For a prepared restore they also check the backup guard,
  node, trial, print order and all 20 fields against the uploads before the write. A damaged backup can leave
  the drive changed. Keep the raw capture, count the attempt and stop for review. The runner returns 1 for an
  inconsistent dump. In `request.json`, `backup.complete` describes the recorded print. The firmware's
  `TRIAL_BACKUP complete=0` still means the complete set of persistent parameters is unknown.
- **The backup is kept for the compare (fix round f2).** It lives in firmware RAM only. Once a node's restore may
  have taken effect, a later `Tf` replaces that backup only with `--replace-backup` (the line's optional last
  field); otherwise it is refused before any read. A reused trial number is refused before any read, because
  trial numbers must rise; a firmware restart loses the counter and every backup, so the printed values are the
  durable copy.
- **After a restore, nothing is re-applied automatically.** The read-only route `Tc` (`--command
  backup-compare`) reads the five groups again and prints `compareBackup` field by field (`COMPARE_FIELD`: the
  backup's raw bits, the re-read's, the change class and the write class) and the `prepareBackupReapply` plan
  (`COMPARE_REAPPLY`). The plan names candidates only for fields whose typed write can name the recorded value;
  each is a separate explicit typed request. Every other changed field is reported as changed. `compareBackup`
  refuses a re-read of another axis or route.

Observed on node 1 (B14, 2026-12-11, image P, `.build/c1210` runs 481-532, owner present): `Tf` printed 20
backup fields, `2300=1` was acknowledged and 2300 read 0 before and after. At once the drive stopped its
heartbeat (`1017` read 0). All 20 backup fields matched on the immediate comparison. After a drive power
cycle, a 90-object read compared with the one before the restore differed only in `1017` (1000 to 0), `2100`
(0x0011 to 0x0001), `6041` (8050 to 8037) and `6061` (1 to 0): the drive powered up enabled in mode 0 with no
heartbeat. PDO communication records and maps were unchanged. Mode 1, motor release and `1017=1000` written again
and saved (`Ts`, 2300 read 2 after the acknowledgement) brought node 1 back to 8031 in mode 1 with its heartbeat
after the next power cycle. One specimen and firmware: the complete factory set stays unknown.

### Comparing fields across restart

The [P3 comparison](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/P3.md#field-comparison)
lists the 20 backup fields, unsupported writes, both drives' cold reads and the PDO inventories.
Keep the live value, first cold read before any reapplication, and final restoration separate.
Credit retention only for a distinguishable change with a witnessed restart and no intervening
write. Unknown fields stay unknown. No source establishes flash completion time, endurance,
the complete saved set or all factory values. Never repeat factory restore for coverage.

On node 1 the first saved 6083 and 2201 came back as 200 and 4000. The second session
returned 100 and 1000. Both drives retained 1017 at 1000 ms after separate saves and
power cycles, including node 2 on 16 December. Only a fresh zero to 1000 ms is supported.
Repeats, other periods and disable requests fail before download. Never use a power cycle
as a way to disable heartbeat. A new transition needs a reviewed return path, readback,
measured cadence or cessation, and verified restoration.

The ordinary console refuses `driver read persistence` under Q20. The S2's separate
one-use 2300 upload (`5` or `6`) does no download. Readings 2 and 0 in runs 848 and 850
do not establish busy state, rearming or durability. After restart discard all prior
references and inhibit motion even when the target survived.

## Node setting (prompt 61)

`2203` "CAN ID" is U16 RW 0..127 (EN86/ZH86 p18). DIP SW1-5 select nodes 1..31, and all OFF means user-defined
(p10). DIP precedence, when a stored 2203 takes effect and whether a save is needed are documented nowhere.

`prepareNodeSetting` (`Communication.h`) refuses node 0, the current node and every node the caller declares
configured on the interface. It also needs three named prerequisites: a fresh clean STATUS/MONITORS read of
this boot that reports released, the operator's DIP attestation, and a recorded route back. The DIP attestation
is a nonzero record and the attested SW1-5 state as a value: 0 for all OFF, 1..31 for the DIP node. The state is
recorded and reported only: whether the DIP switches or 2203 take precedence is unknown, so no state is refused
for it. The workflow first reads 2203 on the original route, the baseline that the context and
`NodeSettingResult::baseline` keep with the drive and boot it was read on; a failed read ends it before any write.
Then follow one 2203 download and one readback on the original route at the next configuration epoch. An
acknowledgement there is not activation. `prepareNodeSettingConfirmation` then reads 2203 read-only on at most
two exact candidates (the before or the requested route), each with its own deadline: no scan, switch or replay
(MotorControl-RS's two-slot rule). `NodeSettingResult` keeps activation and persistence `UNKNOWN`.
Its `before` and `requested` fields describe the latest answer on each route.
`answeredOnRequested` records whether any requested-route upload returned the requested value.
If both routes answer, keep both raw values and verify the peer separately before proceeding.

A restore (`NodeSettingRequest::restore`, with `recorded` set to an earlier setting's baseline) writes that
recorded value back, 0 included, with the same baseline read, single write, readback and confirmations. It is the
only way to write 0, the current node or the node a setting moved away from; a new setting still refuses them.
Both bench drives read 2203 = 0, so a restore of 0 is the typed way back that trial N3 needs. A restore is refused
for another bus, for a drive that is now at neither the node the baseline was read on nor the node that setting
requested, for any value other than the recorded one, and for a nonzero value that is another configured node.
A restored 0 names no SDO route, so `confirm requested` is refused for it.

The console's `node-setting set NODE released-state dip=RECORD:STATE route-back=RECORD`, `node-setting restore
VALUE released-state dip=RECORD:STATE route-back=RECORD` and `node-setting confirm before|requested` call these
APIs. `ProbeCommissioning` keeps the baseline of the last released new setting (`recordedNodeBaseline`) for the
restore, in RAM only: after a host restart nothing is recorded and a restore is refused. A restore never replaces
it with another value; releasing a restore that ended STORED retires it (`nodeBaselineRetired`, 2026-12-11), and
a failed or uncertain restore keeps it. An application that ends the helper can keep that baseline for the same drive and hand it to the next idle
helper with `adoptNodeBaseline`. Adoption checks exactly the restore's drive facts (the same bus, and the drive at
the node the baseline was read on or at the node its setting requested), and the restore checks them again. The
S2 bench console keeps one per wire node. It checks the axis and binding generation before automatic
adoption. A replacement at the same address cannot inherit a restore. An answered confirmation can
carry the original baseline to the selected successor. The helper can then be released
(`BenchConsole::keptBaseline`, described in `examples/s2_bench/README.md`). The terminal record reports
`restore`, `dip_state`, `node` and `baseline_raw`.

### Confirming a node setting

Use one isolated, released peer with an independently checked identity, photographed switches,
a spare address and a demonstrated route back. The measured product fields do not distinguish
two identical drives. Keep other producers quiet. Record both SDO identifiers, the original
write terminal and each result. A confirmation never switches routes or issues a write.

1. For a held terminal at node 1, `node-setting confirm before 500` reads 2203 on
   `601/581`. Each accepted slot starts a session operation with its own deadline in
   milliseconds, even after the write deadline. At most two slots total, including
   unanswered, expired or cancelled ones. Either slot may be reserved for the new route.
2. To check a requested 5, release the delivered console results by operation ID. Keep
   this console running. It retains one terminal setting, including the original uncertainty
   and consumed slots. A new setting supersedes it. On the S2 disarm the old axis and
   release its bench record first. Check that the baseline kept the console open.
3. Use `nodes rebind 1 5` on the attached runtime table. This retires the idle old
   session and binding locally. If old traffic, conflicts or an unconfirmed download
   prevent retirement, stop here. Neither a quiet wait nor releasing the result settles
   an uncertain write. Do not remove and recreate the entry or scan for an answer.
4. Select `useaddr 5` and establish the new axis session on the same slot. Run
   `read identity` separately and release its result. Check it against the isolated
   specimen. Then `node-setting confirm requested 800` admits one upload on `605/585`
   only with a fresh matching product on that binding. The timeout also bounds identity
   age. A table removal, a change of product or a different axis cannot continue the write.
5. Check the returned raw value even when the route answered. A reply with a different
   value leaves the mismatch visible. Releasing an answered confirmation carries the
   original baseline to the new helper for an explicit restore. Recheck the old route
   and identity separately after restoration. Stored value, responding peer and cold
   activation remain separate facts. Restoring zero has no requested route.

On the [10 December bench](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261210-attended/README.md#open-items),
node 1 still answered with a stored 5 when the DIP selected 1. With SW1–5 OFF,
the request for 5 timed out. The watches saw heartbeat `705 7F` but no SDO
reply identified the drive at 5. Activation timing and any intervening boot
remain unknown. After the power cycle, node 1 returned `2203=0`. Keep the
uncertain write and verify the intended peer before using a new route.


## Shared console requests (prompt41)

[Exact command grammar and prerequisites](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/cli_contract.md#explicit-reviewed-commissioning)
now connect the existing native communication, persistence and narrow TPDO1
contexts through `ProbeCommissioning` and the sole owner. The console does not
construct review records, grant unqualified reads or choose another route after
silence. Host `host SLOT` / `useaddr NODE [SUBAXIS]` selection remains separate
from native `2203`, heartbeat and PDO mutation. The three-field
`motion-profile` record is not a full factory-recovery backup.

The helper shares the session, live target and selection with the motion helper. An RPDO setting, a node
setting's readback, a heartbeat confirmation or a TPDO1 readback moves an idle session in place, on the same
reservation, to the next configuration epoch (`ProbeCommissioning::followOwner`). A busy session is left
behind while the owner advances alone. On its next `service`, an attached `ProbeMotion` follows exactly that
one step with no traffic. It keeps units, origin, soft limits and the reference generation, clears the
position witness and forgets the named prerequisites, so the next motion command reads again. Old results
keep their old epoch. A boot-up, a session left behind, a closed and reopened session, a second step or
another binding is not followed, and motion stays refused until the axis is opened and attached again. The session's in-place
follow also drops its acknowledged controlword history, so a normal stop is refused until a controlword
is acknowledged again, and a fast stop is only the uncertain best-effort `000B`
([console contract](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/cli_contract.md#finite-motion-and-actions-prompt-42)).

Since prompt 57 `persistence save parameters` with nothing armed prepares its
own context: `ProbeCommissioning::startPersistence` reads identity,
STATUS/MONITORS and `MOTION_PARAMETERS` through the session, prepares the save
with the library's default guards (none) and requests it, under the command's
cutoff; the result names the guards that were off. `persistence restore factory
settings` with nothing armed keeps the restore's backup guard, which the console
cannot name, and is refused before any read; a restore needs an armed context
with its backup record, or `persistence restore factory settings without-backup`,
which clears only the backup guard bit and keeps every other guard of the plan. A factory restore is refused
before any download unless the MONITORS read reports 2100 released (fix round f2). A failed prerequisite read or a
refused preparation ends the command as `PERSISTENCE_PREPARATION_FAILED` with
nothing written.

Arming is explicit application code over actual public preparation. It copies a
finite native plan, requires its exact preparation time/cutoff and current
reservation at request, then preserves every original acknowledgement/partial
prefix and unknown effect. Readback needs actual local TX retirement and owner
configuration migration; a missing grant or failed migration cannot reinterpret
a previous acknowledgement as untransmitted. Original persistence outcome and
independent verification stay separate. Default firmware supplies no broad review
or permission. Physical configuration, power cycling and qualification remain
separately recorded bench procedures.

## Startup verification recipe

The optional [checked startup example](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/firmware_examples.md#checked-startup-application-settings-and-reset-history)
uses explicit finite PROBE and IDENTITY scans followed by typed state, configuration,
ramp, DI and PDO-map readback. The application compares its table against the observed
product and raw fields, including 1017 as found. A silent node is still probed; no
response, unresolved channel, identity mismatch and configuration mismatch are separate
report outcomes. Startup does not apply a configuration. Use existing reviewed
commissioning commands independently, and repeat the check after verified changes.
