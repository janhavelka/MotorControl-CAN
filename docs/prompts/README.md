# MotorControl-CAN implementation prompts 1-78

Execute the numbered files below in ascending **numeric order** among ready work. Finish each ready prompt; if blocked, preserve its remaining scope, advance only to independent work within the assignment, and return when evidence arrives under COMMON. This checkout resumes from [PROGRESS.md](PROGRESS.md), with earlier Partial obligations retained. Complete prompts were moved to `archive/v2/` behind a do-not-execute banner and carry `"archived": true` in [SEQUENCE.json](SEQUENCE.json): 30 on 2026-12-07, 25 on 2026-12-08 and prompts 52 and 63 on 2026-12-16. Each [PROGRESS](PROGRESS.md) row identifies any remaining hardware, owner or vendor checks. Their rows below link the archived copy for traceability and they are not executed again; open prompts and family promptsets link the archived copy where they cite its contract. The [roadmap](../roadmap.md#what-comes-next) shows what comes next. Names use `1_...md` through `78_...md`; filesystem alphabetical order is not the execution order. [START_HERE.md](START_HERE.md) provides copyable instructions for one prompt, a range or the whole sequence.

Every prompt includes its objective/boundaries, exact prerequisites, targeted source audit, concrete implementation work, tests, documentation, delegation and commit/sync closure. [COMMON.md](COMMON.md) applies in full. Read relevant shared contract sections and source deltas, rather than reloading every historical audit. Complete the current owned work before marking it done; a later integration review is not permission to defer component tests or leave stubs.

The prompt42 user instruction authorizes merging into `main` after its gates and
continuing on `main` until version0 is finished, with no new branches. This takes
precedence over the historical execution-branch instructions for that period.

For a new execution, follow root [AGENTS.md](../../AGENTS.md)'s branch policy. This execution continues on `main` until version0 is finished; create no new branch. Commit and sync after every prompt and useful completed checkpoints. Only the lead changes Git state. A maintenance audit does not start another execution.

Prompts 51-54 were added on 2026-11-12 at the user's request (SYNC master, changes during motion,
multi-axis with configurable capacity and group stop, and their hardware qualification). By the
ascending-order rule they run after prompt 50 unless the user reorders them; their dependencies are
real prerequisites, and prompt 53's group stop and capacity work can start once 45 and 51 are done.

Prompts 55-67 were added later on 2026-11-12 at the user's request: communication self-repair and retry policy,
host throughput, regular enable/release/mode select, measured records from the console, full-range and
reverse velocity, user units, node/bitrate/RPDO/save configuration, the wired stop line, other CAN protocols on
the same bus, a common axis interface for several brands, an optional package for the bus code, and their
hardware qualification on the S2 bench and on ESP32-S3 boards. They also run in ascending order unless the
user reorders them; every feature lands as library API, and the examples consume it.

Prompts 68-71 were added on 2026-11-13 at the user's request for examples of everything an upper firmware does:
a dedicated CAN task with bounded queues and a headless job runner, a hardware watchdog with MCU and
drive I/O, startup checks with settings storage and reboot handling, and their hardware qualification.
They are prepared and host-tested before the hardware exists; the trials wait for the user's wiring.

Prompts 73-76 were added on 2026-11-17 at the user's request for good engineering practice, more
responsibility for the end user and optional, settable guards: timing, deadlines and freshness as optional
guards; a reference self-repair example after FieldCore-node's RS485 handling, for which prompt 55 now delivers
only the library primitives; a runtime node table with monitor-only drives and a flexible bench; and
PSRAM-aware storage placement with stacks and memory reporting. They also run in ascending order unless the
user reorders them.

Prompt 74's module is the only self-repair policy implementation. Prompts 66 and 71 qualify prompt 55's primitives
and their own application checks first; their policy parts are evidence-gated on prompt 74 and resume after it, as
prompt 67's placement items wait for prompt 76. No dependency is added, so the graph stays acyclic and ascending.

## Shared contracts

