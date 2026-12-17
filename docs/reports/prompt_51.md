# Prompt 51 host SYNC and synchronous PDO evidence

Status: **Partial**. The finite host producer, owner/adapter/console path and
conditional TPDO1 type setting are implemented and tested. A CL86-C specimen
responded to every SYNC in two short sampling trials. Same-cycle qualification
(Q27), buffered RPDO behavior/withdrawal (Q28), the M09 map and prompt 56
throughput remain distinct gates. No common motion start or sustained 10 ms
qualification is claimed.

The retained one-node, 20-frame 10 ms capture predates prompt56 and is
exploratory evidence. It does not satisfy this prompt's gated 10 ms
qualification criterion.

The [fresh independent audit](audit_50_51.md) records subsequent routing and
stale-time corrections, integrated verification and the unchanged feature gates.

The [source review](prompt_51_sources.md) records fresh RS/FieldCore revisions,
original EDS/manual and pinned implementation facts. RS has no SYNC counterpart;
CONVENTIONS records the CANopen-specific names. The [SYNC guide](../sync.md) owns
the implementation, timing and retirement contracts.

## Implemented and reviewed scope

- Pure DLC-zero codec and finite fixed-origin caller-owned schedule, supporting
  60,000 slots at 10 ms; checked arithmetic, exclusive cutoffs and no catch-up.
- Independent owner admission/result/adapter capacity, urgent precedence, final
  local TX evidence, explicit arm epochs, foreign-producer conflict and fault disarm.
- Passive SYNC observations preserve exact, bounded or unknown receive time.
- Shared ProbeSync/console in native, Arduino/IDF and S2 assemblies; passive startup.
- Existing typed `1005` and all eight PDO-type reads reused. Conditional TPDO1
  type 1/255 uses one U8 write plus exact readback and retains uncertain effects.
  S2 `J` and its protocol-6 runner use explicit isolated experiment scope.
- The prompt's former suggestion that an asynchronous `6040` could cancel a
  buffered synchronous RPDO was corrected. That write does not prove withdrawal.
  No RPDO-start path is enabled.

Independent reviewers traced queued TX, cancellation, time, result retention and
source premises. Corrections preserve an owner terminal that wins cancellation,
prevent an old schedule resuming across disarm/rearm, and end a schedule on a
between-slot bus-off/conflict. An unrelated owner failure invalidates the helper
instead of leaving it stuck. Late TX reports remain separate diagnostics.

Integration checks found missing test/package inventory entries and a Python
capability parser limited to prompt 50. The parser now checks the producer's
positive uint8 owner field, with positive and hostile-stream regressions; owner
metadata does not grant a capability.

## Physical fixture and procedure

The new image was flashed through ESP-Prog2 COM15, USB serial `94A990398B40`.
Its ELF SHA-256 is
`77b4c9ffc43737f08d5da378ccb82fb7400f771b8e23a65295028ab562af3106`.
The [boot capture](../bench/20261116-p51-new-ping/rx.txt) matches
[the build/flash record](../bench/20261116-p51-flash/build.json), including exact
input hashes. This was base `63060047` plus the retained source changes, not an
unmodified HEAD build. Startup had the controller closed and transceiver silent.

The existing OPTAK S2/TJA1051 fixture uses RX16/TX17/silent18 and two CL86-C drives
with LC60H2127 motors, nodes 1/2 at 1 Mbit/s. One lead owned the UART. No new
supply, electrical, shaft or independent CAN observation was available.
Fresh [communication records](../bench/20261116-p51-preflight/rx.txt) showed
`1005=80`, all eight PDO types 255, heartbeat zero and the retained default maps.
[Identity](../bench/20261116-p51-identity-state.txt) remains raw
`1009=0C`, `100A=20`, `2000=0400`, `2001=0200`, not a decoded vendor firmware version.
Fresh status/monitor/feedback reads retained `6041=C050`, mode 3, `2100=0015`,
`2101=2102=0`, `606C=0`, and `6064=16846/16845`. These are drive reports,
not independent standstill observations.

