# Application CAN owner contract

The [shared native application](native_application.md) now layers explicit typed
reads and bounded platform I/O over this same owner. It leaves terminal service
results available for inspection until explicit advancement/release and provides
no additional CAN receive path.

The working application owner is
[`MotorControlCANOwner::CanBusOwner`](../adapters/owner/CanBusOwner.h),
implemented in [CanBusOwner.cpp](../adapters/owner/CanBusOwner.cpp).
It schedules copied CANopen SDO work from existing typed reads/settings, routes
all ingress once and retains immutable results. It provides reserved urgent
admission, explicit cancellation/invalidation and bounded host/controller
recovery. It is application code, excluded from the installed/exported core.
Cached communication health, statistics and bounded diagnostic copies are
implemented in [CanBusDiagnostics.cpp](../adapters/owner/CanBusDiagnostics.cpp).
The owner imports no motion context. `AxisSession` composes actual profile stop
and finite motion work above it. A service cutoff may be earlier than its
operation cutoff, never later: prompt35 bounds mode/parameter/enable work by
stop due while reserving the unchanged operation deadline for stop settlement.
At the earlier cutoff the same retirement/uncertainty rules apply; no queued
start is granted the remaining stop budget. See the [velocity contract](velocity.md).

The [offline consumer](../examples/owner_preview/README.md) needs no controller
or SDK. The [independent tests](../test/can_bus_owner_test.cpp) exercise two nodes,
multiple producers, passive events, public typed reads and an actual confirmed
loop-setting sequence. The [recovery suite](../test/can_bus_recovery_test.cpp)
adds external pending queues, missing adapter hooks, cancellation timelines and
two abstract vendor-profile bindings through that same backend. Host fixtures
do not qualify a drive. Prompt 23's owned software is complete. Q20 remains an
inherited device-evidence gate; the DEC-1 accepted read list is a project risk
acceptance, not proof of non-consuming reads. It does not reopen completed owner
software scope under the usable-prerequisite rule.

## One storage table

An application resource container owns one stationary `SdoClient`, controller
and `CanBusOwner`. The owner borrows that same idle adapter and copied `Transport`
callback bundle for its lifetime. All admission, receive, TX and terminal
progression passes through this owner. Do not independently drain controller RX
or use the adapter's admission/TX methods as a parallel path. Configure native
routes, map evidence and observers before scheduling, or in the same cooperative
context while idle. There is no global registry, allocation or task.

The adapter's existing storage remains authoritative for every channel, node,
NMT/liveness fact, EMCY record and PDO map/sample. Owner reservations copy the
identity they exclude; they are not another current node table. `collect` copies
the entire native terminal into the already reserved owner slot and immediately
releases native result storage. An older unread owner completion therefore
cannot monopolize a service channel.

Capacities marked N follow the application's capacity set (next section); the values in
brackets are the defaults, which keep the earlier two-channel layout.