The [bench continuation for prompts 18-33](archive/bench_closure_18_33/README.md) ran all
eight packets from 2026-11-06 to 2026-11-09 and is kept for traceability; do not
execute it again. Its [execution index](../reports/bench_closure_18_33/README.md)
records each packet's commits and hardware results. The original prompts' Partial
rows in [PROGRESS.md](PROGRESS.md) and the [backlog](../backlog.md) hold the
remaining work. It did not renumber or replace prompts 1-50.

The [external coder handoff](archive/handoff_19_33/README.md) for prompts 19–22 and
29–33 has run all 22 packets and is archived for traceability; do not execute it again.
Its [execution table](../reports/handoff_19_33/README.md) records what each packet
delivered, and the [backlog](../backlog.md) tracks the physical trials still owed.

- [CONVENTIONS.md](CONVENTIONS.md): authoritative names, Status/outcomes, owner, health/statistics and CLI behavior.
- [DOCUMENTATION.md](DOCUMENTATION.md): current guides, general project files, meaningful public Doxygen and strict tooling.
- [MAINTAINABILITY.md](MAINTAINABILITY.md): direct code, single ownership, explicit state and justified abstractions.
- [DELEGATION.md](DELEGATION.md): bounded subagents, model/effort choices, disjoint ownership and integrated review.
- [MULTIDRIVE.md](MULTIDRIVE.md): each prompt's stepper/servo and protocol-neutral acceptance criterion.
- [DEVICE_EVIDENCE.md](DEVICE_EVIDENCE.md): focused routes to concrete Lichuan object, motion and timing facts, source conflicts and reviewed public implementation examples. Recheck original sources before using any value.

The first implementation is Lichuan C over Classical CANopen. N5/EPOS4 are test-only design contrasts. Other CAN protocols and CAN FD remain separately implemented future capabilities. The [scope decision](../multidrive_decision.md), [architecture](../architecture_plan.md), [API/CLI map](../api_cli_mapping.md), [requirements](../requirements_matrix.md), [audits](../audit/) and [original references](../reference/README.md) remain authoritative inputs.

## Repair audit

The [prompts 34-50 repair audit](PROMPTSET_AUDIT_34_50_2026-11-02.md) closed W1 to W8 in [packet 10](../reports/handoff_19_33/packet_10.md). It stays the source of its decisions and findings for prompts 33-50, and its W10 and W11 order still applies, as [COMMON.md](COMMON.md) item 5 states.

## Owner absence: deferred steps

