# CAN bench facts and evidence gaps

The [December 2 audit](bench/20261202-prompt-audit/README.md) verified the
running protocol 19 image at `83d90d2c`. Both nodes ended released at zero
reported velocity, with all 38 baseline fields restored. The final controller
and node queues were clear. Physical travel and switch qualification remain
open.

The December 1 prompt 77 campaign ended with S2 route protocol 18 and CAN
active on COM15. Both nodes reported released and zero velocity. Volatile
DI trials settled with matching restores and final equal 38-field snapshots.
The final link had no pending or unresolved request. Physical wiring and
motion remain unobserved for this campaign. [Captures](bench/20261201-p77-fixture/README.md)
and [prompt 77 disposition](reports/prompt_77.md#bench).

Prompt54's [campaign and raw records](bench/20261116-p54/README.md) supersede
the live-session portion below. Final image ELF is
`96d81d97f62471950bfa4589c2bb21cd8bb2eda0f97b150d8bef26ceb4b8c469`,
protocol15/PDO7 on COM15. CAN is active; SYNC is disarmed with no held schedule,
trial, watch or capture. Both TPDO1 types remain1, with no persistent save.
The [qualification report](reports/prompt_54.md) records the failed sustained
10 ms attempt (42988 slots, complete receive capture) and passing 100 ms/60 s
baseline. They qualify no physical motion or same-cycle sampling.

Node1's uncertain stop52012 remains unresolved: the new 600-second boot watch
saw only Operational heartbeats, no external session boundary. Node2's explicitly
interrupted position54004 has a successful separate checked quick stop, but its
original trajectory fence remains; velocity54006 refused before writes.
Node2 was last directly read in mode3, status4050, monitor0014, position36162,
velocity0. Later TPDOs carry no velocity field. Both histories survive MCU
flashing in this handoff; volatile counter0 is not a new motion allowance.
The durable campaign retains six of twelve weights. No further motion is
admitted by treating a host restart as drive reconciliation.

Previous session: [prompt52](reports/prompt_52.md), 2026-11-16. The S2 bench
image ELF is `9a96eecef07ecfe01166dee0d08995a68aede90daf2a973882398101a206187b`,
protocol14, SDK5.5.5, COM15 / ESP-Prog2 serial94A990398B40. CAN remains active,
host SYNC disarmed, no active operation; final typed-read record52036 is held.
Node2's checked moving quick stop completed, TPDO1 type255 was explicitly
restored, and NMT Operational was explicitly requested. Final reports: mode1,
`6041=4050`, `2100=0014`, `606C=0`, stable `6064=35981`, `1001=603F=0`.
These observations do not establish independent physical standstill.

**Node1 remains quarantined after unconfirmed stop52012.** Its temporary TPDO1
type1 remains in place. No subsequent node1 SDO was sent. A requested power
cycle has not been evidenced; a90-second watch saw normal heartbeats only.
Do not use an MCU restart, new host binding or normal heartbeat to erase this
obligation. Establish the external drive-session boundary, then inspect and
restore its type explicitly. The earlier bench states below are historical.

The [raw measurement report](reports/prompt_52_measurements.md) separates the
positive velocity change, all eight position cases and the moving003F stop
from finished-operation qualification. Bare writes without an observed active
curve effect remain closed. Shafts were not independently watched.

The [prompt48 campaign](reports/prompt_48.md) retains current-image bounded
read/console load on both CL86-C specimens. The high-load capture has one
64-byte diagnostic deficit after the console accounting boundary; the precise
UART/bridge/USB/host cause remains unresolved. This is independent of the
reported CAN/SDO outcomes and needs simultaneous external observation.

Current review, 2026-11-15: the shared IDF S2 console uses UART0/core 0; its
ordinary configured image remains CAN-inactive. The separate S2 bench image
includes the shared console over its existing owner and explicitly gated bench
routes. Its final campaign source build passed at
`bf8a0d9518c6b42ff06d4f29516bf82ee66abf79` with the pinned ESP-IDF 5.5.5 SDK,
43 reviewed source hashes and actual S2 ELF/BIN outputs checked; see
[firmware support](firmware_examples.md). The pre-replacement UART, requested-silent
capture and DEC-1 baseline are retained under
[`20261115-p47`](bench/20261115-p47/00-uart-intake/result.json), with the old running
image identified as `0db0c1f2` / ELF `1f8d76db`. These observations do not establish
electrical silence, local TX retirement on the wire, remote-session drain or
physical motion. T04/H04 remain open. The dated checkpoints below retain their
original scope and are not a current fixture baseline.

The [prompt47 report](reports/prompt_47.md) records final-image identity/state
captures and one finite +30 rpm trial per node, each followed by its own quick
stop. Both retained all 88 terminals/264 traffic records, reported zero velocity
afterward, and ended without unresolved stop evidence. These are unattended
controller observations, not measured shaft motion or standstill. Both axis
contexts fit after the console allocation fix: 2,880 free heap bytes, largest
block 1,024, stack high-water free 5,636; the trials' maximum owner gap was 6 ms.
These short measurements are not sustained-load or worst-case memory proof.

As of 2026-11-02, the [NMT/TPDO checkpoint](reports/2026-11-02_nmt_pdo_checkpoint.md)
records 26 successful raw uploads on each CL86-C node, node1 heartbeat1000,
qualified bounded Pre-operational observation and the fixed TPDO1 map change
with exact readback. At mutation completion node1 had map2 and producer1000; no save/restore,
start/reset or motor action was sent. A later user power cycle produced both
boot-up frames and withdrew cached producer confidence. Fresh readback found
node1 back at producer0/map3 without a save or restore command, for this one
cycle only. Both nodes then completed 30 readiness uploads; reads
607A=5000/60FF=120 equal the EDS defaults, and with mode0 they leave enable/motion readiness unresolved. Firmware starts
with CAN disabled; explicit controls own each experiment. The earlier
[connection checkpoint](reports/2026-11-02_s2_live_connection.md) remains historical.

The user reports an attached ESP-Prog2, an ESP32-S2 PCB and two
CL86 drives with free-shaft motors bolted to a table, and authorizes board testing.
Windows USB enumeration and read-only EasyEDA schematic/PCB net inspection are
recorded in [the board intake](reports/2026-11-02_s2_bench_intake.md). The user now
reports 3.25 V/4.75 V rails, bridged PCB JP1 and last-drive SW8 ON. Cable continuity,
reference ground and transient power behavior remain unmeasured. A bounded target
ROM identification succeeded through UART with automatic EN/BOOT entry. The later
upload and acquisition are recorded above. No JTAG target session has been
performed; later motor actions are in the dated reports, including prompt47.
The installed
drive version fields are now captured as raw values; their human version encoding
and exact motor ratings remain unknown. Host readiness, firmware
builds, acquisition and physical qualification remain separate facts.

## Actual fixture record

| Item | Established fact | Evidence needed before dependent live work |
| --- | --- | --- |
| Drive | User confirms both labels CL86-C; nodes 1/2 share the captured raw identity tuple | Manufacturer interpretation of version fields, unique specimen identity and applicable dialect |
| Motor and feedback | User identifies LC60H2127; free shafts with paper mask, somewhat visible but imperfect. [Manufacturer model page](https://en.xlichuan.com/product-xq/71.html) lists representative ratings. On this configuration `6064` counts command pulses, 1000 per revolution on node 1, where 250 turned the marked shaft about a quarter turn ([2026-11-03](reports/2026-11-03_attended_bench.md)), and **`606C` reads rpm**: 30 during moves at 30 rpm, 1 at 2 rpm, both nodes ([2026-11-04](reports/2026-11-04_bench.md)). Both shafts hold torque at power-up (user, 2026-11-03 and 2026-11-04, except trial 108; not checked by hand on 2026-11-05, see the NOTE.txt of trials 108, 704 and 712) | Installed variant/ratings, wiring, encoder configuration and adequate motion observation remain unqualified; node 2's scale has no shaft observation |
| PC interface | User reports PCAN-USB opto IPEH-002022 available; not inspected or exercised | Exact connected interface, driver/version, timestamp and queue behavior, wiring and applicable authorization; availability is not adapter integration or qualification |
| Embedded controller and SDK | EasyEDA specifies ESP32-S2-MINI-2-N4; ROM reports ESP32-S2FH4 revision 1.0, embedded 4 MB flash, no embedded PSRAM, 40 MHz crystal. S2 UART/core-0/TWAI firmware was built, uploaded and exercised on IDF 5.5.5 | Physical PCB/module revision still unrecorded; requested P4 adapter support remains separate |
| Transceiver | User confirms TJA1051TK/3/1J on the ESP32-S2 PCB; user-reported, physically unqualified | Supply, electrical connections, silent polarity/behavior and compatibility on the actual board |
| Interface and pins | User confirms CAN RX GPIO16, TX GPIO17, silent GPIO18; no physical signal verification | Pin orientation and actual board/firmware routing, CAN_H/CAN_L/reference wiring; no inferred RS COM port |
| Debug/programming | ESP-Prog-2 303A:1002 serial 94A990398B40 is uniquely COM15. With only UART/programming cable attached, esptool 4.12.0 automatic EN/BOOT entry, flash verification and application restart succeeded; firmware responds at 115200 baud. Since 2026-12-08 the probe runs esp-usb-bridge `09a1604` instead of the factory `v1.1.0-5-g6e89bbb`, which lost console bytes under load (backlog S45, [record](bench/20261208-attended/README.md)). Opening its port at 1200 baud and closing it puts the probe into its own download mode; replugging it restarts the S2 | JTAG remains untested. Earlier manual/no-reset connection failure does not invalidate the successful automatic path or establish its cause |
| Bus topology | User reports PCB to drive to drive daisy chain; CN2 pin1 L, pin2 H in both design netlists | Physical cable/reference continuity and endpoint termination. Drive RJ45 pin1 is H, pin2 L, pin3 GND; CN2 is only two pins |
| Node and bitrate | Matched replies on 581/582 prove service communication with nodes 1/2 using 1 Mbit/s. User reports PCB JP1 bridged and last-drive SW8 ON | Measure unpowered bus resistance and cable/reference continuity; successful short exchanges do not establish electrical margins |
| Power | User reports both probe selectors and PCB jumpers at 5 V, measured rails 4.75 V and 3.25 V on probe/PCB; green VPROG LED blinks. Design supplies MCU through U14; U3 uses separate VCC/VIO | These are user measurements, not captured rail traces. Green activity indication alone is not a power diagnosis; transient behavior, EN and other attached supplies remain unconfirmed |
| External I/O | Post-cycle both nodes report 2400:01=0, :02/:03/:04=1/2/3, :05..08=0; raw2101/60FD=0. Terminals reportedly unconnected. On 2026-11-04 both also read `2400:00=0x10`, `:0C=0`, `:0D=1`, `:0E=:0F=0` and filters `2401..2407` = 2, 1, 0, 0, 0, 0, 0; `60FE:00` answered in two bytes against its U8 ([backlog D16](backlog.md)), and under `CountWidths::MEASURED_U16` `60FE:00`, `:01` and `:02` read 0, 0 and 0 (trials 608, 609). On node 1, DI3 (`2400:05`) was set 0 → 7 → 0, each read back, and polarity bit 3 set, which raised `2101` bit 3 but not `60FD`; that polarity read 0 again after the next power cycle, with no save sent ([report](reports/2026-11-04_bench.md)) | Configured origin/positive-limit/negative-limit functions remain present; confirm electrical levels and active semantics needed by the operation. DI0..DI2 were never written; no protective function was disabled or reassigned. Output terminals and their levels are unobserved |
| Mechanics | User reconfirmed free shafts, motors bolted to table and independent drive-power cutoff available | Actual ratings, finite motion bounds and independent observation for any motion experiment |
| Authorization | User explicitly authorizes starting board testing and, on 2 November 2026, physical tests generally for this promptset: bench ready, two drives in series, free shafts, motors fixed to the table. No repeat permission request for that scope is needed | Concrete electrical/session facts and experiment bounds must still exist; no arbitrary motion recipe, save/reset or eFuse change follows |
| Evidence | First image: heartbeat/NMT/fixed TPDO1; 197RX/80TX, stackFree9452. Second image: post-cycle26 plus readiness30 uploads/node; 112RX/112TX, stackFree9580. Both stats report zero errors/drops | Global network history separately reports49 then351 dropped entries. One-cycle reversion is observed; broader persistence, firmware, electrical, sample and motor qualification remain pending |

An unconnected input does not mean its protective or enabling function is
disabled. An SDO acknowledgement does not prove physical standstill, a valid
position reference or a cleared fault cause.

The reported parts/pins and successful communication establish the functional
path above, without electrical qualification or a defined motion envelope.
A PCAN interface and an embedded interface do not imply permission for
two active controllers. One designated operator and one application owner
control the selected physical interface. An independently configured observer
must not transmit or change the bus; its presence and electrical effect belong
in the fixture record.

## Documentary wiring facts, not fixture settings

For switch trials use the EN86 p. 7 DI and DICOM wiring diagram. Record
DICOM reference, voltage, actual pins and normally-open or normally-closed
switch type for each drive. The proposed function assignment is DI0 origin,
DI1 positive limit, DI2 negative limit. Current reports of unconnected
terminals are fixture declarations. They establish neither electrical level
nor drive reaction. The [deferred owner checklist](reports/prompt_77.md#deferred-to-owner-return)
covers the power cycle, polarity emulation, wiring and attended trials.

Original sources are in [SOURCES.json](reference/SOURCES.json). These are
one-based PDF pages. The independent page review is recorded in
[the execution audit](reports/prompt_1.md).

| Source | Documentary claim | Limit |
| --- | --- | --- |
| EN86 pp5/9 | RJ45 pins 1 CAN_H/CAN+, 2 CAN_L/CAN-, 3 GND; pins 4-8 NC | Confirm exact connector/model and wiring before use; this is not an Ethernet interface |
| EN86 pp9-10 | SW1-5 select nodes 1-31; all OFF is user-defined | Actual address and DIP/parameter precedence are not established |
| EN86 pp9-10 | SW6/7 choices 125/250/500/1000 kbit/s; SW8 ON connects 120 ohms | 1 Mbit/s works on this fixture; total installed resistance remains unmeasured. EDS also advertises 50 kbit/s without a documented DIP choice |
| EN86 p3 | CL encoder specification 1000 lines; OL entry N/A | Does not establish actual-position units, quadrature conversion or command-pulse scale |
| OP86 pp3/10 | Cover says 86C; internal headers say 57C and p3 pin table says RS485 despite CAN labels | Preserve source inconsistency; do not substitute its labels for an inspected fixture |
| EN86/ZH86 p4; OP86 p3; manufacturer page | Panel artwork and product page say 30-110 VDC / 20-80 VAC | Conflicts with both rows below; not a merged allowable range |
| EN86/ZH86 p3 | Specification tables say 36-110 VDC / 18-80 VAC | Use the actual nameplate and applicable manufacturer confirmation |
| EN86/ZH86 pp6-7; OP86 p5 | Power terminal/wiring says 24-50 VDC | Does not resolve the higher-voltage panel/specification claims |
| OP86 p5, p9 | CL57-C/OL57-C body says locked at power-up; the position procedure later says 6/7/15 enables the motor | Family-wide CL86-C applicability unconfirmed; holding torque and operation enable are distinct. Q11 records holding torque on both bench specimens. Independently observe every boot/restart and capture `2100`/`6041` before commands |

The three-way supply disagreement inside each manual is an unresolved Q19
fixture prerequisite. No voltage is selected from those conflicting ranges.
Use the actual nameplate and applicable manufacturer evidence.

## Persistence evidence and restart boundaries

The [commissioning order and persistence guide](commissioning.md) distinguishes
save parameters (`2300:00=2`), restore factory settings (`2300:00=1`) and host
re-application of recorded configuration. Original EN86/ZH86 PDF p15 documents
the save SDO and gives homing speed, ramps and homing mode as examples. Their
p18 tables and EDS `[2300]` establish the U16 action; EDS RW/PDO flags and default
zero establish no completion or harmless-read guarantee. The `2300` upload is
outside DEC-1 and needs an explicit reviewed acquisition.

No retained source establishes a save completion delay, endurance, complete
saved set, rearm write, reply-before/after-flash ordering, factory activation
timing or guaranteed communication route after factory restore. In particular,
whether heartbeat `1017`, node `2203` or PDO maps are saved remains unknown.
Count each possible save attempt in the application record, including a lost
reply; never automatically replay it. A successful SDO response is protocol
acknowledgement, not proof of flash completion or survival through restart.

There is no documented vendor restart command. The manuals' alarm wording
about restart does not define one. Here a restart means an actual user drive
power cycle, or an independently gated NMT service whose parameter-reload
effect is unknown. An MCU reboot does not prove a drive restart. Capture the
power-cycle evidence, times, raw traffic, actual route and fresh identity/state
and field readbacks. A field matching after that cycle establishes survival only
with an unchanged recorded post-cycle route/configuration epoch and independent
evidence excluding intervening configuration writes from every producer. Values
re-applied after restart are not survival evidence. This neither identifies the whole
saved set nor changes an earlier uncertain write into an acknowledged one.

Factory restore needs a reviewed backup and independently established route
back before live use. No factory-default dump or factory-reset bench setup is
provided. If a reply is lost, preserve the possible effect and channel quarantine;
use explicit current-route reconciliation with real retirement evidence. A host
epoch alone cannot retire a delayed same-ID reply or qualify a PDO sample.
No save/factory-restore hardware sequence or physical persistence qualification
is established by prompt 39's host tests. Earlier no-save power-cycle reversions
above remain observations of those particular cycles.

## Finite acquisition and interpretation

The [conflict guide](device_conflicts.md) lists the exact source claims,
observations and per-feature gates. The canonical ledger's Q20 remains open as
a device fact: no reviewed upload descriptor has established non-consuming
effects, and `read_effect` stays `not_established`. The owner's DEC-1 acceptance
of 2026-11-02 (`1000`, `1018:00..03`, `1009`, `100A`, `2000`, `2001`, `6041`,
`6061`, `6064`, `606C`, `2100`, `2101`, `2102`) is risk acceptance, not evidence
that those reads have no effect. Packet 11 read all 16 listed rows live on two
specimens, through typed identity and the soak, with no read-effect observation.
Packet 15 adds one `607A` and one `60FF` upload per enable as
`accepted_action_prerequisite`: a bounded prerequisite, not a poll, with effects
unknown; both specimens ran an enable in the attended session. An ordinary
device plan is admitted only when every object is accepted; any other row is
rejected. `603F`, `1001` and `1003` stay unqualified explicit single reads (first
bench read records LED fault state before and after). An identity or RO label
does not waive this gate, and a successful upload does not resolve it.

The evidence harness uses the ordinary application and typed identity,
configuration and selected state reads through the same `CanBusOwner`. Startup,
cached inspection and construction are passive. Host fake mode demonstrates
request/response ownership and failure recording only. A real acquisition
requires an explicit request and an exact finite plan; there is no discovery
sweep, unsolicited polling, command parser or raw write sender.

The application-side API is
[`DeviceEvidence`](../examples/common/DeviceEvidence.h). `request(plan, nowUs)`
copies one `AcquisitionPlan` only after admission; `DEVICE` is the default
environment and returns `READ_EFFECT_UNQUALIFIED` unless every object in the plan
is on the DEC-1 accepted list.
`requestExperiment(review, nowUs)` takes a `ReadExperiment` containing the exact
plan and the source, independent review, fixture, control, failure and
reconciliation references. It does not authenticate those references or grant a
production capability. `HOST_FAKE` is construction-time test provenance and must
only be paired with an offline fake controller.

Run the ordinary application/owner service turn before `DeviceEvidence::service`.
The collector copies owner diagnostics and each retained completion before
advancing the ordinary typed read; it never receives or services the bus itself.
Inspect `record()` without I/O and explicitly `release()` the terminal record
after retaining it. `interrupt()` cancels local acquisition and preserves
evidence; it does not stop a motor. Do not independently advance/release the
borrowed application or drain owner diagnostics during an acquisition. Storage
is bounded to 64 traffic entries plus the typed field/terminal capacities;
overflow marks lost evidence and interrupts further acquisition.

The [native evidence example](../examples/device_evidence/README.md) documents
the build and runs as `device_evidence --fake-only`. It accepts no live mode or
controller arguments. It demonstrates ordinary `DEVICE` rejection, nine fake
identity and six fake communication reads, then a separate non-replayed timeout
with unknown effects. Its fixed revision label and review references are
explicitly synthetic. Retain its printed output as host evidence only.

The record also retains controller/recovery events, initial and final owner
statistics/resource snapshots, and the largest collector-service interval during
the acquisition. Owner statistics are cumulative; resource snapshots are not
peak or stack measurements. `rxLost` counts explicitly reported missing ingress;
`rxDropped` also includes rejected frames whose raw traffic may remain present.
Missing ingress, overwritten diagnostics, local trace capacity exhaustion and
untrustworthy loss counters mark incomplete evidence. Do not clear statistics
or independently drain diagnostics during acquisition. These observations do
not establish a device response deadline or a physically measured service rate.

Firmware uses the same collector through `FirmwareProbe::evidence()`, fixed to
the `DEVICE` environment. Its service turn runs the ordinary application/owner,
then the transport and collector. A clock/progression failure invalidates owner
evidence, interrupts acquisition and attempts local controller shutdown; it
does not reset, stop or re-enable a drive. This integration is not S2 hardware
qualification or live experiment authorization.

Use these review steps before a future device run:

1. Complete the fixture record above, choose the single interface/owner and
   preserve the exact software commit, build/SDK and board configuration. Record
   profile/model selection as unqualified until Q01 is actually satisfied;
   status dialect remains unknown until Q02 is satisfied.
2. Name every intended read, object/subindex and native width. The nine identity
   candidates are `1000:00`, `1009:00`, `100A:00`, `1018:00..03`, `2000:00` and
   `2001:00`. No `1018:04` is present in the retained EDS. Configuration/state
   acquisition is a separately selected plan, never an implicit follow-up.
3. Confirm each row is on the DEC-1 accepted list or has its own evidence and
   authorization. Otherwise normal device acquisition remains rejected. A separately
   reviewed, explicitly authorized read-effects experiment may request the exact
   finite typed plan with effects still unknown; it is not ordinary probing and
   does not grant future polling permission.
4. Specify route IDs/node, binding/configuration generations, deadline,
   service/observation interval policy, exact step/frame/storage bounds and
   expected observations. These are host policies, not manufacturer response
   guarantees. Retain the independent stop/control, observation, failure and
   reconciliation provisions and their review/authorization references.
5. Preserve raw traffic and terminal records, including failed, aborted,
   stale, interrupted and uncertain acquisition. Record timestamp basis,
   controller TX outcomes, matching object/route identity, owner request/step
   identity, boot-up/EMCY/heartbeat events, service gaps and capture overflow.
   Copy owner traffic without consuming frames from ordinary dispatch. A
   truncated capture is explicitly incomplete evidence.

An acquisition record needs fixture/experiment ID, exact software revision,
source/ledger revision, selected profile and dialect status, route/configuration,
intended rows and bounds, admission evidence references, raw requests/replies
and events, successful typed values with provenance, terminal outcome and
independent observations. Each record distinguishes **documented**,
**implemented**, **host-tested**, **physically observed** and
**hardware-qualified**. A matched SDO response establishes the service result
for that exchange, not motion, units, terminal state or a harmless read.

Read-experiment review applies only to the exact captured plan/binding and
bounds. References document the external decision; software cannot verify that
a physical fixture or authorization is true. Effects remain unknown on success
and potentially uncertain after an interrupted submitted request. Do not turn
local cancellation/recovery into a motor stop or replay a request automatically.
Boot-up, bus-off, rebind or configuration change invalidates dependent current
evidence while the failed historical acquisition remains retained.

## Bench tooling

These tracked scripts replace the ignored `.build` helpers. One lead alone runs
anything that opens the port; `--dry-run` and the parser never do.

**Build and upload.** [`scripts/s2_flash.py`](../scripts/s2_flash.py) requires one
explicit mode. Run it from PowerShell or cmd, because ESP-IDF refuses MSYS.

```text
python scripts/s2_flash.py --dry-run
python scripts/s2_flash.py --build-only --build-dir .build/s2-bench-live
python scripts/s2_flash.py --flash --port COM15 --serial 94A990398B40 --released-evidence READ_NODE1 READ_NODE2
python scripts/s2_flash.py --reset --port COM15 --serial 94A990398B40 --released-evidence READ_NODE1 READ_NODE2
```

- `--app` selects the image: `s2-bench` (the default, `examples/s2_bench`) or
  `probe-idf-optak-smoke`, the shared `examples/probe_idf` image with this fixture's
  board values and the one-`G` smoke hook. Each is checked before any write against
  its own project, defaults, target, compiler inputs and flash layout, and one is
  refused as the other. The smoke image is then checked with
  `scripts/s2_smoke.py --artifact <upload record>`
  ([firmware examples](firmware_examples.md)); `--check-ping` is for the bench image only.
- `--dry-run` prints the plan from files only. It runs no process, enumerates no
  USB device and creates nothing, and its verdict is `INCOMPLETE`.
- `--build-only` never touches a port. Tool paths come from arguments or
  `IDF_PATH`, `IDF_PYTHON` and `IDF_TOOLS_PATH`, then the known local installs;
  a named path that does not exist is refused rather than replaced.
- It requires ESP-IDF v5.5.5 with its reviewed source hashes, the compiler version
  the SDK's `tools.json` recommends and esptool 4.12.0. A different tool is refused
  and never upgraded. `IDF_COMPONENT_MANAGER=0` keeps the build from downloading.
- The build reconfigures first, because the embedded Git revision is set at
  configure time. It then refuses an image when sources or `HEAD` moved during the
  build, the compiled revision differs from `HEAD`, or `sdkconfig` drifted from
  `sdkconfig.defaults`. It also refuses generated flash options, offsets or chip
  IDs outside the reviewed set, and an application image that does not embed the
  linked ELF's hash at `0xB0`.
- `--flash` requires the recorded USB serial and 303A:1002 uniquely on the named
  port, before the build and again before writing. `read_mac` must then report the
  recorded chip and MAC, and `write_flash @flash_args` runs once. A failure is
  retained and never retried, and the image on the target is then unknown. The
  fixture is a table in the script; a changed fixture needs a reviewed edit there.
- `--reset` runs only the USB check and `read_mac`, whose hard reset restarts the
  MCU once. It builds and writes nothing, and it fails as `reset_unverified` when
  esptool reports no hard reset.
- `--flash` and `--reset` restart the MCU. The reset guard (S35) requires
  evidence that both axes are released and still. `--released-evidence` names one retained
  `s2_bench.py` capture of node 1 and one of node 2 from the recorded fixture:
  `motion-readiness1`/`2`, or a read-only trial (`readiness-actions`,
  `readiness-history`, `readiness-io`, `readiness-tuning`, `limits-snapshot`). Each
  must replay `complete` or `failed-evidence`, record `reset=false`, show
  no MCU restart in the metadata or raw capture (including ROM boot output),
  and show the
  node released (every successful `6041` read with bits 1 and 2 clear, every `2100`
  read with bit 4 set) and still (every `606C` read 0, every `6064` read the same).
  `2100` bit 2 is not judged: it was seen set on a released, still drive. Each read
  must have ended between 0 and 120 s earlier inclusive, without rounding.
  The tool checks both ages when it starts and again just
  before `read_mac`. A refusal at the start builds and opens nothing (exit 2); one
  before `read_mac` stops as `reset_guard_refused` with nothing reset or written.
  Then read both nodes again and repeat; a prior `--build-only` keeps the build
  short. While no `s2_bench.py` image runs, `--owner-attended TEXT` replaces the
  evidence, with the owner's own statement that they are at the bench and accept
  the restart, stored verbatim. `build.json` keeps the basis and both checks as
  `reset_guard`.
- After restarting the bench image, `--flash` and `--reset` read that boot. They
  open the port at once at `--baud`, with DTR and RTS deasserted as `s2_bench.py`
  does. For `--flash` that is the built image's rate; for `--reset` it is the
  running image's, so pass `--baud 115200` for an image older than the 3 Mbaud
  console and `--baud 3000000` for one built at that rate before the 2 Mbaud
  default. They read until one complete `S2_BENCH ready` line and then 1 s without
  a byte, at most 10 s for the banner and 5 s more for the pause. `boot.bin` keeps
  the bytes. `build.json` `boot` keeps the banner, its rate, the printed reset
  reasons (images before `b6577bb3` print none), the byte count and the hash. No
  banner, a second banner, a banner naming another rate, output that never pauses
  or a port that does not open ends as `boot_unverified`, which is a failure; the
  write, if any, has happened, and nothing is retried. The shared probe images are
  not read, because their runners need those lines (`s2_smoke.py`) or reset the
  board themselves (`s2_console.py --reset-en`).

No mode erases all flash, changes eFuses or downloads a vendor executable. Each
real run creates one new directory, by default `docs/bench/<UTC>-s2-upload` for
`--flash`, `docs/bench/<UTC>-s2-reset` for `--reset` and
`.build/s2-flash-artifacts/` for `--build-only`, or `--output`. It
holds `build.json` (status, phases, revision, `git status`, dirty and source hashes,
tool versions, image hashes, USB and target identity, commands), `build.log`,
`read_mac.log`, `flash.log`, `boot.bin` after a restart, `sdkconfig`, `flash_args`,
`flasher_args.json` and `project_description.json`. Add a retained upload to
`docs/bench/SHA256SUMS.json` as with any other evidence. Images are hashed, not copied.

Flashing or `--reset` restarts the MCU. That clears no uncertainty and establishes
no fresh SDO session. `s2_bench.py` itself never resets: it opens the port with DTR
and RTS deasserted. When a capture still holds boot output (`S2_BENCH ready`,
`MCU reset reason=`, `ESP-ROM:` or `rst:0x`, anywhere in the bytes), the runner
records it as `unrequested_restart` in `request.json`, prints an `ALERT` at once and
after the dump, and exits 5 unless a motion alert already sets 4. Nothing is waited
for or retried; read both nodes before anything else. In the prompt 66 campaign
(`.build/c1205`), runs 080 and 115 held a `power_on` boot that no tool requested.
Runs 183, 190, 212, 223 and f10 held the boot of an esptool reset run by hand
(after f25, f26, g11, g18 and f09). Each opened 135 to 220 ms after that reset,
while the image was still booting. Every open 3.2 to 4 s after a reset or upload
(boot-ping0, 038-ping, 040-start, 124-ping736, f01-ping, g01-ping0) held no boot
output: what the image printed with the port closed was not received later. Because
`s2_flash.py` reads its own restart's boot before it exits, an open right after it
does not receive that boot, and a later restart still shows.

These reset paths are not guarded by rule 4: `s2_console.py --reset-en` and
`s2_smoke.py --reset-en` (one EN pulse each, for the shared probe images), esptool
run by hand, and the EN button or a power cycle. An `s2_bench.py` open that catches
such a boot reports it as an unrequested restart.

Verify the running image as two separate steps:

```text
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command ping --seconds 2 --output NEW_PING_DIRECTORY
python scripts/s2_flash.py --check-ping NEW_PING_DIRECTORY --artifact UPLOAD_DIRECTORY
```

The second step is offline. It compares the reported base revision, ELF hash, SDK
and target with the build record.

**Offline evidence.** [`scripts/s2_evidence.py`](../scripts/s2_evidence.py) replays
retained capture directories without changing them. `rx.bin` is authoritative.
Older captures have CRLF-translated `rx.txt` files, reported as `crlf_only`.

```text
python scripts/s2_evidence.py docs/bench/20261102-final-node1 docs/bench/20261102-final-node2 --expect-terminals 30 --expect-traffic 90 --require-complete
python scripts/s2_evidence.py CAPTURE... --report NEW.json --transitions NEW.jsonl
```

| Verdict | Meaning |
| --- | --- |
| `complete` | Consistent and fully terminated successful record; not device qualification |
| `failed-evidence` | Consistent record of a failure, lost trace or uncertain effect, retained with its successful prefix |
| `incomplete` | Output missing or damaged: truncation, a dropped or corrupt line, a boot during the record, a failed capture |
| `inconsistent` | Contradiction: wrong run, node, channel, object, width, bytes, stale or duplicated frame |
| `control` / `refused` | A console response or refusal, with no SDO record |
| `unsupported` | An `s2_pdo.py` session directory (`session.json` names `pdo-session`); not checked here, use `s2_pdo.py analyze` |

It checks the requested byte and procedure, operation and step identities, node and
channel, address, subindex and direction, actual width and bytes against the wire
frame, terminal and traffic counts, and start and end completeness. Controller and
node epochs are checked only on lines that carry them: `epoch` on `TRAFFIC` and `ne` on
`RESULT` from the soak image on, and `not_emitted` for older captures. Exit status is nonzero
for `incomplete`, `inconsistent` and `unsupported`, and `--require-complete` adds `failed-evidence`.

A raw upload is never a typed success, so `typed_successes` counts only typed
`EVIDENCE` terminals. The one-byte `1009`/`100A` replies stay listed against their
EDS U16 widths. The typed rejection in `20261102-s2-identity1-fixed` stays failed
evidence with its wire width and abort code.

`GRAMMAR` in the script is the record format. A new firmware line needs one row; its
signals put it in the transition log. An unknown line or field is preserved and
counted, and does not change a verdict by itself. A record header's tail count is a
lower bound, because tail copies continue until release; `END` holds the total.

`RESULT` now also has `req` (the transfer's request), `oreq` (the owner's result handle),
`ne`, `reason` (the owner's closure) and `st` (stage bits: adapter admitted, controller
accepted, queued, possible TX, confirmed TX, acknowledged, uncertain, cleanup queued). `TRAFFIC`
has its local TX identity as `txk`, `txr` and `txf` on TX and report records, and its state as
`ctrl` or `rec` on controller and recovery records. `STATS` and `PONG` have a firmware time `t`.

The transition log is JSON lines, in capture order across the listed captures. Each
entry has category (`health`, `status`, `controller`, `nmt`), signal, node, previous
and new raw value, firmware processing time where the record has one, receive bounds
and the source line. Unchanged observations add nothing, and cumulative `rx`/`tx`
counters are not transitions. After an observed MCU boot, previous values are stale.
The log shows what the capture recorded, not continuous bus history: `NETWORK` and
`EVENT` come from bounded copies with their own dropped counter.

## Silent capture

The bench image from packet 4 on (PONG `pdo=3 capture=0`) has one bounded receive capture,
[`SilentCapture`](../examples/s2_bench/SilentCapture.h). It records what the ordinary owner receives
while every transmission is refused and GPIO18 requests the TJA1051 Silent mode. It runs on the same
controller, driver, owner and tap as everything else, adds no receive task or TWAI node, and sends
nothing. Its record shows what the software did. It does not show what reached the bus.

`C<capture>,<seconds>,<frames>` and a line end start one capture. `capture` is a nonzero identity
above every earlier accepted capture in this boot; `seconds` is 1..600 and `frames` the record's
capacity, 1..128. `C0` ends a running capture early. Lines are collected like the `N`, `P`, `R`, `W`
and `E` lines ([`PdoCommand.h`](../examples/s2_bench/PdoCommand.h)). An older image reads `C` as an
unknown command followed by single-byte commands, so `scripts/s2_pdo.py` sends a `C` line only to
an image reporting `pdo=3`.

**Entry.** The firmware refuses a capture unless all of the following hold. The answer is
`CAP refused reason=...; no work`; the reason is in brackets below.

- `c` has started the controller and lowered S18, and no soak, route record, PDO, raw or evidence
  record, NMT result, watch, dump or network listing is held (`state`; `busy` while a capture
  collects or its record is held).
- The firmware runs, and the owner is neither inhibited nor recovering (`controller`).
- No ordinary, urgent or NMT request is queued or active, and no typed read or acquisition is active
  (`work`).
- Each configured SDO slot passes `CanBusOwner::localTxRetired`, no NMT handoff awaits its report,
  and the tap holds no frame the SDK may still transmit (`unretired`). Unknown retirement refuses.
  A reply that overtook its TX report, a staged client abort and an uncertain submission all
  refuse.
- The silent-level request is accepted (`silent`). If it is refused, the normal level is requested
  once. The gate opens again only if that request is accepted; otherwise transmission stays closed
  for the boot (`closed` from then on).

Then the tap's transmit gate closes, and only then is S18 requested high. The reply is
`CAP admitted cap=... seconds=... frames=... gpio=18 silentHigh=1; TX gate closed, silent level
requested, nothing sent`. Entry starts no drive PDO, NMT or SDO, and changes no route, quarantine
or retained result.

**While capturing.** Received frames reach the owner as before: heartbeats, EMCY, unsolicited SDO
and every unknown frame are still dispatched. The capture keeps a copy of each, taken at the tap as
the watch does. The watch is refused meanwhile, because it shares that ring. Every path to the SDK
meets the closed gate and closes provably unsent: SDO requests, segments and client aborts, drain
markers, best-effort stops, urgent work and NMT. The library has no PDO or SYNC producer, and the
gate would refuse those frames too. Only `p`, `s`, `n`, `d`, `r` and `C0` are served; any other byte
answers `CAP refused reason=active` and any other line `PDO_LINE refused reason=capture`. The
capture ends at its duration (`duration`), at `C0` (`stop`), or when the firmware stops, the owner
becomes inhibited or a recovery begins (`controller`).

**Exit.** The copies stop first. After a `duration` or `stop` end with a usable controller, S18 is
requested low. The gate opens only once the owner and the tap are idle and retired again, normally
in the same turn. Work admitted during the capture closes unsent at the gate before it opens. After a
`controller` end no normal level is requested, and the gate stays closed for this boot. A refused
normal request also leaves the level unknown and the gate closed for the boot. The record then
prints, one line per turn, is reprinted with `d` and is released with `r`
(`CAP record released; level, gate and SDO state unchanged`).

| Line | Fields |
| --- | --- |
| `CAP_REC` | `cap`, `reason`, `seconds`, `capacity`, `stored`, `overflow` (copies after the record was full), `tapDropped` (copies the 32-entry tap ring had no room for), `pre`, `post`, `untimed`, `txRefused` (submissions refused at the gate between begin and end), `lost` (any tap, driver or owner receive loss) |
| `CAP_TIME` | `begin` and `end` processing times, `nominal` end, `gap` (largest interval between capture services), `clock=esp_timer_us` |
| `CAP_LEVEL` | `gpio`, `silentHigh`, `begin=1`, `exit` (1 normal requested, 2 refused, 3 left silent), `reopened` and its time `at`, as at printing, and `latched` |
| `CAP_CTRL` (`which=0` begin, `1` end) | `t`, controller `epoch`, `counters` with `tec` and `rec` from `twai_node_get_info`, owner and adapter `inhibited`, adapter `twaiDropped`, `twaiErrors`, `twaiFlags` |
| `CAP_OWNER` (`which=0`, `1`) | Owner lifetime totals `rx`, `dropped`, `lost`, `unmatched`, `tx`, `txRej`, `busOff`, and the tap's lifetime `refused` |
| `CAP_IMAGE` | `base` (source revision) and `elf` (the image's ELF SHA-256) |
| `CAP_F` | `i`, `id`, `ext`, `rtr`, `dlc`, `data` (hex, `-` without payload), `bounds`, `exact`, `lo`, `hi`, `epoch`, and `pre` (received wholly before `begin`, copied after it) or `post` (received wholly after the nominal end, copied in the end turn) |
| `END capture` | `cap`, `stored`, `overflow`, `lost` |

`lo` and `hi` are the driver's receive bounds on the S2 clock, never bus timestamps. The record
holds frames the owner took between the begin turn and the end turn. A frame still in the driver's
FIFO at the end turn is outside it.

**What a capture shows, and what it does not.** It shows that the software refused every
submission (`txRefused` and the tap counters), which frames the owner received, the counters at both
boundaries, and the GPIO levels that were requested. It does not show that the transceiver was
silent, that the S2 sent no ACK or error flag, or that a drive's pending SDO session drained. The
controller stays in normal mode and still drives ACK and error bits onto TXD; only Silent mode on a
correctly wired pin S keeps them off the bus ([SDK evidence](adapters/twai_sdk.md#listen-only-mode-the-silent-transceiver-input-and-the-bench-capture)).
When both drives are powered, each acknowledges the other's heartbeats, so a correct capture sees
their frames whether or not the S2 is silent. With only one drive powered, the S2 would be the only
acknowledger. A silent S2's controller would then read its own dominant ACK back as recessive, a bit
error under the CAN 2.0B rule. It would drop each attempt and raise its own error counters, while
the drive retransmits. This is an expectation from the standard, not a measurement, and a wiring
fault could look the same. A capture of zero frames proves neither capture nor silence. Physical
no-ACK and no-TX need an independent listen-only observer, still to be integrated.

**Runner.** `scripts/s2_pdo.py run` accepts a `C` step with `expect` `CAP admitted`, `end`
`END capture` and an `end_timeout_s` longer than the capture. Its record is the one held record
until an `r` expecting `CAP record released`. The step succeeds only when the record names the sent
identity, ends at its duration with no loss, overflow or gate refusal, requested the normal level,
reopened the gate, and holds exactly the `CAP_F` lines it says it stored. Zero frames pass that
check. If a plan stops while a capture collects, only `C0` is sent. The preflight refuses an image
that reports `capture=1`, and `analyze` lists each capture's frames per identifier with their gaps
on `hi`, leaving out `pre` and `post` frames.

## Discovery, communication reads and heartbeat commissioning

The bench image with PONG `pdo=4` integrates prompts 37 and 38 as three console lines
([`PdoCommand.h`](../examples/s2_bench/PdoCommand.h)), each one record held until `r` and printed
after its terminal. They run through the same owner, adapter and dispatcher as everything else. An
older image reads `D`, `K` and `H` as unknown bytes followed by single-byte commands (`K1` would be
a node-1 identity read), so `scripts/s2_pdo.py` sends them only to a `pdo=4` image. Host tests:
`discovery_bench`, `communication_bench` and `pdo_command`. Bench runs on 2026-11-09:
[round 2](reports/2026-11-09_bench_r2.md) and [round 4](reports/2026-11-09_bench_r4.md); both suites
replay those captures value for value (`replayDiscovery20261109`, `replayReads20261109`,
`replayCommissioning20261109`, `replayPendingTransition20261109`, `replayHeartbeatRefusals20261109`).

**Entry, all three.** `c` has started the controller, and no dump, network listing, NMT result,
raw, typed, PDO, route, soak, capture or other `D`/`K`/`H` record is held (`reason=state`, or
`PDO_LINE refused reason=active` while a soak, route or one of these records is held). Each line
first applies the bench premise to its routes (`ensureRoute`: exclusive, initially unused server
session, not service confirmation). While one of these records runs or is held, every other
acquisition, NMT, route, soak and capture is refused; `p`, `s`, `d`, `r`, a `P` watch and `n` stay
served, `n` only once a scan has ended (`NETWORK refused reason=discovery`), because a running
scan's passive evidence is the network history the listing drains.

**`D<o|p|i>,<seconds>,<select>,<expect>`: discovery (prompt 37).**
[`DiscoveryBench`](../examples/s2_bench/DiscoveryBench.h) builds one fixed `DiscoveryPlan`: both
configured slots in node order at their current route and node epochs, CANopen on bus 0 at
1 000 000 bit/s (the rate `c` configured, the scan's interface fact), 250 ms queue and response
budgets, a 3 s evidence age and the window as the immutable deadline. `o` observes only (no
service); `p` makes one accepted `1000:00` upload per node; `i` makes nine accepted identity uploads
per node with `IdentityWidths::MEASURED_U8`, as both specimens answer `1009`/`100A` in one byte.
`expect=1` (with `i` only) supplies the retained identity of both specimens (2026-11-04: `1018:01..03`
= 1000/1/0, `2000` = 0400, `2001` = 0200) as caller evidence; a match is `EXPECTATION_MATCH`, never a
model, firmware or motor fact, and a difference is `CONTRADICTORY_IDENTITY` or `UNSUPPORTED_FIRMWARE`.
The scan gets a zero owner budget: the ordinary firmware turn alone receives, transmits and admits,
and the scan consumes the terminal its read produced. The record therefore counts admitted uploads
itself (`admitted`); the scan's own `servicesAdmitted` stays 0 here. After the scan completes, a
nonzero `select` calls `ProbeApp::select` with that node's requested target, which checks cached
route facts only (`tx0` equals `tx1`); after a boot-up during the window it refuses, as the node
epoch has changed. A probe without a reply is finite: its route stays unresolved and its possible
effects are kept; nothing is retried.

```text
DISC admitted mode=1 seconds=3 select=1 expect=0; uploads only, selection sends nothing; no retry
DISC id=… mode=1 seconds=3 targets=2 attempted=2 completed=2 admitted=2 terminals=2 occupied=2 free=0 unresolved=0 drops=0 cancelled=0 deadline=0 changed=0 failed=0 lost=0 gap=…
DISC_T node=1 slot=0 outcome=1 confidence=1 read=1 state=2 fields=1 uncertain=0 hb=… hbp=… boot=0 bootp=0 pdo=0 pdop=0 dup=0 unresolved=0 current=1 completed=…
DISC_T node=2 …, DISC_PROBE node=1 type=00040192, DISC_PROBE node=2 type=00040192
DISC_SELECT node=1 attempted=1 selected=1 current=1 tx0=… tx1=…
RESULT … object=1000:00 dir=0 outcome=0 … (one per upload), END discovery terminals=2 targets=2; selection sends nothing; r=release
```

`outcome` is `DiscoveryOutcome` (1 presence, 2 generic identity, 3 no response, 4 protocol rejected,
5 unsupported firmware, 6 contradictory identity, 8 local rejection, 9 invalidated), `confidence`
`DiscoveryConfidence` (1 responder only, 2 raw identity, 3 expectation matched). `DISC_ID` prints
the retained raw values of a completed identity read. Refusals: `DISC refused reason=` `state`,
`route`, `memory`, `invalid`, `busy` or `scan` (the scan itself refused: stale or unresolved route,
the app's read occupied, or an interface mismatch).

**`K<node>`: typed communication reads (prompt 38).**
[`CommunicationReads`](../examples/s2_bench/CommunicationBench.h) reads eighteen groups in a fixed
order: `NETWORK` (`1005`, `1014`, `1017`, `1200:00..02`), `NODE_SETTING` (`2203`), TPDO1..4
communication (`1800..1803:00..05`), TPDO1..4 mapping (`1A00..1A03:00..04`), RPDO1..4 communication
and mapping (`1400..1403`, `1600..1603`), 95 uploads, every child and inactive slot included. Each
group is one `CommunicationReadContext` through the profile's typed calls, published by
`getCommunication`. Every unqualified upload gets its own exact one-use grant first, from the same
increasing per-slot sequence as `R`, `W` and `E`; the read effects stay unknown (Q20). It holds
producer 4 of the owner, waits for each TX's retirement before the next upload, has a 15 s deadline,
and ends at the first failure with that terminal held; nothing is retried or written, and it is not
in the download dispatcher. The record is `COMM` (failure, groups published, the failing group's
read outcome, uncertainty and last refused profile call), the typed lines, one `RESULT` per upload
and `END comm`:

```text
COMM_NETWORK node=1 sync=… emcy=… producer=… sdo=… cs=… sc=… lo=… hi=… skew=…
COMM_NODE node=1 raw=…
COMM_PDO node=1 dir=t pdo=1 entries=… cob=… type=… inhibit=… compat=… event=…
COMM_MAP node=1 dir=t pdo=1 count=… w1=… w2=… w3=… w4=…
```

The values are raw stored words: `producer` is raw `1017` (milliseconds per CiA 301, not
vendor-confirmed), `2203` is the stored node setting and not the active node or DIP position,
`1200` and the COB-ID words are not adopted as routes, inhibit and event raw units stay Q17 gated,
and a mapping count or word certifies no live map or sample. Refusals: `COMM refused reason=`
`state`, `route`, `memory`, `invalid`, `busy`, `unresolved` or `reserved` (see `H` below).

**`H<node>,1000`: guarded heartbeat commissioning (prompt 38).**
[`HeartbeatCommission`](../examples/s2_bench/CommunicationBench.h) runs the profile's
`CommunicationContext` for the one reviewed CL86-C transition, `1017:00` raw 0 to raw 1000, with
scope `ISOLATED_EXPERIMENT` and the attestations fixture 20261102, identity record 20261104,
procedure 38 and authorization 20261102. Any other value is refused by the parser and the runner;
there is no reverse transition, save, NMT or reset. Steps, each with its own exact grant:

1. Before anything is sent, and again before the baseline and before the write, the node premises
   of the owner's epoch migration after the write must hold (`SdoClient::configurationEligible`);
   otherwise `CanBusOwner::advanceConfiguration` refuses after an applied, acknowledged write, as on
   both nodes on 2026-11-09 ([report](reports/2026-11-09_bench_r2.md)). Two need bench steps.
   Ordinary service: a current qualified Pre-operational or Operational state, or service evidence
   from an accepted ungranted upload after any `N` line, on this bench a `D` probe or identity scan;
   every step here is a granted experiment that establishes none (`HB refused reason=service`). No
   pending NMT transition: an `N` line's transition stays pending until a matching heartbeat or
   boot-up is observed or its 5 s window ends, and at producer time 0 no heartbeat comes, so wait
   at least 5 s after `N` (`HB refused reason=transition`). Any other premise refuses
   `reason=configuration`; one lost after admission ends the record with `failure=13` and no
   write. A known current state other than Pre-operational ends it before the baseline
   (`failure=8`).
2. One exact U16 upload of `1017:00` under the actual NMT observation. `prepareCommunication`
   refuses anything but a fresh exact raw 0 before any write (`failure=9`, the `HB_PREP` detail is
   its `ReadError`). It checks the NMT premise before the value: a known state must come from a
   heartbeat received at or after the record's admission, and the baseline is admitted at once, so
   on a node that already heartbeats (raw not 0) the last heartbeat normally precedes the admission
   and the refusal is `detail=2` (ARGUMENT), as measured on node 1 on 2026-11-09 12:06Z. `detail=6`
   (VALUE) needs an unknown NMT state, or a heartbeat inside the few milliseconds between admission
   and baseline. Either way nothing is written.
3. The one download, `2B 17 10 00 E8 03 00 00`. Immediately after admission the node's producer
   interval and PDO routes are withdrawn and `noteCommunicationTransmission` advances the
   application epoch; the dispatcher's `preflight` then matches only this noticed download.
4. After the acknowledgement, the released result and authoritative TX retirement, the owner moves
   the route to the next configuration epoch; `prepareCommunicationConfirmation` arms the readback
   at that epoch. A first heartbeat reporting Operational refuses it, leaving the acknowledged write
   recorded and uncertain.
5. One exact U16 readback upload; raw 1000 publishes the stored value with `getCommunication`.

The record is `HB` (workflow result: state, outcomes, acknowledgement, possible effects,
uncertainty, readback), `HB_PREP` (the NMT observation given to the profile, preparation, epoch
migration, `cfg`, scope, restart and persistence both unknown, last refused profile call), three
`RESULT`, the copied `TRAFFIC`/`TAIL` and `END heartbeat`. Failure numbers follow
`HeartbeatBenchFailure`: 3 service, 8 NMT, 9 baseline, 10 configuration, 11 readback, 13
eligibility. A lost acknowledgement leaves the write uncertain and the route unresolved; nothing is
retried, rolled back or read back. Success shows that this node's stored `1017:00` read back raw 1000
after one acknowledged write; it is not active producer timing, persistence or a host-loss reaction.
The producer interval stays withdrawn after release (`n` shows `producerKnown=0`), and the heartbeat
period is a separate measurement, for example with a `P` watch. Refusals: `HB refused reason=`
`state`, `route`, `memory`, `invalid`, `value`, `busy`, `unresolved`, `service`, `transition`,
`configuration`, `grant` or `reserved`. `reserved`, for `K` too, means another holder keeps the
axis's owner reservation: on this bench an open route `AxisSession`, which keeps it until the
session close `x` (see the attended routes below). `grant`, for `K` too, means the request's first
operation or first grant identity is not above the channel's last experimental grant
(`SdoClient::lastExperiment`); the image continues both counters from there before each `K` and `H`
line, because a route draws its grants from 100000 and its own operation numbering, so this refusal
is a firmware fault, not an ordering rule.

**Restoration.** No reviewed software transition returns `1017:00` to raw 0. On 2026-11-02 node 1
read raw 0 again after one power cycle of the drive supply with no save; both nodes have read raw
1000 since the 2026-11-06 session. The bench restoration is therefore the operator's power cycle,
observed by a passive `D` window (`boot=1`, `current=0` on both nodes), followed by `N1,p` and
`N2,p` (until 2026-12-15 the owner held a node in Initializing after an observed boot-up and admitted
no SDO until an explicit NMT intent; since the backlog S64 fix a boot-up leaves the exact state
unknown and admits probe reads and markers without it, not yet observed on the bench) and
`K1`/`K2`, whose `COMM_NETWORK producer=0` confirms the stored value. If a power
cycle leaves raw 1000, that is new persistence evidence, and no software restoration exists.

**Runner.** `scripts/s2_pdo.py` checks every `D`, `K` and `H` line before sending: mode, window,
selection and expectation of a `D` line (with `end_timeout_s` above its window), `K1`/`K2`, and
exactly `H1,1000`/`H2,1000`. Each holds one record (`discovery`, `comm`, `heartbeat`) released only
by its own `DISC`, `COMM` or `HB record released` line. Terminal checks: a `D` record completed both
nodes without cancellation, interface change, refused progression or unresolved route; passive mode
sent nothing and each node is presence or no response; probe and identity modes have every upload
successful and both nodes presence or generic identity, with expectation matched when asked; the
requested selection succeeded and sent nothing. A `K` record published all eighteen groups of the
sent node in order, with 95 successful uploads and no download. An `H` record is the confirmed
result described above with exactly one non-upload frame to the node, the write's bytes. `analyze`
lists each record's header and typed lines. Run order for the first session: discovery (`o`, `p`,
`i`), `K1`/`K2`, the power-cycle restoration while `producer` is nonzero, then per node `N<n>,p`,
a wait of at least 5 s for that intent's window to end (no heartbeat at `producer=0`), a `D`
probe, `K<n>`, `H<n>,1000` gated on `producer=0`, a `P` watch, `n` and `K<n>` again. After a `T`
route of the node in the same MCU boot, release its record and send `x` first.

**Heap plan and `M`.** The same image changes the bench's memory layout
([s2_bench README](../examples/s2_bench/README.md#heap-plan)): the raw, PDO, `D`, `K` and `H` collectors share one
23688-byte arena instead of 46248 bytes of static DRAM, and `BenchRoute`, both `AxisSession`s, the arena and
`RouteWork` are reserved once at boot, largest first. This answers the 2026-11-09 node-2 `TRIAL_REFUSED reason=memory`
at `8293b3e`, where the region after `.bss` (123872 bytes) could no longer hold the route and two 35592-byte sessions.
`M` prints `HEAP free=… largest=… minimum=… regions=… r0=start:size:free:largest … reserved=1f arena=… arenaBytes=23688`;
`reserved=1f` means all five reservations were granted. Since 2026-12-05 `RouteWork` is not reserved at boot (two
console armings after `o` need the 9,408 bytes it held), so the mask has four bits and reads `reserved=0f` when all are
granted. It is allocated for each route that needs it and, since a later change the same day, given back to the heap
once that route's record is released and no route session is busy. The line's last field, `work=`, gives the bytes
`RouteWork` holds at that moment, 0 when none is placed; earlier images print no `work=`. Plan for one console arming at a time on the S2
([S65](backlog.md)). Two fitted on image K. On later images the second could fail with
`reason=memory`. The bench routes can reach both nodes without console armings. Since 2026-12-10 `u` (`--command disarm`) gives back the blocks of every armed node that holds nothing, with
nothing sent; its `DISARM` line reports the heap after it ([s2_bench README](../examples/s2_bench/README.md#heap-plan)).
Image M (`d1877159`) still read 21,428 bytes free, largest 8,192, after `u`, because the console's own blocks (about
35 KB) stayed. `u` now also closes a console that holds nothing and reports `console=closed`, or `console=kept:REASON`
when it stays; the next `o` or `@` places a new one. [Run 681](bench/20261210-attended/README.md) recorded `console=closed` with 61,148 bytes free and a largest block of 47,104 bytes.
A reading is a measurement of that boot, not a budget for others.

## Communication soak

A finite, read-only soak of the two-drive bus, through the ordinary public path. It does not
enable, move, write, send NMT, clear a fault, save or reconfigure a PDO, and it has no raw sender
or second receiver. Startup stays passive until the explicit request.

```text
python scripts/s2_soak.py --until 09:00 --dry-run
python scripts/s2_soak.py --duration-s 120 --interval-ms 200 --summary-s 10 --reads full
python scripts/s2_soak.py --until 09:00 --interval-ms 200 --summary-s 60 --reads full
```

Run the short one first. A reply of an unexpected width ends with a local client abort, which
leaves that route unresolved until an MCU restart, as `607D:00` and `60FE:00` did on 2026-11-04.
If it fails, use `--reads identity` for the long run and record the result.

`--keepalive-s N` is a HIL-only diagnostic: the runner writes one bare newline every N seconds
while it captures, which the firmware ignores outside a command line, and counts them in the
trial's `host_keepalives`. It exists to test whether console loss after a long quiet spell follows
the idle link (see the [soak report](reports/2026-11-03_overnight_soak.md)). It is off by default
and sends nothing else.

After a trial starts, an idle `PONG` is logged while the runner waits for
its end or a boot diagnostic. The finite capture deadline and one stop
request still apply. Lost `SOAK_END` leaves the trial incomplete. After a
port loss the runner requires the prior trial's settled end or boot evidence
before it admits a replacement trial. See the [S2 host verification](reports/residual_software_audit.md#14).

**Read set.** Each object has `read_disposition: accepted_not_qualified` in
[the ledger](reference/lichuan_objects.json). DEC-1 in the
[November audit](audit/PROMPTSET_AUDIT.md) lists them as accepted with polling
allowed. Their effects stay unknown, and a clean night does not show they have none.

| Selected by `--reads` | Objects | Typed read | Last read on these specimens |
| --- | --- | --- | --- |
| Always | `6041:00`, `6061:00`, `6064:00`, `606C:00` | `STATUS` and `FEEDBACK` blocks | `20261102-motion-readiness-node1/2` |
| `monitors`, `full` | `2100:00`, `2101:00`, `2102:00` | `MONITORS` block, a separate operation | `2100` and `2101` as above; `2102` in every `readiness-actions` record and soak since 2026-11-03 |
| `identity`, `full`: once per node | `1000:00`, `1009:00`, `100A:00`, `1018:00..03`, `2000:00`, `2001:00` | `IDENTITY` with `MEASURED_U8` | `20261102-final-node1/2` |

`603F`, `1001` and `1003` are never read: DEC-1 keeps them explicit single reads, and this is a
poll. `1017` is not accepted either, so the soak cannot learn the producer interval. Unless an
earlier explicit procedure established it, heartbeat freshness reads `PRODUCER_UNKNOWN`, and
observed heartbeats are still counted with their largest gap.

**Behavior.** One operation at a time, alternating nodes, each with its own identity and a
2 s deadline. A soak snapshots each selected binding's timeout at admission unless the plan includes an explicit override. SOAK_BEGIN reports the effective microseconds for each selected node in resp1Us, resp2Us and resp3Us. Unselected nodes show zero. A failed read is retained
and never retried: the next scheduled tick is a new operation. An unresolved route stops that
node's reads with `SOAK_NODE_STOP`, and the other node keeps its cadence. Nothing reopens a route
or starts a recovery, so **one lost reply, one drive boot-up or a reply on a retired exchange ends
that node's reads for the rest of the MCU's run**, and a controller fault ends both. The soak then
keeps observing to its stated end. A new start needs a new MCU boot, which the runner never causes.
Images that answer PONG `pdo=8` (prompt 55) change this under the owner's default reuse policy:
a timed-out read gets one cleanup abort and the owner's one marker read, the node's ticks wait for
that step instead of stopping, and an explicit marker (`y`, `z`) replaces the MCU restart after a
client abort. The section "Prompt 55 self-repair bench" below gives the procedure and the first
two short runs.

**Records.** Bounded, and never blocking service. Every line has `n`, without gaps.

| Line | Meaning |
| --- | --- |
| `SOAK_BEGIN`, `SOAK_END` | Trial, plan, budgets, resources; reason, `lines`, and whether owned work had settled at formatting |
| `SOAK_TR` | One change, or `first=1` for a first observation: `sig`, old and new raw value, `t`, `ne`, `ce` |
| `SOAK_EMCY`, `SOAK_BOOT` | Raw bytes in wire order, node and network disposition |
| `SOAK_OP` | A failed operation. `local=0`: owner terminal with object, step, outcome, abort, `reason`, `stages`. `local=1`: no terminal, with the read outcome |
| `SOAK_NODE_STOP` | Reads ended for that node, and why |
| `SOAK_ANOM` | One anomaly: `kind`, and `dump=1` when a trace dump follows |
| `SOAK_T`, `SOAK_TEND` | One copied trace entry of that anomaly's dump; end of the dump |
| `SOAK_SUM`, `SOAK_GAP`, `SOAK_CON` | Summary: bus counters; service gaps, high-water marks, stack and heap; console and scheduling pressure |
| `SOAK_NODE`, `SOAK_HIST`, `SOAK_OUT`, `SOAK_ABORT` | Per node: totals and latency; histogram; counts by outcome, reason and read outcome; abort codes |

`SOAK_TR` signals: per node `health`, `streak`, `lastError`, `nmt` (`ff` before any observation),
`eligibility` (bits exact NMT, ordinary SDO, probe upload, service qualification), `heartbeat`,
`unresolved`, `nodeEpoch`, `serverSessions`, `producer` and the native values named by object.
Interface signals, with `node=0`: `controller`, `controllerEpoch`, `inhibited`, `recovery`,
`firmware`, `busOff`, `recoveries`, `twaiErrors`, `twaiFlags`, `twaiDropped`, `rxDropped`, `rxLost`,
`txRejected`, `unmatched`, `queueRejected`, `resultsRejected`, `traceOverwritten`, `networkDropped`
and `submitOverwritten`.

Trace kinds in `SOAK_T`, separating the stages of an exchange: `k=1` adapter handoff with
enqueue result, `k=6` SDK submission with `st` its `TwaiSubmit` result, `k=2` final TX report,
`k=0` RX with receive bounds as offsets `dlo` and `dhi` before processing time `p`, `k=3` terminal
publication, `k=4` controller state, `k=5` recovery. In `k=3`, `id` is index and subindex, `data`
is outcome, reason, stages, reply present and the little-endian abort code, `dlo` is admission to
completion, `tr` the operation and `tf` the step. A dump holds up to 96 entries around the
anomaly. The first service turn at or after 50 ms freezes the range even
when another response holds the console. `trLost` counts entries lost inside
that range. At five seconds the remaining entries count once as `unprinted`
on the abandoned `SOAK_TEND`. Earlier overwrite losses stay in `trLost`.
Reads resume while the end waits for output room. The final `SOAK_CON`
follows the last dump end, including on an early stop.

Replay checks each trace's anomaly ID, increasing indices within a span of
96 and one matching end. Internal index gaps and abandoned tails set a lower
bound on `trLost`. A trace alone cannot reveal how many entries disappeared
at either edge. A gap in line numbers `n` leaves the capture incomplete.
The [host fixture](reports/residual_software_audit.md#13) checks exact losses
with known traffic. Latency buckets end at 2, 5, 10, 20, 50, 100 and 250 ms. A
successful reply processed before its final TX report counts as `earlyReply`, and local TX
retirement after the operation as `retireMax`.

**Under console pressure.** The UART limits output to about 11.5 kB/s, and the console queue takes
one complete line per turn at most, only when it fits. Waiting records sit in a 96-entry queue.
When full, records are dropped and counted (`evFull`), value and counter records are also rate
limited to ten per second (`evLimit`), and a dropped change shows as a break in that signal's
old-to-new chain, which the parser reports as `soak_transition_gap`. A value or counter signal
raises at most one `SOAK_ANOM` per summary window, at its first change in that window; its later
changes show only in its rate-limited `SOAK_TR` chain and in the summary's cumulative counters.
Before this, a lasting fault kept the queue full: after the drives stopped acknowledging on
2026-11-03, `twaiErrors` raised one anomaly per pass, about a million lines, and no summary
printed for 3 h. Up to two dumps per kind and sixteen per soak can start.
An active dump, a full event queue or an exhausted budget increments `dumpSkip`.
Every line fits the 480-byte line buffer with each field at
its type's maximum, and the console queue takes 512 bytes.

In `SOAK_CON`, `blocked` counts turns a formatted line waited for room. `conRej` is the console's
total of refused submissions since the MCU booted, from every writer. The other routes' dumps
retry a refused line on the next turn, so there it counts retries, not lost lines. The soak
writes only after measuring room and never adds to it, so a constant `conRej` through a soak
comes from earlier commands on the same boot. `defBusy` counts turns a due read waited for the
previous operation. `slips` counts ticks that had already passed when the next was set; the next
read then starts one interval later, with no catch-up burst. When the interval is shorter than
one operation, both grow every minute by design: the run is bound by the drives' reply time.
`submitOverwritten` is also a since-boot total: the TWAI tap keeps the two latest submission
records and only the soak takes them, so each single-frame request by an earlier command on the
same boot, after the first two, replaces an untaken one. A constant value through a soak is that
history, not loss during it. Two records are kept because a pass's end-of-pass handoff and the
next pass's owner turn can each submit one frame before the soak takes them (images from
2026-12-05 on; earlier images kept one and had no end-of-pass handoff).

`SOAK_BEGIN.stale` counts network history copies retired at admission.
`SOAK_GAP.staleDiag` and `staleSubmit` report how many owner diagnostic and TWAI
submission copies were retired at the same boundary. Prior copies cannot become
this trial's events or heartbeat gaps. Live network facts and cumulative counters
stay available. Older images can omit the fields.

`unmatched` counts current receives that no dispatch path accepted. Use the
copied frame and disposition to identify an undeclared PDO, a rejected sample
or another unmatched frame. The S2 image refuses requested background PDO
workloads because it cannot establish a declaration. The driver reports
receive drops in `twaiDrop`. The owner includes each accepted overflow report
in both `rxLost` and `rxDrop` (transition signal `rxDropped`). It also adds
invalid or old-epoch envelopes to `rxDrop` alone. Never sum the three totals.
`traceOverwritten`, `networkDropped` and `submitOverwritten` cover their separate
copy buffers. `trLost` measures the selected dump range, while a host gap in `n`
means the captured line sequence is incomplete. A successful read supplies no
evidence about those losses.

`uartBytes` and `queued` (images from 2026-11-06 on; optional in the grammar) are taken when
`SOAK_CON` is formatted: the bytes the UART FIFO accepted since boot, modulo 2^32, and the bytes
still in the console queue. Their sum is the line's position in the S2's output stream, so
`scripts/s2_console_account.py rx.bin` compares the bytes the S2 admitted
with those the host received between consecutive `SOAK_CON` lines.
It skips intervals spanning a boot. If a missing newline joins boot output
to a counter, comparisons resume from the next clean counter.
A shortfall is bytes the UART FIFO had
accepted that never reached the host: lost on the UART line, in the bridge, in USB or in the
host driver, which these counters cannot tell apart. FIFO acceptance is not host receipt. The
position is exact unless another writer's output (a `PONG`, a watch line) was admitted while
the formatted line waited for room; such windows are marked. Overhead: one 32-bit increment per
accepted byte, at most 39 more bytes per summary (0.3% of the 115200-baud line at 1 s summaries)
and 32 bytes of line buffer; the service budgets are unchanged.

The host checks every line's `n`. A gap or a malformed line in the digest, while the firmware's
`lines` stays contiguous, is loss between the S2's UART and pyserial. These losses, each a deletion of at most 64 bytes
in the host bytes, are analysed in the [soak report](reports/2026-11-03_overnight_soak.md) and
the [stress report](reports/2026-11-05_motion_and_stress.md#overnight-communication-stress).
An `OUTPUT_FORMAT_ERROR` line is different: the firmware itself could not format that line.

Timing effects, all in the summary so they can be accounted for: formatting costs a share of a
1 ms turn, measured by `gapMax`; a dump holds the next scheduled read until it has printed,
about a second at this baud by calculation, recorded in `dumpUs` and `defDump`, and bounded
at 5 s by `dumpAb`.
A started read is never cancelled for the sake of the log. A held read means a dump's traffic
is not the normal cadence: compare intervals only away from one.

**Runner.** `s2_soak.py` checks the recorded USB identity by enumeration and opens only that
port. A run directory holds `run_request.json`, `events.jsonl`, `transitions.txt` and `summary.txt`,
appended and flushed as things happen, `run.json` at the end, and one `trial-NN` per trial with
`rx.bin`, `rx.times.csv` (byte offset, count, UTC, monotonic time and host queue depth for
each read) and `request.json`. A board reset or lost port ends that trial and keeps its evidence.
Within `--max-trials` the runner then waits for the port and starts a new trial, with a new
identity and directory. A soak still running under a lost port is stopped by command rather than
continued under a new name. A refused start ends the run. Exit status: 0 complete, 1 damaged or
not finished, 3 consistent with anomalies retained, 2 refused before anything was created.

Each trial directory replays through `s2_evidence.py`, which adds verdicts as in the table above:
`complete` requires no anomaly or gap, a settled successful `SOAK_END`, and the
final interface/resource/console and both-node summary records. A duration end
and its final summary must reach the declared duration. An observed explicit-stop
marker requires a later final summary. Missing final measurements stay incomplete;
unsettled/internal ends and node failures stay failed evidence. A complete capture
can contain no reads (for example, a stop before the first tick); the campaign must
check its actual workload. Add a retained run to
`docs/bench/SHA256SUMS.json`, as with any other evidence.

**Limits.** A soak measures the stated finite read/console workload; it does not
establish electrical limits, arbitrary sustained-load reliability or motion behavior, and it
carries no TPDO load unless a drive was started by other means. `twaiErrors` and `twaiFlags` are
the SDK's error-callback count and flag union; `SOAK_GAP` adds the controller's TX and RX error
counters (`tec`, `rec`), sampled once per summary. Bench time is MCU uptime; UTC comes only from
the host's side file.

## Attended bench routes

Named finite routes for the attended trials of packets 13, 14, 15, 16, 19, 20, 21 and 22, and the
`1003` error history read of packets 4 and 22, in
[`BenchRoute`](../examples/s2_bench/BenchRoute.h). The [attended session](reports/2026-11-03_attended_bench.md)
ran `actions`, `mode1`, `enable`, `position` (one with a named HALT) and `rearm`; the
[unattended session](reports/2026-11-03_unattended_bench.md) ran `move` once, `stop` twice and
`history` on both nodes. The [2026-11-04 session](reports/2026-11-04_bench.md) ran every route but
`clear-alarm`, for which no alarm occurred: `actions`, `history`, `io`, `tuning`, `mode1`, `enable`,
`stop`, `position`, `rearm` (after a trigger, a halt and a relative trigger), `move` (absolute with a
planned stop, relative and observed), `released-quick`, `word67`, `relative`, `io-di3`,
`counter-zero`, and `settings-2202`, which first stopped at its prior read before any write and,
on `2920479`, wrote and read back codes 1 and 0 on both nodes (trials 604 to 607). The
[2026-11-05 campaign](reports/2026-11-05_motion_and_stress.md) ran `mode1`, `enable`, `move`,
`position` and `rearm` again at higher speeds. Each is
a fixed table through the ordinary owner and an `AxisSession` opened with `ProbeApp::openAxis`:
typed reads, the session's own `requestEnable`, `requestMove`, `requestMoveRelative`,
`requestStop`, `requestCounterZero`, `requestClearAlarm`, `requestVelocity` and `requestHome`, the
library's settings transactions (`prepareSoftLimitSettings`, `prepareIoSettings`, `prepareSubdivisionSettings`) on the session's
reservation, and caller-built transfers through `admitPrepared` only for the two 6060 writes (`mode1`,
`mode3`), the position and relative experiments' writes, the rearm's `000F`, the `released-quick`
`000B`, `word67`'s `0006` and `0007` and the `velocity-target` `60FF` write. The prompt 35 and 36 routes (`mode3`, `velocity`, `home`)
ran from [round 5](reports/2026-11-09_bench_r5.md) on; `velocity-target` ran in
[round 9](reports/2026-11-10_bench_r9.md) (trials 2001 and 2003, node 2). Prompt 59's `subdivision` route and
the `velocity` range probe (protocol 9) have not run on hardware, nor has the `loop` route (protocol 13). There is no
raw sender, object selector or command language. Startup is passive. A route is refused while a
soak runs or any other record is retained, and nothing else but `p`, `s`, `d`, `r` and `A` is served
while its own record is held.

| Runner `--command` | Firmware line | Reads and writes | Ends early on |
| --- | --- | --- | --- |
| `readiness-actions` (packet 15 P1) | `TA<node>,<trial>` | STATE `1001`, `603F`, `2100..2102`, `6041`, `6061`, `6064`, `606C`; MOTION_PARAMETERS `6081`, `6083`, `6084`; single uploads `1017`, `607A`, `60FF`; the accepted image again. No write | Any failed terminal |
| `readiness-io` (packet 13 P1) | `TI<node>,<trial>` | Image; `2400:00..08`, `2400:0C..0F`, `2401..2407`, `60FE:00..02` as the four typed I/O groups, `60FE:00` read in two bytes (`CountWidths::MEASURED_U16`), as both specimens answered it; image. `2400:0B` is never read. No write | As above |
| `readiness-tuning` (packet 14 T0) | `TU<node>,<trial>` | Image; the four typed tuning groups `2502..2520`; image. No write | As above |
| `readiness-history` (packet 4, packet 22 step 2) | `TH<node>,<trial>` | The `readiness-actions` STATE read; STATE `ERROR_HISTORY` alone: `1003:00`, then only the entries `1003:01..` its count names, at most four, each upload with its own one-use grant; STATE `ERRORS` (`1001`, `603F`) again, so both are on record before and after the first `1003` read. Values raw, never interpreted. No write | As above; a `1003:00` count above four fails the typed read after that upload |
| `mode1` (packet 15 P2; released start 2026-11-10; typed since prompt 57) | `TM<node>,<trial>,1,<cycles>,<interval>` | A fresh identity read (fix round c: the mode select compares it, product fields that differ refuse, firmware fields only flag; 9 more terminals), the `readiness-actions` reads, a second fresh full read and the route's check, then `requestModeSelect` for mode 1 (`prepareModeSelect`) on that second read: `2F 60 60 00 01 00 00 00` once, then the library's MONITORS/STATUS/FEEDBACK cycles every `<interval>` until `6061` reads 1, at most `<cycles>` (the route then withdraws it locally, no motor command), with `TRIAL_MODE` holding it. Never `6040`, never an enable. The library judges the fresh report alone, with no per-boot history: a not-enabled report (`2100` released, `6041` bits 1 and 2 clear, low bits 000 or 001) admits any documented mode, and the measured power-up report (`8037`/`0001` in mode 0) admits mode 1 only; a mode the fresh `6061` already reports succeeds with nothing sent. The first read's mode picks the route's start: mode 0, the power-up baseline as packet 15 P2 states it on both reads; mode 3, the released standstill a stop left, both reads released with `6041` bits 0..6 `0x50`, `606C` 0, `1001`/`603F` 0 and the same `6064` (`2100` running admitted latched). The latest controlword recorded at admission must still be the latest at the request | Before the write: the route's check (`1001` or `603F` nonzero, alarm, `606C` nonzero, `control`; for mode 3 `unreleased`, `status`, `mode`, `position` between the two reads) and the library's refusals (an enabled report other than the power-up one, `why=mode`, `TRIAL_STATUS`). After: no `6061=1` within the cycles, an alarm, running or a fault code end it as failure ACTION `why=mode`; the `6060` is never written again |
| `enable` (packet 15 P3) | `TE<node>,<trial>,1,<start>,<shaft>,<6041>,<607A>,<60FF>,<deadline>,<interval>` | A fresh identity read (`1009`/`100A` one byte; since prompt 57 the enable compares it: product fields that differ from the two specimens' refuse, firmware fields only flag), a fresh `ERRORS`/`MONITORS`/`STATUS`/`FEEDBACK` read, then `requestEnable`. `<start>` 1 (`--no-motion-write-recorded`) is the regular measured power-up enable since fix round c, `EnableGate::MEASURED` with `EnableStart::POWER_UP`: the fresh measured power-up report alone decides, and the line's trial, reviewed values and `<shaft>` are recorded but not consulted. The runner asks no shaft question and sends `<shaft>` 0 (no observation, allowed for start 1 only). Unattended enable requires an explicit waiver covering motion. A relayed observation stays optional. The route still refuses it after a motion write of the session in this boot. `<start>` 2 (`--released`) is the regular measured enable since prompt 57, `EnableGate::MEASURED` with `EnableStart::RELEASED`: the fresh released report alone decides, with no record, stop run or per-boot history (`--released-by-recorded-stop` and its record check are gone), and `<shaft>` is 1 (`FREE`), read from the released start report and never felt; the parser refuses `HOLDING` with it. The library admits only a released standstill in mode 1: in place either way, the running latch a moving quick stop leaves admitted (`2100=0014`/`0015`), `6041` bits 0..6 `0x50` or `0x31` (the report word 6 leaves); `6041` bits 5 and 6 may change; the latch (`2100` running, `6041` bit 14) must clear by word 7's cycle; `6064` repeats the start in word 6's cycles, is free in word 7's, word 15 waits until two word 7 cycles read the same `6064`, and any `6064` or `606C` change from word 15 on fails ([drive actions](drive_actions.md)). Start 2 then has the route's own stop: when the enable fails by itself once word 15 may have reached the drive (`TRIAL_ENABLE_STEP word=15 history=1 possible=1`), one `QUICK_STOP` follows at once, 1500 ms with cycles every 500 ms and the best-effort `000B` to the same deadline (record 2108's planned stop budget), from the enable's last cycle after an acknowledged `000F`, or with no report when that acknowledgement is missing; `TRIAL_STOP` and `TRIAL_BEST_EFFORT` show it. Every start 2 line reserves its 31 terminals and 1500 ms, adds no motion weight, and so needs an interval above 1250 ms at a 10000 ms deadline with the identity read (`10000,1300`: 124 terminals of 128); `10000,800` and `10000,1250` are refused as `capacity`. A failure before word 15 (the latch still reported at word 7) sends nothing more: the drive is then switched on, and a `stop` line with a nonzero best effort sends the DEC-2 `000B` on a fresh running report and is refused on an idle one | The library's own conditions; a nonzero EMCY of the node withdraws it with `DRIVE_FAULT`. Start 2 after word 15: the route's `QUICK_STOP`; the runner prints `ALERT: node N MAY BE MOVING` and exits 4 when none left |
| `stop` (packet 15 P4, packet 16) | `TS<node>,<trial>,1,<1 halt/2 quick>,<deadline>,<best effort or 0>,<interval>` | A fresh `MONITORS`/`STATUS` read, then `requestStop` with that kind and policy; the binding's stop age guard defaults to off. A QUICK_STOP may also read `6064` and `606C` each cycle to observe standstill | The session decides the path |
| `position` (packet 19) | `TP<node>,<trial>,1,<6064>,<607A>,<rpm>,<up>,<down>,<cycles>,<interval>,<stop>,<after>,<stop deadline>,<best effort>,<stop interval>` | A fresh full read and a check: latest controlword the session's acknowledged `000F`, mode 1, low bits 111, released, alarm and running clear, `606C` 0, `6064` equal to the reviewed start. Then `6081`, `6083`, `6084`, `607A` read for the record; `607A`, `6081`, `6083`, `6084` and `6040=001F` written, each after the previous acknowledgement; 1..16 fresh image cycles; an optional `requestStop` after a named cycle | Alarm, a failed terminal, EMCY. No stop follows unless planned |
| `rearm` (packet 19) | `TR<node>,<trial>,1,<predecessor>,<cycles>,<interval>` | The operator names the predecessor: 1 the acknowledged `001F` of a finished `position` record, 2 the acknowledged `010F` of that record's planned HALT (does clearing a halt resume the halted target?), 3 the acknowledged `005F` of a finished `relative` record, all on that node. Admitted only while the session's latest controlword is exactly that terminal: missing, uncertain or any other word refuses with `control`, and a `relative` record's HALT is no predecessor. A fresh full read and the `position` check without the start position. Then `2B 40 60 00 0F 00 00 00` once through the session, so it becomes the latest word when acknowledged, then 1..16 fresh image cycles, recorded and never judged. Project policy until the mode 1 falling-edge behavior is measured | Alarm, a failed terminal, EMCY. A lost reply leaves no latest word: `position`, `relative`, `rearm` and `move` then refuse |
| `release` (prompt 57) | `Tr<node>,<trial>,1,<experiment>,<word>,<cycles>,<interval>` | A fresh identity read (fix round c: compared once the table chose a word; 9 more terminals), a fresh `CONTROL` read (`2500`, `2501`) for the table's row 2, a fresh full read, then `requestRelease`: the measured release table chooses `0x0006` (power-up report), `0x0000` (mode 3 switched-on with a fresh `2500=1`) or `0x0080` (`8010`/`0001`), sends nothing for an already released report and refuses every other report before TX ([drive actions](drive_actions.md)). `<experiment>` 1 with `<word>` 0 or 6 sets `ReleaseExperiment`, admitted only for an unmeasured report or another word than the row's, never over an alarm, running or a released report, and marked `EXPERIMENT`; without it `<word>` must be 0. Then at most `<cycles>` of the library's cycles until the row's released report (`TRIAL_RELEASE`). Never a stop, never a standstill claim, never resent. Attended, a motion route since fix round c (one `6040` word that frees the shaft; the runner asks the motion route's questions and counts one motion admission). Runner: `--command motor-release --cycles N --interval-ms MS [--experiment --word 0x0000\|0x0006]`, which refuses any other word, or a word without `--experiment`, before anything is sent | The table's refusals before TX (`why=release`, `TRIAL_STATUS`); no released report within the cycles (`why=release`, failure 10), the word not repeated |
| `save` (prompt 57) | `Ts<node>,<trial>,1` | A fresh identity read (`1009`/`100A` one byte), a `STATUS`/`MONITORS` read and a `MOTION_PARAMETERS` read (`6081`, `6083`, `6084`) as the prerequisites, then `prepareSave` with no review guard set (`TRIAL_SAVE guardsOff=0f`) and its one `2B 00 23 00 02 00 00 00` download; the notice advances the configuration epoch and the owner and session follow. The acknowledgement is protocol success only. Follow the [current attendance and restoration rules](prompts/COMMON.md) for this persistent change. The console places `ProbeCommissioning` in the [shared record arena](../examples/s2_bench/README.md#heap-plan) for a `persistence` command on the selected armed node. A retained bench record prevents placement and the command sends nothing. The runner requires `--persistent` for both save and factory restore. This flag records intent and grants no attendance waiver. Attended, the settings caps, no motion weight | The library's refusals before TX (`why=save`); a refused or lost reply stays uncertain (`why=uncertain`), never resent |
| `move` (packets 20, 22 step 4) | `TG<node>,<trial>,1,<6064>,<607A>,<rpm>,<up>,<down>,<deadline>,<interval>,<record>,<accept source>,<accept mask>,<accept value>,<complete source>,<complete mask>,<complete value>,<rule>,<1000>,<1009>,<100A>,<1018:01>,<1018:02>,<1018:03>,<2000>,<2001>,<relative base>,<base>,<observer>,<stop>,<after>,<stop deadline>,<best effort>,<stop interval>` | Refused unless the latest word is the acknowledged `000F` and no earlier move is fenced. A fresh identity read (`1009`/`100A` one byte), a fresh full read and the `position` check, then `requestMove` with `MoveEvidence` built only from the line: the record, both signals (1 `6041`, 2 `2100`), the rule (1 after absence, 2 after acceptance) and the raw identity, whose product fields must equal the fresh read (firmware fields that differ only flag the move, prompt 57). An absolute `STEPS` target in the native frame and rpm as motor turns per minute, with no scale claimed. The session writes `607A`, `6081`, `6083`, `6084`, `001F`, runs its cycles to its own terminal and writes its own `000F` only after an observed completion. An optional `requestStop` after a named number of move cycles, with the move's last complete cycle. `<relative base>` 0 is that absolute move, with `<base>` 0. 1 (`ACTUAL`) or 2 (`COMMANDED`), the base packet 21 measured, makes `<607A>` a nonzero displacement: a second fresh full read must pass the same check, and `requestMoveRelative` gets that basis as `MoveEvidence::relativeBase` and the request's basis, and an idle, stationary witness from the two reads (`ACTUAL`: `<base>` equal to `<6064>`, read back; `COMMANDED`: `<base>` the reviewed commanded position, the host's assumption), observed at the second read's earliest `6064` bound and aged by the move's own cap. The session's trigger is then `005F`. `<observer>` 0, or the other node (packet 22 step 6): before the move a fresh full read of it must show running and alarm clear and `606C` 0, released or not as found; while the move or its planned stop runs, its image is read at the move's interval through its own route, session and read context, never the moving node's, and it gets no write. Its cycles are recorded and never judged: `TRIAL_OBSERVER` reports whether any read `606C` nonzero, running or another `6064`. The planned stop stays on the moving node | As the absolute move. A second read that does not repeat the first's state refuses before any write. An observer that does not read stationary refuses (`why=observer`); an EMCY or failed read of it ends only the observing |
| `released-quick` (packet 16 step 3) | `TQ<node>,<trial>,1,<cycles>,<interval>` | Two fresh full reads, each with `2100` bit 4 released, alarm clear, `6041` low bits 000, mode 1, `606C` 0, `1001` and `603F` 0; `2100` bit 2 set in either only with the same `6064` in both, because it stayed latched after a `000B` stopped a move (trial 213). No predecessor: the session's latest word is recorded as `TRIAL_CONTROL`, and must be unchanged when the write is offered. Then `2B 40 60 00 0B 00 00 00` once through `admitPrepared` under its own grant, which becomes the session's latest word when acknowledged, then 1..16 fresh image cycles, recorded and never judged. An application-local experiment, not a stop: `requestStop` refuses a released drive by design | The check (`unreleased`, `status`, `mode`, `alarm`, `velocity`, `running` and the error reasons); after the write alarm, a failed terminal, EMCY |
| `word67` (packet 15) | `TW<node>,<trial>,1,<cycles after 0006>,<cycles after 0007>,<interval>` | The `released-quick` reads and check, then `2B 40 60 00 06 00 00 00` once and 1..4 fresh image cycles; only when the last of them shows mode 1 and low bits 001, `2B 40 60 00 07 00 00 00` once, offered only while this route's acknowledged `0006` is the latest word, and 1..16 fresh image cycles with `6064` and `606C`, recorded and never judged. No other word: the drive is left switched on with `0007` the latest word | As `released-quick`; after `0006` failure 9 `mode` or `status`, and nothing more is written |
| `relative` (packet 21) | `TL<node>,<trial>,1,<6064>,<displacement>,<rpm>,<up>,<down>,<cycles>,<interval>,<stop>,<after>,<stop deadline>,<best effort>,<stop interval>` | Exactly `position`, with the signed nonzero displacement (-1000000..1000000) in `607A` and the trigger `6040=005F`: the base measurement. `TRIAL_BASE` shows the `607A` read before the writes and the firmware's own record of the last `607A` it had acknowledged on that node (trial, value, whether a displacement); the start `6064` is in `TRIAL_CHECK` | As `position` |
| `settings-2202` (packet 12 T1/T2) | `TD<node>,<trial>,1,<code 0/1>` | A fresh `SOFT_LIMITS` read (`2202`, `607D:00..02`, `607D:00` in two bytes under `CountWidths::MEASURED_U16` here and in the readback, as both specimens answered it) and a fresh `STATUS`/`MONITORS` read, then `prepareSoftLimitSettings` with that code on the session's reservation (its own prerequisites: a prior code of 0 or 1, no running, alarm or undocumented `2100` bit; for code 1 the minimum below the maximum and homing not complete). Its one write `2B 02 22 00 <code> 00 00 00` through `admitPrepared` under its own grant, with the library's pre-transmit notice, then its readback of the group. An unchanged code sends nothing (`why=unchanged`, `noop=1`). Prior and readback raw in `TRIAL_LIMITS`. Not motion: attended, three per route and node | The library's refusal (`why=settings`, `TRIAL_STATUS`), a failed terminal, EMCY. Codes other than 0 and 1, the EDS default 10 among them, are refused by the parser |
| `io-di3` (packet 13 P2/P3) | `TJ<node>,<trial>,1,<case 1..4>` | A fresh `IO_INPUT_CONFIGURATION` read (`2400:00..08`) and a fresh `STATUS`/`MONITORS` read, then one complete `IoSettings` candidate through `prepareIoSettings` changing exactly one thing: case 1 `2400:05` (DI3 function) 0 to 7 (USER0), case 2 7 to 0, case 3 sets polarity bit 3 of `2400:01`, case 4 clears it; every other field and unknown polarity bit is the prior readback's. Its one write, the readback, then `2101` (MONITORS) and `60FD` (INPUTS) once (`TRIAL_INPUTS`). Packet 13 P4 (output `2400:0E`) stays unrouted. Not motion, as `settings-2202` | Before any write: the prior not in the state its case names (`why=di3`), another input holding an undocumented code a candidate cannot carry (`why=undocumented`), the library's refusal |
| `counter-zero` | `TZ<node>,<trial>,1,<deadline>,<interval>` | A fresh `MONITORS`/`STATUS`/`FEEDBACK` read, then `requestCounterZero` with native position 0, this node's coordinate configuration and a witness that knows no position; the session writes `2B 02 23 00 00..`, `..01..`, `..00..`, moves its reservation to the new configuration epoch itself and reads until `6064` reads 0. Motion class: it moves the position reference | The library's refusal (`why=clear`), EMCY (`cancelClear` with `DRIVE_FAULT`), abort or lost evidence (`cancelClear`) |
| `clear-alarm` | `TC<node>,<trial>,1,<deadline>,<interval>,<method>` (protocol 10; runner `--method 2301\|controlword`, required) | A fresh `ERRORS`/`ERROR_HISTORY`/`MONITORS`/`STATUS`/`FEEDBACK` read, refused unless `2100` reports the alarm (`why=no-alarm`), then `requestClearAlarm` with the line's method, which judges mode and running itself (mode 1 not running, or mode 3 released with running clear or latched beside `606C` 0; [policy](fault_reference_actions.md#mode-3-admission-project-policy-2026-11-13)). Method 1 writes `2B 01 23 00 01 00 00 00` then `2B 01 23 00 00 00 00 00`; method 2 writes `2B 40 60 00 80 00 00 00` then `2B 40 60 00 00 00 00 00`, each second write only after the first one's acknowledgement. Then cycles of `MONITORS`/`STATUS` until the [completion rule](fault_reference_actions.md#completion-measured-2026-11-13) holds, then `ERRORS` once. `TRIAL_PLAN` ends in `method=1\|2`, `TRIAL_CLEAR` in the context's `method=0\|1`; request.json and the send entry hold `clear_method`. Nothing follows: no enable, mode write or resume. Motion class | As `counter-zero` |
| `mode3` (prompt 35, Q11 released mode change; typed since prompt 57) | `TN<node>,<trial>,1,<cycles>,<interval>` | A fresh identity read (fix round c, as `mode1`), then two fresh full reads, each with `2100` bit 4 released and alarm clear, `6041` low bits 000 or 001 (the released reports after `000B` and after word 6), mode 0 or 1, `606C` 0, `1001` and `603F` 0, and the same `6064` in both; `2100` running only as the latch a moving `000B` leaves (`0014`/`0015`). The session's latest word at admission (`TRIAL_CONTROL`) must be unchanged at the request. Then `requestModeSelect` for mode 3 on the second read: `2F 60 60 00 03 00 00 00` once and the library's cycles until `6061` reads 3, bounded and ended as for `mode1` (`TRIAL_MODE`). The library judges the fresh not-enabled report alone, with no per-boot history, and refuses an enabled drive, the specimens' power-up report included (`8037`, `2100=0001`): no source documents changing `6060` while enabled. Never enables; a `6060` write no longer blocks a later `mode1` or enable for the boot | The check (`unreleased`, `status`, `mode`, `running`, `alarm`, `velocity`, `position`, the error reasons, `control`) and the library's refusal (`why=mode`); after the write no `6061=3` within the cycles, an alarm, running, `606C` nonzero, a fault code, a failed terminal or EMCY. A lost reply stays uncertain and is never resent |
| `velocity` (prompt 35; range and reverse probes prompt 59; stop interval protocol 21) | `TV<node>,<trial>,1,<rpm>,<up>,<down>,<duration>,<interval>,<deadline>,<kind>,<record>,<layout>,<1000>,<1009>,<100A>,<1018:01>,<1018:02>,<1018:03>,<2000>,<2001>,<range probe 0/1>,<reverse 0/1>,<stop interval 0 or 10..10000>` | A fresh identity read (`1009`/`100A` one byte), a fresh full read and the route's check: released (`2100` bit 4), running and alarm clear, mode 3, low bits 000, 001 or 011, `606C` 0, `1001`/`603F` 0. Then `requestVelocity` under `VelocityGate::ATTENDED_EXPERIMENT` ([scope](velocity.md#attended-experiment-scope)): the run measures its mode 3 start and stop and claims neither, so `startQualified` and `stopQualified` stay false and no line field sets them (protocol 7 removed the host's flags). The rest of `VelocityEvidence` comes only from the line: the record (the trial's own), layout (1 EN86, 2 ZH86, 4 OP86), the stop kind (1 HALT, 2 QUICK_STOP) and the raw identity, which the library compares with the fresh read; the route adds the line's rpm as the forward maximum and claims no reverse qualification and no mode change. The library refuses a rate over 60 rpm or a duration over 20000 ms for this scope, and the runner before sending. The field after the identity (protocol 9) is prompt 59's range probe, `--range-probe`: with 1 the route sets `VelocityEvidence::rangeProbe`, the rate may reach 6000 rpm (twice the documented 3000; project policy, never a drive limit) and both ramps must be at least 200 ms, which the firmware's parser and the runner refuse otherwise before anything is counted; with 0 the line field stays 1..3000 and the 60 rpm cap applies. A probe still claims and qualifies nothing (`TRIAL_PLAN` and `TRIAL_VELOCITY_EVIDENCE` end in `probe=`), and every running cycle carries the library's over-speed stop (`606C` above the command by a fifth plus 10 rpm ends the run with its stop). The next field (protocol 12) is prompt 59 item 4's reverse probe, `--reverse`: with 1 the route sets `VelocityEvidence::reverseProbe`, requests `-<rpm>` (`<rpm>` stays the magnitude, with the same 60 rpm cap, or 6000 with the range probe) and states `<rpm>` as `maximumReverseRpm` too; the session then writes `60FF` as the two's complement I32 (-6 is `23 FF 60 00 FA FF FF FF`). No source states which way a negative `60FF` turns (Q03 open), so from the enable report on, before running is reported too, a `606C` against the command by more than 2 rpm ends the run as `OBSERVATION_SCOPE` with its own stop at once (`"reported velocity opposes the command"`); `reverseQualified` stays false and the record qualifies nothing (`TRIAL_PLAN` ends in `reverse=`, `TRIAL_VELOCITY_EVIDENCE` in `reverseProbe=`, its `reverse=0` still the qualification, and `TRIAL_VELOCITY rpm=` and the samples' `velocity=` are signed). With 0 the rate is positive as before. The line's last field (protocol 21, backlog S19) is the own stop's interval, `--stop-interval-ms`: 0 keeps `<interval>`, otherwise 10..10000 ms, sent as `VelocityOptions::stopPollIntervalUs`. The stop the run requests at or after its due time then reads every stop interval while the run reads every `<interval>`; a stop requested earlier, after a failure, keeps `<interval>`, and the route's S16 fallback stop reads at the stop interval. With QUICK_STOP the parser refuses a line whose `<deadline>` minus `<duration>` does not exceed the stop interval, and the library refuses the run before any write (`VelocityError::TIME`) unless that time also holds 15 service budgets beside the interval (5250 ms at the route budgets): a mode 3 released standstill completes only on two stop cycles in a row. `TRIAL_PLAN` ends in `si=`, the field as received. The runner checks the motion waiver separately from the range limit. Past waivers cover only their original campaigns. [P2](prompts/driver/21_motion.md) uses the recorded failures as bounds and calls for no further overspeed fault. The run's duration starts at that request; `maxPolls` is the fewest `<interval>` cycles covering it; the age cap covers nine fields and the stop reserve is eight services (2800 ms). The session writes `23 FF 60 00 <rpm>`, `23 83 60 00 <up>`, `23 84 60 00 <down>`, then `6`, `7`, `15` each after a fresh cycle that reports it, reads a cycle per interval and, at the due time or after a failure that asks for it, asks for its own stop: HALT `010F` or QUICK_STOP `000B` from the acknowledged `000F`, also when the cycle after that word does not report the run yet (trial 1009, backlog S16). When the run ends needing a stop with none of its own sent (`needs=1` with `sexec=0`, for example after word 15's reply was lost, which leaves no acknowledged `000F` to follow), the route sends one fallback QUICK_STOP through `requestStop` before the record ends, with the best-effort `000B` allowed, whatever `<kind>` names: a HALT has no best-effort path when the predecessor is unknown, and a `000B` released both specimens on every measured occasion (trials 124, 208, 213, 413, 713, 833, 1005 and 1109, all in mode 1; none in mode 3). Its deadline is `<deadline>` minus `<duration>`, cut to the time left before the route cutoff; `TRIAL_STOP kind=2` and `TRIAL_BEST_EFFORT` record it, and it counts no further motion. Every run sets the library's final-enable report window (backlog S17, [velocity guide](velocity.md)) to the experiment's chosen budget, `ROUTE_VELOCITY_WINDOW_MS` 2000 ms with cycles `ROUTE_VELOCITY_SPACING_MS` 300 ms apart, never a drive timing. While the cycle after word 15 still shows word 7's report, up to six more seven-field cycles follow, and the duration must cover the window too (at least 11470 ms). The record adds `TRIAL_VELOCITY_WINDOW` and three samples. The line is unchanged (protocol 7); a 2000 ms interval with an 18000 ms deadline no longer fits the record. The session's `VelocityContext` keeps the experiment gate, so a successful record qualifies nothing by itself. An explicit unattended motion waiver is supported by the existing runner; it records absent physical observations and never sets qualification flags. Without that waiver an attendant must supply the observations. Motion class; its stop counts against `stop` too | The library's refusals before any write (`why=velocity`, `TRIAL_STATUS`); a run or stop failure (`why=velocity`, failure 10). A nonzero EMCY withdraws the run with `DRIVE_FAULT` and no stop follows, the fallback included. An abort is refused while the run is active, and lost evidence does not withdraw it: its own stop, or the fallback, is its only software bound. After a record whose run still needs a stop and in which no stop left, the runner alerts the attendant and exits 4 |
| `velocity-target` (ledger gate Q03) | `TF<node>,<trial>,1,<value>` | Two fresh full reads, each with `2100` bit 4 released, alarm clear, `6041` low bits 000, mode 3, `606C` 0, `1001` and `603F` 0, and the same `6064` in both; `2100` running may stay latched (`0015`), as the velocity admission admits it after a moving quick stop. The session's latest word at admission (`TRIAL_CONTROL`) must be unchanged when the write is offered, and a session that holds a velocity, home or move fence or a fault block refuses the line before any read (`reason=fenced`). Then `23 FF 60 00` and the value's four bytes in two's complement (`-6` is `FA FF FF FF`, `3001` is `B9 0B 00 00`) once through `admitPrepared` under its own grant. Only after its acknowledgement, one granted `60FF` upload, kept raw, and one more full read that must report the same standstill at the same `6064`. `TRIAL_VELOCITY_TARGET` repeats the value and its bytes, the download's outcome, acknowledgement, uncertainty and abort code, the upload's bytes, whether they are the written ones (`match`) and the last read's verdict (`after` 1 passed, 2 not, 0 not reached); `s2_evidence.py` checks it against the record's own RESULT and TX lines. Never `6040`, `6060` or another object, never an enable, no retry. The write is the session's own, so `enable` refuses after it in that boot. The value is -3000..3001 in the firmware's parser and in the runner: p13's 0..3000 rpm, its negation, and 3001, one above it, the range probe. No rate, unit or direction is claimed for any value. Attended, three per route and node, no motion weight; no fault LED or shaft question ([60FF encoding probe](reports/bench_closure_18_33/velocity_homing_procedure.md)) | Before the write: the check (`unreleased`, `running` with low bits other than 000, `status`, `mode`, `velocity`, `position`, `alarm`, the error reasons, `control`). An abort of the write ends the route there with its code (failure 3, `why=uncertain`: the library keeps a server-aborted download's effect unconfirmed), with no readback and no further read; a lost reply does the same and leaves the route unresolved until an MCU restart. After the readback, failure 9 when the last read does not report the check's standstill |
| `subdivision` (prompt 59 Part 3) | `TK<node>,<trial>,1,<2201 400..51200>` | A fresh `DRIVER` read (`2200`, `2201`) and a fresh `STATUS`/`MONITORS` read, then `prepareSubdivisionSettings` on the session's reservation (its own prerequisites: no running, alarm or undocumented `2100` bit, and `2100` bit 4 reporting the drive released, project policy so the scale never changes under torque; the value in 400..51200, the range both EN86/ZH86 claims admit). Its one write `2B 01 22 00 <value, two bytes> 00 00` through `admitPrepared` under its own grant with the library's pre-transmit notice, which advances the configuration epoch, then the library's readback of the group, then one more fresh `DRIVER` read at the new epoch. `2200` is read back, never written. An unchanged value sends nothing (`why=unchanged`, `noop=1`). `TRIAL_SETTINGS` holds the transaction's result and the epochs before and after (`cfg0`, `cfg1`); `TRIAL_DRIVER which=0..2` holds `2200` (hex) and `2201` (decimal) of the prior read, of the readback uploads as delivered (also when the library then judges them a mismatch) and of the read after; `TRIAL_SUBDIVISION` repeats the requested value and the write's own terminal (`written`, `outcome`, 255 while none settled, `ack`, `uncertain`, `abort`). No `6040`, no enable, no save: a power cycle may restore the stored value, and when the drive applies it (at once, at the next enable or after a power cycle) and the pulses per turn it gives are unmeasured (Q04). Targets and positions prepared at the old scale go stale with the epoch. Not motion, as `settings-2202`; no fault LED or shaft question | The library's refusal (`why=settings`, `TRIAL_STATUS`, for example `2201 change refused unless 2100 reports released`), a failed terminal (an abort, its code in `TRIAL_SUBDIVISION`; a lost reply, `why=uncertain`, never sent again), a readback that differs from the value written (failure 3, `why=settings`, the read-back value kept in `TRIAL_DRIVER which=1`, no read after), EMCY. Values outside 400..51200 are refused by the parser and the runner |
| `loop` (protocol 13, backlog S21) | `Tl<node>,<trial>,1,<2500 0..2>` (lowercase `l`: every capital is taken) | Whether the loop selector `2500` (EN86/ZH86 p19: 0 noneffective, 1 open loop, 2 closed loop) avoids or clears the enable-fault state ([report](reports/2026-11-13_velocity_limits_and_fault_recovery.md#afternoon-position-mode-the-51200-limit-and-the-enable-fault-state)). Built as `subdivision`: a fresh `CONTROL` read (`2500`, `2501`) and a fresh `STATUS`/`MONITORS` read, then `prepareControlSettings` on the session's reservation, model CL86_C ([rules](tuning.md)): no running, alarm or undocumented `2100` bit, a documented code, and closed loop (2) only while `2501` reads nonzero; the library leaves `2100` bit 4 undecided, and the route adds its own rule that `2100` must report released, so the write never lands on a drive that may hold torque (`why=released`, failure 8, before the library is called). Its one write `2B 00 25 00 <code> 00 00 00` through `admitPrepared` under its own grant with the library's pre-transmit notice, which advances the configuration epoch, then the library's readback of `2500` and the unchanged `2501`, then one more fresh `CONTROL` read at the new epoch. `2501` is read back, never written. An unchanged code sends nothing (`why=unchanged`, `noop=1`). `TRIAL_SETTINGS` holds the transaction's result and the epochs before and after; `TRIAL_CONTROL_GROUP which=0..2` holds `2500` and `2501` (decimal) of the prior read, of the readback uploads as delivered and of the read after; `TRIAL_LOOP` repeats the requested code and the write's own terminal (`written`, `outcome`, 255 while none settled, `ack`, `uncertain`, `abort`). No `6040`, no enable, no save: a power cycle may restore the stored selector. An acknowledged or read-back selector is register acceptance only; when the drive applies it, what 0 does and whether the next enable behaves differently are unmeasured, and the enable that would show it is a separate route. Not motion, as `subdivision`; no fault LED or shaft question | The route's released rule (`why=released`, no `TRIAL_STATUS`); the library's refusal (`why=settings`, `TRIAL_STATUS`, for example `clean reserved state with no running, alarm or undocumented report required` or `closed loop refused while 2501 reads zero`); a failed terminal (an abort, its code in `TRIAL_LOOP`; a lost reply, `why=uncertain`, never sent again); a readback that differs from the code written (failure 3, `why=settings`, the read-back `2500` kept in `TRIAL_CONTROL_GROUP which=1` with `present=0` when `2501` was not reached, no read after); EMCY. Codes outside 0..2 are refused by the parser and the runner |
| `controlword` (protocol 11, 2026-11-13) | `TT<node>,<trial>,1,<word>,<cycles 1..10>,<interval 100..2000>` | After trial 5323's `2301` writes, node 1 reported `8010`/`0001` in mode 3 even after NMT Reset Node. Protocol 10 had no release route from that state. This experiment tested which non-enabling word could change the report to `8050`/`0011`. One fresh full read (`ERRORS`, `MONITORS`, `STATUS`, `FEEDBACK`) must show `6041` bits 0..2 clear (bit 3, the fault bit, either way), `2100` running clear, `606C` 0 and mode 0, 1, 3 or 6; `1001`, `603F` and the `2100` alarm and released bits are recorded, not judged. Word `0000` alone is also admitted from low bits `001` or `011` (`8031`, `8033`; never `111`) under the other conditions (2026-11-13, backlog S21): node 2 stayed at `8033` with `2100=0001` after the velocity enable refused at word 7 in open loop (trial 5976), with no alarm to clear and no stop admitted. The session's latest word at admission (`TRIAL_CONTROL`) must be unchanged when the word is offered. Then exactly one `2B 40 60 00 <lo> <hi> 00 00` through `admitPrepared` under its own grant, of a reviewed word only: `0000` or `0006` (CiA402's disable voltage and shutdown; the Lichuan manuals give `6040=0` and `6` only as status pairings and enable steps, not as named release commands), `000B` (quick stop) or `0080` (fault reset, a bit 7 edge from 0), decimal 0, 6, 11 or 128 on the line. None has bits 0, 1 and 2 all set, which the CiA402 switch-on (`0007`) and enable-operation (`000F`) commands need; `0007`, `000F`, `001F`, `010F` and every other word are refused by the runner, the firmware's parser (`routePlanValid`, `reason=plan`) and again before the write. Then the stated cycles of `MONITORS`, `STATUS` and `FEEDBACK`, the first right after the acknowledgement and each kept as a `TRIAL_CONTROLWORD_CYCLE` line (`which`, the read's completion time `us`, `blocks`, `2100`, `6041`, `6061`, `6064`, `606c`, `enabled`, `moving`), then one more full read (`TRIAL_LAST`). `TRIAL_CONTROLWORD` repeats the word and its request (`tx`), the download's own terminal (`written`, `outcome`, 255 while none settled, `ack`, `uncertain`, `abort`), the completed `cycles` and the mark; `s2_evidence.py` checks it against the record's own RESULT and TX lines. No second word, no retry, no enable, no `6060`, `60FF` or `2301` write. The word is the session's own, so `enable` refuses after it in that boot. Motion class, as every `6040` write (`released-quick`, `word67`, `rearm`, `clear-alarm`'s bit 7): attended, three per route and node and toward the twelve, with the shaft question after it | Before the word: the check (`status`, `running`, `velocity`, `mode`, `snapshot`, `control`). A read after the word that reports `6041` bit 1 or 2 (switched on or enabled: `8033`, `8027`, `8037`) or `606C` nonzero ends the route there, failure 9 `why=enabled` or `why=velocity`, with nothing more sent; `TRIAL_CONTROLWORD` then shows `marked` (1..cycles a cycle, cycles + 1 the final read) and `alert=1`, and the runner prints `ALERT: node N MAY BE ENABLED OR TURNING after controlword 0xWWWW ...; use the cutoff` at once and at the end, keeps it as `controlword_alert` and exits 4. Low bits `001` (`8031`, ready to switch on) is no mark. An abort or a lost reply of the word ends the route at its terminal (failure 3, `why=uncertain`), with no cycle and no read |
| `home` (prompt 36) | `TO<node>,<trial>,1,<method>,<search rpm>,<creep rpm>,<ramp>,<offset>` | A fresh identity read, `IO_INPUT_CONFIGURATION` (`2400:00..08`), a fresh full read (`2101` with it) and `DRIVER` (`2200`, `2201`), each as `requestHome` consumes it, then `requestHome` with method 17, 18, 24 or 29 and a CLOSED `HomeEvidence`: no record of this fixture establishes a homing method, its wiring, direction, offset or a mode 6 enable, so no line field opens the gate. The library refuses before any write (`code=3 detail=7`, `homing needs exact selected-firmware qualification`); a session with no latest controlword refuses first (`code=1 detail=3`). Nothing is written, and an input is never reassigned. Attended, three per route and node, no motion weight | Expected: failure 11 `why=home`. A failed read ends it before the request |
| `acknowledge-standstill` (protocol 21, backlog S19) | `Tk<node>,<trial>,1` | Two fresh full reads, then the route's check on both (`checkStandstill`): `2100` bit 4 released, `6041` bits 1 and 2 clear (neither switched on nor enabled), `606C` 0, and the same `6064` in both. Other `2100` bits, the running latch a moving quick stop leaves among them (`2100=0015`, reads 1514 and 1608), and `6041` low bits 001 are not judged; `1001`, `603F` and the alarm bit are printed, not judged. The latest controlword recorded at admission must still be the latest. Then the session's two-read `AxisSession::acknowledgeStandstill` on the same reads, with an age cap of 19 service budgets (two nine-field reads and one for the check's turn) and the route's admission as the earliest acquisition. It clears the move fence and the velocity and homing needs-stop facts, for example after a velocity run's own quick stop ended `DEADLINE` on a released, still drive. No write: no enable, stop, fault clear or motion, and without the fault field `faultBlocked()` stays. `Tk<node>,<trial>,1,1` (2026-12-10, a fourth field; older images refuse the line at parse) also lifts the fault fence a routed drive fault (EMCY, `DRIVE_FAULT`) leaves, which needed an MCU restart before: both reads must then also report `1001` 0, `603F` 0, the `2100` alarm bit clear and `6041` bits 3 and 7 clear (the alarm bits ZH86 p12 and EN86 p12, OP86 p10, name), and `AxisSession::acknowledgeFaultCleared` runs first on the same pair. It refuses while `clearBlocked()` stands, while an operation is active, and for reads not acquired after both the session's latest write and the routed fault; its refusal leaves every fence as it was. Clear the alarm first (`clear-alarm`); the route clears none. `TRIAL_STANDSTILL before=<hex> acknowledged=<0/1> after=<hex> fault=<0/1>` prints the fences (1 move, 2 velocity needs a stop, 4 homing needs a stop, 8 fault block; `ff` when the check did not pass) and the line's fault field. Attended: the runner asks the attended confirmation or takes `--unattended-waiver`; no motion or settings count and no campaign. 18 terminals. Host-tested only | A read that fails ends as in the other read routes. The check: failure 8 with `why=control`, `snapshot`, `unreleased`, `status`, `velocity` or `position`, and with the fault field `error` (`1001` or `603F` nonzero), `alarm` (`2100` bit 3) or `fault` (`6041` bit 3 or 7). The session's refusal: failure 11, `why=acknowledge`, or `why=acknowledge-fault` for the fault acknowledgment. A line without the attended flag is refused `reason=unattended` |

Every line also ends in an integrity field the table leaves out: `,K` and eight lowercase hexadecimal
digits holding the CRC-32 (IEEE, as Python's `zlib.crc32`) of every byte from `T` up to that comma,
for example `TA1,5,K62328164`. The firmware checks it before parsing and refuses a missing or
mismatched field with `reason=crc`, because a digit corrupted in transit can still parse as another
valid plan. `PONG routes=13` names this protocol (3 added the integrity field; 4 the rearm's
predecessor, the move's relative base and `TQ`, `TW`, `TL`; 5 `TD`, `TJ`, `TZ`, `TC` and the move's
observer; 6 `TN`, `TV`, `TO`; 7 `TV` without the host's start and stop flags, as the attended
experiment; 8 `TF`, gate Q03's 60FF probe; 9 the `TV` line's then last field, prompt 59's range probe, and `TK`, one
2201 write; 10 the `TC` line's last field, the clear's reset method; 11 `TT`, one reviewed non-enabling controlword; 12
the `TV` line's last field, prompt 59's reverse probe, so a protocol 11 image refuses every 12 `TV` line as
`reason=parse`; 13 `Tl`, lowercase because every capital is taken, one `2500` loop selector write); the runner refuses any other value before
sending, so an image
that reports an earlier protocol takes no line from this runner. Every protocol 7 line is unchanged in 8; in 9
every `TV` line ends in the probe field, so a protocol 8 image would refuse it (`reason=parse`). The
released starts of 2026-11-10 (`TE` start 2, `TM` from mode 3) widen a value and a check, not the
grammar, so the protocol stays 8: an older protocol 8 image refuses both before any write, start 2 as
`reason=plan` and a mode 3 drive in `TM` as `why=mode`, and either still counts in the campaign ledger.
Check the image's `base=` before such a line. That holds for the latched start too: an image before it
refuses a latched start report before any write (`why=enable`), but runs an in-place start 2 line with
neither the still word 7, the check after word 15 nor the route's own stop, so run start 2 lines only on an
image that has them.

**NMT reset experiments (PONG `pdo=5`, 2026-11-13).** Not a `T` route: the `N` line of
`scripts/s2_pdo.py` gains `N<node>,r` (Reset Node: COB-ID `0x000`, data `81 0n`) and `N<node>,c` (Reset
Communication: `82 0n`), the library's `NmtCommand::RESET_NODE` and `RESET_COMMUNICATION`. The firmware admits them
as it admits Start, Stop and Pre-operational, one request at a time, and no other path sends either. Each is an
attended fault-recovery experiment: a boot-up that follows invalidates every fact about the node, its route epoch,
sessions, reservations and evidence, as an unsolicited boot-up does, so a later route needs fresh reads and the
drive needs its heartbeat and NMT state reviewed again. The boot-up also leaves the node's SDO route unresolved
until an explicit marker (`y` or `z`, below) reopens it: until then a `T` route on that node is refused
`reason=unresolved`, as a `K` record is, before it opens a session or sends anything. A route session left open
across the boot-up is then refused `reason=reservation` until `x` closes it ("After every reopening, `x`",
below). The runner checks the line, the admission and the
`NMT request` result (sent node and command, outcome 0, TX confirmed) as for every `N`, refuses a reset on an image
before `pdo=5` (`image_without_nmt_reset`), and refuses a plan whose reset has no `P` watch started before it and not
ended, so that the boot-up (`0x700` + node, one byte `00`) is in the record if one follows. `analyze` lists each
reset under `nmt_resets`: whether a watch covered its TX completion, `unprinted`, and the first boot-up after it and
its delay. A plan, for review:

```json
{"purpose": "node 1 Reset Node after FF05", "authorization": "attended, user 2026-11-13",
 "steps": [{"send": "P60", "expect": "PDOW admitted"},
           {"send": "N1,r", "expect": "NMT admitted", "end": "NMT request"},
           {"wait_s": 5},
           {"send": "r", "expect": "NMT result released"},
           {"send": "n", "expect": "NETWORK"}]}
```

No source documents what either reset does to this drive's alarm, its `603F`, its parameters or its CiA402 state;
a boot-up shows only that the node reported one. Nothing has been measured.

**Hold-back.** No route read or write starts once less than its queue and response budget (350 ms
at the route budgets) remains before its operation deadline or the sixty-second route cutoff, for the
reason of the library's own rule (trial 213: an exchange cut at its deadline with its request possibly
sent left node 2's route unresolved until an MCU restart). The route then ends at once with failure 7
(`why=cutoff`, or `why=operation` at an operation deadline) and nothing in flight. A `000B` is a stop
word and is exempt. The sessions' own actions follow the library's rule.

**Closing the route sessions (`x`, backlog S15).** A route opens its node's `AxisSession` and leaves
it open, so that its latest controlword and history reach the next route. An open session keeps its
axis's owner reservation, so `K`, `H`, the raw and the PDO experiments on that node are refused
`reserved` until it closes. `close-sessions` sends `x`, which runs `BenchRoute::closeSessions`:

```text
SESSIONS closed node1=1 node2=0 kept1=60 kept2=00 motion=2; nothing sent; latest controlwords dropped; fences, trials and caps kept
SESSIONS refused reason=busy node1=0 node2=0; nothing sent, nothing else changed
SESSIONS refused reason=stop node1=0 node2=0; nothing sent, nothing else changed
```

- **When.** Only when nothing is held or in flight. `state`: a soak, capture, dump, network listing,
  NMT result or any raw, typed, PDO, `D`, `K` or `H` record is held, or the firmware's own read is
  active. `record`: a route record is held, active or terminal; release it with `r` first. `busy`:
  a session has a stop, enable, move, velocity, home or clear in progress, an admitted request or an
  unread result, or its node's local TX has not retired. `configuration`: a counter zero's (or
  home's) move of the owner to its new configuration epoch is still owed, for example after its last
  write went unanswered; closing would drop it. `stop` (backlog S34): a session's latest
  acknowledged controlword is one a regular stop can follow (`000F`, `001F`, `003F`, `005F`, `007F`,
  or `010F` for a quick stop), current on its reservation in this controller epoch
  (`AxisSession::closeDropsStopEvidence`). Closing would leave only the best-effort stop until an MCU
  restart; run a stop first (a quick stop leaves `000B`) or release the drive, then `x`. A session
  whose reservation a reopening or boot-up invalidated holds no such word and is not refused `stop`.
  `none`: no route has run in this boot. Every check comes before the first close, so a refusal
  closes nothing (`owner`, the owner refusing a release after the checks, names any session already
  closed).
- **What it does.** `AxisSession::close` on every open session: it releases the reservation the
  session took. It sends nothing on CAN and changes nothing on a drive. It is not a stop, release,
  disable, NMT command or recovery, and an enabled drive stays enabled.
- **What it drops.** Each session's latest acknowledged controlword. A later route that needs one
  refuses as after an MCU restart: `position`, `relative`, `move` and `rearm` with
  `reason=control`, `home` with the session's `code=1 detail=3`. `released-quick`, `word67` and
  `mode3` record `prior=0`. A regular `S` stop is refused `code=1 detail=3` ("stop needs
  acknowledged controlword history") and only the best-effort stop remains. On 2026-12-05 (runs 101
  to 106) `x` dropped node 1's `000F` while the drive stood enabled in mode 1 and the next regular
  stop was refused this way; `x` now refuses `stop` in that state. The word it may still drop, such
  as `000B` after a quick stop, admits no regular stop either: in runs 068 to 077 the velocity
  fence after an own quick stop's `DEADLINE` was already unresolvable before `x` (the drive had
  released), and `x` did not change that (backlog S34). From route protocol 21 `acknowledge-standstill`
  (`Tk`, in the route table) retires that fence on two fresh reads of the released, still drive, with
  no write and no MCU reset (backlog S19; on node 1, trial 285 on 2026-12-08). With the fault field
  (`Tk<node>,<trial>,1,1`) it also retires the fault block a routed drive fault left, after a clear
  whose reads show no fault (table above).
- **What it keeps.** The session objects are stationary and the next route on that node reopens the
  same one on a new reservation, so every fact that refuses later work survives, unlike across an EN
  reset: the move fence, the clear and fault blocks, the velocity and home needs-stop facts, the
  motion write history (`enable` stays refused `history`) and its enable trials. `BenchRoute` keeps
  its trial identity, the per-boot motion, stop, settings and `home` counts and caps, and its record
  of an admitted `6060` write (`mode1` stays refused). `kept1`/`kept2` print the `SessionKept` bits:
  1 move fence, 2 clear block, 4 fault block, 8 velocity needs a stop, 16 home needs a stop, 32
  motion written, printed in hex (`kept2=20` is motion written alone: only `enable` stays refused
  `history`). Bit 64, `6060` written, is no longer reported since prompt 57. An unresolved route stays
  unresolved.

Grants across producers. The channel grants an experiment only above its last grant, in authorization
and in operation identity, whoever drew it. On 2026-11-09 a route after `K` was refused its first
granted upload (`why=grant`, homing's `2400` read in trials 903 to 906): the route session's own
operation numbering started below `K`'s. Each route now raises its sessions above the channel's last
granted operation at admission and draws its grant identity above the channel's last one, and the
image continues the `K` and `H` counters from the channel's last grant (above).
Raw inventories and PDO `R`/`W` use `reserveRawExperimentIds`. The typed
`E` path also accounts for earlier grants. The one-shot `m` plan now reserves
24 consecutive grants on node 1 above prior work and room for both operations.
It refuses if either range cannot fit. Only admission advances the local
counters. Typed identity reads through `DeviceEvidence` leave the raw grant
unchanged. See the [S15 regression and live limits](reports/residual_software_audit.md#bench-grants).

`trial-abort` sends `A`: a local withdrawal, with no stop sent. A request on its way settles first,
an active enable ends through `cancelEnable`, an active move through `cancelMove` and an active clear
through `cancelClear`, and a stop in progress refuses it. An active velocity refuses it too
(`reason=velocity`): withdrawing it would suppress its own stop at the due time and send nothing
instead. The runner sends one `A` on Ctrl-C.

A relative `move` needs the base `relative` measures first: until a record shows what the drive adds
a displacement to, `<relative base>` 1 or 2 is an unsupported claim, and the library only binds the
host's statement. A `move` refused by the library still counts as a motion admission, as every motion
route does.

**Prerequisite for an enable.** The session admits its enable words and a sequenced stop as
ordinary SDO work, which needs a current exact NMT state or service qualification. This fixture's
ingress carries receive bounds only. A checked SDO reply now qualifies service from its bounds when
the earliest bound is strictly after the request's handoff and after the node boundary; the full
rule and its residual risk are in [SDO service qualification](adapters/twai_receive_time.md#sdo-service-qualification).
Before any such reply nothing qualifies, so a route's fresh reads come first, and `enable` is
refused with `reason=eligibility` before anything is sent when no current qualification exists. A
heartbeat is no longer needed for this. `heartbeat1` stays a separate `1017` write experiment, not a
route prerequisite; if it is run, run it and `release` before the first route on that node, because
`RawEvidence` takes its own reservation and refuses once a session holds one. Without current
qualification, a stop can only take the policy's best-effort `000B` branch. The routes' own writes
take one-use download grants and do not need it.

### Attendance and trial records

For an attended sequence, the operator confirms attendance once with
the independent drive-power cutoff in hand and the shaft marks visible.
The caller can then pass `--attended` on each invocation for that sequence.
The runner records the flag in `request.json` and skips optional shaft and
wiring questions. It records no observation for either. On routes with an
LED check, this flag defaults the LED to `unobserved` unless the caller
requests `--fault-led prompt`. Without the flag, interactive confirmation
accepts `yes`, `y`, `attended` or `attended for all` regardless of case.
It applies to the current process only. No reply is remembered on disk
as permission for later runs. Older scripted answers still have to match
their own trial. The separate unattended waiver remains mutually exclusive.

The firmware records each admitted route in `TRIAL admitted`. Trial numbers
still increase across runs and boots. Motion, settings, home and standstill
acknowledgement use the same attended field as before. The firmware's
`RouteCaps` and the runner's `--motion-caps` are optional and off by default.
The campaign preset allows twelve motion admissions, three per route
and node, and four combined saves and restores per node. A planned stop
also counts against the stop route. The ledger records attempts regardless
of caps.

Every unqualified upload and every write of the route's own takes
an exact one-use grant, numbered from 100000 or above the channel's last grant. The node's response timeout bounds both queueing through TX handoff and the subsequent reply wait. An expedited exchange reserves twice that timeout. The project default is 100 ms per phase. A plan whose
polls could exceed the record (128 terminals) or the sixty-second cutoff is refused before anything
is sent. Any failed terminal, lost reply, refused grant or admission, changed epoch, nonzero EMCY,
lost evidence or abort ends the route and keeps its evidence. Nothing is retried, enabled, cleared,
zeroed, restored or switched to another mode. A lost reply leaves the state unknown: after one on
`6060` the session refuses any enable, and the route stays unresolved until an MCU restart.

**Lost evidence** (copied traffic or terminals overflowing the record, or the owner's trace or
receive path dropping frames) ends every route with failure 5 (`why=lost`), never 0. The lost span
may have held an EMCY or a status report, so an active enable or move is also withdrawn locally
through `cancelEnable` or `cancelMove`, as an abort withdraws it, and the header shows
`lossCancel=1`. Nothing is sent because of the loss: no stop, no rearm and no planned stop; the
drive may still be moving, and the attendant's independent cutoff is the control. A trigger that may
have left without an observed completion still fences later moves. An active velocity is the
exception: it is not withdrawn, because its own stop at the due time is its only software bound, and
it runs to its own terminal (`lossCancel=0`).

**Record capacity.** The firmware refuses a route as `capacity` when its polls could exceed 128
terminals, and as `duration` when its steps could need more than 55 s; it does so after the host has
counted the send, so the runner computes the same bounds (`plan_bounds`) and refuses such a plan
first, sending and counting nothing. The dry run prints the bounds it can determine offline. The live runner reads the node's timeout in PONG before sending a trial. A move deadline must exceed 13 exchanges, or 2600 ms at the default timeout. Older protocol-compatible images without timing metadata still apply their own admission checks. A stop's cycles are bounded at seven
fields, because a QUICK_STOP that observes standstill also reads `6064` and `606C`: a stop takes 3 plus
7 per cycle, one at once and one per interval to its deadline. So `stop` with a 2000 ms deadline needs
an interval of at least 200 ms (85 terminals; 100 ms would be 155). `position` and `relative` take 18
plus 7 per cycle, so at most 15 cycles without a stop, and with a planned stop of 2000 ms polled every
250 ms (66 more) at most 6, although the parser accepts 16. `rearm` takes 10 plus 7 per cycle (16
fit), `released-quick` 19 plus 7 per cycle (at most 15), `word67` 20 plus 7 per cycle of either word
(at most 15 in all), and a relative `move` nine more than the absolute one. An observer node adds 9 plus 7 per cycle,
one at once and one per interval over the move's deadline and its planned stop's span: an observed
move fits only short deadlines or long intervals, for example a 6000 ms deadline at 2000 ms (103
terminals); the move's own 10000 ms at 1000 ms does not. `settings-2202` takes 14, `io-di3` 28, `subdivision` and `loop` 12 each,
`counter-zero` 10 plus 7 per cycle and `clear-alarm` 18 plus 5 per cycle, each with one cycle at once
and one per interval to its deadline. `mode3` takes 28 plus 7 per cycle after the first, `home` 29.
`velocity` reserves `87 + 7 * ceil(deadline / interval) + 3` terminal records.
The 87 cover setup and the six final-enable observation cycles; running and stop
cycles share the fixed deadline, including an early failed run and its own stop.
The separately admitted S16 fallback can occur only when the own stop has not
transmitted, so its cycles fit the same joint bound. Runtime poll limits do not
change. A 12000 ms run polled every 5000 ms with a 23000 ms deadline reserves 125
of 128 slots; 12000/4000/22000 reserves 132 and rejects. The native early-failure
regression retains 123 actual terminals. See the prompt47 report for the proof
and the fixed runtime stop-settlement budget; capacity admission alone is not
permission to weaken that budget.
The library also refuses a velocity, after the firmware counted it, whose duration does not cover
27 setup services at the selected node's timeout, the 2000 ms window and two 10 ms enable intervals. The remaining deadline after the duration must exceed eight exchanges. At the default 100 ms timeout these bounds are 7420 ms and 1600 ms respectively. The live runner checks them before counting or sending the trial when PONG provides the binding timeout.

**Release after every route.** A route sent while a record is held is refused before its line, and the host still counts it.

**Planned stops and the cutoff.** A `move`, `position` or `relative` with a planned stop is refused with
failure 11 (`why=deadline`) before its first write unless the stop's whole span (its deadline, or
the best-effort cutoff when later) still fits the sixty-second route cutoff when the stop is asked
for at its latest: for `move`, after the move's deadline; for `position` and `relative`, after its writes' five-
second operation deadline and `<after>` cycles of up to five seconds each (an interval, or one read's
operation deadline). A plan that could never fit is refused at admission with `reason=duration`. A
stop refused for the cutoff can therefore not leave a trigger running.

**Predecessor at the write.** The check step judges the session's latest controlword (the
acknowledged `000F` for `position` and `relative`, the named acknowledged predecessor of a finished
record for `rearm`, no write or controlword yet for `mode1`) on one turn; the first write is offered
on a later one. The same predecessor is judged again each time that first write is offered, and a
changed one ends the route with failure 8 and the same reason before anything is written.
`released-quick` and `word67` require no predecessor, but the latest word they recorded at admission,
or none, must still be the latest when their first word is offered, and `word67`'s `0007` is offered
only while its own acknowledged `0006` is the latest. A plan built in code is judged by the parser's
own range check at admission (`reason=plan`).

**Sessions stay open** once a route has opened them, so that their written-motion record, latest
controlword and trial record survive between routes, as P3 and P4 need. While one is open,
`RawEvidence` and `PdoExperiment` on that node refuse. Release (`r`) frees the record only.

**Records.** After the terminal the firmware prints the record once; `d` reprints and `r` releases.
It has the same form as `RAW`: a `TRIAL` header (route, failure, `why`, counts, step, cycles,
motion counts, `unsettled`, gap, `lossCancel`), summaries, then `RESULT` for every owner terminal including the
session's own, `TRAFFIC`, `TAIL` and `END trial`. From protocol 5 each `RESULT` names its `node`, and
each TX and TX report its SDO channel as `txc`, so that an observed move's record holds both nodes:
`s2_evidence.py` then matches each node's terminals to that node's own frames, steps and epochs, and
the record's outcome follows the moving node. A settings transaction and a state read that includes
`1003` number steps by field slot (the readback from slot 10, unread entries skipped): for
`settings-2202`, `io-di3`, `subdivision`, `loop` and `clear-alarm` steps rise with gaps; every other route still needs 1..N. A
client abort a request's terminal names as its cleanup is that request's own second TX, with its own
TX report. Summaries:

| Line | Meaning |
| --- | --- |
| `TRIAL_PLAN` | The parsed request, only the fields the route uses: `pred` a rearm's predecessor, `c6` the cycles after `0006`, `rel` and `base` a move's relative base and witness position (`rel=0 base=0` absolute); records before 2026-11-04 lack them. A velocity route's `si` (protocol 21) is its stop interval field, 0 for the run's interval |
| `TRIAL_RES` | `stack0` and `stack1`, the task stack high-water mark at admission and at the terminal (a lower `stack1` was reached during the route), heap free before and after, least ever, largest free block, service gap, lost records, a refused admission, and the controller TX and RX error counters at admission and terminal (`tec0`, `rec0`, `tec1`, `rec1`; absent from records before 2026-11-03's counter change) |
| `TRIAL_FIRST`, `TRIAL_CHECK`, `TRIAL_LAST` | The first of two fresh check reads (`released-quick`, `word67`, a relative `move`, `acknowledge-standstill`), the values a prerequisite check judged (with two reads, the second), and the latest fresh read; `passed` is the check's verdict on both check reads; `blocks` names the StateBlock bits it holds (`history` ends with `01`, its closing `1001`/`603F`). In a paired arming (`Ta`, `Te`, protocol 16) they are the other node's reads and end in `node=` |
| `TRIAL_PAIR_CHECK` | A paired arming's first node (`node=`): its checked read, kept when the route moved on to the other node; `passed=1`, since a failed check would have ended the route there |
| `TRIAL_HISTORY` | `history` only, after a successful `1003` read: `count=<1003:00>` and `e1=..e<count>=` the entries read, raw hexadecimal; an entry not read is absent, not zero. `s2_evidence.py` requires it to equal the record's own `1003` terminals |
| `TRIAL_EMCY`, `TRIAL_STATUS` | The EMCY that ended it; a library refusal with its code, detail and message |
| `TRIAL_ENABLE`, `TRIAL_ENABLE_STEP` | The enable context and each word's acknowledgement and accepted report |
| `TRIAL_STOP`, `TRIAL_BEST_EFFORT` | The requested and final path, the sequenced context with its predecessor, and both best-effort contexts; `own=1` marks this route's |
| `TRIAL_REARM` | The word (`pword`, from 2026-11-04), operation and completion time of the predecessor the rearm followed, and the session's latest word afterwards (`latest=0` after a lost `000F`) |
| `TRIAL_CONTROL` | `released-quick` and `word67`: the session's latest word at admission (`prior=0` when it knows none, as after an MCU restart), and its latest word afterwards |
| `TRIAL_BASE` | `relative` and a relative `move`: the `607A` read before the writes (`read`, `target`), the firmware's own record of the last `607A` it had acknowledged on that node at admission (`known`, `prev`, `prevTrial`, `prevRelative`; absent after any `607A` that may have been written unacknowledged, or across a node boot-up), and a relative move's witness (`basis`, `witness`). None of them measures what the drive adds a displacement to |
| `TRIAL_EVIDENCE` | The move's evidence exactly as the line gave it: record, signals, rule, raw identity, and `rb` its relative base |
| `TRIAL_SETTINGS`, `TRIAL_LIMITS`, `TRIAL_IO`, `TRIAL_INPUTS` | A settings transaction's result (prepared, unchanged, state, outcome, changed and acknowledged fields, effects, uncertainty), the configuration epoch before and after its write and whether the owner and the session followed; the group raw, `which=0` the prior read and `which=1` the matched readback; `io-di3`'s `2101` and `60FD` after it |
| `TRIAL_OBSERVER`, `TRIAL_OBSERVER_CHECK`, `TRIAL_OBSERVER_LAST`, `TRIAL_NODES` | A move's observer: its check, cycles, whether any read showed motion, the `6064` range, largest `606C`, `2100` of all cycles combined, an EMCY; its check and last reads; both nodes' copied RX frames and those dispatch did not accept, the service gap, and the interface's dropped, unmatched and lost counters at admission and terminal (a dropped frame has no node) |
| `TRIAL_CLEAR`, `TRIAL_CLEAR_STEP`, `TRIAL_INCIDENT`, `TRIAL_BASELINE`, `TRIAL_EXTRA` | The session's clear context (kind, state, outcome, execution, completion, a 1 that may remain, withdrawn coordinates, `clearBlocked`), each write's terminal by slot, the alarm incident or the counter baseline, and the extra observation, raw |
| `TRIAL_MOVE`, `TRIAL_MOVE_SAMPLE` | The session's `MoveContext`: state, final phase and phases seen, outcome, interruption, setup, trigger, completion and rearm execution, uncertainty, cycles, fence; then its admission, latest, acceptance, absence and completed samples, raw |
| `TRIAL_VELOCITY_EVIDENCE` | `velocity`: the line's evidence exactly as received (record, layout, stop kind, raw identity) and what the route adds: `gate=2` (ATTENDED_EXPERIMENT), `start=0 stop=0`, the forward maximum (`max`, the line's rpm) and `reverse=0 modeChange=0` (no reverse qualification), then `probe` (protocol 9), the line's range probe, and `reverseProbe` (protocol 12), its reverse probe, with which `max` is the reverse magnitude too; its `TRIAL_PLAN` ends in `probe=` and `reverse=` |
| `TRIAL_VELOCITY`, `TRIAL_VELOCITY_TIME`, `TRIAL_VELOCITY_WINDOW`, `TRIAL_VELOCITY_SAMPLE` | Once requested: the session's `VelocityContext` (state, phase, outcome, first failure, interruption, setup, enable and stop execution, completion, stop outcome, uncertainty, `needs` its own needs-stop, `fenced` the session's, `running` observed, all and running cycles, operations, effective rpm, status); its timeline (`started`, `due` = started plus the duration, never restarted, `deadline`, `stopAt` when its stop was asked for, `serviced`, the parameter and word evidence masks); its final-enable report window (backlog S17: `window` and `spacing` in µs, `cycles` the most extra cycles, `pending` the cycles that still showed word 7's report, `ack` word 15's acknowledgement time or 0); its samples, raw: `which=0` admission, `1` latest, `2` and `3` the first and last cycle that still showed word 7's report, `4` the cycle that first reported the enable (`present=0` when none did). Records before S17 have no window line and only `which=0` and `1`. Its stop is the `TRIAL_STOP` and `TRIAL_BEST_EFFORT` lines, `path=0` because the run asked for it, not the route; after the route's fallback QUICK_STOP they show that stop instead, `kind=2` with the path `requestStop` returned (2 when the best-effort `000B` left, which `TRIAL_BEST_EFFORT which=0 own=1` records) |
| `TRIAL_DRIVER`, `TRIAL_SUBDIVISION` | `subdivision` (protocol 9), after `TRIAL_SETTINGS`: `which=0` the prior `DRIVER` read, `which=1` the readback uploads as delivered, `which=2` the `DRIVER` read after the transaction, each `present`, `2200` raw hex and `2201` decimal; then the requested value and the `2201` download's own terminal (`written`, `outcome` 255 while none settled, `ack`, `uncertain`, `abort`). Raw: what the drive did with the value is the reviewer's |
| `TRIAL_CONTROL_GROUP`, `TRIAL_LOOP` | `loop` (protocol 13), after `TRIAL_SETTINGS`: `which=0` the prior `CONTROL` read, `which=1` the readback uploads as delivered, `which=2` the `CONTROL` read after the transaction, each `present` (both words held), `2500` and `2501` decimal; then the requested code and the `2500` download's own terminal (`written`, `outcome` 255 while none settled, `ack`, `uncertain`, `abort`). Raw: a read-back selector is register acceptance, not a measured loop change |
| `TRIAL_HOME` | `home`: the method, `gate=0` always, which reads were published (identity, the input mapping in `TRIAL_IO which=0`, the full read, `DRIVER`), `2101`, `2200`, `2201` raw, and `admitted`, always 0 |
| `TRIAL_STANDSTILL` | `acknowledge-standstill` (protocol 21): the session's fences as bits (1 `moveFenced`, 2 `velocityNeedsStop`, 4 `homeNeedsStop`, 8 `faultBlocked`) when the route's check passed (`before`) and after the acknowledgments (`after`), both `ff` when the check did not pass, `acknowledged`, the session's result, and `fault`, the line's fault field (2026-12-10; older images print no `fault=`) |

`failure` values: 0 none, 1 grant, 2 admission, 3 service, 4 correlation, 5 evidence loss,
6 invalidated, 7 deadline, 8 prerequisite, 9 observation, 10 action, 11 refused, 12 aborted.
`s2_evidence.py` reads every line, checks the request, plan, summary count and, for the four read
routes, the fixed inventory (for `history`, as many entries as its own `1003:00` reply names), and
gives the verdicts above. A record that reports `lost=1` cannot be
accused by matching its terminals to the copied traffic it says is incomplete: those findings stay
as warnings and the verdict is `failed-evidence`. In the transition log the enable, stop and move
summaries publish under their own names (`enableOutcome`, `stopPath`, `stopOutcome`, `moveOutcome`,
`moveCompletion`, `moveUncertain`, `moveFenced`), so a move and its planned stop in one record are
never one signal. `scripts/s2_bench_test.py --transcript` replays a record of every route that the
real `BenchRoute` printed against a synthetic drive, and one move whose copied traffic overflowed.

```text
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command readiness-actions --node 1 --trial 101 --fault-led prompt --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command readiness-history --node 1 --trial 102 --fault-led prompt --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command mode1 --node 1 --trial 104 --cycles 5 --interval-ms 500 --campaign CAMPAIGN.jsonl --new-campaign --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command enable --node 1 --trial 105 --status 0x8037 --position-target 5000 --velocity-target 120 --deadline-ms 10000 --interval-ms 800 --no-motion-write-recorded --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command stop --node 1 --trial 106 --kind quick --deadline-ms 2000 --best-effort-ms 0 --interval-ms 200 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command position --node 1 --trial 107 --start-position 0 --target 16 --rpm 1 --ramp-up-ms 1000 --ramp-down-ms 1000 --cycles 4 --interval-ms 250 --stop-kind halt --stop-after 2 --stop-deadline-ms 2000 --stop-best-effort-ms 0 --stop-interval-ms 250 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command rearm --node 1 --trial 108 --predecessor position-halt --cycles 4 --interval-ms 250 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command move --node 1 --trial 109 --start-position 16 --target 32 --rpm 1 --ramp-up-ms 1000 --ramp-down-ms 1000 --deadline-ms 10000 --interval-ms 1000 --record RECORD --accept-source SOURCE --accept-mask MASK --accept-value VALUE --complete-source SOURCE --complete-mask MASK --complete-value VALUE --rule RULE --device-type RAW --hardware-version RAW --software-version RAW --vendor-id RAW --product-code RAW --revision RAW --model-code RAW --firmware-code RAW --stop-kind none --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command released-quick --node 1 --trial 110 --cycles 4 --interval-ms 250 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command word67 --node 1 --trial 111 --word6-cycles 2 --word7-cycles 6 --interval-ms 250 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command relative --node 1 --trial 112 --start-position 0 --target 16 --rpm 1 --ramp-up-ms 1000 --ramp-down-ms 1000 --cycles 4 --interval-ms 250 --stop-kind none --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command move ... --move-base actual --target 16 --stop-kind none --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command move ... --deadline-ms 6000 --interval-ms 2000 --observer 2 --stop-kind none --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command settings-2202 --node 1 --trial 114 --soft-limit-code limits-off --fault-led prompt --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command io-di3 --node 1 --trial 115 --di3-change function-user0 --fault-led prompt --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command counter-zero --node 1 --trial 116 --deadline-ms 3000 --interval-ms 500 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command clear-alarm --node 1 --trial 117 --deadline-ms 3000 --interval-ms 500 --method 2301 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command home --node 1 --trial 118 --method 24 --search-rpm 60 --creep-rpm 6 --ramp-ms 200 --offset 0 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command mode3 --node 1 --trial 119 --cycles 2 --interval-ms 500 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command velocity --node 1 --trial 120 --rpm 6 --ramp-up-ms 200 --ramp-down-ms 200 --duration-ms 12000 --interval-ms 5000 --stop-interval-ms 2700 --deadline-ms 20000 --kind halt --record TRIAL --layout LAYOUT --device-type RAW --hardware-version RAW --software-version RAW --vendor-id RAW --product-code RAW --revision RAW --model-code RAW --firmware-code RAW --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command velocity-target --node 2 --trial 121 --value 3001 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command velocity --node 1 --trial 122 --rpm 3000 --ramp-up-ms 500 --ramp-down-ms 500 --duration-ms 12000 --interval-ms 5000 --stop-interval-ms 2700 --deadline-ms 20000 --kind quick --record TRIAL --layout LAYOUT --device-type RAW --hardware-version RAW --software-version RAW --vendor-id RAW --product-code RAW --revision RAW --model-code RAW --firmware-code RAW --range-probe --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command subdivision --node 1 --trial 123 --value 10000 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command loop --node 1 --trial 127 --value 1 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command clear-alarm --node 1 --trial 124 --deadline-ms 3000 --interval-ms 500 --method controlword --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command controlword --node 1 --trial 125 --word 0x0006 --cycles 5 --interval-ms 500 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command velocity --node 1 --trial 126 --rpm 6 --ramp-up-ms 200 --ramp-down-ms 200 --duration-ms 12000 --interval-ms 5000 --stop-interval-ms 2700 --deadline-ms 20000 --kind quick --record TRIAL --layout LAYOUT --device-type RAW --hardware-version RAW --software-version RAW --vendor-id RAW --product-code RAW --revision RAW --model-code RAW --firmware-code RAW --reverse --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command acknowledge-standstill --node 1 --trial 128 --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command acknowledge-standstill --node 1 --trial 129 --acknowledge-fault --output NEW_DIRECTORY
```

The three velocity lines read the running drive every 5000 ms and give the own stop at or after due its
own 2700 ms stop interval (`--stop-interval-ms`, protocol 21) and a 20000 ms deadline. The stop interval,
not the run interval, paces the stop's checks after due. The 8000 ms after due hold up to three stop
checks, and at the route budgets (175 ms timeout, 350 ms per service) the library's quick-stop rule
holds: 2700 + 15 x 350 = 7950 ms < 8000 ms, so the second check fits even at full service budgets. The
plan needs 127 of the record's 128 terminals. The earlier plan, 5000 ms interval and 15500 ms deadline,
gave the stop one check, so a released quick stop could not settle and the route ended at its deadline
([velocity](velocity.md)); trial 30 on 2026-12-05 repeated this. The firmware and the runner now refuse
that quick plan as a plan, and the runner with the node's live timeout, like the library, refuses the
S18 plan `--interval-ms 4000 --deadline-ms 17000` (4000 + 5250 ms do not fit in 5000 ms). At the S2 bench's
100 ms response timeout (15 exchanges are 3000 ms) that plan fits only with a stop interval of 1667 to
1999 ms: a shorter one exceeds the 128 terminals (500 ms needs 176), a longer one the 5000 ms after due.
Trial 224 on 2026-12-07 (image H, node 1, +30 rpm) ran it at 1700 ms; two checks 1.74 s apart confirmed
the stop. A HALT
completes on one not-running check, so a HALT line without the stop interval is still admitted.
`acknowledge-standstill` retires a fence such a run left on a released, still drive (table above).

The prompt 35 and 36 procedure, with every value and the order the routes need, is
[velocity_homing_procedure](reports/bench_closure_18_33/velocity_homing_procedure.md).

`--predecessor` is `position-trigger`, `position-halt` or `relative-trigger` and is always required.
`--soft-limit-code` is `limits-off` (0) or `after-homing` (1); `--di3-change` is `function-user0`,
`function-undefined`, `polarity-set` or `polarity-clear` (cases 1..4). The settings routes ask the
attended confirmation and, with `--fault-led prompt`, the fault LED before and after, and no shaft
question. `--observer` names the other node.
`--move-base` is `absolute` (the default, as before), `actual`, whose witness is `--start-position`,
or `commanded` with `--base-position`, the reviewed commanded position; for either relative base
`--target` is the displacement.
`velocity` takes `--kind halt|quick` for its own stop, `--layout en86|zh86|op86`, `--record` (the
trial's own experiment record) and the move's identity arguments; `--rpm` is at most 60 (6000 with
`--range-probe`, whose ramps must then be at least 200 ms each) and
`--duration-ms` at most 20000 and below `--deadline-ms`. It refuses `--start-qualified` and
`--stop-qualified` with any value, because no record of this fixture measured either fact, and
`--unattended-waiver` without `--waiver-covers-motion`. `request.json` holds `velocity_scope` and the send entry `scope`, both
`ATTENDED_EXPERIMENT`, and both `range_probe`; with the probe `velocity_scope` names `maximum_rpm` 6000 and `minimum_ramp_ms` 200.
`--reverse` (protocol 12) makes the rate `-<rpm>`, with `--rpm` still the magnitude under the same caps (a signed
`--rpm` is refused, and so is `--reverse` on another route); `velocity_scope` adds `reverse_probe`,
`reverse_qualified` (always false), the signed `rate_rpm` and with `--reverse` `reverse_sign_margin_rpm` 2, the send entry
`reverse_probe`, which the ledger check compares with the line's reverse field. The dry run prints the `60FF` bytes.
`--stop-interval-ms` (protocol 21, backlog S19) on `velocity`, `velocity-change` and `velocity-nmt` fills the stop
interval field, 10..10000; without it the field is 0. Before sending, the runner refuses a quick plan whose time
after the duration does not exceed that interval or, with the node's live timeout, that interval plus 15
exchanges, and a plan whose stop cycles at that interval exceed the record. The dry run prints the cadence and
`request.json` keeps `velocity_scope.stop_interval_ms`. `acknowledge-standstill` takes `--node`, `--trial`
and `--acknowledge-fault` (the line's fourth field) only; it asks the attended confirmation, or takes `--unattended-waiver`, and needs no campaign. `home` takes `--method 17|18|24|29`, `--search-rpm`, `--creep-rpm`,
`--ramp-ms` and `--offset`; it asks no shaft question, since it writes nothing. Both keep their request
in `RouteWork` and are refused with `reason=memory` when that block cannot be allocated.
`velocity-target` takes `--value`, the signed `60FF` value, -3000..3001; a value outside it, or `--value`
on another route, is refused before anything is created. It asks only the attended confirmation and is
counted as a settings route (`"settings": 1`, three per node across boots, no motion weight).
`subdivision` takes `--value`, the `2201` value, 400..51200; it is attended and counted the same way, with its
own count, and takes `--unattended-waiver` as `settings-2202` does.
`loop` takes `--value`, the `2500` code, 0 (noneffective), 1 (open loop) or 2 (closed loop); it is attended and counted the same way, with its own count, and takes `--unattended-waiver` likewise.
`controlword` takes `--word`, one of `0x0000`, `0x0006`, `0x000B` or `0x0080` (any other word, `0x0007` and `0x000F` among them, is refused before anything is created), `--cycles` 1..10 and `--interval-ms` 100..2000. It is motion class: the attended confirmation and the shaft question after it, one motion admission, and `request.json` and the send entry name the word as `controlword`.

The values are placeholders for review, not recommendations: P2 and P3 take theirs from P1's fresh
reads, and the position values need packet 19's reviewed bounds. The move's evidence has no
placeholder at all: every signal, rule and identity value comes from packet 19's reviewed
measurement record, and without one the move stays unrun. Every route value is required; the
runner refuses a missing one. Each command checks the recorded USB identity, pings, and refuses
unless the image matches the runner protocol, the selected node is free,
the controller is running and no soak is active. The [attendance options](#attendance-and-trial-records)
apply to the route descriptions above. Interactive shaft, LED and wiring
observations go to `request.json`. The current enable uses the fresh drive
report. A power-up enable sends shaft field 0 unless an observation was
explicitly relayed. A released enable uses the drive's release report.

For historical trials 704 and 712 on 5 November and 108 on 3 November,
the recorded HOLDING answers cannot establish a fresh observation after
power-up. See their NOTE.txt files.

**With nobody at the bench**, `--unattended-waiver TEXT` takes the owner's
own written statement accepting the run. The runner records that statement
and marks physical observations unobserved. Enables and velocity runs
require explicit motion coverage through `--waiver-covers-motion`. Keep
such trials within the existing finite stop bounds.

`--dry-run` prints the plan without enumerating, prompting or creating anything. Exit status: 0
complete, 3 a consistent record of a failure, 2 nothing admitted, 1 damaged or unfinished, and 4,
whatever else holds, after a velocity record whose node may still turn (backlog S16): `TRIAL_VELOCITY`
shows `needs=1` or `fenced=1` and no stop of the record left (`TRIAL_STOP` `own=0` or `exec=0`, and
no `TRIAL_BEST_EFFORT` with `own=1` and a nonzero `exec`). The runner then prints
`ALERT: node N MAY BE RUNNING: no stop left; use the cutoff` to stderr as soon as the record ends,
before the shaft question, and again at the end, and keeps the line in `request.json` as
`velocity_alert`: the attendant opens the drive-power cutoff. In a velocity record `s2_evidence.py`
accepts stop terminals after a failed one (a `6040` download of `010F` or `000B` and the stop cycle's
`2100..2102`, `6041`, `6061`, `6064`, `606C` reads); any other terminal after a failure stays
`result_after_failure`.

**Campaign ledger.** The firmware's caps restart with the MCU, so every motion command needs
`--campaign PATH`, a JSON-lines file the operator names for the whole campaign. Before a motion line
is written its `send` entry (route, node, trial, motion weight, planned stop, line, image) is
appended and flushed; a `result` entry follows the capture. Every send counts, admitted or refused by
the firmware. The runner refuses reused or decreasing trial identities before
opening the port. The optional campaign caps apply across boots only
when requested with `--motion-caps`. A missing ledger is refused unless `--new-campaign`
starts it, and `--new-campaign` on an existing one is refused, so a mistyped path cannot reset the
counts. A partial last line or a malformed entry is refused and never repaired. If the send entry
cannot be written nothing is sent (`reason=campaign_unwritten`). Read routes may name the ledger too;
their entries count toward trial identities only. A settings route's send entry carries `"settings": 1`
and motion 0, counts three per route and node and never toward the twelve; an entry whose mark does
not match its route is refused.

One invocation at a time holds a ledger: `PATH.lock` is created exclusively before the ledger is
read and removed after the result entry is written. A second invocation refuses with `campaign
busy`, naming the lock file. A lock left by a crash is refused the same way and never removed by the
runner: when no runner is active, check the ledger, then remove the lock yourself. After a ledger
write error, or a ledger that changed under the lock, the runner keeps the lock and says so. Right
before the send entry is written the ledger is read and checked again (`reason=campaign_refused` if
that refuses; nothing is sent). Each entry carries `seq`, its line number from 1, and `prev`, the
SHA-256 of the previous line's bytes without its line feed (64 zeros for the first). A gap, a broken
chain, a send entry whose `motion` does not match its route and `stop`, whose line does not carry
its own route, node, trial, stop kind and matching integrity field, a trial that is not an integer,
or a result entry without its send entry is refused. **The chain cannot detect a ledger cut at a line
end or an older copy restored in place: both are valid chains.** Commit the ledger together with each
session's evidence, so that git history is the anchor that shows a shortened or replaced ledger.

**Memory.** Static DRAM is unchanged by `rearm`, `move`, the integrity field and the shared plan
check: on the 2026-11-03 review-fix tree `dram0_0_seg` has 2520 bytes left (169512 used, 98.5%;
2576 were left at `01190cf`), and the map places no `BenchRoute` section in DRAM. The parser's field
tables and route grammars are in flash, and the CRC-32 is computed bit by bit with no table. On the 2026-11-03 tree `BenchRoute`
takes 41888 bytes of internal heap on the first route request (it holds the move's identity read,
one coordinate configuration per node and the move request, off the task stack), and each node's `AxisSession` 23576
bytes on its first route, with the session as in that tree. Like the soak's they are never freed, and a
failed allocation refuses with `reason=memory`. With no soak run on that boot, both sessions fit:
node 2's took the internal heap from 73,640 to 50,060 bytes free and the largest block from
49,152 to 25,600, once. Whether both sessions fit beside a soak is unmeasured; `TRIAL_RES largest`
reports it.

The routes of 2026-11-04 (`released-quick`, `word67`, `relative`, the rearm's predecessor, the
relative move) add no static DRAM: their step tables, field lists and words are in flash, and the map
still places no `BenchRoute` `.data` or `.bss`. On that tree `dram0_0_seg` has 2264 bytes left
(169768 used), the same as an image built without them earlier that day, so the 256 bytes less than
above predate these routes. `sizeof(BenchRoute)` is 42256 bytes on the S2 (368 more, for the relative move's
witness per node and the new record fields) and `sizeof(AxisSession)` 28784, measured with the target
compiler and the build's own flags. Both sessions and the route then need about 99.8 KB of internal heap
once; whether they fit beside a soak is still unmeasured. The deepest measured stack chain is a move
request from `BenchRoute::service`, 4784 bytes as a lower bound, inside the 6144-byte chain limit of
`scripts/check_stack.py`.

The settings routes, the observed move, the two clears and the hold-back add no static DRAM either
(2264 bytes left, no `BenchRoute` `.data` or `.bss`). `BenchRoute` is then 42616 bytes, and the
settings contexts and the observer's read context take a block of their own, `RouteWork`, 7712 bytes,
allocated once on the first settings route or observed move and never freed (`reason=memory` if it
cannot be). Since 2026-12-05 it is given back once no record holds it and no route session is busy
(heap plan and `M`, above). The deepest stack chain measured on that tree is 5072 bytes as a lower bound,
again a move request from `BenchRoute::service`.

Protocol 6 (`mode3`, `velocity`, `home`) adds no heap block. It adds 64 bytes to `BenchRoute` (42624
bytes on the S2 at `8293b3e`, 42688 with it: the plan's and record's new fields) and 528 to `RouteWork`
(7904 to 8432: the velocity and home requests, which are borrowed only for their calls and are kept
out of `BenchRoute`, the largest block the heap gives). Backlog S17's final-enable report window adds
144 bytes to each `AxisSession` (35736: the window options and three kept samples in its
`VelocityContext`) and 16 to `RouteWork` (8448: the options it holds); `BenchRoute` stays 42688.
Protocol 8's `velocity-target` adds 32 bytes to `BenchRoute` (42720: the plan's value, the record's probe
fields and one more cap row) and nothing to `AxisSession` (35744) or `RouteWork` (8448), which it does not
use. A protocol 9 working tree (2026-11-13, uncommitted, compiled by the firmware gate and not flashed) reads
`BenchRoute` 42912, `AxisSession` 35752 and `RouteWork` 8448 bytes; the delta since 42720 spans every change
since protocol 8 and was not attributed. These sizes are read from the S2 ELF's debug information. The boot reservation in `main.cpp` reserves `sizeof`
of each block, so it grows with them. On round 6's boot, after the reservation, region r2 kept 26256
bytes free and r1 3532 (`HEAP ... reserved=1f`), so the 304 bytes are expected to fit. The next boot's
`HEAP` line must show `reserved=1f` again. `velocity` and `home` need `RouteWork` and
allocate it on first use, as the settings routes do. Measured with the pinned compiler and the firmware
gate's own compile flags for `BenchRoute.cpp`. `AxisSession` is 35592 bytes on the S2 since prompt 36,
so `BenchRoute`, both sessions and `RouteWork` need about 122 KB of internal heap, in blocks of 43, 36,
36 and 8 KB. On 2026-11-09 the `8293b3e` image refused the second node's session (`reason=memory`):
after `BenchRoute` and one session the largest free block was 34816 bytes. That allocation order is
being changed in `main.cpp`; until an image allocates every block, the prompt 35 and 36 procedure cannot
run on node 2. `TRIAL_RES heap1` and `largest` report what is left; a `reason=memory` refusal is a stop
condition. The deepest known chain with these routes is 5248 bytes at `-Os` (a move request from
`BenchRoute::service`) and 5008 at `-Og` (`BenchRoute::startHome` into `prepareHome`), lower bounds
inside the 6144-byte limit.

**Not established.** Nothing here qualifies an enable, stop, move, scale or firmware. On one
image, the least stack ever free during the routes was 8,492 of 12,288 bytes, during a moving
HALT, and the largest service gap 5 ms ([attended report](reports/2026-11-03_attended_bench.md#resources-during-the-actions)).
The [2026-11-04 session](reports/2026-11-04_bench.md) holds the later stop and move records, and the
first hardware runs of the routes added that day, each once or twice on one or two specimens and one
firmware, judged from drive reports with no shaft observed. Their host tests use a synthetic drive
whose every response is the test's own. `clear-alarm` ran with method `2301` once with writes, on node 1 in
mode 3 on 2026-11-13 (trial 5323, [fault actions](fault_reference_actions.md#completion-measured-2026-11-13)); the
controlword method has not run; `settings-2202`
has written and read back `2202` codes 1 and 0 on both nodes (trials 604 to 607).

## Conditional state-changing evidence

Some questions cannot be settled by readback: velocity start, target rearm,
zero ramps, stop behavior, clear/save effects and DO truth tables need applicable
manufacturer evidence or a scoped physical experiment. The exact gates and
[experiment prerequisites](device_conflicts.md#conditional-experiment-prerequisites)
remain owned by prompt 29 and can be resumed before completed motion APIs or the
later CLI exist.

The user authorized the bounded PDO test and confirmed independent power cutoff.
State-changing sequences have since run through the bench routes: enables, moves,
stops, the counter zero, the `2202` and DI writes (2026-11-03 to 2026-11-05), and the
2026-11-06 [PDO sessions](reports/2026-11-06_pdo_stream.md)' `1017` and `1800:05`
writes and addressed NMT transitions. Each was a reviewed finite sequence; none
qualifies the firmware, and the selected-firmware edit/state prerequisites of other
sequences are still unproved. Before another runs,
specify and independently review a single exact finite sequence through the
checked public codec/service path and the same owner, implement its isolated
harness support, and fake-test its bytes and failure/uncertainty branches.
Independent observation/control must bound the experiment without relying on
the disputed stop/completion semantics. No hidden enable, NMT start/reset,
fault clear, parameter save, I/O reassignment or PDO reconfiguration is allowed.
Never try both disputed output addresses or motion recipes to discover which
one works. Incomplete prerequisites keep only the dependent feature blocked.

## When hardware is needed

Prompts 1-28 can produce their independently supported software/design results
without a physical fixture. Unknown firmware semantics can keep specific
features in 18/20-22 pending while the owner/adapter path reaches 29. Prompt 29
builds and host-tests the evidence harness; its acquisition steps need the
actual fixture and authorization. Obtain matched-firmware evidence there for
the dependent production operations before qualifying their behavior. A
confirmed, applicable manufacturer clarification may resolve a documentary
question without an experiment.

Prompts 47-48 require physical hardware for finite and sustained qualification.
Host tests, firmware compilation and readback are different evidence. Missing
hardware does not prevent independent software work, and no fake result closes
a physical qualification requirement. Follow [COMMON](prompts/COMMON.md) and
retain the precise feature gates in [the backlog](backlog.md).

## Application I/O and external watchdog trials

**Pending owner wiring and attendance.** There is no measured stop latency, brake timing, external watchdog trip or
host-loss reaction for this circuit. The [wiring sketch](host_loss.md#wiring-sketch-practice) and
[I/O settings](io_settings.md) give the electrical and drive assumptions. Record the board revision and image SHA,
chip marking and supply, pins and polarities, RESET-to-EN, WDO-to-MR and WDO readback wiring, motor/load, selected
drive identity and firmware, node/bitrate and all relevant DI assignments as read. Identify the de-energized stop
path, external RUN pull-down and independent manual cutoff. Use a secured horizontal load for initial trials.
Establish each response with supplies isolated or the axis stationary before a slow one-node run. Keep limits,
stop assignments, hardware protection and the manual cutoff in service throughout.

Capture RUN, WDI, WDO, RESET/EN, drive-side DI, and the changed input or output together with timestamped CAN traffic
and feedback. Record scope/host clock alignment and its error. At each trip distinguish the electrical line dropping,
the drive's reported state and the independently observed shaft stop. A GPIO write, ACK or deasserted enable is
insufficient evidence of standstill. Check for any unsolicited release, enable, fault clear or motion after the
trigger is removed. Read `watchdog status`, `stopline status` and the drive after reconnection; retain raw traffic and
the reset reason. Releasing the line is a separate operator action on a stationary axis. For each velocity trial,
start from freshly checked state and make a new explicit enable and motion request.

| Trial | Operator action and evidence to retain |
| --- | --- |
| Boot and wire break | Confirm relay off, RUN at STOP and any fitted brake engaged from power-up through boot, then qualify WDI and explicitly release the line. During a slow run open the drive stop-line wire and measure DI and standstill. Verify a latched STOP before reconnecting. A WDO readback upstream of the break cannot prove that the wire opened. Where downstream continuity cannot latch the break, keep the line open, command STOP and record the reconnection guarantee as unavailable. |
| MCU reset and power loss | Reset the MCU with the supervisor powered, then in a separate run remove MCU board power while the drive remains powered. Measure RUN reaching its pull-down with MCU outputs undriven. Restore power. Record WDO, RUN and DI through WDI restart and until explicit release. Check for boot glitches or held pads. |
| Stopped toggling | In an attended image built with `MOTORCONTROLCAN_WATCHDOG_TRIALS=1`, issue `watchdog test`. Record the last WDI edge, RUN drop and actual WDO timeout. After `watchdog resume`, check WDI edges resume and the line stays at STOP until `stopline release`. |
| Frozen RUN | With RUN first explicitly released, issue `watchdog freeze`. The CAN task spins with the pin held. Capture the external WDO trip, RUN, EN, effective DI and the MCU task watchdog reset if it occurs. If the MCU resets before external expiry, only the MCU reset path was exercised. After recovery verify STOP through resumed toggling. |
| High-impedance WDI and supervisor reset | Use `watchdog high-z`; record RUN dropping before WDI floats. WDO may rise immediately. Resume WDI and verify no release. With WDO tied to MR, capture WDO, MR, RESET, EN and RUN through the timeout. First check with the motor supply isolated. WDO-to-MR without RESET-to-EN cannot hold STOP against frozen RUN; the example refuses release. For supervisor supply-dip/recovery, record whether EN actually reset the MCU and whether a WDO-low sample could have been missed. |
| NC stop, limit, home, permit | Exercise the NC stop switch and open its wire; confirm both the line and group stop. On each mapped axis, operate its limit and home switch with the ordinary CAN channel both idle and occupied. Record the electrical edge, first changed GPIO sample, accepted debounced stop request, first confirmed stop-frame TX, and observed standstill. Include debounce interval, bus traffic, owner service gaps, channel delay, failed or missing TX, and the configured edge-to-standstill budget. Missing TX or feedback leaves delivery or standstill unknown. With the permit open verify an enable is refused, then close it and verify no drive command follows. |
| Relay, brake and indicators | Confirm the supply relay changes only after an explicit request. With the load mechanically supported, test refusal of brake release before fresh operation-enabled feedback, coil voltage and actual brake travel on release, the delay before allowing motion, and brake engagement and settling before drive torque or supply is removed. Check ready, moving, fault and CAN health LEDs against their observations. A coil command alone cannot qualify brake travel. |
| Drive terminals | Preserve initial functions and polarities. With the drive stationary, explicitly assign stop, limit or home to the intended spare DI under the reviewed volatile procedure, verify full readback, then exercise that terminal. Record `2101`, `2102`, electrical level, function, polarity and reaction. Keep existing protective assignments intact. Exercise the console refusal for DO writes and `60FE`; expect zero downloads. Record the final DI configuration and any operator-approved restoration. |
| Host CAN loss at 6 rpm (D10) | With independent observation and the wired stop available to the operator as backup, explicitly establish a steady 6 rpm run on one node. Unplug only the MCU's CAN connector. Record whether the drive keeps turning while its stop DI still permits RUN. Measure velocity independently during the disconnect, drop the wired stop to end the trial, confirm physical standstill and read drive state, velocity, faults and DI after reconnecting. If the stop line dropped automatically first, report that event and leave the CAN-loss-only reaction unresolved. Never bypass it to obtain a result. |

If the expected line or drive reaction fails, operate the independent cutoff, retain waveforms, timing and uncertain
commands, and account for the drive and load before another trial. Leave the failed path open until the cause is
identified. Each evidence record names the exact wiring and load it qualified. [M15 and D10](backlog.md)

## P51 SYNC bench refresh, 2026-11-16

The [P51 report](reports/prompt_51.md) records a new S2 image flashed through
ESP-Prog2 COM15 (USB serial `94A990398B40`), with its exact input and ELF hashes.
Both CL86-C nodes at 1 Mbit/s answered fresh identity, complete communication
configuration, status, monitor and feedback reads. Raw identity remains
`1009=0C`, `100A=20`, `2000=0400`, `2001=0200`; these bytes are not a decoded
manufacturer firmware version. No new electrical or shaft observation was made.

Node 1 accepted a temporary TPDO1 transmission type 1, emitted twenty frames for
twenty host SYNCs at each of 100 ms and 10 ms, then accepted an explicit return to
255. Final reads show all eight PDO types 255 on both nodes; maps remain unchanged.
The host producer is disarmed and has no retained request. Explicit setup left
both nodes Operational with `1017=1000 ms`; no save was issued and persistence
is unmeasured. Final `6041=C050`, mode 3, `2100=0015`, `2101=2102=0`,
`606C=0` and `6064=16846/16845` match the pre-trial observations.

Final controller counters report zero errors, dropped RX and TX rejection. The
maximum observed owner service gap was 4259 us; runtime stack high-water evidence
leaves 5604 of 12288 bytes free. The 5952-byte static known-chain result is only
a lower bound and does not cover the full SDK/application call graph. UART trace
backlog and bounded RX timing are retained in the report. These short experiments
do not qualify sustained timing, simultaneous sample provenance or a common
motion start. No enable, motion, RPDO, fault clear, save or reset was sent.

## Prompt52 motion-change experiments (protocol14)

The existing single-owner harness adds three explicit CRC-protected routes:
`mode-probe` (`m`), `position-change` (`p`) and `velocity-change` (`v`).
Use `python scripts/s2_bench.py --help` for named fields and `--dry-run` to
review an exact plan without opening the port. Every motion plan needs its
campaign ledger, trial identity, fixture-scoped evidence and explicit bounds.
A failed write is never replayed. The `release` command releases a retained
record; it does not release motor torque or reopen a quarantined channel.

- `mode-probe`: one disabled-state6060 write to2/4/7/8/9/10, followed by
  bounded6061/status/monitor/feedback reads. Restore1/3 with another explicit
  request. Acceptance/display says nothing about mode behavior.
- `position-change`: cases1/2/3 write6081/6083/6084 without a trigger;
  case4 clears bit4; case5 changes speed with003F; cases6/7 set an ahead
  target with003F/001F; case8 writes607A without a trigger. One change only,
  positive reported motion required, at most60rpm. Required finite stop and
  best-effort budgets retain their original deadlines. A bare parameter write
  does not create a qualified controlword predecessor or stop result.
  Cases 9 and 10 (gate Q22 case 2, added 2026-12-15) follow case 5 with `6083`
  or `6084` in place of `6081`: `000F`, the ramp time (1..2000 ms), the move's
  own `607A` again and `003F`. They ask whether a new set-point applies a
  changed ramp to the running move. No case writes the original `6081`, `6083`
  or `6084` back; the drive's value changes again only when a later route writes
  it (`position`, `relative`, `move` and velocity runs write their own ramps).
- `velocity-change`: the finite velocity request plus one positive replacement
  rate (at most60rpm) and preparation-relative change time. The harness waits
  for a fresh completed RUNNING cycle before its single admission attempt.
  It never extends stopDue/deadline or retries a refused change.

Every cycle retains raw6041 (including bits10/12),6064 and606C with the
service/traffic time evidence. These sequential uploads are not simultaneous
samples, and controller feedback is not independent shaft metrology. The
128-terminal/448-traffic record is bounded: an overflow invalidates evidence.
The prompt52 record retains a real overflow and its unsolicitedTPDO1 traffic.
The subsequent explicit type1 setting with SYNC disarmed is a recorded fixture
change using the reviewed TPDO path, not a hidden trace filter or default.
See [report52](reports/prompt_52.md) for exact images, plans, failures and gates.

## Prompt 55 self-repair bench

**Status: run.** Items (a) and (c) ran on 2026-11-18 (images `12130ece` and `50050825`), and items
(b), (d), (e) and (f) ran on 2026-11-19 on `50050825` with the user at the bench (results below). A
shared-console `drv bus` reading was not run; the bench image's `L` lines read the same counters.
The primitives are host-tested (`owner_self_repair`, `sdo_reconciliation`, `retry_class`,
`can_bus_health`, `twai_adapter`, `twai_driver`, `link_watch`, `soak`, `bench_route`,
`probe_console` and the runner tests). These are single short runs on two specimens, not
qualification. Q18 stays unqualified, and no trial here shows that an ordered server or remote
retirement was established.

**Results on `12130ece`, 2026-11-18.** Both drives read released in mode 1 before the trials.
These are single short runs on these two specimens, not qualification:

- (a) [`20261118T200253Z-p55a-shorttimeout`](bench/20261118T200253Z-p55a-shorttimeout/summary.txt),
  89 s on node 1 at a 20 ms interval, `--response-us 1000 --marker-ms 250`: 2067 operations, each
  ending in a response timeout. The node's `SOAK_LINK` counts 2067 owner markers and 2067
  reopenings, with `failed=0`, `reuseStopped=0` and `waits=0`. It also counts `aborts=0`: every
  late reply was taken in the timeout's own owner turn, so no cleanup abort went out. TEC and REC
  stayed 0, with no MCU restart.
- (c) [`20261118T200459Z-p55c-absentnode`](bench/20261118T200459Z-p55c-absentnode/summary.txt),
  89 s at a 20 ms interval, `--nodes 7` without a marker budget: nodes 1 and 2 completed 1171
  and 1170 operations, all successful, with matching latency. Node 3 got one probe and the owner's
  one marker, both unanswered (`noResponse=2`). No further probe was sent while its route stayed
  unresolved (`held=87`). No explicit marker followed, because the run set no `--marker-ms`.

**Results on `50050825`, 2026-11-18.** These are the first board readings of the controller status
and of the new counters, again single short runs:

- [`20261118T211341Z-s2-link`](bench/20261118T211341Z-s2-link/rx.txt), idle, before any route
  was configured: `LINK interface ... state=available receiveLost=0`; `LINK bus read=1 known=1
  state=active tec=0 rec=0 busErrors=0 arbLost=0`, the first reading, so no deltas; `LINK
  counters` all 0.
- [`20261118T211355Z-p55c2-absent-counters`](bench/20261118T211355Z-p55c2-absent-counters/summary.txt),
  45 s at a 20 ms interval, `--nodes 7 --marker-ms 250`. Nodes 1 and 2 completed 557 operations
  each, all answered. Node 3's probe, the owner's marker and the soak's one explicit marker went
  unanswered, each followed by its cleanup abort (`SOAK_ABSENT probes=1 explicit=1 held=41
  unresolved=1 noResponse=3`). TEC and REC stayed 0. The verdict is `failed-evidence`: the absent
  node's failures are expected, and one admission anomaly is recorded with `node=0`, not
  attributed to nodes 1 or 2; its cause is not established.
- [`20261118T211441Z-s2-link-after-absent`](bench/20261118T211441Z-s2-link-after-absent/rx.txt),
  after that soak. Nodes 1 and 2 show `answered=2228 errors=0 misses=0 notObserved=0`, counting
  services, four per operation. `LINK bus` reads `state=active tec=0 rec=0 busErrors=0 arbLost=0`,
  with `dTec=0 dRec=0` and no new bus errors since the idle reading. `LINK counters` shows
  `abortsSent=3` (node 3's three cleanup aborts) and every other counter 0, and the interface line
  shows `markers=1`.

**Results on `50050825`, 2026-11-19, attended** ([records](bench/20261119-p55-attended/NOTE.txt)). Both drives read released in mode 1 first:

- (e) [`09-position-trigger-timeout`](bench/20261119-p55-attended/09-position-trigger-timeout/rx.txt),
  node 1 enabled from its released report (`07`), then a 200-count move at 1 rpm with
  `--trigger-response-us 1000`: exactly one trigger frame `2B 40 60 00 1F 00`. The drive acknowledged
  it 2.4 ms later, over the budget, in the timeout's own owner turn, so no cleanup abort was sent
  and the write ended `TIMEOUT` with `uncertain=1`. Nothing resent it. The owner's marker failed:
  by default it inherits the route's last response budget, here the trigger's deliberate 1 ms
  (`SdoReuse::markerResponseTimeoutUs`), and its answer came 3 ms later. The route stayed
  `unresolved=1` until the explicit marker `y` (`12`) reopened it on `1018:01`. The move's effect
  stays unsettled by any resync.
- (f) and (b): the first quick stop (`17`) found 6041 `9437` (enabled, target reached) and sent
  exactly one `2B 40 60 00 0B 00`. It took the best-effort path, because `x` had dropped the
  session's last controlword, and ended `UNCONFIRMED_SENT`; the drive's acknowledgement does not
  qualify it. Item (b) followed: `LINK node=1` read `unresolved=1 pending=0` (no owner step), and
  one explicit marker (`20`) reopened the route. The second stop (`23`), a new operation with its
  own trial, read the drive released (6041 `8050`, 2100 `0011`) and was refused with nothing sent
  to 6040. Neither record holds `010F`, `000F` or an enable word. A second `000B` needs a drive
  that is still enabled after the first stop, which this drive never was.
- (d) [`31-unplug`](bench/20261119-p55-attended/31-unplug/run/rx.txt): the user pulled the S2's
  main CAN connector about 14 s after the watch armed and plugged it back about 38 s later. Node
  2's in-flight read expired 100 ms after its submission (`kind=expired`), and in the same turn the
  watch called `recover()` once (causes 4, TX expired); it was retired 6 ms later. The watch's
  explicit marker for node 2 then went into the still-open bus and expired too (`expired=2`, no
  second restart). **That frame stayed in the controller and was transmitted when the connector
  went back in, 38 s later**; its reply arrived unmatched (`unmatchedAfter=1`). The owner did not
  take it as an answer: it resynced node 2 with the next marker object, `1018:01`, 8 ms after
  NO_LISTENER ended (`resynced=1,1`). Node 1 had nothing in flight and resynced at the restart.
  The read stranded before the restart never reached the wire: the restart removed it. While
  the bus was out, node 1's 73 operations were refused at admission, and 278177 error callbacks
  arrived with no bus-off. Afterwards: state active, TEC 0, REC 0, `recoveries=1`. This is the owner's
  documented contract seen on the board: an expired frame may still leave, and only a restart
  retires it, as possibly sent. Here it was a read, and ordinary work is refused during
  NO_LISTENER, so no write was exposed.
- Records `05`, `26`, `15` and `16` are refusals with no CAN traffic. `06` and `30` ran without a
  disconnection: the unplug instruction most likely reached the user after their window closed.

**Image.** The bench image answers PONG `pdo=8` and builds with three SDO channels
(`CONFIG_MOTORCONTROLCAN_SDO_CHANNELS=3` in its `sdkconfig.defaults`; the library default
stays 2, and `check_firmware.py --target s2` checks the resolved value). The third channel
serves only the absent node 3 of item (c). The image names its reuse policy in its evidence:
`c` (`--command start`) answers `CAN ready ... reuse=marker lifetime=100000`, or
`reuse=marker-default` before its first route is configured, because the owner's default then
applies to every new route; every `SOAK_LINK` line has `reuse=`; a position or relative
`TRIAL_PLAN` with a trigger budget ends in `trigResp=` and `reuse=`. The owner's defaults are
`ACCEPTED_RISK_WITH_MARKER` with the marker list `1000:00`, `1018:01`, `1018:02`, `1018:03`, and
a TX lifetime of 100 ms. The commands are in the [S2 bench README](../examples/s2_bench/README.md): `y`, `z`
(`--command marker1`, `marker2`) admit one explicit marker on node 1 or 2, and `U` arms the
unplug watch. `L` (`--command link`) sends nothing on CAN and prints, one line per turn:

| Line | Fields |
| --- | --- |
| `LINK interface` | `lifetime`, `noListener`, `expiredPending`, `txExpired`, `markers`, `reuseStopped`, `recoveries`, `inhibited`, `t`, then the interface `state=available` or `state=offline` (a bus-level fault: the recovery interlock, an RX overflow episode or NO_LISTENER), `offlineSince` (the time it began; 0 while available) and `receiveLost` (an RX overflow episode, until a retired recovery) |
| `LINK node=N` | Per fixture node: `reuse`, `unresolved`, `stopped`, `pending`, `accepted`, the presence observations (`responded`, `lastResponse`, `heartbeat`, `lastHeartbeat`, `bootUps`, `noResponse`), the node's services by evidence class (`answered`, `errors`, `misses`) and `notObserved`, set while a bus-level fault leaves the row at its last state. `LINK node=N configured=0` before the route exists |
| `LINK bus` | The controller error counters, read then: `read=1 t=`, `known`, `state` (`active`, `warning`, `passive`, `busoff`, or `unknown` while `known=0`, as with no TWAI node), `tec`, `rec`, the error-callback counts `busErrors` and `arbLost`, then `prev`, `prevT`, `dBusErrors`, `dArbLost` (the change since the previous reading) and `deltas`, `prevState`, `dTec`, `dRec` (meaningful when both readings had a known status). `read=0` when the reading is refused. The previous reading can be the shared console's `drv bus`: both read through `FirmwareProbe::readBusCounters`. Bus evidence: it names no node and locates no node or cable segment |
| `LINK counters` | `busOff`, `recoveriesStarted`, `recoveries` (succeeded), `recoveriesFailed`, `rxOverflows`, `abortsSent`, `abortsReceived`, `resyncs` |

The shared console gives the same facts in JSONL: `@ID drv bus`, `@ID drv`, `@ID stats`,
`@ID stats times`, `@ID health counts` ([CLI contract](cli_contract.md)), sent with
`python scripts/s2_bench_console.py --send "@1 drv bus" --output NEW_FILE`. Images before this
revision (`12130ece` included) print neither `LINK bus` nor `LINK counters` and lack the new
fields. On `50050825` the `L` lines have recorded the board's TWAI state, TEC, REC and
error-callback counts (above). Item (d)'s `L` lines after the unplug are recorded (above). **Not run:** a
shared-console `drv bus` reading. Before the SoakTwaiTap fix the bench image's tap did not pass
the controller status read through, so these forms would have reported the status unknown.

**After every reopening, `x`.** A boot-up (an unsolicited one, or after `N<node>,r` or `N<node>,c`),
an accepted best-effort stop or a client abort leaves the node's route unresolved, and no owner
step reopens it: every route on that node is refused `reason=unresolved`, before it opens a session
or sends anything, until the explicit marker `y` or `z` (`--command marker1`, `marker2`) reopens
it. Under the default reuse policy a lost reply is followed by the owner's own marker instead; when
that marker fails too (item (e)), the route also waits for `y` or `z`. Either reopening invalidates every
reservation on the node, an idle open session's included. A route session left open across it is
refused `reason=reservation` until `x` (`--command close-sessions`) closes the idle sessions; the
next route then opens its session on the reopened route. With no session open on that node, the
next route needs no `x`. Images before this revision opened the session without a reservation and
refused `reason=session` in both cases, leaving that session open, so `x` was needed after the
marker as well. `x` sends nothing, keeps every fence and drops only the latest controlwords; the
reopening already left those words stale (no stop can use them), so `x` is not refused `stop` here.
Run it after each item below that reopens a route with a session open, before the next route on
that node:

```text
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command link --seconds 2 --output NEW_DIRECTORY
python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command close-sessions --seconds 2 --output NEW_DIRECTORY
```

**Trace kinds.** Prompt 55 adds three owner diagnostic kinds. In `SOAK_T` they are `k=7`, a
resync step (`st` the `ResyncStep`, `tr` the channel); `k=8`, a TX lifetime expiry (`st` the TX
kind); and `k=9`, a NO_LISTENER edge (`st=1` begins, `0` ends). A `k=5` recovery entry carries
its causes in `data` byte 0 (1 bus-off, 2 receive lost, 4 TX expired). Route records print the
same kinds as `rs=`/`ch=`, `nl=` and `rec=`/`causes=`.

**The 1 ms response budget.** Items (a) and (e) force a response timeout with a 1000 us budget.
The reply window counts from the frame's SDK submission. The owner's queue cutoff is the
admission time plus the same budget: a request still unsent then ends locally (`QUEUE_EXPIRED`)
and tests no reply. Images before 2026-12-05 left work admitted after the owner's turn queued
until the next pass's turn, so such a request could reach that cutoff unsent. Images since then
hand it off in the turn that admits it (`ProbeApp::service`) or at the end of the pass
(`FirmwareProbe::dispatchAdmitted`). The
[host throughput report](reports/2026-11-12_host_throughput.md) explains why it is below every
reply observed on this fixture. Section 1 reads 320 node 1 exchanges of the 2026-11-11 night series:
the reply interrupt came 2.15 to 2.69 ms after the handoff, and the owner took the TX report and the
reply in the same pass, about 3 ms after it. Section 2 explains the pacing: the adapter keeps one
SDK frame in flight, and its TX-done is consumed only in a later pass. The figure is an inference
from those traces, not a measured drive reply time. The late reply is then usually taken in the
same turn as the timeout, and in that case no cleanup abort follows (in item (a)'s run, every
time), so `SOAK_LINK` counts reply timeouts and `aborts` separately. Since 2026-12-05 it splits
the timeouts into `replyTimeouts` (the request reached the SDK) and `localEnds` (it ended before
that, at the queue cutoff or the deadline); older images print both kinds as one `timeouts`.

| Item | Invocation | What it records |
| --- | --- | --- |
| (a) Short response-timeout read on node 1, repeated about 1000 times | `python scripts/s2_soak.py --duration-s 90 --interval-ms 20 --summary-s 30 --reads state --response-us 1000 --nodes 1 --marker-ms 250` (check it first with `--dry-run`: `S...,1000,1,250`), as run on 2026-11-18 | Node 1's tick comes every 40 ms (node 2's tick stays unused); the retained run completed 2067 operations. Each read is completed, or its route is retained unresolved, before the next: a tick waits while a resync step or its reopening is pending (`waits=`), and a route that stays unresolved stops the node (`SOAK_NODE_STOP`). `--marker-ms 250` gives the owner's marker a 250 ms response budget, so it does not inherit the reads' 1 ms. `SOAK_BEGIN` names `resp=1000 nodes=1 markerMs=250 lifetime=`. Each `SOAK_LINK` line counts `replyTimeouts` and `localEnds` (older images: one `timeouts`), `aborts`, the owner's `markers`, `explicit`/`explicitOk`, `reopened`, `failed`, `other`, `reuseStopped`, `waits` and the presence observations. The runner prints one `ITEM_A trial=N exercised` or `not_exercised` line per trial and records it as `item_a` in `run.json` and `events.jsonl`. Any queue expiry, deadline end or local end, or no request handed to the SDK (empty `SOAK_HIST` buckets), makes that trial not exercised; the 2026-11-18 run replays as exercised (2067 handed off, none expired). The verdict is reopenings against reply timeouts and every failure kept, with no MCU restart |
| (b) The 2026-11-04 read cases without a restart | Trial 503's case: a `stop --kind quick` whose path is best effort, then `--command link`, `--command marker1` (or `marker2`), `--command link`, `--command close-sessions` | No owner step follows an accepted best-effort stop or a client abort. The `LINK node=N` line shows `unresolved=1 pending=0`. Until the marker, a route on that node is refused `reason=unresolved` with nothing sent. The explicit marker prints `MARKER admitted node=N object=1000:00` and, after its terminal, `MARKER node=N ... reopened=1`, and a second `L` shows the route open. The stop's session stayed open across that reopening, so a route before `close-sessions` is refused `reason=reservation`; after it, the next route opens the session on the reopened route. The other two causes need no repair here. The read cut at a stop's deadline (trial 213) is prevented since `5b5b6c1`/`e7f28ac`; a timeout there would take item (a)'s path. The two-byte `60FE:00` and `607D:00` counts (D16) are read under the measured width since trials 604 to 609; any client abort still gets the same explicit marker |
| (c) An absent node ID beside nodes 1 and 2 | `python scripts/s2_soak.py --duration-s 90 --interval-ms 20 --summary-s 30 --reads state --nodes 7`, as run on 2026-11-18; add `--marker-ms 250` for the soak's explicit marker, and run `--nodes 3` for a baseline without node 3 | Mask 4 adds node 3 (`0x603`/`0x583`) on the third channel: one `1000:00` probe per second on its own reservation, using its binding's timeout (20 ms in the recorded 2026-11-18 experiment). Nodes 1 and 2 ACK its frames and nothing answers. The probe times out, and the owner's marker follows it (with `--marker-ms`, the soak's one explicit marker too). No probe is resent while the route stays unresolved (`held=`). `SOAK_ABSENT` counts the probes and terminals and carries node 3's presence observations (`noResponse=`, `responded=`, `heartbeat=`, `bootUps=`). The verdict compares nodes 1 and 2's `SOAK_NODE` counts and latency with each other and with a run without node 3 |
| (d) Unplug the S2's CAN connector for 10 s with the drives released | `python scripts/s2_pdo.py run --port COM15 --serial 94A990398B40 --plan PLAN.json --output NEW_DIRECTORY --tail-s 40`. The plan's steps are an `S<trial>,150,200,10,0,0,3,250` soak (expect `SOAK_BEGIN`), `U` (expect `LINK_WATCH armed`, end `LINK_WATCH_END`, `end_timeout_s` 150) and `L` (expect `LINK interface`) | **The one physical action:** after `LINK_WATCH armed`, the user unplugs the S2's CAN connector for 10 s with both drives released, then plugs it back. In its 120 s window the image calls `recover()` itself exactly once when a TX lifetime expires. After that restart it probes each unresolved node with an explicit marker, at most 4 per node, 1 s apart. `LINK_EVENT` lines give `expired`, `restart`, `recovery` (with its causes), `listener-end`, `marker`, `marker-result` and `resynced`, each with its time. `LINK_WATCH_END` gives `restarts`, `expired`, `recovery`, `causes`, `listenerEnd`, `listenerUs`, `resynced=1,1`, `unmatchedAfter`, `refusedAfter`, `markers`, `explicit`, `explicitOk`. Expected: expiry reported within the lifetime (100 ms from the stranded frame's submission, checked each service turn), one restart and both nodes resynced. A frame submitted after the restart while the bus is still out can expire and still go out when the cable returns (2026-11-19: the watch's own marker, 38 s late). "No stale frame" can only be shown as no unmatched or reuse-refusing frame after the restart. An unmatched frame there can be the late reply to the watch's first probe, which the traffic distinguishes. Nothing shows the wire without an independent observer (H04) |
| (e) Slow move with a forced trigger timeout and no replay | After an enable: `python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command position --node 1 --trial TRIAL --start-position POSITION --target TARGET --rpm 1 --ramp-up-ms 1000 --ramp-down-ms 1000 --cycles 4 --interval-ms 250 --stop-kind none --trigger-response-us 1000 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY` (or `--command relative`); then `x` | Only the trigger (`001F`, relative `005F`) gets the 1000 us budget; the other writes keep the binding's timeout (250 ms in the recorded 2026-11-19 experiment). An older image refuses the longer line as syntax. `TRIAL_PLAN` ends in `trigResp=1000 reuse=marker`. The traffic must hold exactly one trigger frame. A cleanup abort `80 40 60 00 00 00 04 05` may follow it. The owner's marker inherits the trigger's 1 ms budget, so on this fixture it fails and an explicit marker `y` reopens the route (2026-11-19). The move stays uncertain: nothing replays it, and no resync settles its effect. A later read can record where the drive is; it does not settle the move |
| (f) Quick-stop reissue | Two `python scripts/s2_bench.py --port COM15 --serial 94A990398B40 --command stop --node 1 --trial TRIAL --kind quick --deadline-ms 2000 --best-effort-ms 3000 --interval-ms 500 --campaign CAMPAIGN.jsonl --output NEW_DIRECTORY` records with different trials (after item (e); between them `y` when the first left the route unresolved, then `x` when it reopened with the session open, as above) | The second stop is a new operation with its own identity, not a replay. Both records' traffic must hold only `2B 40 60 00 0B 00 00 00` downloads to 6040, never `010F`, `000F` or an enable word. Whether the drive stopped is a separate observation |

The plan of (d) uses no NMT, write or stop. A soak runs beside the watch so that a read is in
flight when the connector comes out. Start the controller first with `c` (`--command start`)
when PONG reports it inactive. Add every retained run to `docs/bench/SHA256SUMS.json`, as with any other evidence.
D14, H04 and T04 in the [backlog](backlog.md) keep the obligations these runs cannot meet
(Q18 and an independent observer).

## Runtime inventory and UART qualification

The S2 exposes its compiled capacity and occupied node IDs over the shared console. Protocol 20 PONG reports the application UART baud, controlled node IDs and retained route records. Use addressed dump/release with the exact node and trial ID. A peer can retain a record while another node runs, subject to available internal memory. The pre-existing paired arming recipe still requires two independently checked axes.

The rate trial takes two full dumps of the same retained long record and compares wire bytes, row accounting and the firmware's input/output counters. Preserve the actual capture baud with each record. All three measured rates passed on this bridge and cable. The host and S2 defaulted to 3,000,000 baud after this trial and now default to 2,000,000 baud, for the backlog S45 byte-loss comparison. [Raw fixture evidence and per-rate results](bench/20261202-p75-runtime/README.md)

Offline accounting and UART comparison report the baud and its source. For a standalone capture without rate metadata, supply `--baud` when the recording differs from the reported 115200-baud assumption.
Keep `PDOW_BEGIN` with a compact watch capture so the comparator can decode
frame times and check sequence numbers. Byte differences can still be located
in a shorter excerpt. Identical bytes can contain parser errors or sequence
gaps. Locating actual loss relative to the UART tap requires an independent
capture of the same transmission.