| Storage | Capacity | Authority/lifetime |
| --- | --- | --- |
| Service channels / physical-node anchors | `SdoClient::CHANNELS` = N [2] | One active native request per actual channel; explicit routes and shared node anchors |
| PDO wire routes / raw network history | `PDO_ROUTES` [8] / 4 | Actual map/sample qualification and FIFO/drop policy remain [service contracts](canopen_services.md#one-owner-independent-sample-provenance) |
| Logical-axis reservations | `SEQUENCES` = N [2] | One per channel binding. Span operations and service gaps; exclude the same logical axis or physical node across all its SDO channels |
| Ordinary request/results | `REQUESTS` = max(6, N + 4) [6] total | Queued, active and unread terminals share ordinary slots; admission reserves result storage before TX |
| Urgent request/result | `URGENT_REQUESTS` = N: 1 separate slot per channel | Ordinary work cannot use it, and one axis's unread result cannot block another's. Urgent work uses an existing reservation; a best-effort stop or drain marker needs none |
| Recovery result | 1 separate slot | Pending or unread recovery blocks another recovery independently of request/result pressure |
| External TX tracking | One per SDO channel, plus one each for NMT, SYNC and RPDO | Tracks the handoff and epoch through its final report, proven retirement or successful controller recovery. Includes cleanup aborts. The TWAI adapter has its own shared slot limit. |
| NMT request/result | 1 separate retained slot | Explicit manager intent; TX outcome and observed network transition remain independent |
| Raw request/results | 4 separate retained slots | Three ordinary slots and a dedicated exclusive stop slot. A terminal with outstanding TX keeps its slot until local retirement. |
| Producer identities | `PRODUCERS` = max(4, N + 2) [4], numbered 1..PRODUCERS | Cyclic eligible-producer selection, independent of CAN node/subaxis or motor kind |
| Active associations | N [2] slot indexes/native handles, one per channel | Refer to existing channels and canonical result slots; no second client or node state |
| Binding health | At most N [2] channel-associated records | Cached logical-service totals, failure streak, timestamps and communication projection; protocol state stays in the adapter |
| Owner diagnostic history | `TRACE_CAPACITY` 24 complete copied records | Oldest-first pull; overflow replaces the oldest copy and increments `traceOverwritten`; independent of authoritative RX and retained results |

When a transport proves retirement after RPDO submission, no future report
can arrive for that frame. If no terminal exists yet, the owner records
`TRANSPORT_ERROR` with transmission possible and unconfirmed. A queued
frame that never reached submission retains its earlier deadline or
invalidation result. If retirement fails, the original handoff stays
tracked for its report or controller recovery.

A rejected direct RPDO handoff without proof of non-submission retains
`TRANSPORT_ERROR` and possible delivery. A definitely unsent rejection
retains `REFUSED`. An affirmative controller report takes precedence over
a contradictory unsent flag. [Remote start withdrawal](sync.md#buffered-rpdo-starts-remain-gated)
is a separate requirement that survives local retirement.

`OwnerResources::rpdoPending` describes an unfinished request.
`rpdoTxPending` covers the external handoff even after result release.
`txExpired` includes expired RPDOs still awaiting local retirement.
The owner checks a shared raw identifier plan against outstanding RPDOs
at activation and checks new RPDOs against the active plan. The
application still owns the inventory of other nodes' custom routes.

Two channels for one physical peer are synthetic ownership contrasts, not a
claim that Lichuan provides a second server. The retained
[prompt-6 proof](../experiments/api_ownership/README.md) stays test-only; its
one-channel bridge, three slots and urgent prototype are not this owner.

## Raw protocol domains

Use one protocol per interface by default. `activateRawDomain` installs a
copied `IdentifierPlan` for one application protocol. A plan describes up to
eight disjoint inclusive ranges, each with a wire format and optional
broadcast designation. A shared plan requires a nonzero application review
of every device's receive and transmit identifiers, broadcasts and handling
of the 11-bit versus 29-bit format. Supply up to 2,048 `IdentifierRange`
claims covering all additional CANopen device-side routes on the fixture.
The owner checks these claims and its loaded CANopen routes. An overlap, a
restricted standard ID or a format-blind device refuses activation.
Deactivate the domain before changing route configuration and review the
new setup before reactivating it. Shared mode refuses NMT reset, standard
COB-ID writes and Lichuan `2203` and `2300` writes, which can change or reload
the actual communication settings. An accepted CANopen boot-up or controller
loss or recovery invalidates the shared review. Raw admission and delivery
stop until the application releases retired results, deactivates the domain
and installs a fresh reviewed plan.

An exclusive plan uses the entire 11-bit identifier space. Activation needs
an interface free of CANopen bindings, configured channels and routes,
armed producers and unfinished CANopen handoffs. The owner then refuses
CANopen configuration and transmission on this interface, including before
the first application protocol binding. This allows a protocol with a
broadcast on `0x000` to run on its own interface.

One bounded dispatcher calls the raw receive callback with the original
`ReceivedFrame` and supplied processing time. Copy the capture time or
bounds and any retained frame data before returning. Shared dispatch settles
CANopen first. The callbacks run in the owner context and cannot reenter it.
Controller callbacks report bus-off, recovery and availability with the
owner epoch. Each protocol owns its own evidence invalidation.

`admitRaw` copies the frame and an absolute deadline. There are four slots,
including one reserved for an exclusive-domain stop. CANopen stops precede
shared raw frames, which precede ordinary SDO work. In exclusive mode an
admitted stop supersedes earlier ordinary raw work. Locally retained work
can be retired before submission. A handed-off frame without a matching
completion or proved retirement can still transmit. `rawResult` retains
that uncertainty and refines local evidence when a late report arrives.
The recorded handoff time and completion bounds use supplied owner time.
Local confirmed TX establishes only transmission. The owner never resends
a raw frame. Release each retired result before `deactivateRawDomain`.

## Capacity set

The installed core has no axis, node or channel capacity. The adapters and examples take
theirs from one header, [Capacity.h](../adapters/canopennode/Capacity.h), whose
compile-time defaults reproduce the two-channel layout byte for byte:

| Macro | Default | Checked range | Sizes |
| --- | --- | --- | --- |
| `MOTORCONTROLCAN_SDO_CHANNELS` | 2 | at least 1; channels + requests at most 255 | `SdoClient::CHANNELS`, and with it `SEQUENCES`, `URGENT_REQUESTS`, `TwaiAdapter::TX_CAPACITY` (N + 2) and the `ProbeApp` sessions |
| `MOTORCONTROLCAN_OWNER_REQUESTS` | max(6, channels + 4) | at least 1 | `CanBusOwner::REQUESTS` |
| `MOTORCONTROLCAN_OWNER_PRODUCERS` | max(4, channels + 2) | 1..255 | `CanBusOwner::PRODUCERS` |
| `MOTORCONTROLCAN_PDO_ROUTES` | 8 | 1..255 | `SdoClient::PDO_ROUTES`, independent of the channel count |
| `MOTORCONTROLCAN_DISCOVERY_TARGETS` | min(channels, 2) | 1..channels, at most 28 | `DiscoveryPlan::CAPACITY`; larger scans run as several plans |

`static_assert` refuses values outside these ranges, including the 8-bit slot indexes
(`RequestId::slot`, `SequenceId::slot`, `SdoRequestId::channel`). `NETWORK_HISTORY`,
`TRACE_CAPACITY`, the per-turn limits and the TWAI RX ring stay fixed: they bound one
turn's work or one diagnostic history, not the number of axes.

One program uses one capacity set across the library and its consumers.

- With CMake, configure the bus library using the cache variables of the same names, for example
  `-DMOTORCONTROLCAN_SDO_CHANNELS=8`. Consumers inherit the built values through the
  installed `MotorControlCAN::CanopenNode` target. Leave derived options empty for their defaults.
- ESP-IDF's `MotorControlCANBus` component declares the capacity menu and exports the selections
  as public compile definitions to its dependent components. Set an optional derived count to
  zero to keep its default. [Capacity options](../adapters/canopennode/Kconfig.capacity)
- PlatformIO applies environment-wide `build_flags` to the libraries and application.
  Eight channels require `-DMOTORCONTROLCAN_SDO_CHANNELS=8`.

Every unit that includes the header references the link tag
`CapacityLinkTag<channels, requests, producers, PDO routes, discovery targets>`, and
`SdoClient.cpp` defines only its own set. A unit compiled with other values therefore fails
to link with an undefined reference that names its own set, instead of running with two
layouts of one object. The supported S2, S3 and Linux ELF builds retain the reference
with section garbage collection enabled. Each Xtensa firmware image retains one read-only
pointer per capacity set. On other toolchains, use consistent build flags across all units.

The application still owns placement: every sized object is caller-owned, so a larger set
can live in static internal RAM or in a block reserved at startup. A capacity is a storage
count, not a timing qualification:

- The TWAI adapter submits at most one SDK frame per service turn. Stopping N axes needs at
  least N turns to hand off, plus each channel's in-flight exchange.
- Owner CPU per turn grows faster than N. On the host (x86-64, MinGW GCC 15.1, `-O3`),
  one `service()` turn with every ordinary and urgent slot queued and one exchange in
  flight per channel took 0.5 us at N = 2, 4.7 us at N = 8 and 183 us at N = 32 on
  2026-11-12. About 95 % of that was the expiry scan each channel's transmit attempt
  repeated. Since the TX scan skips empty channels (see the service turn below) the same
  turn took 2.3 us at N = 8 and 27 to 36 us at N = 32 (2026-11-19); each remaining expiry
  is still O(N²). `capacity_n32` prints its own measurement. No target figure exists yet;
  measure `maxServiceGapUs` on the board before relying on a large N.
- Bus time, CANopen node IDs 1..127 and the per-turn limits above stay real limits.

## Binding timing

`MotorControlCAN::TimingPolicy` in `Timing.h` defines host defaults.
`CanBusOwner::timing` reads one configured binding. `setTiming` validates
the binding and policy for subsequent work. An admitted request carries its
own timeout and operation deadline state. Direct service callers can supply
`ReadOptions::responseTimeoutUs` explicitly.

The default response timeout is 100,000 microseconds. The supported range is
1 through UINT32_MAX microseconds. Prompt 56 measured TX done to the next RX
at 0.15 to 0.26 ms, and a mean read of 4.22 ms including host service on the
event-woken S2. The default allows contention and scheduling delays.
[Throughput measurements](reports/prompt_56.md)

One timeout covers queueing, staging and waiting for TX handoff together.
Handoff starts one reply timeout. An earlier operation deadline wins at
every phase, including equality. `serviceBudgetUs(timeout)` widens before
doubling for reservation calculations. Processing timeout after possible
transmission retains the effect evidence. Outstanding driver TX must retire
before reuse of that channel. Independent nodes remain serviceable.

The six observation-age guards default to off. A positive cap is inclusive
and applies to the earliest required component. A positive `stopAgeUs`
must cover five complete service budgets at the selected response timeout.
`setTiming` checks both values together on every change. Heartbeat consumer time and
controller TX retirement keep their own clocks. The default move estimate
multiplies travel plus both ramp times by 200 percent and adds 5 seconds.

## Admission and lifetime

`beginSequence(binding, producer, nowUs, id)` reserves actual configured identity.
It rejects aliases of the same logical axis or physical peer, stale node epochs
and any quarantined peer channel. It never configures a drive or discovers nodes.
The reservation survives waits, released requests and operation boundaries.

`beginOperation` selects a strictly increasing nonzero operation and either
a fixed exclusive deadline or an explicit `noDeadline` state with zero
deadline time. Each service retains its own finite cutoff. The operation
requires no nonterminal request in that reservation;
older retained terminals remain inspectable and unchanged. Continuous exclusion
spans prerequisite reads and later settings while each operation can restart
step numbering. `admit` validates exact route,
epochs, current service eligibility, operation, deadline, size/direction and
increasing step before copying all input. Rejection changes neither output ID
nor queued work/reservation/time.

`RequestId` and `SequenceId` contain the stationary owner, fixed slot and a
nonwrapping serial. `RecoveryId` contains the owner and its nonwrapping serial.
One counter issues all three; exhaustion rejects new issuance.
Constructor `lastIssued` permits an explicit application serial seed, not wire
freshness or reconstruction of old handles. Never use a handle after its owner
is destroyed/reconstructed. Operation IDs remain caller supplied.

`result(id)` is non-consuming and null while pending or for foreign/stale IDs.
The first terminal is immutable until `release(id)`. `releaseSequence` separately
refuses while any associated request/result remains occupied. No unread result,
including uncertainty, is evicted to admit another request.

`Completion.admittedUs` is owner admission. `Completion.service.admittedUs`
remains actual native admission. Full transfer bytes, native node epoch,
unsigned abort, reply and effect evidence survive copying. Queued local failures
produce consistent native failure evidence without claiming transmission.

### Finite unknown-effect upload experiments

An explicitly reviewed scalar write uses `authorizeDownloadExperiment` with one
exact 1–4-byte payload. Upload and download grants share the existing one-use
slot and increasing review serial; each copied intent includes the direction,
payload, route, operation/step, lifecycle epoch and immutable time budgets.
The grant is not a production profile capability or service confirmation.
`clearUploadExperiment` clears either unused grant; admitted work still needs
explicit owner cancellation. The current bench uses fixed heartbeat and TPDO1
procedures, with retained partial effects and no replay or automatic rollback.

The application may install one exact
[`authorizeUploadExperiment`](canopen_services.md#one-use-experimental-upload-grants)
grant on the borrowed adapter in this same serialized context. It then submits
the copied `BusRequest` through ordinary `admit`; the grant creates no competing
receiver, sender or service loop. Owner reservation, current binding/node epoch,
increasing operation/step, deadlines, result capacity and controller eligibility
still apply. An altered object, route, size policy, effect policy or budget
cannot use the grant. Native admission consumes it once. An unused grant can be
withdrawn independently; ending the experiment also requires explicit owner
cancellation of any pending request and retention of its terminal.

Experimental permission remains `UNQUALIFIED`. A successful exchange records
the raw service observation and possible effects without creating channel
confirmation or service qualification. It cannot authorize another upload,
download, implicit recovery or automatic retry. Existing qualifications remain
independent. Unknown effects on successful uploads and execution uncertainty
after a submitted failed/interrupted upload survive the owner completion copy.

`SdoUploadSize::EXACT` remains the production default. Typed read and map-readback
consumers reject `SERVER_INDICATED` completions. That experimental policy gives
an upload a fixed capacity and retains the actual successful byte count; it
does not substitute an observed count for a reviewed object width or native
meaning. Neither an EDS width disagreement nor a raw successful read silently
changes profile metadata or read-effect policy.

The bench-only [`RawEvidence`](../examples/s2_bench/RawEvidence.h) collector
reserves one operation and producer through this owner, grants/adopts at most
one next fixed-inventory upload per collector turn, and copies ordinary owner
diagnostics and immutable completions. Service the owner first and collector
second; do not drain diagnostics, clear statistics or run `DeviceEvidence`
concurrently. A preceding accepted TX awaiting its final controller report
delays the next grant within the original deadline. Failure or evidence loss
stops further field admission without replay. A bounded post-terminal cleanup
tail remains separate from frozen terminal facts, and release waits for local
handoff/cleanup retirement. This application collector supplies no typed
interpretation, drive mutation or qualification shortcut.

`DeviceEvidence::requestExperiment` retains external review references for its
typed finite plan. Those references alone do not install an adapter grant or
establish the configured fresh-session premise. Both collectors remain subject
to the actual service admission rules and separate fixture authorization.

## Scheduling and time

The [counter-zero handoff](fault_reference_actions.md#coordinate-withdrawal-and-owner-synchronization)
withdraws application coordinates at possible trigger TX. Its ordered writes
retain the old wire epoch; after their results and external handoffs retire,
`advanceConfiguration` synchronizes the already advanced application epoch for
readback. The configuration invalidation callback must not increment the axis
again. Failed/uncertain prefixes remain retained, with no automatic final-zero
cleanup or channel reopening.

The [Lichuan stop handoff](stop_actions.md#owner-handoff-and-retained-interruption)
uses these same methods and reserved slots. `beginUrgentOperation` retires obsolete
unsubmitted work and leaves in-flight work to settle; `admitUrgent` alone preserves
FIFO and does not withdraw later queued work. Preserve the original terminals and
consume the application's prior controlword eligibility when the stop may transmit.
A new operation ID cannot make old `000F` evidence current again.

All time is supplied nonwrapping, nondecreasing monotonic microseconds; zero is
valid. No clock is acquired. Overall deadlines are immutable. Owner queue delay
counts against the first-frame queue budget: dispatch passes its original cutoff
to the adapter without modifying the copied transfer. Per-frame response/segment
budgets stay clamped to the same overall deadline. No polling or unrelated
traffic renews it.

The queue cutoff (admission time plus the response timeout) counts while work waits for a
turn with TX budget. An application that admits after its owner turn therefore hands that
work off before its next scheduled turn, or a response timeout shorter than its turn interval
ends the work `QUEUE_EXPIRED` unsent. The examples run a dispatch-only turn for this:
`ProbeApp::dispatch` (only `tx` and `starts` nonzero) at the owner's own last time, which
is valid because time is only nondecreasing. It moves no cutoff, and work admitted at that
time cannot expire in it. `ProbeApp::service` does this itself when its sessions or read
admitted work, and `FirmwareProbe::dispatchAdmitted` ends each firmware pass with it and the
adapter's promote when the owner's resource counts show SDO, NMT, RPDO or SYNC work admitted
since the pass's owner turn. For a new RPDO the firmware samples the clock again because
admission leaves the owner's time unchanged. A missing clock prevents dispatch and a
reached cutoff ends the RPDO unsent. An idle pass runs no extra turn. A dispatch turn receives nothing. A
boot-up or EMCY frame that reaches the receive queue after the pass's receive step is
processed by the next full turn, as if it had arrived just after that transmission. A route's
EMCY fence before a trigger therefore covers frames received up to the pass's owner turn.
Work already handed off follows the usual uncertainty rules.

| `ServiceBudget` | Per-turn maximum | Zero behavior |
| --- | --- | --- |
| `rx` | 8 receive callback calls, stop on empty | No controller receive calls |
| `events` | 8 actual TX-report callback calls, stop on empty; nonzero also permits at most one retirement attempt per channel | No report or retirement callbacks from `service` |
| `tx` | 2 controller enqueue attempts, none replayed | No enqueue and no new dispatch |
| `starts` | 2 new native admissions, also needs TX budget | No new native admission |
| `recovery` | 1 recovery poll, regardless of a larger nonzero value | No recovery poll; recovery deadline still expires |

Larger requests clamp to these bounds. With every budget zero, bounded native
progression, deadline expiry, invalidation and result collection still execute.
Passive events continue during active or unresolved SDO work whenever the
application supplies RX budget. Diagnostics never acquire another receiver.

Each turn settles deadlines, progresses an explicitly requested recovery within
its budget, takes controller reports, routes RX, retires invalid external
handoffs, then services staged frames and eligible new requests.

The staged-frame scan tries only channels with a frame staged, then runs one expiry before
the resync step, new-request selection and the adapter's later promote. Expiry never stages
a frame, so a skipped channel could not have sent; every handoff still runs its own expiry
first, and so does the transmit after each new admission. The post-scan expiry also sees a
refusal on the last channel the scan tried. Work it invalidates therefore ends INVALIDATED
in the same turn, with that turn's time, instead of at the next turn's first expiry. A frame
already handed over for a reservation that refusal invalidated then fails the adapter's
`canTransmit` recheck and is withdrawn before SDK submission. The current admission rules
leave no such peer frame reachable: one physical node holds one reservation, a peer stop
waits for live peer work, and markers and cleanup aborts exist only on unresolved routes,
which already invalidate peer reservations. Best-effort stops keep their eligibility and
outcome. Returning from `transmit()` before its expiry when nothing is
staged was rejected: a refusal's effect on a peer would then wait for a later channel with
a staged frame, a new admission or the next turn, up to one turn late.

Producer selection cycles 1..PRODUCERS, skipping
busy/ineligible channels; earlier nonterminal steps in the same sequence retain
FIFO order. Reservations do not block other nodes or passive delivery. Sequence
order is not a success dependency: dependent work is admitted only after its
caller has checked/advanced the prior result.

All scans and callbacks have fixed bounds: `TOTAL_REQUESTS` request slots,
`SEQUENCES` reservations and `PRODUCERS` producers per selection (eight, two and four
with the default capacity set). Selected-stack progression retains its
existing bounded per-channel calls and 32-byte FIFO drain. These are source work
bounds, not measured board service gaps.

## Copied TX and receive-time responsibility

`Transport` callbacks borrow a stationary application/controller context and run
synchronously without reentrancy. `receive` and `takeTxReport` publish complete
copies. A valid ingress frame enters normal PDO/network/SDO routing once.
Only afterward may `observe` inspect a call-only copy; it cannot consume a frame
or release/admit owner work. Unknown identifiers stay diagnostic traffic.
Rejected malformed/future-capture frames also reach this raw diagnostic callback;
its copies are not qualified evidence and cannot publish typed cache observations.

Capture time is present only when externally qualified. Unknown capture remains
unknown; processing time is never substituted. `ReceivedFrame.controllerEpoch`
must be stamped when the adapter captures ingress, before any local queue. It
must never be replaced with the current epoch on dequeue. Old-epoch traffic
reaches only the optional raw observer. Source-time, binding/map/epoch
validation and same-ID/same-DLC PDO ambiguity rules remain in the
[service contract](canopen_services.md#passive-network-events-and-node-lifecycle).

`ReceivedFrame` may instead carry `receiveBoundsKnown` with inclusive
`receivedEarliestUs`/`receivedLatestUs`. Exact and interval flags are mutually
exclusive; reversed/future intervals are rejected before normal dispatch and
remain raw diagnostics. Network freshness uses the oldest possible ingress,
while definite expiry uses the newest. Bounds do not establish SDO correlation
or PDO route retirement. The pinned TWAI shim defers future-upper-bound entries
until the adapter's accepted service cutoff reaches them; it never clamps or
relabels their timestamps. See the [source proof](adapters/twai_receive_time.md).

For a staged first download, optional `beforeTransmit` validates application
prerequisites and notifies the actual settings or stop-action context before possible TX.
It runs once per download request, never for cleanup aborts. It performs no
operation stepping, I/O or reentrant owner call. `nextTx`, exact-token
`canTransmit` and one-shot `transmit` then run in the same cooperative turn
without receive interleaving. Failed enqueue is not retried.

The transport-level hook is optional for a native application, but the firmware
assembly now requires an explicit dispatcher for ordinary downloads. Missing or
unmatched work closes `PREFLIGHT_REJECTED` before controller enqueue. The shared
bench dispatcher matches owned sequence/transfer/payload/policy, then invokes the
concrete workflow's notice and preflight. Construction of another helper cannot
replace it. The best-effort stop exception remains separate. This once-only
boundary does not promise repeatable application preflight during deferred SDK
promotion; native service eligibility is still checked there.

New communication PDO/2203 uploads and heartbeat confirmation set
`requireUploadReview`. Their exact one-use acquisition grant is required even on
a confirmed SDO channel; confirmation of serviceability never qualifies read
effects. See [commissioning](commissioning.md#explicit-communication-commissioning)
for the typed workflow and configuration/retirement ordering.

A turn receives before it transmits, so an EMCY received in a turn does not by
itself stop a download queued earlier from leaving in that turn. An application
that withdraws motion on a fault decides the fault itself (the S2 bench: a
nonzero EMCY code since its per-node baseline) and passes that fact through
`beforeTransmit`, as `AxisSession::preflight`'s `driveFault`, so that the
download is refused unsent. A frame already handed over settles as evidence.

The transmit callback now has signature
`bool transmit(void*, const Frame&, TransportTxId, uint32_t controllerEpoch)`.
`TransportTxId::Kind` distinguishes an exact SDO request/frame ID from an NMT
request ID. `sameTransportTxId` compares the active identity only; reports for
another kind, generation or controller epoch cannot settle pending work.
The final argument identifies the local enqueue epoch. True means enqueue
acceptance only; false conservatively permits uncertain acceptance, closes native
work as a transport failure and is never an instruction to retry the same bytes.

Controller acceptance is separate from actual transmission. `takeTxReport`
supplies the exact native request/frame token and its original controller epoch.
Both positive and negative reports must prove this exact frame cannot transmit
later. A positive report additionally proves actual TX/ACK and calls `confirmTx`;
a stale report cannot affect a newer segment. One external frame per channel,
including a cleanup abort, must settle before another handoff on that channel.
A protocol reply may settle service before its controller report; later reports
never rewrite the retained first terminal. Queue acceptance, CAN ACK and SDO
confirmation are not drive acceptance or motion completion.

When an external handoff becomes ineligible, `retire(context, id, epoch)` may make
one bounded attempt to prove the frame cannot leave any local SDK/controller
queue later. A successful retirement preserves possible earlier effects. A
missing or unsuccessful retirement leaves the affected channel blocked; other
channels and ordinary receive dispatch remain available. There is no hidden
retirement retry. An exact final report or explicit successful whole-controller
recovery supplies the other settlement paths. These are application adapter
obligations, not a guarantee about an unimplemented SDK or controller port.

The same owner exposes `admitNmt`, `cancelNmt`, `nmtResult` and `releaseNmt`.
Service hands off at most one explicit NMT frame within the ordinary TX budget,
using the same transport, RX dispatcher, retirement and controller-report path.
A pending or unretired NMT handoff blocks dependent SDO work for its addressed
node, or all local nodes for a broadcast; unrelated addressed-node traffic
continues. Releasing a terminal does not retire a potentially transmitting frame.
Late reports can retire that frame but cannot rewrite its terminal outcome.
NMT results are manager-service facts, never a motor-stop or enable result.

## Cancellation, observations and channel uncertainty

`admitUrgent` validates and copies the same native work as `admit`, using the
urgent slot of its channel: `TOTAL_REQUESTS = REQUESTS + URGENT_REQUESTS`, and
`URGENT_REQUESTS` is `SdoClient::CHANNELS`. The slot belongs to the channel, not to
a node number or to a reservation index. One channel cannot take another's slot,
and an unread urgent result on one channel leaves the others free. The next urgent
admission on the same channel returns `RESULTS_FULL` until that result is released.
It reuses the axis's existing reservation, one per channel; there is no extra urgent
axis reservation. Ordinary request/result pressure cannot consume these slots, but route
validity, result lifetime and the same-sequence FIFO still apply. Eligible urgent
work gets the next safe dispatch opportunity. It neither preempts an active request
nor cancels earlier intent. An occupied or quarantined channel does not become free
through urgency.

`beginUrgentOperation(id, operation, deadlineUs, nowUs)` starts a new operation on a
live reservation. Queued work that has not reached the transport ends with an
explicit no-TX result under its own identity, while work in flight is left to settle:
cancelling it could quarantine the route, and its reply is still evidence. New work
waits behind it on the FIFO. The operation number must increase, and the deadline is
immutable and independent of the old work. Old results stay readable by `RequestId`.
A quarantined route refuses the call. `findSequence(binding, output)` gives a
producer that does not hold the reservation its identity, and fails on an unknown
binding, an invalidated reservation or a quarantined route. A later `beginSequence`
takes a free slot first, then reuses the slot of an invalidated reservation with
nothing live. Its old `SequenceId` stays invalid and retained results stay readable.
`releaseSequence` on that old identity returns true and changes nothing, because it
no longer holds anything, so its holder can finish. Retired urgent work keeps its
channel's urgent slot until released, and a server abort of old in-flight work ends
queued steps of its own operation only.

### Best-effort stop route (DEC-2)

`admitBestEffortStop(transfer, nowUs, output)` is the one transfer allowed outside
any reservation and on an unresolved route. It takes only the `6040:00` U16 download
of `000B`, and packet 7 owns the action that calls it. The route exists so that a
stop can still be tried after a lost reply, and it claims nothing about the stop:

| Case | Result |
| --- | --- |
| Other object, word, width, direction, `requirePreOperational`, zero identity or timeout, or an expired deadline | `INVALID`, no slot used, whatever the channel is doing |
| Bus-off or recovery | `INHIBITED` |
| Known `STOPPED` or an outstanding NMT action on the node; a boot-up alone is not one (backlog S64) | `NMT_BLOCKED` |
| An earlier handed-off frame on the channel that can no longer leave and is not yet retired | `ROUTE_BLOCKED` |
| Exhausted node | `INVALID_BINDING` |
| That channel's urgent slot holds other work or an unread result | `RESULTS_FULL`. The stop never displaces anything. Read and release that result, or cancel and release queued work, then admit again |
| Work in an ordinary slot live on the channel or a peer channel of the node | Admitted, waits for it to settle; every rule rechecks at dispatch. No new peer work starts meanwhile |
| Its queue budget ends while waiting | `QUEUE_EXPIRED`, no TX. Size it for the settling time |
| Controller reports the TX | `SdoOutcome::UNCONFIRMED_SENT`, execution unknown |
| No report by the deadline | `TIMEOUT`, effect still possible |
| Never submitted by the deadline | Terminal, no effect possible |
| Boot-up before submission | Invalidated, no TX |

It is submitted at most once. It skips the `beforeTransmit` guard, because that guard
consumes a sequence's controlword eligibility and this request has no sequence. A
frame arriving during it, including an identical `60 40 60 00`, is retained. It cannot
retire the handoff, qualify the route or refresh service evidence: classic SDO has no
transaction tag, so that frame may answer the write before it. The route ends
unresolved, and ordinary work stays blocked until a drain marker settles it.
`UNCONFIRMED_SENT` is not a stop result. It says one frame left the controller. An
independent physical stop stays mandatory.

`cancel(id, nowUs)` closes only that request. Unlike RS owner sequence
cancellation, it does not revoke the reservation or cancel its other queued
requests. It performs no receive or unsent-work progression. `Cancel::CANCELLED`
means cancellation won locally; external retirement and possible drive effects
remain independent. `ALREADY_TERMINAL` preserves earlier completion/expiry;
`INVALID` rejects a foreign/stale handle, backward time or reentrant call.
Use `invalidate(sequence, nowUs)` to revoke a reservation and cancel its pending
group, or `invalidateProducer(producer, nowUs)` for all that producer's
reservations/work. Both retain earlier terminals and perform no drive reset.
Cancellation, invalidation and controller-state reports may also attempt bounded
external retirement, at most once per channel. Local cancellation is not a motor
stop.

Processing-time expiry wins at the inclusive cutoff before receive or cancel.
An earlier qualified capture timestamp delivered after closure may update the
separate raw observation, but cannot rewrite a timeout, cancellation or another
terminal. A service already confirmed before cancellation stays confirmed.
This preserves the native adapter's existing precedence; no retroactive success
is inferred from buffered evidence.

Timeout after possible transmission preserves unknown effects and channel
quarantine. Owner release, quiet time, new host IDs or a new sequence cannot
reopen it; only an explicit drain marker on established premises can, and no
real fixture has those premises yet (Q18). A matched server rejection on a clean
exchange leaves the route open and ends queued steps of its sequence.
Same-peer quarantine revokes reservation usability; queued
work fails and active work is invalidated before later RX/TX can restore success
or emit a segment. Already retained terminals stay unchanged; unrelated nodes
continue normally. Boot-up uses existing synchronous node/cache invalidation,
preserving interrupted outcomes and previous uncertain effects.

## Explicit host/controller recovery

`reportController(state, nowUs)` reports actual controller state through the
serialized owner. A non-`AVAILABLE` report invalidates reservations and dependent
evidence, closes pending work and inhibits TX. `receiveOverflow(nowUs)` reports
lost authoritative receive evidence through the same `RECOVERING` path. A later
direct `AVAILABLE` report cannot bypass the owner's interlock.

`recover(nowUs, deadlineUs, recoveryId)` reserves its own result, invalidates all
reservations and node freshness, closes interrupted work without deleting its
results, and advances the nonwrapping controller epoch. It invokes at most one
`beginRecovery(context, newEpoch)` callback. Rejection leaves output/work
unchanged. Missing callbacks or a failed begin produce a retained `FAILED`
result; accepted recovery is not success.

With nonzero `ServiceBudget.recovery`, `pollRecovery(context, epoch)` runs at
most once per turn. `PENDING` continues within the original deadline. `RETIRED`
must prove all older local TX, RX, reports and asynchronous callbacks retired,
including other local producers, and establish controller readiness. It clears
external handoff blocks and the host TX interlock only. `FAILED` or the exclusive
deadline produces an immutable failure/`TIMEOUT` result and leaves the interlock
set. Zero recovery budget still enforces the deadline. Before another recovery,
the adapter must stop any older attempt; late completion cannot rewrite a result.

`recoveryResult(id)` is non-consuming until `releaseRecovery(id)`. An unread
result blocks another recovery, even when all ordinary/urgent storage is full.
Releasing a failed result does not clear the interlock. Exhausted owner serials
or controller epochs reject fresh recovery rather than wrapping.

Recovery sends no CAN command, replays no write and performs no enabling, fault
clearing or physical stop. Host/controller retirement cannot establish a fresh
remote SDO session or reopen unresolved channels. It cannot qualify PDO samples
on a reused route: local epochs do not identify delayed same-ID/same-length
remote frames or retire another producer's pending remote TX. Reconciliation
still needs the independent evidence below. No real SDK queue retirement,
firmware behavior or hardware service-gap guarantee is claimed by host fixtures.

The [reconciliation evidence contract](canopen_services.md#settling-and-reopening-a-route)
still requires actual retirement/freshness evidence; local tokens cannot resolve
identical delayed SDO replies. Q20 leaves Lichuan read effects unestablished.
The DEC-1 accepted list is owner risk acceptance, not evidence; reads are not
automatically harmless.

## Self-repair primitives (prompt 55)

The owner supplies primitives and observations; the presence state machine, retries, reconciliation, the restart schedule and the opt-in fault clear are prompt 74's reference module. Nothing here retries or restarts by itself.

| Primitive | Contract |
| --- | --- |
| Timeout abort and reuse | `setSdoReuse(binding, reuse, nowUs)` and `sdoReuse` select `SdoReusePolicy` per binding (default `ACCEPTED_RISK_WITH_MARKER`; marker list `1000:00`, `1018:01`, `1018:02`, `1018:03`; marker budgets 0, inheriting the route's last request budgets; `setSdoReuse` refuses an invalid list or budget whole). After a timeout with possible TX the client stages one abort and the owner resyncs the route under that policy: the CANopen services guide, "Settling and reopening a route", gives the rules. Markers wait behind urgent work. A pending stop drops an unsent cleanup abort on its channel, and an accepted best-effort stop ends the node's pending resync, so no marker follows a stop. Results carry `reusePolicy`, `acceptedCorrelation` and `automaticMarker` |
| Contradicting traffic | Stops reuse on the route (`Health::reuseStopped`, `Stats::reuseStopped`). `reacceptReuse(binding, nowUs)` is the explicit application decision that resumes it; the route stays unresolved until a resync reopens it |
| TX lifetime | `setTxLifetime`, `txLifetimeUs`, `noListener`; an expired frame is counted and logged once, NO_LISTENER refuses ordinary work with `BusAdmission::NO_LISTENER`, and `recover()` stays the one restart entry point (TWAI SDK guide). Controller hardware retransmission (DEC-4) is link-level, not an application retry: it has no retry class and this lifetime is its only bound (guide rule C7). Single-shot transmission is an option to evaluate on the bench, not a default |
| Evidence class | Each terminal gets one `Completion::evidence` (guide rule C3): `ANSWERED` (a success), `ANSWERED_WITH_ERROR` (server abort, wrong multiplexer, toggle error, malformed or wrong-size reply, a contradicting frame, or a timeout after a frame arrived for the awaited request), `NO_ANSWER` (a response timeout of a request frame confirmed by a positive TX report, with no frame since and no bus-level fault) or `LOCAL_END` (everything else, an unconfirmed request frame included: no ACK is bus evidence, not node absence). The client's own cleanup abort is not evidence; an EMCY is a node event that counts neither way. `Health` counts by class: see "Passive communication health" |
| Bus-level faults | The recovery interlock (controller bus-off, recovering or reported unavailable, a recovery running or failed), an RX overflow episode (`OwnerResources::receiveLost`, from `receiveOverflow` until a recovery closes `RETIRED`) and NO_LISTENER make the interface `OFFLINE` (`OwnerResources::interfaceState`, `offlineSinceUs`). While one lasts every terminal is `LOCAL_END`, no miss is counted, and each node row keeps its last `state` with `Health::notObserved` and `notObservedSinceUs`. No binding becomes `OFFLINE` from a bus fact (guide rule C2). An RX overflow also ends pending SDO work and withdraws node freshness, the evidence the lost frames may have carried |
| Presence | `Health` per node: `lastResponseUs` (any frame on the node's response ID), `lastHeartbeatUs`, `bootUps` and `lastBootUpUs` (counted only when the adapter accepted the frame), and the miss streak `consecutiveNoResponse` (`NO_ANSWER` terminals of the node, cleared by an answered terminal, any frame on the node's response ID or a heartbeat). Observations only; the owner decides nothing from them |
| Counters | Saturating, each with the processing time of its latest event, cleared only by `clearStats` (guide rule C13). `Stats`: `abortsSent` (client aborts confirmed by a positive TX report), `abortsReceived`, `resyncs` (routes reopened), `txExpired`, `rxOverflows`, `busOffEvents`, `recoveriesStarted`, `recoveries` (succeeded) and `recoveriesFailed`. Per node in `Health`, from node-level evidence only: `abortsSent`, `abortsReceived`, `resyncs` |
| Controller error counters | `TwaiAdapter::readErrorCounters(nowUs, output)` reads the error state, TEC and REC (`twai_node_get_info`) and the adapter's error-callback and arbitration-lost counts, with the read time and each one's change since the previous read. Bus evidence only (guide rule C5): never a node miss; no threshold is applied (TWAI SDK guide) |
| Retry classes | Every prepared core context states `RetryClass` (`ActionOperation.h`): `REPEATABLE_READ` only for reads whose every field is `REVIEWED_NON_CHANGING` or `ACCEPTED_UNQUALIFIED`, `IDEMPOTENT_SETTING` for absolute settings confirmed by readback, `MOTION_LIKE` for motion starts, enable, homing, save, factory restore and NMT (`NmtTransfer::retryClass`), and `NOT_REPEATABLE`, the default, for everything else including stops, alarm clear, counter zero and the fault and history reads. `classifyRead` with caller-owned `RepeatPermission` records lets an application promote a named object to R; it never changes `readEffect`. The library never retries; a quick stop is reissued only as a new operation |

`CanBusOwner::markerPairsExhausted(binding)` reports whether an unresolved
route has run out of distinct marker objects. It uses the same exclusions
as drain admission, including the last completed transfer. A false result
also covers a missing or settled binding. This read-only diagnostic
neither evaluates all admission conditions nor reopens a route.

The bench image names its reuse policy in its evidence. Host tests: `owner_self_repair`, `sdo_reconciliation`, `can_bus_health`, `twai_adapter`, `twai_driver` and `retry_class`.

Under the default policy an application sees one resync as follows. A read times out after its frame may have left, and the client stages its one abort, `80 <index> <subindex> 00 00 04 05`. Once the request and the abort are locally retired and no stop waits on the node, the owner admits its own marker read (`RESYNC` `MARKER_ADMITTED`, `Stats::markers`, `Completion::automaticMarker`). A matching reply settles the channel: the owner invalidates every reservation on the node, an idle open session's included, and reopens the route (`RESYNC` `REOPENED`). The application then opens a new reservation, and every later result on the binding carries `acceptedCorrelation` until the node's next boot-up. The marker read that follows a boot-up with nothing of the route left in local TX or in flight reopens the route without the mark (backlog S75). Nothing replays the timed-out read or settles its effect. The owner takes no step after an accepted best-effort stop, a client abort or a failed automatic marker (`MARKER_FAILED`, `MARKER_UNAVAILABLE`). That route stays unresolved until the application admits one marker itself through the policy form of `admitDrainMarker`, as the S2 bench's `y` and `z` commands and its unplug watch do.

## Native settings exclusion and configuration epochs

The [confirmed settings](driver_settings.md#explicit-position-parameter-settings)
and [loop selection](tuning.md#explicit-loop-mutation-and-retained-effects)
use ordinary copied work and retained completions. Acquire the reservation
before prerequisite reads. Construct `AxisReservation` from that actual
owner identity/sequence generation/acquisition time and explicit model/target
facts; consult `sequence(id)` for current exclusion validity. Do not refresh a
revoked reservation from an obsolete copy.

The application's `beforeTransmit` calls `noteDriverTransmission` with the actual
settings context, live reservation and actual axis/configuration binding.
Each changed download is notified; the configuration epoch increases only for
the first possible effect of the transaction. Only that exclusive transaction
finishes its original-epoch downloads. The fixed reservation retains its
original target; it is not rewritten for readback. A later transaction takes a new
value holding the same owner facts and the current target.

After writes and service terminals are released, call the owner's checked
`advanceConfiguration(sequence, actualBinding, nowUs)`. It delegates the native
healthy-idle check, preserves exclusion/node history, and advances the reservation
to the actual new configuration. Pending or unretired external frames on the
same node reject this advance even after their owner results are released.
The adapter's node premises apply as well, notably current ordinary SDO service
and no pending NMT transition; `SdoClient::configurationEligible` reports them
before the settings download is admitted, when a refusal can still be avoided.
New-epoch reads then use the same reservation
and operation. Map/sample qualification, physical activation and motion completion
stay independent; no hidden save, reset, enable or retry occurs.

Typed contexts stay outside the owner. Native tests trace a public state read
and actual loop-setting ACK/readback through this path, keeping the original
reservation unchanged. They also retain an unconfirmed write and an
acknowledged write followed by failed readback, without replay or loss of the
confirmed prefix. Unrelated nodes continue while these results remain unread.
`settings_owner` runs position, selector and DI settings through this boundary.
Future confirmed groups in 20–22 use it too;
prompt 45 checks combined integration again.

## Passive communication health

`health(binding, output)` and `driverState(binding, output)` copy cached evidence
for an exact configured binding, including its current configuration generation.
Unknown or stale bindings return false without changing output. A known binding
can be `UNINIT`. The accessors, `stats()` and `resources()` perform no I/O,
callbacks or clock reads. `stats()` borrows a view until the next owner mutation;
copy it to retain a snapshot. `resources()` returns a fixed-scan value containing
queued, active and retained request counts, reservation count, trace occupancy,
TX inhibition, pending recovery, NO_LISTENER, the RX overflow episode and the
interface state with the time it went `OFFLINE`.

Health ageing occurs when an owner method refreshes it using supplied monotonic
time, particularly `service(nowUs, budget)` and
`setHeartbeatMaximumAge(binding, maximumAgeUs, nowUs)`. Repeated cached getters
never advance time. Applications must keep scheduling service turns, including
zero-budget turns when only local deadline/health progression is needed.

The projection applies this precedence:

| State | Cached condition |
| --- | --- |
| `OFFLINE` | An expired configured and evidenced heartbeat deadline. Bus-off and controller unavailability no longer set it: they are interface facts (below) |
| `DEGRADED` | A current streak of answered-with-error or no-answer services remains |
| `READY` | Checked current-generation endpoint evidence meets the selected evidence-age policy |
| `UNINIT` | No qualifying current endpoint evidence |

Contract change (prompt 55, guide rule C2; the planned revision of prompt 25's
projection): bus-off and controller unavailability used to make every binding
`OFFLINE`. A bus fact names no node, and counting it against every node made a
recovery look like node loss and hid which node was silent. Now the interface
carries it: while a bus-level fault lasts (the owner's recovery interlock for
bus-off, a recovering or otherwise reported unavailable controller and a running
or failed recovery; an RX overflow episode; NO_LISTENER),
`resources().interfaceState` is `OFFLINE` with `offlineSinceUs`, and each node
row keeps its last `state`, marked `notObserved` with `notObservedSinceUs`.
Nothing is projected for a node while it cannot be observed: no heartbeat
expiry, no miss. When the fault ends the rows are observed again; a recovery
has withdrawn old freshness, so a row returns to `UNINIT` or `DEGRADED` until
new evidence arrives.

`READY` describes communication. Controller state, NMT state, heartbeat
freshness, statusword, mode, EMCY, drive fault, operation outcome and uncertain
effects remain separate facts. A diagnostic state does not independently refuse
an otherwise serviceable stop, read or reconciliation. Existing transport,
channel, binding, capacity and operation prerequisites continue to apply.

`setHeartbeatMaximumAge` changes host observation policy only; it never writes
`1017`. Its age cap is inclusive: age equal to the cap is fresh; age greater
than the cap expires. Zero disables this host monitor. Expiry requires a known
effective nonzero producer interval and a qualified observed heartbeat in the
current node generation. Unknown or disabled producer timing, unknown capture
time and a never-observed heartbeat are inconclusive; there is no invented
startup timer, heartbeat default or interval multiplier. The independent node
evidence-age policy determines whether current checked evidence supports READY.
An evidenced heartbeat expiry has priority even if other traffic is present.

`Health` holds saturating `uint32_t totalSuccess`, `totalErrors`, `totalMisses`
and `totalFailures` (their sum of errors and misses), saturating
`uint8_t consecutiveFailures` and `consecutiveNoResponse`, supplied `uint64_t lastOkUs`, `lastErrorUs` and
`lastSeenUs`, their known flags, retained `Status lastError`, and `state`.
Timestamp zero is valid when its known flag is true. Success/failure timestamps
are terminal processing times. `lastSeenUs` is the latest checked endpoint
delivery/processing time; it is not a substitute for qualified wire capture
time. The adapter retains capture-time/generation facts separately. A checked,
currently qualified PDO delivered after its capture-age limit still updates
`lastSeenUs`; it cannot establish READY. Unqualified, revoked-map, malformed and
unknown-capture PDO samples cannot update that delivery history.

For startup diagnosis, `lastAttemptUs` records SDO admission and `lastHandoffUs`
records the latest SDO frame offered to this route's transport, including segments,
markers and aborts. Check `lastAttemptKnown` and `lastHandoffKnown` separately.
`lastHandoffAccepted` is meaningful only with a known handoff. It records the
enqueue callback's answer. TX confirmation and a drive reply each need separate
evidence. The times survive `clearStats()` and can predate the current operation.

One SDO upload/download counts once at its terminal, including every
segment, by its evidence class (`Completion::evidence`, guide rule C3). A
multi-object read or motion operation adds no extra owner total. Owner
collection of the native terminal is the authoritative counting boundary.

| Class | Counts |
| --- | --- |
| `ANSWERED` | `totalSuccess`; clears `consecutiveFailures` and the miss streak; sets `lastOkUs`; preserves `lastError` and `lastErrorUs` |
| `ANSWERED_WITH_ERROR` | `totalErrors` and `totalFailures`, `consecutiveFailures`, `lastError`; the node is present, so it clears the miss streak and is never a miss |
| `NO_ANSWER` | `totalMisses` and `totalFailures`, `consecutiveFailures`, `lastError`, and one `consecutiveNoResponse` for every binding of the node |
| `LOCAL_END` | Nothing |

`NO_ANSWER` needs a response timeout of a request frame that a positive TX
report confirmed, no frame on the response identifier since that frame left,
and no bus-level fault at the terminal. A report taken in the timeout's own
service turn comes too late (deadlines go first), so that terminal is a local
end. A segment's reply does not answer the next segment. A heartbeat also ends
the miss streak but counts no success; an EMCY and a boot-up count neither way.
Contract change (prompt 55): an attempted service used to count as a failure
whenever a frame possibly left, including a refused enqueue, a negative or
missing TX report, bus-off and boot-up; those are now local ends.

`lastError.detail` contains `SdoOutcome`; the unsigned abort is never
narrowed into that field. Server abort maps to PROTOCOL_ERROR, malformed client
abort to FRAME_ERROR, and other failed services to INVALID_CONFIG with their
native cause in detail. A valid server abort both fails that service and proves endpoint
communication; its complete unsigned abort code stays in the retained terminal
and copied terminal history. Checked malformed responses fail their service as
answered with error. A frame naming another object cannot end a request or
extend its deadline, but it shows that the server answered: the request's
timeout is then an error, not a miss.

Local validation, unsupported capability, queue refusal, waiting, local
cancellation and pre-handoff withdrawal do not change logical-service totals
or the streak. Fire-and-forget TX is not endpoint confirmation. Explicit probes
using a reviewed confirmed service count normally. Passive heartbeat, EMCY and
qualified PDO observations update endpoint liveness without changing service
totals, `consecutiveFailures` or the prior error; a heartbeat ends the miss
streak. A successful independent reconciliation
service may clear the current streak; it cannot rewrite an earlier failed
operation or settle its uncertain effects. Cleanup traffic never replaces the
original failed service result.

Controller recovery withdraws old node freshness. New qualified evidence can
restore communication health while failed-operation evidence, drive faults and
uncertainty remain. Changing logical binding identity or binding generation
resets that binding's entire current Health and its host heartbeat-age setting.
A configuration-only generation advance preserves communication history;
accessors require the updated exact binding. Interface statistics survive
rebinding. Historical diagnostic copies and old operation results retain the
binding/generation recorded at their creation.

The unresolved Lichuan statusword dialect remains unresolved here. EN86 PDF p12
assigns alarm to bit 7; ZH86 PDF p12 assigns it to bit 3; OP86 PDF p10 combines
bit 7 alarm with a different running-bit description. A fresh `6041` sample does
not choose between those claims. Preserve raw/unknown interpretation until
applicable model/firmware evidence establishes the dialect. The EDS `1017`
default zero is factory metadata, not live heartbeat readback or proof of a
drive-side host-loss stop. See the retained
[motion conflicts](audit/LICHUAN_MOTION_FACTS.md#three-incompatible-status-descriptions) and
[communication facts](audit/LICHUAN_OBJECT_FACTS.md).

The cited OP86 page header actually names CL57-C/OL57-C despite its retained 86
filename. Its bits do not establish an additional 86C dialect or model claim.

## Statistics boundaries and reset lifetime

All named counters saturate at `UINT32_MAX`; `maxServiceGapUs` is a `uint64_t`
observed maximum. There are no duplicate binding-service totals in `Stats`.

| Field | Single authoritative increment/update |
| --- | --- |
| `txFrames` | Exact pending frame's matching current-epoch final controller report says `transmitted=true`; includes cleanup frames and reports arriving after service closure. Enqueue acceptance does not increment it. |
| `rxFrames` | One frame is returned by the owner receive callback, including ingress later rejected by owner or protocol validation. Empty receive calls do not count. |
| `txRejected` | One enqueue callback refuses a frame, or that exact frame's matching final report is negative. A refusal followed by a negative report counts once; a later positive report can independently prove actual TX. |
| `rxDropped` | Owner rejects invalid, old-controller-epoch or future-capture ingress; also adds the nonzero reported lost-frame minimum accepted by `receiveOverflow(nowUs, droppedFrames)`. These lost frames need not have reached the receive callback. |
| `rxLost` | Subset of `rxDropped` added only by accepted `receiveOverflow` reports. No raw frame exists for these reported losses; retained rejected/unmatched frames do not increment it. |
| `unmatchedFrames` | Structurally valid current-epoch ingress is accepted by neither PDO/network/SDO dispatch nor passive SYNC observation. This includes unrelated frames and protocol-route rejects; use retained native dispositions to distinguish them. |
| `queueRejected` | Each non-reentrant rejected `admit` or `admitUrgent` call, including local invalid input, expired input, inhibition and exhausted IDs. Reentrant rejection leaves all storage unchanged. Sequence/operation/recovery refusal is not a request admission. |
| `resultsRejected` | Subset of `queueRejected` where admission returns `RESULTS_FULL`, including occupied urgent capacity. |
| `cancelled` | Each newly terminal request whose winning cause is local withdrawal: explicit cancel, sequence/producer invalidation, recovery interruption or preflight guard. Earlier eligible terminals win; repeat cancellation does not count again. |
| `timeouts` | Each request TIMEOUT terminal, including untransmitted owner queue/deadline expiry, and each recovery TIMEOUT terminal. This interface count does not imply an attempted-service health failure. |
| `busOffEvents` | Accepted `reportController(BUS_OFF, nowUs)` changes the reported controller state into BUS_OFF. Repeated BUS_OFF reports do not increment it. |
| `recoveriesStarted` | An accepted `recover()` call: one controller restart started, including one whose begin callback fails at once. |
| `recoveries` | An explicit host/controller recovery first closes `RETIRED`: a restart succeeded. Attempts, refusals, failed recovery and timeout do not count. |
| `recoveriesFailed` | A recovery closes `FAILED` or `TIMEOUT`. |
| `rxOverflows` | An accepted `receiveOverflow` report; `rxLost` counts its frames. |
| `txExpired` | An accepted handoff reaches the TX lifetime without a final report, once per frame; none while a recovery is pending. |
| `abortsSent` | A client abort frame (cleanup after a timeout or a rejected reply) receives a matching positive final report. A handoff alone does not count. Also per node in `Health`. |
| `abortsReceived` | A current-epoch abort frame arrives on a configured SDO response identifier, matched to a request or not. Also per node in `Health`. |
| `resyncs` | A route reopens (`ResyncStep::REOPENED`), after a marker or without one. Also per node in `Health`. |
| `traceOverwritten` | A new owner diagnostic replaces the oldest copy when all `TRACE_CAPACITY` history slots are occupied. Reading copies does not increment it. |
| `maxServiceGapUs` | Maximum difference between consecutive accepted `service` timestamps; first accepted turn establishes the baseline. Other owner calls do not create service turns. |

Each counter's `last...Us` field holds the processing time of its latest event
and is meaningful while the counter is nonzero; `markers`, `reuseStopped` and
the counters of the table above that have no time field are plain counts.

`clearStats()` returns false during callback reentrancy. Otherwise it zeros all
interface totals, their times and high-water marks, and each binding's
`totalSuccess`, `totalErrors`, `totalMisses`, `totalFailures` and node counters
(`abortsSent`, `abortsReceived`, `resyncs` with their times). It preserves both
streaks, current state and `notObserved`, the service and presence timestamps
and known flags, last error, heartbeat-age policy, configuration/binding/node
generations, controller interlocks, drive faults, uncertain effects, active and
queued work, retained completions and diagnostic history. It also preserves the
previous accepted service timestamp: the next measured service gap still spans
the actual interval. Resetting statistics does not perform recovery or clear
operational evidence.

Positive per-frame `Transport.retire` evidence now includes retiring every queued
or future final report for that exact ID/epoch, alongside preventing later TX.
If an adapter cannot establish report retirement, it returns false and waits for
the ordinary matching report or explicit whole-controller recovery. This avoids
unbounded retired-ID history and diagnostic-driven TX backpressure. `txFrames`
counts positive reports delivered to this owner before explicit retirement;
it is not an estimate of earlier unconfirmed physical transmissions. Retirement
alone never upgrades a result or increments actual TX. Unrelated frame reports
must survive exact-frame retirement.

## Bounded diagnostic copies and output scheduling

`takeDiagnostic(output)` copies and consumes one oldest owner-history record;
it never receives from the controller or consumes normal dispatch input. An
empty/reentrant/overlapping-output call returns false without changing output.
`DiagnosticKind` selects raw RX, enqueue-attempt TX, matching final TX report,
complete copied terminal, controller report or recovery closure. Records own
their frame/terminal bytes, processing time, RX exact capture or conservative interval,
exact local TX identity, controller epoch and applicable acceptance/controller/
recovery facts. A TX trace records enqueue acceptance; a TX_REPORT copy records
the distinct actual transmission report. Native retained histories
remain available independently through the adapter's documented bounded stores.

The owner stores `TRACE_CAPACITY` complete records (24) without heap allocation. Full history
overwrites the oldest copy and leaves ordinary/urgent work and receive dispatch
running. Taking a diagnostic does not release the canonical terminal. Clearing
statistics preserves buffered records; consuming records is the explicit owner
history retirement policy. Exported copies are application-owned. Larger traces
and console/output queues belong in application storage with their own bounds.

The application [DeviceEvidence collector](../examples/common/DeviceEvidence.h)
uses this existing drain while an explicit typed acquisition is active. It
retains terminals before advancing the app and keeps up to 64 wire/controller/
recovery copies. Trace overwrite, increased `rxLost`, observed decrease or
saturation of either monitored loss counter, or exhausted collector capacity
marks evidence loss and interrupts further acquisition. A retained rejected frame
alone is diagnostic evidence, not an unrecorded RX loss. Initial/final cumulative
statistics and resource snapshots preserve their owner meanings; a late TX report
can arrive after the acquisition terminal and need not appear in its frozen
snapshot. Do not reset statistics or independently drain diagnostics during this
collector's ownership. See [the application flow](native_application.md#finite-acquisition-collector)
for admission and release; the owner remains the only physical receive path.

One service turn still uses the RX/TX/event/start/recovery budgets above.
Diagnostic publication adds fixed copied records and bounded scans over
`SdoClient::CHANNELS` channel-associated health records and
`SdoClient::PDO_ROUTES` PDO routes (defaults 2 and 8). Slow consumers
lose copied history instead of blocking dispatch. Drain only a chosen number of
copies per application output turn and schedule ordinary owner service and urgent
admission independently. The synchronous legacy `Transport.observe` callback
must remain bounded and perform no console/output I/O; queue a copy there if an
application uses it. No arbitrary callback can provide a nonblocking guarantee
if its implementation waits or prints.

The native preview demonstrates cached health/statistics/resource access,
bounded diagnostic pulls and a statistics reset without extra transport calls.
Host type sizes and measured service gaps are separate observations; fixed work
bounds do not claim board memory, SDK queue placement, PSRAM suitability or a
hardware scheduling guarantee.

## Pinned controller boundary

`localTxRetired(slot)` is a cached, read-only check of native staged frames and
the owner's external pending/blocked handoff. Invalid or unconfigured slots
return false. A controller-completed frame still blocks until its final report
is consumed or exact retirement is established. This check never calls the
transport, retires work itself, settles remote effects or qualifies a channel.
Collectors use it for progression/release; lossy diagnostic copies cannot own
that decision.

The optional [TWAI adapter](../adapters/twai/README.md) supplies concrete S2/S3/IDF
5.5.5 enqueue, transmission and retirement evidence. Service the owner before
adapter TX promotion with the same supplied time; unread RX defers promotion.
SDK callbacks copy into bounded internal-RAM storage and sample receive-time
upper bounds. Explicit recovery
destroys the old node before a fresh instance can accept work. See the
[SDK evidence](adapters/twai_sdk.md) for bus-off deletion proof, unavailable
hardware-overrun evidence and ISR latency limits. This does not reopen an
ambiguous SDO session or qualify a reused PDO route.

## Shared motion console capacity

Prompt42 adds an optional application-only `ProbeMotion` over the existing registered
`AxisSession`. It retains one ordinary operation and independent normal/fast stops;
ordinary work cannot overwrite a terminal before explicit release. The console reserves
normal and fast stop output per axis, independently of ordinary replies. Group
stop and host recovery each have a separate correlation. See the
[CLI contract](cli_contract.md#finite-motion-and-actions-prompt-42) for capacities,
component evidence, cancellation and delivery rules.
`followHostConfiguration` advances only an idle checked existing reservation and
withdraws old current controlword evidence; it preserves terminals and fences.
`followSelectionConfiguration` follows only the selected session's exact epoch and
keeps retained reads at their old, now stale, provenance.

## SYNC admission and retirement

`armSync`, `admitSync`, `syncResult`, `cancelSync`, `releaseSync` and `disarmSync`
use one independent retained request and transport slot. The [SYNC contract](sync.md)
specifies urgent precedence, the processing cutoff, foreign-producer conflict and
explicit rearming after retirement. `resolveSyncConflict` records external
resolution evidence; it performs no network reset and never arms automatically.
SDO, NMT, SYNC and RPDO share `CHANNELS + 2` TWAI transmit slots.
Raw frames have separate slots. Only one SDK frame can be active. Receive evidence remains independent of console output.
Passive SYNC detection does not short-circuit configured heartbeat/PDO dispatch;
route collisions inhibit local production while ordinary reset and sample evidence
still reach the service layer. The shared helper rejects stale owner/schedule time
before cancellation or terminal consumption; see the linked timing contract.

## Multiple application axes

`ProbeApp` gives each open axis a distinct producer, including when a session
adopts an existing read reservation. Reopening a closed session never registers
the same context twice. Every registered session progresses after the one owner
turn, independently of console selection and output pressure.

The example `GroupStop` owns separate member results and requests each axis's
existing stop path once. It neither changes the owner channel rules nor invents
space on a quarantined channel. The console reserves per-axis normal/fast results
and output plus a separate group result. See [multi-axis](multi_axis.md) for the
full contract and synchronous/shared-RPDO evidence gates. The measured host
N=32 cost and firmware storage figures belong in [report53](reports/prompt_53.md).
## Application command ingress

The example's `CanTask` is the only worker that services the CAN interface. Producers submit a copy
of each command with its original cutoff and binding. A successful submission reserves the terminal
before the command becomes visible. A refused enqueue releases the reservation and consumes the
unused owner token. A caller identifies a result by source, request ID and token. It can inspect
repeatedly and take it once. Each source owns its request ID namespace.

Four ordinary commands may wait. Six ordinary result slots allow active and completed requests
to coexist. Each of the `CAN_RUNTIME_AXES` lanes has separate HALT and fast stop
slots. The lane count follows the configured SDO channel count with a minimum of two. Group stop
and controller recovery each have their own slot. A stop cuts off older queued motion on its axis
even if its result has already been taken. After stop and recovery selection, ordinary dispatch
rotates by channel and preserves FIFO order on that channel. A checked standstill or the application's
explicit acknowledgement with fresh evidence can clear a motion inhibit. Execution uncertainty
stays in the original result.

`canRuntimeWithdrawBeforeDispatch` checks the exact request identity under the ingress lock.
Success prevents that request from starting native work. Its caller still takes the cancellation
terminal. On abort a job withdraws its waiting commands and stops axes where its own motion began
or may have begun. A move refused before native admission gives the job no claim on another
producer's active motion.

Each worker pass polls up to two active results, publishes one coherent status, and calls the optional
supervisor once with the owner, per-node observations and settled results. It then dispatches one
command. Immediate dispatch results reach the supervisor before the next dispatch. The default has
no scheduled recovery. Command, result, event, TX, RX and trace metrics expose depth, capacity, peak
and overflow. The eight-event queue evicts the oldest notification on overflow. Retained terminals
survive event loss and deferred console dumps. [Command interface](../examples/common/CanRuntime.h)

A submission timestamp later than the current worker pass leaves that request queued until the
worker catches up. A group stop freezes the configured members at submission. If a member changes
binding or reboots before dispatch, its result records the refusal and the other members can still
stop. A newer fast stop supersedes an older group HALT only on that lane. Attachments remain
borrowed until their active native work settles.

Each node's no-response observation has a generation and completion time. Resetting diagnostic
totals preserves this evidence, so the runner can detect a miss even when successive misses have
the same timestamp.

## Monitoring a runtime entry

The example owner can receive heartbeat, EMCY and confirmed, qualified TPDO traffic for a monitor-only node while another node runs an SDO transaction. Passive sampling originates no traffic. Each observation carries its own ingress time. The owner evaluates the configured observation period and stale threshold separately. A fresh heartbeat can coexist with a stale TPDO. Read `nodes health NODE` for timestamps and the last observed EMCY code and count.

A monitor-only entry allows explicitly requested bounded, reviewed SDO uploads. The TWAI owner submits at most one frame per service turn. Polling throughput therefore depends on available host turns, server responses and physical bus time. Changing the passive sample cadence never starts an SDO poll. Monitor-only restrictions also apply to addressed downloads, default or declared RPDO routes, and NMT broadcasts which could affect a protected node. A disabled binding has no active local service route.

## Application presence and repair

`NodeSupervisor` samples the existing owner's service evidence and controller diagnostics in the CAN worker. The application supplies the slots, monotonic time and bounded event ring. Each supervised operation retains its attempt history. Its terminal accounts for one operation even if it used several attempts. A responding server abort or malformed reply is an error. A local refusal or cancellation contributes no miss. Bus-off, RX loss and the owner's no-listener condition freeze node observations.

During a bus outage read the frozen row with `notObserved` set. After
recovery, `Health::lastResponseUs` still reports the processing time of
the last frame on the response identifier. Use `lastResponseBoundaryMet`,
`lastOkBoundaryMet` and `lastErrorBoundaryMet` to distinguish that history
from evidence eligible at delivery. After a strict boundary the capture
time or the lower bound of its receive interval must be later than the
boundary. An unknown time cannot establish this. A reply can settle a
service without establishing current presence. A current boot-up may
itself establish the boundary. Recheck the binding and generation when
using the observation. A later recovery retires it.

For supervisor samples use `Health::replies`. It counts each eligible
success and answered error in the current node generation, even when
stale frames or a missed response arrive in the same sampling interval.
The last eligible times and error stay separate from the raw history.
`clearStats` leaves those counts intact. A heartbeat does not change
`lastBootUpGeneration` or make a previous boot current.

`SupervisedTransfer` waits for eligible route reuse before admitting another attempt. The original operation cutoff limits backoff and each repeat. A repeated DEC-1 read retains its accepted-unqualified effect. W uses native readback and only repeats a download proved unsent. Motion, enabling, homing, saving and NMT keep their original result. An independently identified quick stop has its own outcome.

`SupervisorRecovery` submits through the ordinary command ingress and the reserved stop and controller lanes. It consumes the owner's latched causes and failed-install indication. A scheduled restart has one result, bounded backoff and per-window and per-boot limits. A server timeout alone does not arm it. [Policy commands](cli_contract.md#reference-repair-policy)
