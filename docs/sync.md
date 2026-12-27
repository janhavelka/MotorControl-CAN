# Finite host SYNC

The portable `canopen/Sync.h` codec and `prepareSync` / `nextSync` / `advanceSync`
context perform no I/O. The application supplies monotonic microseconds and owns
one `ProbeSync` over the existing `CanBusOwner`. There is no second receiver,
CANopen stack scheduler, timer, automatic retry or background producer.

## Requests and timing

A schedule has nonzero count and period, a fresh generation and a fixed origin.
Slot k is eligible in `[origin + k*period, origin + (k+1)*period)`. Preparation
checks the entire arithmetic range before publishing. An expired slot ends the
schedule; queue delay consumes its window. Neither completion nor a late turn
moves the origin. A missed slot is never sent as catch-up. The uint32 count
supports the 60,000 slots needed for ten minutes at 10 ms without retaining an
unbounded per-slot history.

The application helper retains bounded processing-time measurements for every
consumed owner terminal. `sync timing` inspects them without sending a frame.
They distinguish terminal count, actual local TX confirmations and handoffs;
the first/last handoff, minimum/maximum handoff interval, maximum lateness from
the fixed due time and maximum terminal-processing delay are microseconds.
These are host scheduling measurements, not wire jitter. Inspection and release
preserve them; only a successful new schedule resets them. A refused request
cannot erase the preceding measurement.

A slot is judged at the time its outcome was established. The owner stamps
each SYNC terminal with its processing time (`SyncCompletion::completedUs`, with
`completedTimeKnown`), and `advanceSync` applies the slot cutoff at that time
rather than at the later call that consumes the report. A `LOCAL_TX` the owner
recorded before the cutoff therefore continues the schedule even when the
application consumes it after the cutoff. This stamp is an upper bound on the
controller's TX completion, never a wire timestamp: the owner itself ends a
handed-off slot with `MISSED_DEADLINE` when it reaches the cutoff before reading
the TX report. A completion without a known time is judged at the consuming call,
as before. The next slot's window is judged at the consuming call's time and is
never extended; a missed slot is still never sent as catch-up.

