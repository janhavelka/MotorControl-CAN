# Native examples and shared application

Build the [one-axis example](../examples/minimal_axis/main.cpp) from the repository root.

```sh
cmake -S . -B build -DMOTORCONTROLCAN_BUILD_CANOPENNODE=ON -DMOTORCONTROLCAN_BUILD_EXAMPLES=ON
cmake --build build --target minimal_axis
ctest --test-dir build -R "^minimal_axis$" --output-on-failure
```

The desktop port supplies the qualified inputs, clock and fake CAN server. The program binds the
real Lichuan profile, reads position mode, explicitly enables, commands an absolute move, requests
a checked HALT and releases. Each request has a deadline. Returning an error leaves the retained
operation evidence available to the board's owner. An embedded port must acquire its own binding,
drive identity, drive state, limits and arming evidence. The example's desktop values describe its
simulator. [Board port](../test/support/MinimalAxisBoard.cpp)

For the Lichuan implementation, a job's `WAIT_INPUT` mask selects the effective levels of X0
through X6 in `2101:00`. Standstill requires both the running bit in `2100:00` to be clear and
actual velocity in `606C:00` to be zero. The worker obtains those fields through the ordinary
state-read API. A failed read retains its native abort code and uncertainty.

For applications with several producers, place one `CanRuntimeDetail::IngressState` beside the
interface owner. Copy a `CanCommand` with its exact binding, source, caller request ID and absolute
deadline into `canRuntimeSubmit`. Keep the returned identity. Inspect or take that identity to obtain
the terminal and uncertainty. Only a successful take releases its slot. Service `CanRuntimeMotion`
from the owner task. A native test loop supplies the same increasing microseconds on each pass.
[Command API](../examples/common/CanRuntime.h)

A `HeadlessJob` borrows an immutable array of up to 32 steps until the next load. Start explicitly
after arming the axes. A background move keeps its own identity while the runner advances to the
next row. Each ordinary step has an exclusive timeout. Dwell and operator acknowledgement use no
CAN traffic. Input and standstill waits request fresh typed reads. On interruption the runner retains
the first reason and the masks of started axes, attempted stops, checked stops and unconfirmed stops.
The waiting state requires a new load and start. Inspect the machine before deciding what to do next.
[Table and job interface](../examples/common/HeadlessJob.h)

The shared console now connects typed reads, conditional settings/network work
and finite motion/actions through the same owner. [The CLI contract](cli_contract.md)
owns exact grammar, supplied deadlines, result lifetimes and evidence gates.
`ProbeMotion` attaches the caller's actual live axis/session/reference and explicit
native prerequisites. `MotionIntent` supplies reusable pure host intent; neither
creates qualification, receives CAN or duplicates a native operation state machine.


## Using the common axis session

Include `<MotorControlCAN/AxisSession.h>` in machine code. In the application's
Lichuan integration, select `CanBusOwner` with `find_package(MotorControlCANBus CONFIG REQUIRED COMPONENTS CanBusOwner)`,
link `MotorControlCAN::CanBusOwner` and include `LichuanAxisProfile.h`. The
[bus package guide](../packaging/bus/README.md) covers source installation and capacity.
Open a `MotorControlCANOwner::LichuanAxisSession` on the current binding and the application's sole owner.
Keep that native session, its selected evidence, the profile and any read
storage stationary. Route every operation on the axis through the same session while a read or command is live. The native session's `preflight` remains the callback
for a pending download immediately before transmission.

```cpp
MotorControlCANOwner::LichuanAxisInputs facts;
facts.readOptions = &readOptions;       // caller-selected queue/response budgets
facts.readStorage = &feedbackRead;      // caller-owned Lichuan ReadContext
facts.maximumReadAgeUs = maximumAgeUs;
facts.feedbackCalibration = &calibration; // measured scales for this binding and node generation
MotorControlCANOwner::LichuanAxisProfile selected(nativeSession, facts);
MotorControlCAN::AxisSession axis(selected);
const auto admitted = axis.prepareReadFeedback(deadlineUs, nowUs);
```