The owner is away from 20 November to about 4 December 2026; the binding rules and the waiver are in
[COMMON](COMMON.md#owner-absence-20-november-to-about-4-december-2026). They set no execution order: the order
comes from the instructions that start each run. Physical-only remainders get a "deferred: owner away" record and
a row below, not a wait.

### Deferred to owner return

Each row shows what someone at the bench needs to do and what it helps verify.
The IDs in parentheses identify the exact tests or records. Add newly deferred
steps here and continue with work that can run unattended. The owner returned on
2026-12-05 and authorized the absence-blocked parts unattended; the
[prompt 66 report](../reports/prompt_66.md) records that campaign. Rows marked
done ran in it; rows that need a person or new hardware stay open.

| From | What to do at the bench | What it helps verify |
| --- | --- | --- |
| all | Power-cycle both drives and read back their identity, input/output settings (`2400`), pulses per turn (`2201`), loop mode (`2500`), heartbeat interval (`1017`) and first broadcast feedback message (TPDO1). Node 1's `1017` was set to 1000 (volatile) on 2026-12-05 for the SYNC check; its power-on value read 0 (prompt 66 run 041). | Clears temporary settings and retained fault or halt states (S20/S21) and gives a fresh baseline (77 O1). |
| 19, 29 | Watch the drive's fault LED just before, during and after one read of its fault history (`1003`). | Whether that read affects the fault indication (H03/DEC-1, Q20). Camera 2026-12-09 (runs 012, 013): both LEDs stayed on through the reads; the mono camera saturates, so a colour change is not visible and the row stays open. |
| 20, 33, 59, 60 | Mark the shaft or use a tachometer to observe a +100,000-pulse move. Record the turns and direction. | Which direction the drive calls positive and whether the roughly 1% difference in reported motion comes from position scaling or the actual rate (Q04, `2200`/Q03). **Done by camera 2026-12-09** ([campaign](../bench/20261209-attended/README.md)): +100,000 pulses at `2201`=1000 turned each shaft +100.000 turns, counterclockwise seen from the shaft end; the shafts cruised at 0.992 of the commanded 300 rpm, so the difference is the actual rate. |
| Prompt 21 | Measure DO0 through DO2 against their common terminal (DOCOM) during the reviewed `2400:0E=4` write. | Which physical output changes (P4, Q06). |
| Prompt 22 | Provide the motor's rated current and a probe that can measure the current in a motor phase. | Tuning checks against the real current and motor rating (T1/T2). |
| 27, 47, 51, 54 | Connect a PCAN-USB adapter in listen-only mode to record bus traffic independently of the controller. | Which messages reach the wire, how busy it is, and how much message timing varies (TWAI Q1/Q4, Q18, Q27, HM8). |
| Prompt 63 | **Done 2026-12-05**, unattended (prompt 66): COB-IDs read on both nodes (run 041), then the 29-bit read-shaped frame and the unused standard-ID frames sent once each (run 233). No reply, EMCY or boot-up; one observation. | Whether the two CL86-C specimens preserve the planned separation, based on replies, EMCY, statuswords and error counters. See the [run](../reports/prompt_63.md#physical-remainder). |
| 27, 78 | Use the PCAN-USB to send full-bus test traffic, including frames with unusual values in their length field (DLC 9-15). Prompt 78's levers wait for backlog S33. | ESP32 CAN-controller receive behavior, including rates above about 2,500 messages per second (TWAI Q6). |
| 28, 48 | Attach a logic analyzer to board pins GPIO17, GPIO18 and GPIO43 and the transceiver's S pin. | Whether the board starts in the expected quiet state, and whether missing console bytes were present on the wire. |
| 30, 31, 35, 57 | Observe the shaft directly during the release and stop checks. Check holding torque, actual standstill and distance traveled before stopping. | The real effects of releasing or stopping the drive (Q11, Q12). Camera 2026-12-09 ([campaign](../bench/20261209-attended/README.md)): no shaft motion at any release; quick stops from 30 to 60 rpm took under about 100 ms. Holding torque is not visible to a camera, so the row stays open. |
| Prompt 32 | Count LED flashes during a naturally occurring alarm. For the position-clear test (`2302`), mark the shaft and have the cutoff available. | Which alarm the LED indicates and whether clearing the reported position affects the physical reference (Q14). |
| 36, 58, 77 | Run the trial that simulates switch changes (77 O2), then wire the home switch and the two travel-limit switches to digital inputs DI0 through DI2 (77 O3). | Home direction and reference, travel-limit reactions and drive-side position limits (`2202`, Q05, 77 O4). See Q04, Q11, Q14 and Q21 for homing. |
| 38, 61 | Test the small address switches (DIP switches) off and on, with a power cycle. Photograph their positions. | When the switch setting or software address (`2203`) takes effect (Q16, N0-N3). **Done 2026-12-10/11** ([campaign](../bench/20261210-attended/README.md), runs 353 to 383, 393 to 398, 473 to 480): with the DIP at node 1, `2203`=5 had no visible effect and was lost at the power cycle; with the DIP all OFF and `2203`=0 the drive booted as node 1, and `2203`=5 switched it to node 5 at once without a boot-up, the write's reply lost. A save after a `2203` write was not tried. Photographs of both drives' DIP switches and the panel's DIP table: the campaign's `photos` folder. |
| Prompt 61 | Test the CAN bus speed switches SW6/7 and power-cycle the drive. | Which bus speed the drive uses after startup (B1). **Done 2026-12-11** ([campaign](../bench/20261210-attended/README.md), B13, runs 443 to 459): after SW6/7 and a power cycle both drives answered at 500 kbit/s through `bitrate reopen 500000`, then at 1 Mbit/s again; a reopen with no drive listening at the new rate stays error passive (finding (e)). |
| 39, 57, 61 | With someone present, take a full backup, run the settings save (`2300=2`), then power-cycle and check torque. | Which settings survive the restart and what the drive does when it comes back (Q15, 57 save proof, 61 S1-S4). **Partly done 2026-12-10/11** ([campaign](../bench/20261210-attended/README.md), runs 095 to 116, 214 to 247, 294 to 307, 517 to 530): on node 1, saves (`2300`=2) kept the released mode 1, `2201`, the ramps and `1017` 1000 across power cycles; an unsaved RPDO4 map was lost. Torque after the restart was not measured. [Node 2 retained 1017 at 1000 ms](../bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector) after one save. Actual position reset to zero while the target stayed at 1000. |
| Prompt 61 | Decide whether to run the factory reset trial (`2300=1`). If it goes ahead, have a way to recover the drive or use the vendor tool. | What the reset changes and whether the drive can be brought back to its expected setup (61 S5). **Done on node 1, 2026-12-11** ([campaign](../bench/20261210-attended/README.md), B14, runs 481 to 532, finding (f)): the restore stopped the heartbeat at once; after the power cycle `1017`, `2100`, `6041` and `6061` differed. Node 1 was set back to mode 1, released, `1017` 1000 and saved; see [commissioning](../commissioning.md). The complete factory set stays unknown. |
| 51, 54, 61 | Node 1 exposed the RPDO2 target before SYNC. Check trigger behavior and withdrawal before attempting coordinated starts. | Whether the drives start together, by how much their starts differ, and how a stored start can be cleared (M09/Q28, a2/c, M16, R1). Prompt 61 R2: an RPDO `000B` to a released and to an enabled stationary drive, then the RPDO event-timer watch. |
| 48, 54, 74 | Unplug one drive from the bus, then reconnect it. Not run on 2026-12-05: the absent-node soak injection was refused on image `736ce271` (`refused:route`), and soak segment B declared an absent node 3 and read it once (backlog S43); neither is the unplug. | How the application reports and recovers a missing drive (HM4, Degraded/Offline/Online states). **Done 2026-12-10** ([campaign](../bench/20261210-attended/README.md), B11, runs 330, 331, 346, 348): unplugged node 2 went Degraded, then Offline with reuse stopped; after the replug `reuse accept` brought it Online in under 6 s. On 2026-12-11 the owner also pulled the S2 board's CAN connector during the 4 h soak (see the campaign record). |
| Prompt 73 | **Done 2026-12-05**, unattended (prompt 66 run 261): both released drives set to velocity mode and armed separately, HM5's concurrent runs both `OBSERVED`, then mode 1 restored on both and the settings read back unchanged. | Concurrent velocity runs with independent due-time stops. The earlier HM5 run used paired arming. |
| Prompt 48 | Supply OL86-C, CL57-C and OL57-C drives on appropriate test fixtures. | Baseline behavior for each related model. |
| 62, 69, 71 | Wire the separate stop line with its optocoupler and watchdog chip, plus switches, relay, brake and LEDs. Then run the planned disconnect, controller power-off and CAN-unplug trials. | What the drive and physical outputs do when the controller, power or bus connection is lost (62 item 5, 69 item 6, 71 item 3, 54 DI5/6). |
| 67, 71, 76 | Supply the ESP32-S3 and other planned boards with their exact hardware and memory configurations. | Board-specific checks, including external RAM (PSRAM) and repeating the fixtures on S3 (67 items 1-5, 76, 71). |
| Prompt 70 | Partly done 2026-12-05 (prompt 66): startup with powered drives, save/load across an MCU reset and the software reset reason on image `736ce271`, and CANopen Reset Node of node 2 (run 299). Remaining: the task-watchdog reset reason (the image lacks the panic, backlog S32), the already-powered startup with node 1's power-on `1017=0` (stalled on image `76fa63b3`, S31), and a natural drive power cycle with the reboot recheck. 2026-12-11 ([campaign](../bench/20261210-attended/README.md), B15, runs 401 to 414): checked startup with powered drives finished; node 2 at heartbeat 0 answered, so S31 did not reproduce; a drive power cycle (PC8) ran the reboot recheck and `startup ack`. The task-watchdog reset reason remains. | Startup reports, flash guard and persistence, MCU reset classification, drive reboot recheck and acknowledgment without re-enable. |
| Prompt 72 | For the attended check of the S21 persistent enable fault, reproduce the condition and power-cycle the drive. | The guard against the condition that makes later enable requests fail (72 step 2). |
| Prompt 59 | Attend the test above 3,000 rpm and the position probe. The limit at `2201=25600` was narrowed unattended on 2026-12-05 (node 1: 4250 rpm clean, 4375 rpm FF05, cleared without a power cycle; [prompt 66 report](../reports/prompt_66.md)). | The remaining speed and pulse-rate boundaries for this drive (59). |

#### Choices for the attended switch fixture

- **Choose what happens if a switch wire breaks.** For example, with the
  positive-limit wire unplugged, the drive should report the behavior chosen
  for the fixture. A normally open switch (contacts apart at rest) uses the
  default input setting and leaves a broken wire looking inactive. A normally
  closed switch (contacts joined at rest) makes a broken wire look like an
  active limit after the drive's input setting is reversed. That setting must
  be reapplied after power-up or saved in a separately approved and verified
  step.
- **Choose how to operate the switches during testing.** A person can press a
  pushbutton to check, for example, that the home input changes. A pushbutton
  is simple and gives variable timing. A controller-driven relay or
  optocoupler (an electrically isolated switch) gives repeatable pulses and
  needs extra wiring and an output check. [Prompt 77](77_switch_ready_homing_limits.md)
- **Choose the instrument by what needs to be seen.** If the question is
  whether the controller sent a CAN message, use a second, listen-only CAN
  adapter. If the question is how long a pin stayed high, use a logic
  analyzer. Each can be set up separately for the matching checklist rows.

## Execution order

Prerequisites name the earlier results a prompt consumes, under the usable-prerequisite rule below; the prompt also states any device or fixture evidence gate. All numbers refer to this sequence, not historical stages.

| Prompt | Complete assignment | Prerequisites |
| --- | --- | --- |
| 1 | [Current source audit](archive/v2/1_source_audit.md) | None |
| 2 | [Source inventory and ledger intake](archive/v2/2_source_ledger.md) | 1 |
| 3 | [Reviewed Lichuan semantics and family gates](archive/v2/3_lichuan_semantics.md) | 2 |
| 4 | [Stepper and servo contrast ledger](archive/v2/4_drive_contrasts.md) | 2, 3 |
| 5 | [CANopen service fit experiment](archive/v2/5_stack_decision.md) | 3, 4 |
| 6 | [Common API and ownership proof](archive/v2/6_api_ownership.md) | 5 |
| 7 | [Native build and package foundation](archive/v2/7_native_package.md) | 6 |
| 8 | [Verification CI and documentation gates](archive/v2/8_verification_docs.md) | 7 |
| 9 | [Status and exact units](archive/v2/9_status_units.md) | 6, 8 |
| 10 | [Axis coordinates and references](archive/v2/10_axis_coordinates.md) | 9 |
| 11 | [Classical CAN and SDO codecs](archive/v2/11_can_sdo_codecs.md) | 5, 8, 9 |
| 12 | [Reviewed object generation](archive/v2/12_object_generation.md) | 3, 8, 11 |
| 13 | [Bounded SDO transfer lifecycle](archive/v2/13_sdo_lifecycle.md) | 5, 6, 11 |
| 14 | [SDO ambiguity and reconciliation](archive/v2/14_sdo_reconciliation.md) | 13 |
| 15 | [Passive network events and invalidation](archive/v2/15_network_events.md) | 13, 14 |
| 16 | [NMT requests and service eligibility](archive/v2/16_nmt_services.md) | 15 |
| 17 | [Observed PDO maps and decoding](archive/v2/17_pdo_observations.md) | 12, 15, 16 |
| 18 | [Explicit PDO remapping](18_pdo_configuration.md) | 16, 17 |
| 19 | [Typed identity state and configuration reads](archive/v2/19_typed_reads.md) | 10, 12, 14, 15, 17 |
| 20 | [Driver motion and scale settings](archive/v2/20_driver_settings.md) | 19 |
| 21 | [Digital I/O settings and output actions](archive/v2/21_io_settings.md) | 19, 20 |
| 22 | [Tuning and remaining nonpersistent groups](archive/v2/22_tuning_settings.md) | 19, 20 |
| 23 | [CAN owner dispatch and retained results](archive/v2/23_owner_dispatch.md) | 6, 14, 17, 19 |
| 24 | [Owner urgent capacity and transport recovery](archive/v2/24_owner_recovery.md) | 23 |
| 25 | [Passive health and statistics](archive/v2/25_health_stats.md) | 24 |
| 26 | [Native examples and shared application](archive/v2/26_native_examples.md) | 10, 19, 25 |
| 27 | [TWAI adapter and SDK evidence](archive/v2/27_twai_adapter.md) | 24, 26 |
| 28 | [Arduino and ESP-IDF integration](archive/v2/28_firmware_examples.md) | 27 |
| 29 | [Device evidence readiness and conflict gate](archive/v2/29_device_evidence.md) | 3, 19, 28 |
| 30 | [Drive state enable and release](archive/v2/30_drive_actions.md) | 19, 20, 29 |
| 31 | [Stop operations and owner integration](31_stop_actions.md) | 24, 30 |
| 32 | [Fault clear and device-reference actions](32_fault_reference_actions.md) | 21, 30, 31 |
| 33 | [Finite position operations](33_position_moves.md) | 10, 20, 31, 32 |
| 34 | [Wrapped-angle motion integration](archive/v2/34_angle_moves.md) | 33 |
| 35 | [Finite velocity operations](archive/v2/35_velocity.md) | 31, 33 |
| 36 | [Homing and native coverage reconciliation](archive/v2/36_homing.md) | 31, 32, 35 |
| 37 | [Explicit discovery and binding](archive/v2/37_discovery.md) | 19, 25 |
| 38 | [Explicit communication commissioning](archive/v2/38_communication_commissioning.md) | 24, 37 |
| 39 | [Persistence reset and reconciliation](archive/v2/39_persistence.md) | 24, 38 |
| 40 | [Shared CLI parser and local routes](archive/v2/40_cli_parser.md) | 26, 28 |
| 41 | [Typed device and network CLI routes](archive/v2/41_cli_device_routes.md) | 21, 22, 37, 38, 39, 40 |
| 42 | [Motion CLI and platform parity](archive/v2/42_cli_motion_routes.md) | 34, 35, 36, 41 |
| 43 | [Python Console and evidence primitives](archive/v2/43_python_console.md) | 40 |
| 44 | [Finite Python campaigns and sessions](archive/v2/44_python_campaigns.md) | 42, 43 |
| 45 | [Adversarial ownership and motion integration](archive/v2/45_fault_integration.md) | 36, 39, 44 |
| 46 | [Independent consumers and drive contrasts](archive/v2/46_consumer_contrasts.md) | 4, 10, 28, 42, 45 |
| 47 | [Finite hardware qualification](47_hardware_finite.md) | 29, 44, 45 |
| 48 | [Failure load and related-model qualification](48_hardware_stress.md) | 47 |
| 49 | [User documentation and package audit](archive/v2/49_documentation_package_audit.md) | 42, 44, 46 |
| 50 | [Final independent release-candidate review](archive/v2/50_final_review.md) | 49 |
| 51 | [Host SYNC producer and synchronous PDO operation](51_sync_producer.md) | 17, 24, 38, 42 |
| 52 | [Changes of velocity, ramps and targets during motion](archive/v2/52_motion_changes.md) | 29, 33, 35, 42 |
| 53 | [Multi-axis operation, configurable capacity and group stop](archive/v2/53_multi_axis.md) | 42, 45, 51 |
| 54 | [Hardware qualification of SYNC, motion changes and multi-axis operation](54_hardware_sync_multiaxis.md) | 48, 51, 52, 53 |
| 55 | [Communication self-repair, node presence and retry policy](archive/v2/55_self_repair.md) | 24, 42, 45 |
| 56 | [Host throughput: faster service passes, event wake and owner turn cost](archive/v2/56_host_throughput.md) | 27, 42, 53 |
| 57 | [Regular enable, release, mode select and firmware identity policy](57_regular_drive_operations.md) | 30, 42, 45 |
| 58 | [Measured records through the library API and the console](58_measured_records.md) | 42, 57 |
| 59 | [Velocity in full range and in both directions](59_velocity_range_direction.md) | 35, 52, 58 |
| 60 | [User units for speed and acceleration](60_user_units.md) | 10, 59 |
| 61 | [Node setting, bitrate procedure, command-PDO maps and save trials](61_drive_configuration.md) | 38, 39, 41, 42 |
| 62 | [Wired stop line and host-loss watchdog](archive/v2/62_stop_line.md) | 21, 42, 53 |
| 63 | [Other CAN protocols on the same bus as CANopen](archive/v2/63_mixed_protocols.md) | 46, 55 |
| 64 | [Common axis interface for several drive brands](archive/v2/64_common_axis_interface.md) | 46, 53 |
| 65 | [Optional library package for the bus code and the axis API](archive/v2/65_application_package.md) | 49, 64 |
| 66 | [Hardware qualification of self-repair, regular operations and configuration](66_hardware_regular_operation.md) | 54, 55, 56, 57, 58, 59, 60, 61, 62, 63 |
| 67 | [ESP32-S3, PSRAM and further MCU qualification](67_s3_psram_qualification.md) | 53, 56, 65 |
| 68 | [Application task structure and headless operation examples](archive/v2/68_application_task_structure.md) | 55, 56, 57, 64 |
| 69 | [Application I/O and hardware watchdog examples](archive/v2/69_application_io_watchdog.md) | 62, 68 |
| 70 | [Startup checks, application settings storage and reboot handling examples](70_startup_settings_reboot.md) | 55, 57, 61, 68 |
| 71 | [Hardware qualification of the application examples](71_hardware_application_examples.md) | 66, 69, 70 |
| 72 | [Enable-fault guards: pulse-rate admission, word 7 guard and fault-state reporting](archive/v2/72_enable_fault_guards.md) | 57, 59 |
| 73 | [Simple timing: service timeouts, deadlines and freshness as optional guards](archive/v2/73_timing_freshness_guards.md) | 17, 42, 52, 53, 56 |
| 74 | [Reference self-repair example: presence, retries, reconciliation and recovery](74_reference_self_repair_example.md) | 55, 57, 68, 73 |
| 75 | [Runtime node table, monitor-only drives and a flexible bench](archive/v2/75_runtime_node_table.md) | 53, 70, 73 |
| 76 | [PSRAM-aware storage placement, stacks and memory reporting](76_psram_storage_placement.md) | 53, 56, 75 |
| 77 | [Switch-ready limits and homing: input facts, limit admission, soft-limit state and deferred switch trials](77_switch_ready_homing_limits.md) | 21, 36, 42 |
| 78 | [Receive throughput up to the S2's practical limit](78_receive_throughput.md) | 54, 55, 56 |

## Completion and external blockers

Update [PROGRESS.md](PROGRESS.md) and `docs/reports/prompt_N.md` after each prompt. A Complete verdict requires every owned deliverable and required check. Partial/Blocked preserves exactly what remains; it is not successful completion. A prerequisite is usable when the specific artifact consumed exists and its checks passed, regardless of that prompt's state. Start when the consumed artifacts are usable and name them in the report. If an artifact is missing, the dependent feature is Blocked. Complete means the prompt's owned scope and checks closed. Record predecessor gates in an Inherited gates column; they do not change the state.

Owner/adapters in 23-28 precede device-evidence readiness in 29 and motion in 30-36. Prompt 29 completes the host harness and evidence assessment; it cannot invent missing firmware facts. Affected motion behavior remains gated until resolved. Physical qualification in 47-48 requires actual fixture/authorization and remains pending or blocked when unavailable. Prompts 49-50 close as a scoped software candidate listing all inherited gates; they cannot close missing hardware qualification or silently drop blocked native features. Prompt 18 has no dependents: PDO reads belong to 38 and PDO writes stay with 18, integrated through 38's workflow when 18 resumes.

[SEQUENCE.json](SEQUENCE.json) is the machine-checked inventory of IDs, files, dependencies and original-stage ownership. The archived [split map](archive/v2/SPLIT_MAP.md) records how the original stages were first divided; `source_stages` in SEQUENCE.json is the maintained form. The [historical v1 index](archive/v1/README.md) preserves the original 00-19 assignments for traceability; do not execute both versions. [ADD_DRIVE.md](ADD_DRIVE.md) is a later extension playbook, not an extra current prompt.