Explicit [network setup](../bench/20261116-p51-network-setup/plan.json) wrote
`1017=1000 ms` and requested Operational on both nodes. The subsequent type-1
experiment explicitly requested Pre-operational on node 1, changed only
`1800:02`, read back all nine configuration fields, and requested Operational.
No NMT transition was hidden inside a SYNC or type-setting API. No flash write
occurred during production. No enable, motion, RPDO, fault clear, save or reset
was issued in this stage.

## Trial outcomes

| Trial | Observed result | Evidence and limit |
| --- | --- | --- |
| (a), all PDO types 255, one SYNC | One `LOCAL_TX`; no observed EMCY or changed status/monitor values | [Raw console](../bench/20261116-p51-type255-once.txt), [post-state](../bench/20261116-p51-type255-post-state.txt). No claim about an unobserved internal effect. |
| Type 255 to 1 on node 1 | One U8 write acknowledged; all nine readbacks match | [19-service record](../bench/20261116-p51-type1-setting/rx.txt). This proves stored contents on this specimen, not general firmware support. |
| (b), 20 SYNCs at 100 ms | 20 local TX completions and 20 TPDO1 frames | [Raw capture](../bench/20261116-p51-type1-100ms/rx.txt). Node 1 `181`, DLC 7, payload `50c003ce410000`; zero captured EMCY. |
| (b), 20 SYNCs at 10 ms | 20 local TX completions and 20 TPDO1 frames | [Raw capture](../bench/20261116-p51-type1-10ms/rx.txt). Same payload; zero captured EMCY. A short one-node discovery run, not the required ten-minute/two-axis qualification. |
| Explicit restoration to 255 | One U8 write acknowledged; nine readbacks match | [Restoration](../bench/20261116-p51-restore/rx.txt), followed by [complete communication reads](../bench/20261116-p51-final-communication/rx.txt) of both nodes. |
| (a2), RPDO target buffering; (c), common start | Not run | M09 map/partial-effect contract and Q28 remote buffering/withdrawal evidence are absent. |

The [read-only analysis](../bench/20261116-p51-sync-analysis/analyze.py) reproduces
[counts and timing bounds](../bench/20261116-p51-sync-analysis/summary.json) from
hashed raw captures. Each eight-second passive watch recorded 36 frames: twenty
TPDO1 frames and eight heartbeats per node, with no tap loss, untimed frame or
unprinted frame. Node 2 remained type 255 and emitted no TPDO1 during these watches.
The owner correctly left the new TPDO traffic unqualified (`accepted=false` in
its trace); an experimental response does not bypass the map/provenance contract.

At 100 ms, host enqueue intervals were 99,000..101,000 us; at 10 ms they were
7,996..11,000 us. These are host processing measurements, not physical SYNC wire
jitter. Ordered RX bounds relative to the corresponding enqueue were
255..1343 us and 253..1295 us respectively. Pairing by order is an experiment
comparison, not proof of cycle identity or sampling latency. Receive bounds were
981..1088 us wide and 994..1040 us wide respectively. No independent bus timestamp
or observable cycle marker was available.

The copied watcher retained every RX frame. UART diagnostics had historical
ring overwrites before each debug session; the overwrite counters did not grow
during either trial. At debug-off the 10 ms run still had 31 pending console
trace records. Both runs retained all twenty enqueue and TX-report records, but
the console trace is not claimed to be a lossless general traffic logger.

The attempted `read state errors` after trial (a) was refused by the existing
Q20 read gate before TX. That refusal is retained; it was not bypassed. Supported
status/monitor reads and the passive EMCY capture supplied the stated observations.

## Final bench state and resources