After successful preparation, call `axis.service(nowUs)` on every service turn
after the owner. Read the result with `axis.getFeedback(feedback)`. A successful
getter supplies motor turns from the feedback zero and signed motor turns per second.
Supply independently qualified scales for the two measurements. Unqualified axes
can still acquire raw feedback through the native state reader. Obtain the retained
`LICHUAN_C::ReadContext` through `inspect(AxisOperation::READ_FEEDBACK, result)`
and `result.native.get<LICHUAN_C::ReadContext>()` for the field acquisition
windows. `selected.feedbackCalibration(result.operationId)` returns the calibration
captured for that read, including the originating record ID. Copy both records
before reusing the read slot. A stale or incomplete read leaves the output unchanged. Supply
the appropriate profile evidence before calling a motion operation. The
example's `ProbeMotion` shows how measured records narrow move and velocity
admission. Applications with several axes service each session once per owner
turn and inspect stops separately by axis and kind.

After the native session admits a `6060:00` write, acquire the mode again with
`prepareReadMode`. Both an explicit mode selection and finite velocity setup can
write this object. `getMode` refuses the earlier display even if its age is within
budget or the drive's reply was lost. Its original read remains available through
`inspect(AxisOperation::READ_MODE, result)` until another read replaces it.

The shared [console](cli_contract.md) now uses this application. Offline
axis facts live in ProbeAppLocal.cpp, separately from the selected live route;
ProbeConsole performs parsing/correlation/formatting, never target arithmetic or
CAN receive. The native entry offers bounded `--console-fake FILE` in addition
to the unchanged explicit read demonstration.

The [offline units preview](../examples/units_preview/README.md) uses only the
installed pure Axis/Units API. The [fake native probe](../examples/native_probe/README.md)
adds the optional CANopenNode adapter, ordinary CanBusOwner and shared ProbeApp.
The [finite evidence procedure](../examples/device_evidence/README.md) adds the
same application's bounded acquisition collector. These examples run without a framework, CLI, physical controller or sibling repositories.
They do not qualify hardware or create motion APIs.

The [finite velocity preview](../examples/velocity_preview/README.md) adds exact
rate conversion and a closed firmware gate. `AxisSession::requestVelocity` uses
the same owner and urgent-stop path, with its [fixed timing contract](velocity.md).
It does not auto-run at firmware startup.

## Responsibilities and explicit read flow

| Component | Responsibility |
| --- | --- |
| [ProbeApp](../examples/common/ProbeApp.h) | One copied selection, one concrete typed read context, explicit identity/configuration/state requests, local cancellation and checked getters. No command parser, transport callbacks or firmware startup. |
| [DeviceEvidence](../examples/common/DeviceEvidence.h) | Explicit finite acquisition, copied native terminals and bounded diagnostic traffic from this application/owner. No protocol engine, hardware receiver or parser. |
| [ProbePlatform](../examples/common/ProbePlatform.h) | External time acquisition, bounded byte input/output and one optional bounded idle/diagnostic callback. No CAN receive or operation stepping. |
| [CanBusOwner](can_owner.md) | Sole receive/dispatch path, copied admission, scheduling, passive events and retained terminals. Existing service/node storage is reused. |
| [FakeTransport](../examples/native_probe/FakeTransport.h) | Native-only synthetic server and fixed ingress/TX-report queues. Explicitly supplied time and events; no physical driver. |

