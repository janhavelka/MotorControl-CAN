# Prompt 68 — CAN application task and headless operation

The [one-axis program](../../examples/minimal_axis/main.cpp) exercises the common axis API using the
real Lichuan profile on a native fake CAN server. The larger assembly runs the same command service
and job runner on the host, Arduino and ESP-IDF. All slots and queues have fixed capacities.
[Native application guide](../native_application.md) · [Firmware guide](../firmware_examples.md)

## Application and source boundaries

| Source inspected | Decision |
| --- | --- |
| MotorControl-RS, clean `7976d867`, `examples/common/RtuBusOwner.cpp` (`BusOwner::service`), `examples/probe_cli/OwnerWatchdog.h` (`begin`, `completed`) | One service owner and feed after its pass. The native application supplies time. CAN uses event wake in place of the RS example's tick delay in `examples/probe_idf/main/IdfPlatform.cpp`. |
| FieldCore-node, clean `b5ab02a9`, `src/rs485/Rs485RuntimeIngress.h` (`IngressState::reserveMotor`), `src/rs485/Rs485Diagnostics.cpp` | Reserve a terminal before enqueue, compare exact identities and retain results through pressure. CAN needs independent lanes per axis and continues receiving asynchronous traffic while an SDO is active. The ESP port uses static internal RAM. |
| FieldCore-node, `src/system/WatchdogRuntime.cpp` (`hardwareBegin`, `hardwareFeed`) | Check TWDT state, configure or reconfigure, subscribe, and feed the CAN task itself. FieldCore subscribes its main loop. CAN initialization failures await explicit recovery. |

During integration the local RS checkout advanced through `207231d1` to `6eeadcca`, with
unrelated working-tree changes. The owner, watchdog and idle implementations above matched the
initial audit, including local edits in the comparison. The RS loop throttles its watchdog feed
to 100 ms. The dedicated CAN task feeds after each completed pass.
FieldCore-node remained at `b5ab02a9` on its clean `rodtester` branch.

This change adds application sequencing, ownership and measurement. Existing CL86-C operations
retain their native preflight, exact units, model and firmware gates. No new vendor object or timing
was inferred. Source-confirmed behavior includes the native interruption fence and the checked-stop
observation that can clear it. An interrupted transmitted move can have acknowledged execution and
uncertain arrival. Its retained result still describes that move after a later checked stop.

## Bounds and failure behavior