[Final reads](../bench/20261116-p51-final-state.txt) confirm the host producer is
disarmed, inactive, without retained work or a foreign-producer conflict.
Both nodes have all eight PDO types 255 and unchanged maps. Both remain
Operational with heartbeat 1000 ms from the explicit setup; no save was requested
and persistence is unmeasured. Final status, mode, monitors and feedback match the
pre-trial values above. No claim of physical standstill is added.

Final controller counters report zero errors, dropped RX and TX rejection.
Maximum observed owner service gap was 4259 us. Runtime high-water evidence leaves
5604 of 12288 stack bytes free. The static S2 `-Os` check passed with no budget
breach: largest known chain 5952 bytes, largest frame 2000 bytes. It is a lower
bound with incomplete SDK/indirect-call coverage, not the full runtime stack use.

## Verification

- Combined native build passed. Full CTest executed 150 tests: 146 initially
  passed and four integration checks failed. After the fixes above, all four
  passed; initial failure logs remain retained under `.build/p51-full`.
- The updated hostile-stream Python suite passed 37 tests; the PDO runner suite
  passed 57. Focused SYNC, owner, TWAI, PDO configuration and console regressions passed.
- Isolated package consumers passed all 32 commands. Actual test registration
  passed. Strict Doxygen 1.13.2 passed (38 headers, 156 free functions).
- S2 firmware built, flashed and passed the fresh read/setting/SYNC/restoration
  checks above. Ledger, generated declarations, API coverage, prompt integrity
  and code/document diff checks passed on the final pre-commit tree. Raw bench
  logs retain original CRLF and trailing blank lines; their staged bytes were
  compared exactly rather than normalized to satisfy whitespace formatting.
- The first remote Clang run compiled successfully and passed 149 of 150 tests.
  Its retained-capture contract rejected the new mixed console-JSON/watch records
  as unknown; these captures were acquired after the original local full run.
  The evidence grammar integration is corrected and checked without exempting
  unknown records or rewriting retained traffic.
- Required remote CI is checked on the final pushed commit; its result and link
  belong in the handoff. No older green run verifies this change.

## Remaining acceptance criteria and next work

Q27 still needs applicable sample-production/retirement bounds or an observable
marker before assigning a qualified SYNC identity to TPDO samples. The host's
slot number cannot disambiguate delayed same-ID frames. Keep the production
sample gate closed; the narrow type-1 observation is recorded in the ledger.

Prompt 56 delivered the faster producer. The [December 8 capture](../bench/20261208-attended/README.md)
recorded 180,000 TPDO1 reports per node over 30 minutes at 10 ms. The
[December 10 campaign](../bench/20261210-attended/README.md) demonstrated
asynchronous RPDO4 on one stationary drive. Neither measured a common start.

## Target-only experiment, 2026-12-16