`sync latency` inspects how long finished slot reports waited for the helper.
For each terminal with a handoff it records the consumption delay (helper
consumption time minus the owner's terminal processing time) and the slot age
(consumption time minus the slot's fixed due time). An age at or above the
period is a report consumed after its window; it ends the schedule only when
the owner's terminal time was not before the cutoff. Both keep their maximum
and a six-bin count: delays below 250, 500, 1000, 2000 and 5000 us and longer;
ages below 25, 50, 75, 90 and 100 percent of the period and at or past it.

`ProbeSync::service` makes at most one step per call: it consumes one finished
report or admits one due slot. Where in the application's pass it runs therefore
decides how much of each window the host uses. The console turn runs it once per
pass. The S2 bench and the shared ESP-IDF/Arduino loop also run it through
`ProbeConsole::serviceSync` right after the owner turn and again after the pass's
last admission, each followed by `FirmwareProbe::dispatchAdmitted`. A slot is then
admitted and handed off in the pass where it falls due, and its report is consumed
right after the owner turn that finished it, instead of at the console turn of that
pass or the next. These calls change no window, cutoff or outcome.

`ProbeSync::service` and `cancel` require time at least as recent as both the
owner's last accepted time and the schedule's last progression. Backwards time
rejects without consuming a terminal or cancelling either side. A caller cannot
report cancellation while leaving the owner request eligible to transmit.

The current owner arms only standard COB-ID `0x80`. The pure codec validates
other supported standard identifiers, but the owner rejects custom routes until
the physical network's identifier/broadcast compatibility is reviewed. No counter
byte is generated: the Lichuan EDS has no `1019`. No drive `1005` write is made.

One independent owner request, retained terminal and adapter queue entry are
reserved for SYNC. Ordinary SDO/result pressure does not consume them. Pending
urgent work takes precedence at owner handoff and again at SDK submission.
Already submitted hardware cannot be preempted. A quarantined SDO channel does
not become available because a SYNC or urgent request exists.

Queue admission establishes no transmission. `LOCAL_TX` needs a matching final
controller report; it proves neither a consumer received it nor any drive effect.
Terminal deadline/cancel/fault/conflict outcomes stay stable. Later reports retire
local storage and remain diagnostic evidence. Release cannot erase an outstanding
external queue entry or make rearming safe. Bus-off, recovery and RX loss disarm;
recovery never rearms or replays the schedule.

## One producer and receive evidence

A valid standard data frame at `0x80` with zero or one byte is a foreign-producer
conflict, even though the local codec supports zero bytes only. Its exact receive
time or interval stays as supplied; processing time is not physical arrival time.
Conflict is latched through host recovery. The application must explicitly record
resolution evidence while disarmed and retired, then separately arm again. An
identifier/byte match never establishes a self echo. The current TWAI adapter has
self-reception disabled; another adapter must provide the same contract.

This passive observation never consumes a configured native route. A custom
heartbeat or PDO at `0x80` still reaches its normal decoder and lifecycle once;
the conservative SYNC conflict stays latched and local production is refused.
In particular, a boot-up must invalidate queued work before it can transmit.

The owner retains passive SYNC observation separately from PDO observations. It
does not attach the latest host slot to the next TPDO and call it a simultaneous
sample. Lichuan supplies no on-wire cycle marker; delayed or duplicated same-ID
frames can cross cycle boundaries. Q27 requires applicable production/retirement
bounds and sample association evidence before qualified same-cycle publication.
Raw finite trial traces can compare timing, but cannot close that gate alone.

## Conditional TPDO1 type

The existing typed communication reads already cover `1005` and all eight PDO
transmission-type objects. `Tpdo1Transition::TRANSMISSION_TYPE` extends the existing
TPDO1 lifecycle with one U8 `1800:02` write, followed by all nine exact readbacks.
It accepts only the explicit opposite 255/1 transition on the reviewed original
three-entry map with event timer zero. A nonzero fixture/firmware/procedure/
authorization record and explicit experiment or qualified scope are required.
The current map/evidence is withdrawn before possible TX; partial effects stay
retained. Restore to 255 is another explicit operation. No save, NMT transition,
remap, motion or automatic restoration accompanies it.

## Buffered RPDO starts remain gated

The [December trials](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261210-attended/README.md) confirmed a controlword-only
RPDO4 map and an asynchronous quick stop on one stationary drive. Q28 still lacks measured remote
buffering, event-timer and withdrawal semantics. No start RPDO is sent by this
implementation. A later start implementation must prove every required RPDO
actually left locally before sending one SYNC and must inhibit all later SYNC
after a possibly buffered start until its remote withdrawal is proved. An
asynchronous `6040` without a start edge does not establish buffer retirement;
local recovery or a successful SDO stop is not that proof either.

The owner treats an unclassified `RpdoWork` as `POSSIBLE_START`. A pending
request prevents arming. A foreign producer inhibits admission and invalidates
unsent work, including frames held for SDK submission. Once delivery is possible,
`pendingStartGeneration()` identifies the latest affected ticket on the interface.
A proved-unsent second member leaves the earlier block in place. Releasing results,
disarming, correcting a producer conflict or recovering the controller never clears it.
Removing local routes also leaves this block in place. The owner refuses
exclusive raw CAN activation while remote retirement remains unresolved.

Keep the owner and the unresolved tickets until all local work has retired.
`confirmRpdoRetirement` takes the latest matching ticket and a nonzero external
record covering **every** possible recipient through that ticket. It only clears
the block. It sends nothing and never arms SYNC. No CL86-C procedure currently
supplies this proof. After an application restart keep the interface inhibited
if remote work might remain. A new owner cannot reconstruct that history.

Only reviewed no-start frames may use the other policies. The target and
Shutdown experiments use `ISOLATED_TRIAL`. After a terminal or result
release, `rpdoTxPending` still identifies an unretired local handoff.
Wait for its retirement before arming SYNC or starting a new isolated trial.
The confirmed asynchronous controlword path uses `ASYNCHRONOUS`
so producer conflict alone does not suppress a stop. A local block cannot
prevent a foreign device from sending a pulse.

## Target-only experiment

Use the [console commands](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/cli_contract.md) on an isolated CL86-C. Keep the drive
released and still with the independent cutoff available. Disable automatic
operations, prevent other writers and check that SYNC is disarmed and exclusive.
Record the original live communication settings of every node. The EDS RPDO2
default includes both target and speed. A live map can instead be empty.

1. With fresh Pre-operational evidence, use `rpdo target-map` with the exact
   fixture, firmware, procedure, authorization and trial records. The trial
   record attests release, standstill, absence of pending motion and the plan
   for retiring buffered targets. The software cannot establish physical
   standstill from a record number. Require a matching readback of identifier
   0x300 + node, type 1, event value 1000, count 1 and word 607A0020.
2. Keep the map reservation. Observe an Operational heartbeat after readback.
   Check state, monitor, velocity, actual position and the original target.
   Select a different marker from -1, 0 and 1 command pulses. These are signed
   object values, not distances from the current shaft position.
3. Issue one marker. Require its exact final local TX. Inspect the target
   before SYNC. A change already visible rules out waiting for SYNC in that
   case. Otherwise arm, send one SYNC, check local TX, disarm and inspect
   again. For a two-marker trial, wait for the first marker's final local
   TX and release its operation ID before sending the second. Keep the
   map reservation. Verify the second local TX before sending SYNC.
   Record elapsed time, timer behavior, drive errors and shaft evidence.
4. Stop on uncertainty or conflicting traffic. No replay. Keep further SYNC,
   enables, motion and saves blocked until the trial is reconciled. Use a
   witnessed cold restart where needed and verify the original map and
   target before reuse. An MCU restart cannot empty a drive buffer.

On [16 December](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261216-targets/README.md#target-only-result)
node 1 returned -1 from 607A about 182 ms after the S2 reported local TX,
before any SYNC. In a separate pair, -1 then +1, the drive returned +1
before and after one SYNC. The type-1 map did not hide the target until SYNC.
Only the readable object was observed. There was no start edge. Internal
latching, withdrawal and the skew of two physical starts remain open.

## Shutdown trial

[CiA 301 v4.2.0](https://blog.mbedded.ninja/misc/can-protocol/cia-301-canopen-specification-document.pdf#page=131)
sections 7.2.2.2 and 7.5.2.35 describe type 0 to 240 RPDO data arriving
in one SYNC interval and taking effect on the next SYNC. Type 1 on a
TPDO instead selects a transmission on every SYNC. A readable target can
change without a new position command. Check an observable state transition
separately. The optional RPDO event timer is a deadline monitor in milliseconds.
Its expiry gives no guarantee that a pending start is discarded.

1. Use an isolated, attended CL86-C with no pending command, no other
   producer and a physical restart available. Record all active identifiers,
   the original empty RPDO4, identity, authorization and configuration.
   Require mode 1, released 6041=8050 and 2100=0011, stable position,
   zero velocity and clear 1001 and 603F.
2. In Pre-operational, `rpdo shutdown-map` selects RPDO4 at 0x500 + node,
   type 1, event 1000 and a single 60400010 entry. Require all five
   readbacks and keep the result. Enter Operational explicitly and verify
   the heartbeat. For an interval measurement, send an empty priming SYNC
   with `sync arm`, `sync once`, `sync disarm`. Check its local TX and
   release its result. General periodic SYNC is excluded during this trial.
3. Repeat the state checks after configuration. The nonzero `released8050`
   record attests these measurements. The firmware cannot verify an
   external record's contents. Use `rpdo shutdown` once. It sends 0006
   without a bit 4 edge. Check local TX, then read 6041 before another
   SYNC. A transition from low bits 000 to 001 already distinguishes
   controlword processing from simple target visibility.
4. If the state is unchanged and all evidence remains current, send one
   explicit SYNC as above and check the state again. On uncertainty,
   stop the trial. Never replay the command. Return to Pre-operational
   and verify restoration after a witnessed restart before reuse.

[On node 1](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261216-sync/README.md#type-1-and-a-released-drive)
the first status reply 168.755 ms after local RPDO transmission was
already 8031. No second host SYNC was sent. The primer preceded the
RPDO by 9.100 s. Do not rely on a one-shot SYNC to hold a start edge.

The trial cannot stop a moving drive. Even a delayed transition would
leave start-edge timing and withdrawal unproved. See the [source review](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/prompt_51.md#controlword-timing).

### Ten-millisecond Shutdown check

Use the same isolated fixture and confirmed RPDO4 as above. With a fresh
release record after NMT Start, use `sync arm` followed by
`rpdo shutdown10 4 trial=R released8050=R [TIMEOUT_MS]` in place of
the manual primer and Shutdown. This is a one-use measurement. The
budget must extend beyond the 100 ms schedule and cover the status read.

The console requests ten empty SYNCs, fixed 10 ms spacing, then disarms.
Only a complete train with ten local TX reports can admit 0006, and the
last slot bounds its handoff. A confirmed local RPDO transmission starts
the ordinary 6041 and 6061 read on the same binding. The retained operation
reports `shutdown_local_tx` for that read. A successful read proves only
that the objects were returned. Compare the 6041 reply time with the last
SYNC and the next nominal instant in the raw trace. A late reply cannot
resolve behavior within the cycle. No eleventh SYNC is scheduled.

On any failure keep the outcome, check release independently and never
replay the operation. Read failure after confirmed TX leaves the effect
uncertain. Commands that could change the selection or release the map
wait for a terminal. Stops and SYNC disarm remain available. Cancellation
can interrupt the train or a pending read. It cannot recall a submitted
frame. Follow the restoration step above.

On [17 December](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261217-clocked/README.md)
the S2 processed the first changed TPDO 14.425 ms after the tenth SYNC
handoff and 10.961 ms after it in the same-pass dispatch retest. Node 1
reached 8031 without another SYNC both times. Neither trace can locate
the transition within the 10 ms cycle. Keep queued starts disabled.

### Current two-node qualification

[Prompt54](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/reports/prompt_54.md) tested the two CL86-C specimens on the S2 image
identified in its manifest. After correcting diagnostic output throughput, the
short 10 ms/500-slot capture passed without receive-record loss. The requested
1800-second run stopped at 42988 of 180000 slots with `MISSED_DEADLINE`: the
application consumed a confirmed result 724 us beyond its fixed slot cutoff.
All 42988 TPDOs from each node were captured; this is not a 30-minute pass.

A separate 100 ms/600-slot (nominal 60-second) baseline passed on the same image.
That was the longest pass on that image. Measured values describe owner processing
and S2 receive bounds; wire occupancy, same-cycle sampling and physical skew
remain unmeasured. Prompt56 owns the phase-cost and scheduling follow-up before
the same 10 ms sustained request is repeated.

On 2026-12-07 image `89cad59b` missed after 996 and 2287 slots although each
failing slot had been sent and confirmed in its window: the slot was judged at the
time the application consumed it. Since `65cc7e97` the owner stamps each terminal
with its processing time and the slot is judged at that time. Image `65cc7e97`
then completed 180,000 of 180,000 slots at 10 ms in 30 minutes on both nodes
(`LOCAL_TX`, all confirmed; handoff gaps 8332 to 11729 us; 30 slots consumed at an
age of 10.0 to 10.8 ms, which the old rule would have missed). The host wire
capture of that run covers only its first 80 s (UART byte loss, backlog S45); see
the [bench record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261207-attended/README.md).
On 2026-12-08, after the ESP-Prog-2 firmware update, the same image repeated the
30-minute run with 180,000 of 180,000 slots, and the host captured all of it:
TPDO1 from both nodes 180,000 times each, gaps 7.2 to 15.1 ms, mean 10.0 ms, no
capture gap ([bench record](https://github.com/janhavelka/MotorControl-CAN/blob/main/docs/bench/20261208-attended/README.md)).

The host watch retains all raw frame types in `ids`. Separate `tpdos` counts
and interval metrics require standard data frames on `181`/`182` with the
reviewed seven-byte layout (`6041:16,6061:8,6064:32`). RTR, extended or
wrong-length frames on those numeric identifiers remain raw evidence but fail
target coverage. A valid layout proves neither a fresh map nor same-cycle identity.
