# Concurrent axes and group stop

Qualification status is tracked in [prompt54](reports/prompt_54.md). Native
independent/group-stop tests do not close HM1-HM9 physical trials. On the S2
bench, HM1, HM2, HM3's group HALT and HM5 passed on 2026-11-16 with one paired
arming before either axis moved
([HIL report](reports/2026-11-16_hil_campaign.md)); HM4 and HM6-HM9 remain. In
prompt 54, node1's unresolved SDO session blocked its new motion (SYNC-only raw
reception did not clear that condition), and node2's explicitly interrupted
position kept its trajectory fence despite a checked stop; the user's drive
power cycle of 2026-11-16 retired both. The first sustained 10 ms SYNC attempt
missed a processing deadline. A
[later run](reports/prompt_56.md#sync-10-ms-30-minutes) completed 30 minutes
at 10 ms. Those counts describe traffic. The shared RPDO, motion and wired-stop
requirements below remain open.

One `CanBusOwner` receives and services the physical interface. Register one
`AxisSession` through `ProbeApp::openAxis` for each logical binding and one
`ProbeMotion` for each session. `ProbeApp` assigns distinct fairness producers;
an existing read reservation keeps its identity when the session adopts it.
The application services the owner, then every session, regardless of which
axis the console currently selects. A [second dispatch pass](native_application.md#responsibilities-and-explicit-read-flow)
can hand off new work without receiving again.

Logical axis IDs are application identities. They need not equal CANopen node
addresses. The console registers attachments by logical ID and checks their full
current binding. Ordinary commands use the selected axis. A retained operation's
change, cancellation, inspection and release use its original attachment, even
after the selected axis changes.

## Individual and group stop

`stop ID [normal|fast]` addresses a logical axis without changing selection.
Its default is `fast`. Existing `stop normal` and `stop fast` address the selected
axis. `stop all [normal|fast]` uses the explicitly attached `GroupStop` and defaults
to `fast`. HALT and QUICK_STOP retain their distinct native prerequisites.

`GroupStop` borrows caller-owned member/result storage, separate from ordinary
results. It first requests STOP on an attached wired line, even if the group
is later refused. It validates the unique member list before requesting each
member's stop once. A refusal, fault, missing acknowledgement or occupied
channel on one axis does not prevent requests to other axes. Each member keeps
its admission status, exact stop identity and owned terminal evidence. Group
success requires every member's own qualified stopped observation. Otherwise the
group remains uncertain, including when all commands were acknowledged.

The console reserves normal/fast correlations and reply slots per attachment,
plus a separate group correlation/reply slot. `group_stop_axis` records identify
each logical axis and its result; a finished member can be reported while another
is still pending. Terminal delivery and explicit `release ID` remain required.
The group neither releases an unrelated stop nor erases an interrupted motion.

No group request sends NMT Stop, resets, clears faults, enables or retries a
command. A quarantined SDO channel remains quarantined. Its already supported
explicit best-effort stop path, when requested by the application's policy,
cannot qualify a reply or physical standstill. Communication success is not
physical stopping or a safety-rated function.

## Capacity and storage

The installed core has no global axis capacity or allocator. The optional
adapters and examples use [Capacity.h](../adapters/canopennode/Capacity.h).
Set its build definitions consistently for all translation units through CMake,
IDF Kconfig or PlatformIO. Native mixed-capacity linking is rejected by the
capacity tag. Caller-provided per-interface spans remain a future alternative;
there is no second storage mechanism to maintain today.

Session, channel, producer, retained-result and PDO-route counts are distinct
resources. A capacity refusal performs no transmission. CANopen's node range,
available internal RAM and service/bus time still limit a concrete application.
The TWAI adapter submits at most one SDK frame per service turn. N independently
addressed stop frames require at least N turns, before considering occupied
channels and observation traffic. Host N=32 timing is a measurement of the host
build. The [owner guide](can_owner.md#capacity-set) reports measurements before
and after the expiry-scan change. Measure the actual MCU service gap separately.

Keep live session/stop state, receive/transmit buffers, task stacks and SDK
callbacks internal. `StartupColdStorage` demonstrates a single startup allocation
for an archival byte buffer, preferring PSRAM when explicitly configured and
falling back to internal RAM. It does not move a live owner or session. The
[storage fixture report](reports/prompt_53_storage.md) records actual compile
variants and configuration. The current S2 board has no PSRAM. Compile evidence
does not prove external RAM initialization or runtime timing on another board.

## Bench preparation and synchronization limits

Each `BenchAxis` owns the acquired arming state and identity. Arming another axis
may reuse `BenchRoute` scratch without changing that copy or its original time.
Native validation still rejects consumed, aged or generation-stale prerequisites.
Each accepted move and each explicit stop counts against its own node's bench
budget. A stop remains available after the motion budget is spent.

The SDO path supports concurrent finite motion, with independent admission,
setup and trigger times. It does not promise simultaneous starts. The owner and
controller handoff records establish host skew. The [17 December camera comparison](bench/20261217-pair/README.md)
measured 220–240 ms between visible starts in one independently commanded run.
Synchronous RPDO start, M09 map and partial effects, and Q28 remote pending-trigger
withdrawal remain open. Neither a host generation nor a SYNC counter closes them.

**M16 remains closed.** A shared quick-stop RPDO would need a deliberately
shared, independently verified controlword-only map on both receivers.
The current collision check rejects duplicate allocations. Keep it enabled.
Neither the live eight-byte RPDO1 nor the one-node RPDO4 experiment provides
such a route. [P4](reports/P4.md#stops-and-m16) distinguishes the two
per-axis results from shared-frame delivery and physical stopping times.

`StopLine` (prompt 62) replaced the stateless `WiredStopOutput`. It is the example
firmware side of an energized-to-run stop line with a watchdog pulse and an optional
readback: STOP at construction and boot, latched STOP on every trip, RUN only on an
explicit `release`, UNKNOWN after a failed write ([host-loss guide](host_loss.md#what-the-library-does)).
With a line attached, `GroupStop::request` writes it to stop before it validates the
member list, so even a refused group drops it, then fans out the per-axis stops as
before; the result records the line write, state, cause and time and whether the
group came from a request or a line trip. A dropped line is no axis evidence: group
success still needs every member's own observed stop. `LICHUAN_C::prepareStopInput`
supplies the DI function 5 or 6 assignment for the ordinary volatile `prepareIoSettings`
write. The current bench has no wired stop fixture; the trials are deferred and the
installed core never drives GPIOs.

## Changing the inventory

`FirmwareProbe::nodes()` owns the runtime declarations on one interface. The portable core still has no inventory. The initial fixture declarations are wire nodes 1 and 2, up to the compiled channel count. A logical axis is the occupied slot's one-based index. Rebinding that slot can change its CANopen node ID. Read the host binding generation as well as the address before using a retained selection.

Add a compiled Lichuan C profile, choose `controlled` or `monitor-only`, and supply the expected identity. An addition installs local routes and sends no CAN frames. A disabled entry keeps its slot and identity. Changing a binding, role or enabled state requires that slot to be idle. An admitted request, retained terminal, active arming or unresolved write can prevent an edit. Release settled work explicitly. A successful edit retires the old host evidence. An old TPDO arriving on a reused identifier still needs an applicable wire qualification boundary.

The application settings table stores declarations, roles, product expectations and monitor intervals. Runtime edits update the RAM copy. Explicit guarded `config` storage operations control persistence. An older two-axis settings record loads as controlled entries.

## Per-node supervision

A Required or Optional role controls aggregation independently of the inventory's controlled or monitor-only role. Each binding has its own thresholds, probe due time (Offline, or an unresolved route after the owner's marker), retry evidence and events. All bindings share one controller restart schedule. A fault on the interface freezes the rows. A recovered node must supply fresh evidence for motion. After an uncertain operation the worker uses the existing per-axis inhibit generation and native standstill acknowledgement. An opt-in automatic sequence or explicit `repair reconcile SLOT` can acquire that evidence. Results retained by other producers keep their original uncertainty. [Host policy and commands](cli_contract.md#reference-repair-policy)