The [procedure](../sync.md#target-only-experiment) keeps the common motion API
unchanged. A CL86-C trial maps just 607A to RPDO2. Configuration uses the
existing seven writes, five readbacks, identifier checks, retained failure
state and owner reservation. A separate marker request accepts only -1, 0
or 1. The trial record ties the caller's release and standstill review to
that map. A matching live Operational observation and disarmed SYNC are
required. Each inspection grants one reviewed signed upload. No controlword
or save is part of the trial. A marker is a target, never a proof of
start-edge withdrawal. Q28 remains closed for starts.

The original EN86 and ZH86 manuals (pages 3, 11, 15 and 16) and EDS V1.1
matched the [reviewed hashes](prompt_51_sources.md). Page 11 and the EDS
agree on signed 32-bit 607A. EN86 page 16 prints I3C. The EDS has writable
1401:02 and :05 (U8 and U16), 1601:00 (U8, 0 to 4), U32 map entries
and a two-entry default. Both live maps were empty (run 839). Type 1
buffering is a hypothesis from protocol mechanics. The manuals give no
latching or cancellation guarantee. CANopenNode's pinned CO_RPDO_process
checks syncWas for synchronous processing. It cannot establish drive behavior.

MotorControl-RS at `0f2aed1` had two untracked example manifests.
`examples/common/RtuBusOwner.cpp::BusOwner::service` checks caller time
and expires queued work. Keep that practice, without adopting RTU timing
or inventing a common SYNC API. FieldCore-node at `6cdcfb66` was clean.
`src/devices/rs485_motor/Rs485MotorModule.cpp::startMotor` checks deadlines
and target identity before admission. The CAN owner retains separate route
and node epochs. Neither sibling was modified.

Native checks cover wrong or missing trial records, wrong model, width, map,
type, identifier collision, per-field readback mismatch, stale epochs, signed
bytes, no implicit controlword and no retransmission. An initial console
fixture queued three refusal replies without draining its bounded output.
Servicing the consumer after each command kept all refusal assertions and
the zero-drop check. The expanded help also exceeded the reply buffer and
was shortened. The operation map now includes the marker and inspection.
An independent reviewer checked frame construction, ownership and SYNC
ordering. The console refuses arming while an RPDO result is pending or
failed. External callers must also wait for each final local TX.

The [first hardware attempt](../bench/20261216-targets/README.md#first-mapping-attempt)
applied the RPDO2 map on node 1. Its local operation lost its sequence during
readback. [Prompt 70](prompt_70.md#configuration-readback-during-startup-supervision-16-december)
records the reproducer and fix. A failed operation may leave a working map on a
drive. Do not retry it automatically or infer that the old map is still active.

The [retest](../bench/20261216-targets/README.md#target-only-result) confirmed
the type-1 map. Node 1 exposed -1 before SYNC. With two transmissions, -1
then +1, it exposed +1 both before and after SYNC. Release each completed
marker result before submitting the next. The cold restart restored the
original map and target. No controlword edge or physical start was tested.

## Controlword timing

The [CiA dictionary, p. 97](https://www.can-cia.org/fileadmin/cia/documents/brochures/can_dictionary_v13_2026.pdf#page=97)
describes actuation at SYNC. [CiA 301 v4.2.0](https://blog.mbedded.ninja/misc/can-protocol/cia-301-canopen-specification-document.pdf#page=131)
sections 7.2.2.2 and 7.5.2.35, table 68 and figure 68 place the last
synchronous RPDO of one interval at the next SYNC. The receiver's type 1
belongs to the synchronous range. It does not specify the latency of an
SDO read or the mechanical delay. Subindex 05 is an optional deadline
monitor in milliseconds. There is no specified cancellation on timeout.
The [pinned stack](prompt_51_sources.md#pinned-stack-mechanics) checks
`syncWas` in `CO_RPDO_process` before copying a synchronous receive buffer.
That example cannot identify the stack inside a CL86-C.

[Lichuan](https://en.xlichuan.com/product-xq/143.html) advertises multi-axis
synchronization. Both retained [English](../reference/vendor/86C_CANopen_user_manual_en.pdf)
and [Chinese](../reference/vendor/86C_CANopen_user_manual_zh.pdf) manuals
describe position mode and a rising edge on 6040 bit 4 on PDF pages 11
and 12. They associate 0006 with low status bits 001. Neither defines
type-1 latching, skew or withdrawal. The [EDS](../reference/vendor/LC_StepDriverCAN_V1.1.eds)
lists 1005=80 hex, 1401/1403 subindices 01, 02 and 05 as RW U32, U8
and U16, type 255 and timer 1000 by default. It lists 607A as signed
32-bit RW, 6040 as unsigned 16-bit WO and 6041 as unsigned 16-bit RO,
all mappable. Preserve the manual's conflicting RW for 6040. Observe the
state through 6041. Do not query 6040.

The [previous targets](../bench/20261216-targets/README.md#target-only-result)
all preceded the first host SYNC. Also, 607A can be a stored command
without a start edge. The [Shutdown trial](../sync.md#shutdown-trial)
addresses both limitations by priming a cycle and observing a status
transition on a released axis. A single 0006 contains no start edge.
The two tests use timers 1401:05 and 1403:05 respectively. Neither tests
the original RPDO1 timer 1400:05.

[Run 1009](../bench/20261216-sync/README.md#type-1-and-a-released-drive)
showed the status transition before another SYNC. The 9.100 s gap
from the primer means a dependence on a continuous clock is still possible.
A single common SYNC is unsuitable as the sole start barrier here.

MotorControl-RS at `535bce5` still had the two untracked example manifests.
`examples/common/RtuBusOwner.cpp::BusOwner::admitUrgent` and `collect`
keep urgent admission and reply evidence separate. Adopt that distinction.
There is no common SYNC operation. FieldCore-node `6cdcfb66` was clean.
`src/rs485/Rs485Task.cpp::pollModules` runs around transport processing.
Keep time and service scheduling in the application. Neither sibling changed.

## Ten SYNCs before Shutdown, 17 December

[Run 1074](../bench/20261217-clocked/README.md) replaces the 9.100 s
idle interval in run 1009 with a ten-slot clock. The operator commissioned
one type-1 RPDO4, checked release and entered Operational. The new
`rpdo shutdown10` command requires all ten local SYNC confirmations,
disarms the producer, admits one 0006 in the last slot and requests 6041
and 6061 through the ordinary read path after confirmed transmission.
It never requests the next SYNC or a motion edge.

The RPDO handoff was 5.781 ms after the tenth SYNC handoff, before
the next nominal instant. The S2 processed TPDO1 with 8031 at +14.425 ms
and the 6041 response with 8031 at +20.092 ms. The state transition
without a further SYNC is reproducible with a short gap. Whether the drive
acted within the nominal interval remains unknown. The type-255 TPDO1
was asynchronous. These processing times cannot resolve a drive timer,
internal sampling phase or physical start. Keep a queued start unavailable.
A future test must resolve within-cycle timing and withdrawal before
attempting a common trigger.

Two native tests exposed separate problems.

- Suppressing the RPDO transmit report left an admitted operation pending
  after the transport had retired its last possible report. A later fake
  report was impossible because the transport had already dropped that
  request. The owner now completes it as a transport error and preserves
  possible transmission. The commissioning test covers this path, failed
  transmission, SYNC loss, disarm, aborted readback and success. It checks
  the frame sequence and refuses replay.
- The example checked for newly admitted SDO, NMT and SYNC work at the
  end of a pass. It missed a newly queued RPDO. The firmware test admitted
  one at 20 us with a 50 us cutoff and saw zero submissions at 25 us.
  The firmware now checks the pending flag and samples time again. The
  same case sends once. A missing clock prevents dispatch and the 50 us
  case expires unsent.

After a witnessed restart all 190 communication entries matched the
original baseline. [Run 1101](../bench/20261217-clocked/README.md#timing-in-run-1101)
tested the same-pass dispatch change on image `429aa761`. The S2 processed
the 501 TX report 2.245 ms before the next nominal instant and TPDO1 with
8031 at 2.463 ms after it. The SDO confirmed 8031. No further SYNC was sent.
That brackets the host observations only. An earlier processing time in one
run cannot establish lower drive latency. For a conclusion within one cycle,
use independent wire timestamps or a drive-side measurement. Leave a common
start closed in the meantime.

The [second cold restart](../bench/20261217-clocked/README.md#second-restoration)
cleared the retest map. All 190 communication and 44 readiness readings
matched the pretrial baseline. This closes the Shutdown experiment.
Clearing a map by power cycling does not demonstrate withdrawal of a
queued start on a powered drive.

MotorControl-RS at `535bce5`, including the two untracked manifests, is
unchanged since prompt 51. Keep the distinction between urgent admission
and result collection in `examples/common/RtuBusOwner.cpp` above.
FieldCore-node at `4f6b591d` was clean, unchanged since prompt 54.
`src/rs485/Rs485Task.cpp::pollModules` retains application scheduling.
Neither sibling supplies synchronous drive semantics.