The GUI-free runner and the console use the same command ingress. Every accepted request has a source,
caller ID, owner token, original binding and deadline. Admission can fail before work with a full queue
or exhausted result storage. Taking an event releases no result. Execution, uncertainty, and
checked standstill travel with the retained terminal. Each pass considers urgent stops, recovery,
then ordinary work. The empty supervisor schedules no restart, retry, enable or fault clearance.
[Runtime contract](../can_owner.md#application-command-ingress)

One job can have background motion on two lanes. A fault, loss of presence, changed binding or
uncertain result aborts the table. The runner requests urgent stops for axes it started and waits
for their outcomes. If its own stop was in flight, it adopts that result. It never repeats an
ambiguous stop. The job reports an unconfirmed stop when admission or observation failed. Full
result slots, event loss, original queue deadlines, exact result transfer, headless waits and
stopped-peer behavior have native regression coverage.

The stop bypass applies until ordinary work enters the native session. An in-flight frame can
still reach the drive, and the original operation keeps that transmission evidence. The job
observes newly published faults and terminals before the worker selects another command.

The blocked-console regression reproduced a move reaching the fake drive after a later stop had
already settled. The console had reserved a runtime slot, then deferred native admission until
there was room for its reply. The worker now checks cancellation, the original stop cut, binding
epochs, motion inhibit and deadline again at that deferred admission. A checked HALT and a
refused stop each withdraw the older move before its trigger.

Waiting for reply capacity also keeps the line in a separate pre-dispatch state. When capacity
returns, the worker takes its new owner snapshot and runs the supervisor and job before it can
start that line. A second regression raises a fault on the peer on the same pass that output
reopens and verifies the queued move never reaches the native profile.

## Verification

The initial read-only S2 regression used ESP-Prog2 serial `94A990398B40` on COM15 with image
`3ada5d1e`. Both nodes completed 22 read-only SDOs. Both reported `2100=0011`, `6041=8050`
and zero velocity. Positions were −1520 and 4001. The stored targets were −1520 and 4000,
with native speeds 1 and 30 RPM. The two drives had acceleration/deceleration times of 1000/1000 ms
and 500/500 ms respectively. These are specimen readings, independent of the native tests.

For the simultaneous travel trial, each node was staged on its own and returned partway toward
its saved target. The original five RAM settings and released standstill were verified on that
node before selecting its peer. The resulting actual positions were −1447 and 1865, leaving
73 and 2135 command increments of available travel. Both drives retained their original targets.

On the first integrated image (`d1866a11`), a ping matched the flashed ELF. Before the
console opened, the active controller correctly reported both routes unconfigured. An earlier
regression script expected configured routes at this point and stopped before sending a request.
Opening the console established the two routes; both nodes then passed the 44-upload regression,
with zero bus-off, RX overflow or failed recovery. The task reported a subscribed watchdog,
474 passes/s in its last rate window, a 3524 µs maximum service gap and 10732 bytes minimum
free stack. These readings were taken before job motion.

The local native build registered 194 tests. A combined run passed 186, and the package,
firmware verifier, ledger, operation map and bench CLI gates passed individually. The planning
integrity gate, its 22 mutation tests and the 22 repository checker tests passed on a tracked
snapshot; the shared checkout also contains unrelated untracked reference material. The
deferred-dispatch regressions additionally passed optimized C++11 builds and repeated
combined runtime, motion and job runs.

Strict Doxygen 1.13.2 passed. The S2 and S3 stack checks used the actual ESP-IDF 5.5.5 compile
commands at both optimization settings. The largest known direct call chain was 7344 bytes
against an 8192-byte limit, with no waivers. The firmware task has 16384 bytes. An Arduino S3
firmware and its source-parity check also passed. Physical watchdog expiry and wired I/O trials
belong to prompt 69.

On `27b439ea` the configured console passed the 44-upload regression. Its released TA read
records still owned the node sessions, so the first raw readiness request was refused before
transmission. The documented `x` command retired both idle reservations without any CAN traffic.
Both raw 30-upload readiness checks then passed. The first independent TY motion arming succeeded.
The second returned `TRIAL_REFUSED reason=memory; no work`. After the two explicit guarded stops,
the drives reported released standstill at −1440 and 1859 with all five original RAM settings.
No job move had been admitted. Heap inspection reported 18340 bytes free, a largest allocation of
7680 bytes and largest free blocks of 7780, 2532 and 4436 bytes in the three regions.

The S2 ELF sized `ProbeMotion` at 7424 bytes and the original `BenchAxis` at 4512 bytes.
Only one of the free regions could hold either object. Placing the 1408-byte axis records
independently allows all three pieces to use separate existing regions. Every placed axis
still owns its records for its whole lifetime. A failed reservation returns all its blocks
before publishing an attachment.

The corrected S2 image `e6b81b10` passed two independent armings and the two-axis demo.
Node 1 moved from −1440 to −1454 before its scheduled HALT. Node 2 moved from 1859 to 2209
before the job stopped it. Both original moves retained cancelled, uncertain results. Both
urgent stops retained checked standstill. The runner waited with the original reason and
issued no replay. The final read-only verification confirmed both releases, unchanged positions
and all five original settings. Node 2's latched running bit after a moving QUICK_STOP tripped
the first host check. Subsequent position and velocity reads confirmed the native stop's
two-sample evidence without another command. The worker sustained 303 passes/s across the
stop interval. Its peak gap was 9557 µs and minimum free stack was 6716 of 16384 bytes.
[Fixture records, image hashes and retained identities](../bench/20261202-p68-runtime/README.md)

The mixed-producer test on the real native profile reproduced a job issuing QUICK_STOP on
another producer's move after the job's own request was refused. An abort now withdraws
undispatched job requests by exact identity, retains their cancellation results and stops
only lanes on which job motion began or may have begun. A previous job move on the same
lane still counts. A separate fake-CAN test delivers a nonzero EMCY during a job dwell
without another download. The shared Arduino/ESP-IDF worker observes the bound node's fault
and aborts the job on the same pass.

## Independent audit

The native worker reproduced an input wait that failed before its first frame. Its state
read included `60FD`, outside the ordinary read policy. The runner now uses the existing
`2101` logical input field (X0 through X6) and the `2100` running bit with `606C` for
standstill. The original English CL86-C manual, PDF page 17 (printed page 15), defines
those seven effective-level bits and calls `2101` read-only. The EDS entry is U16 and
lists RW. The job reads the object. A native test records the uploads for both waits
and another checks the abort code and uncertainty on failure.

Group-stop regressions change a member's binding before dispatch and issue a faster stop
on one lane. The original peer still receives its stop. Typed work retains its borrowed
attachments through settlement. A submitted console enable cannot acquire a new axis while
queued, and an ordinary probe can retain its destination without a motion attachment.
Wired-stop tests hold console output, change the pin after the stop, and check that the
first result is delivered exactly once. Other cases cover a producer submitting after the
worker sampled its clock, a missed reply across statistics reset, and a headless failure
whose cause survives the job's remaining stops.

The positional-timeout, default-timeout and estimated-move tests fill the output queue, then
advance the owner's clock to the original cutoff. Each request produces an expired terminal
before device work. An intervening change to the move intent also refuses the old estimate.

For this audit MotorControl-RS was clean at `42730d58`. Its
`examples/common/RtuBusOwner.cpp::BusOwner::service` checks the original cutoff while a
request waits. FieldCore-node at `890adee6` had local changes outside the RS485 ingress.
Its `IngressState::reserveMotor` reserves a result before the command is handed to its
worker. CAN retains independent stop capacity on each axis.

The final integrated firmware at `868a5c47` passed the 44-upload two-node S2 regression
after a matching flash/ping and explicitly requested controller start. Both drives retained
their released positions, zero velocity and original settings. Two read-only coordinate
witnesses placed both complete axis attachments on the integrated S2 firmware. After its
second successful attachment the board had 5900 bytes free, largest block 2816 bytes.
Strict Doxygen passed.
Stack checks using the S2 and S3 ESP-IDF compiler commands passed at both optimization
levels, with a maximum known chain of 7232 bytes against the 8192-byte limit and no waivers.
The ten offline bench CLI tests exceeded CTest's 30-second limit during concurrent builds.
They passed directly, then passed under the same CTest limit in 24.25 s.

### Integrated verification

Three parallel reviewers examined timing, state evidence, and the job and queue
implementation. Their findings were checked against the source and diffs. On the
integrated firmware revision `868a5c47`, all five CI jobs passed, covering Windows GCC,
Linux GCC and Clang with ASan and UBSan, Arduino, and ESP-IDF with S2 and S3 stack
checks. [CI results](https://github.com/janhavelka/MotorControl-CAN/actions/runs/46902844098)

All 194 registered native tests passed locally across the full run and two reruns.
The repository test timed out on its first run and passed in 30.68 s on rerun. The
documentation test picked up Doxygen 1.15.0 on PATH and passed with the pinned 1.13.2.
Package consumers, strict Doxygen extraction, and the pinned Arduino compile and
source-parity check passed. An earlier local full verifier hit its 600 s build limit.
The integrated GCC Release build and its tests were verified directly.