All objects are stationary, caller owned and serviced in one cooperative context.
Discovery borrows the same read context through
`requestDiscoveryRead(PROBE|IDENTITY, target, ...)`. Its explicit acquisition target
does not change `selected()`, even temporarily. The normal selected-target getters
still reject observations for another target; the scan retains its own copied findings.
Constructing them, selecting a target, querying cached health and servicing an
idle application with no pending recovery work generate no CAN command.
Selection identifies a route. It establishes neither presence nor model.
DEC-1 accepts the unknown effects of probe and identity uploads. Configuration
reads still require review under [Q20](reads.md#read-effects-and-the-probe-gate).
The fake explicitly supplies the fresh-session premise. A connected drive
requires its own evidence.

1. Configure the existing service route and lifecycle/network anchor outside the
   application, with applicable session and service evidence.
2. `select` copies a valid target with a known binding. `requestIdentity` or
   `requestConfig` or `requestState` prepares a whole finite raw read and reserves its axis. State reads require explicit nonzero block selection. No TX
   occurs in either call. Operation identities never wrap.
3. Acquire time through `ProbePlatform::nowUs` or supply monotonic microseconds
   directly. `ProbeApp::service(nowUs)` services the owner and registered
   sessions, admits at most one new read field, then services bounded byte I/O.
   When new work increases the queue and both TX and start budgets are nonzero,
   the app runs a second owner pass for starts and TX at the same time.
4. Inspect `owner.result(app.pendingRequest())` explicitly. The pointer is
   non-consuming and remains stable while platform output is blocked. Call
   `app.advanceRead(nowUs)` to consume that canonical terminal and release its
   owner slot. The concrete read context retains copied raw evidence, including
   abort/timeout/uncertain effects. This call can validly advance to failure.
5. Use `getIdentity`, `getConfig` or `getStateBlock` for the applicable publication
   boundary; a completed state block can survive failure of a later block. They reject wrong kind,
   incomplete, stale or invalidated evidence without changing output. No route,
   heartbeat policy or status dialect is adopted from raw readback.
6. `releaseRead` explicitly releases terminal context/history and reservation.
   It cannot cancel live work, clear channel quarantine or replay a failed read.

A reservation can succeed even when the owner later refuses a field.
Before `releaseRead`, call `app.readRefusal(refusal)` with a
`MotorControlCANExample::ReadRefusal`. On success, `refusal.reason` is the
exact `BusAdmission` and `refusal.step` identifies the one-based field.
Otherwise the caller's value is unchanged. For example, a fresh Stopped
heartbeat can block the second upload with `INVALID`. The first answer
remains in the read history and `readEvidence` still describes that answer.

The portable read ends with `INVALIDATED` and retains its uncertainty.
There is no owner request, transmission, SDO completion or node miss for
the refused field. `RESULTS_FULL` waits for space within the original deadline.
Cancellation, deadline expiry and stale identity alone carry no refusal.
A failed attempt to release or replace a retained read preserves it.

`AcquisitionRecord`, `DiscoveryFinding` and `StartupAxisReport` copy the
refusal before releasing the read. The runtime exposes the same pair on
`CanTerminal::readRefusal` for `READ_STATE`. In these copies a zero step
means no refusal. Inspect the reason only for a nonzero step.

`cancelRead(nowUs)` withdraws a live read locally and retains any pending owner
terminal for normal advancement. Earlier terminal/deadline evidence wins.
Cancellation is not a motor stop and does not settle unknown read effects.

## Finite acquisition collector

`DeviceEvidence::request` copies an exact typed plan and its fixture/revision/
observation references. With DEVICE provenance, ordinary acquisition requires every field to be
`ACCEPTED_UNQUALIFIED` under DEC-1. A plan containing an `UNQUALIFIED` field
returns `READ_EFFECT_UNQUALIFIED`. `requestExperiment` is the separate reviewed
path. Its references record external assertions and cannot establish harmless
reads. HOST_FAKE provenance is fixed at construction and applies only to offline
fake transports.

During acquisition, service the application first, then the collector. The
collector owns diagnostic draining and typed advancement until terminal release;
do not advance the app, drain diagnostics or reset statistics independently.
`record()` is a passive borrowed view of owned history: intended descriptors,
raw typed values, up to 15 full terminals and 64 traffic copies, initial/final
owner statistics/resources and observed service gaps. Trace or reported RX loss
interrupts further acquisition and remains visible. Timeouts, aborts, boot-up,
local interruption and unknown effects retain their failed evidence without retry.

The [fake procedure](../examples/device_evidence/README.md) documents build/run
commands and bounded output. [Harness tests](../test/device_evidence_test.cpp)
exercise failures and provenance; [firmware tests](../test/firmware_probe_test.cpp)
prove automatic collection through the ordinary assembly. Applicable source
questions and physical prerequisites remain in the [conflict gates](device_conflicts.md)
and [bench guide](hardware_bench.md). No state-changing experiment executor or
physical qualification is implemented.

Time zero is valid. Backward time is rejected; cutoffs are exclusive. Waiting
for owner result capacity never extends the immutable overall deadline. A
canonical terminal cannot be consumed with a time before its completion. Typed
getters retain the underlying conservative multi-field age/skew semantics;
the read is not an atomic device snapshot. Selection cannot change while a
context is active or terminal-retained. Lifecycle invalidation withdraws current
publication while keeping history inspectable.

## Fixed work and pressure behavior

| Storage/work | Bound and exhaustion behavior |
| --- | --- |
| Selected targets / read contexts | One each. Release the read before replacement. A read uses its session's reservation or reserves an unused producer until release or session adoption. |
| Input queue | 64 bytes; at most 8 read callbacks/turn. Full storage drops newly consumed bytes and saturates `inputDropped`. `takeInput` consumes bytes. `ProbeConsole` parses commands separately. |
| Output queue | 512 bytes, enough for the bench soak's longest line at its field maxima; complete submissions copy atomically. Insufficient capacity preserves queued bytes and saturates `outputRejected` once per submission. Invalid null spans reject separately. |
| Output service | At most 16 byte callbacks/turn. A refusal accepts nothing, stops that drain and preserves the suffix; no wait or retry loop in that turn. |
| Idle/diagnostics | At most one optional bounded callback after byte work; no CAN access, recursion or blocking output. Owner diagnostic copies are pulled through the existing `takeDiagnostic` API. |
| Owner service | Per owner call, at most 8 RX, 2 TX, 8 reports, 2 starts and 1 recovery poll. The second pass above has only TX and start budgets. See the [owner contract](can_owner.md). |
| New read admission | At most one field/turn, with at most one unreleased owner request for this application. Result pressure waits without replay. |
| Fake ingress / reports | 16 owned frames / 4 reports. Full queues refuse new input or a handoff atomically; no silent eviction. |

Callbacks borrow data only during the call. `writeOutput` copies submitted
bytes; controller ingress/report storage owns full values. A slow consumer loses
only the documented input/diagnostic copies, never authoritative owner RX or
retained service results. Callbacks must meet their bounded nonblocking contract;
these budgets are work counts, not a wall-time or embedded scheduling guarantee.
Native sizes and checks are recorded in the [stage report](reports/prompt_26.md).
[Shared firmware startup and platform time](firmware_examples.md) now reuse this
application. The [console contract](cli_contract.md) describes command parsing.

The optional [TWAI transport](../adapters/twai/README.md) now supplies the
pinned S3 controller boundary. The Arduino/IDF assembly uses checked 64-bit
ESP timer microseconds, with no 32-bit wrap extension or hidden core clock.

A motion application registers its actual `AxisSession` with `ProbeApp::openAxis`,
constructs `ProbeMotion(app,owner,session,currentTarget,axis,reference)` in stationary
storage, supplies actual typed prerequisites, and calls `console.attachMotion`.
Call `app.service(now)` once before `console.service(now)`; the console snapshots
its helper after that owner/session turn. A direct caller may snapshot the helper
itself without a console. All operation requests for the attached session must use
that attachment while results are retained. Replaced native contexts are detected
by exact local identities; local IDs still cannot distinguish identical late SDOs.

Downloads require exact `ownsDownload` -> `preflight` dispatch at the owner's
before-transmit boundary, with the application's actual undecided-drive-fault fact.
A matching guard's false result cannot fall through to a permissive route. Firmware
`setPreflight` is explicit and defaults closed. Device counter zero/home can advance
native coordinates; helper and selection follow only that owned exact epoch, keeping
old read provenance stale. Host scale/origin similarly require the existing idle,
stationary evidence and owner migration. Neither path reopens a session or clears
its historical uncertainty fences.

Measured records (prompt 58) reach motion through the same attachment. The
application attaches one caller-owned `AxisRecords` per axis (`attachRecords`;
`SelectedAxis` does it for its axis) with four slots: enable, absolute position,
relative position and velocity, so an application holds at most four records per
attached axis in RAM. The optional [record store](cli_contract.md#measured-records-prompt-58)
keeps a separate canonical line on explicit `record save`.
`loadRecord` decodes and validates a whole record line (or a record built in code)
into its empty slot, `useRecord` binds it to the axis's binding, configuration,
node and controller generations, `showRecord` copies it with its state (LOADED,
BOUND or INVALIDATED) and `dropRecord` forgets it. None of them sends, enables or
moves anything. A bound record governs the regular path of its slot: unless the
setter named an attended experiment for that operation (velocity or enable
`ATTENDED_EXPERIMENT`, which takes precedence in either order, since unmeasured
ranges stay under the attended experiment), `requestMove`, `requestVelocity` and
`requestEnable` (and `startAction`'s enable) build the evidence with
`makeMoveEvidence`, `makeVelocityEvidence` or `makeEnableEvidence` and refuse a
request outside the record with `checkRecordMove`, `checkRecordVelocity` or
`checkRecordEnable` before the session's own preparation, which keeps every library
limit. `MotionResult::attendedExperiment` and `MotionResult::record` say which ran;
a run under a record refuses `requestMoveReplacement` and `requestVelocityChange`
before any TX. A record narrows prerequisites the application named, so it reaches
`requestMove` and `requestVelocity` only where `setMovePrerequisites` or
`setVelocityPrerequisites` named them (the S2 bench console's arming does;
`SelectedAxis` and the probe consoles do not, so there only the enable record
affects a route). A rebinding, configuration change, drive boot-up (as the owner observes it) or
controller recovery invalidates the binding, and requests of that slot are refused
until the record is used again or dropped. A host restart clears RAM slots.
`record restore` loads a saved line without binding it. Nothing restores records
at startup. After a node restart, `record drop` can discard a local slot on the
same unique axis and route even if its node generation changed.

Register multiple stationary attachments to the same console for independent axes.
The application assigns a distinct fairness producer to each open session. Changing
selection never changes a retained operation's owner. A `GroupStop` borrows a
separate caller-owned result array and fans out explicit per-axis requests; ordinary
pressure cannot consume its storage. See [concurrent axes](multi_axis.md) for
individual stop, group results, capacity and storage lifetimes.

## Explicit example storage migration

`DeviceEvidence` and `FirmwareProbe` now take an explicit `AcquisitionRecord*`.
`BenchRoute` takes an explicit `RouteRecord*`. The storage must be constructed,
aligned and stationary while bound; a null pointer refuses acquisition. Only an
idle collector without a retained result can detach or bind another record.
The S2 bench shares these records in its existing exclusive arena; the ordinary
firmware example uses a separate caller-owned record. This changes optional
example constructors, not the installed core ABI.

`AxisSession` shares home/velocity storage. Successful cross-kind admission ends
borrowed references to the earlier native context; copy history needed afterward.
The inactive getter returns an immutable EMPTY context. Failed admission preserves
the old context, and stop/fault fences and published references remain independent.
