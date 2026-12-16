# Open implementation prompts

There are **21 open prompts**. [Progress](PROGRESS.md) lists the remaining
work and evidence for each. The [roadmap](../roadmap.md#what-comes-next)
identifies the checks needed before firmware integration.
The [archive](archive/v2/README.md) holds 57 completed prompts, their reports,
prerequisites and inherited gates.

Resume on `main` under [AGENTS.md](../../AGENTS.md) until version 0 is finished.
Only the lead changes Git state. Commit and sync completed prompts and useful
checked increments. See [START_HERE.md](START_HERE.md) for copyable assignments.

## Execution order

Follow numeric order among ready prompts in the assigned scope unless the user
sets another priority. A prerequisite names the earlier result consumed, even
when that prompt has other work outstanding. If that result is missing, keep
the dependent work blocked and continue independent work in scope.

| Prompt | Open assignment | Prerequisites |
| --- | --- | --- |
| 18 | [Explicit PDO remapping](18_pdo_configuration.md) | 16, 17 |
| 31 | [Stop operations and owner integration](31_stop_actions.md) | 24, 30 |
| 32 | [Fault clear and device-reference actions](32_fault_reference_actions.md) | 21, 30, 31 |
| 33 | [Finite position operations](33_position_moves.md) | 10, 20, 31, 32 |
| 47 | [Finite hardware qualification](47_hardware_finite.md) | 29, 44, 45 |
| 48 | [Failure load and related-model qualification](48_hardware_stress.md) | 47 |
| 51 | [Host SYNC producer and synchronous PDO operation](51_sync_producer.md) | 17, 24, 38, 42 |
| 54 | [Hardware qualification of SYNC, motion changes and multi-axis operation](54_hardware_sync_multiaxis.md) | 48, 51, 52, 53 |
| 57 | [Regular enable, release, mode select and firmware identity policy](57_regular_drive_operations.md) | 30, 42, 45 |
| 58 | [Measured records through the library API and the console](58_measured_records.md) | 42, 57 |
| 59 | [Velocity in full range and in both directions](59_velocity_range_direction.md) | 35, 52, 58 |
| 60 | [User units for speed and acceleration](60_user_units.md) | 10, 59 |
| 61 | [Node setting, bitrate procedure, command-PDO maps and save trials](61_drive_configuration.md) | 38, 39, 41, 42 |
| 66 | [Hardware qualification of self-repair, regular operations and configuration](66_hardware_regular_operation.md) | 54, 55, 56, 57, 58, 59, 60, 61, 62, 63 |
| 67 | [ESP32-S3, PSRAM and further MCU qualification](67_s3_psram_qualification.md) | 53, 56, 65 |
| 70 | [Startup checks, application settings storage and reboot handling examples](70_startup_settings_reboot.md) | 55, 57, 61, 68 |
| 71 | [Hardware qualification of the application examples](71_hardware_application_examples.md) | 66, 69, 70 |
| 74 | [Reference self-repair example: presence, retries, reconciliation and recovery](74_reference_self_repair_example.md) | 55, 57, 68, 73 |
| 76 | [PSRAM-aware storage placement, stacks and memory reporting](76_psram_storage_placement.md) | 53, 56, 75 |
| 77 | [Switch-ready limits and homing: input facts, limit admission, soft-limit state and deferred switch trials](77_switch_ready_homing_limits.md) | 21, 36, 42 |
| 78 | [Receive throughput up to the S2's practical limit](78_receive_throughput.md) | 54, 55, 56 |

Prompt 74's module is the only self-repair policy implementation. Prompts 66 and 71 qualify prompt 55's primitives
and their own application checks first; their policy parts are evidence-gated on prompt 74 and resume after it, as
prompt 67's placement items wait for prompt 76. No dependency is added, so the graph stays acyclic and ascending.

## Shared contracts

[COMMON.md](COMMON.md) applies to every prompt.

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

The owner returned on 2026-12-05. The [absence rules](COMMON.md#owner-absence-20-november-to-about-4-december-2026)
and [prompt 66 report](../reports/prompt_66.md) describe the earlier campaign.

### Deferred to owner return

These steps need a person, a particular fixture or further review. Some belong
to an archived software prompt. See [completed bench checks](archive/v2/README.md#completed-bench-checks)
for the observations already recorded.

| From | What to do at the bench | What it helps verify |
| --- | --- | --- |
| all | Power-cycle both drives and read back their identity, input/output settings (`2400`), pulses per turn (`2201`), loop mode (`2500`), heartbeat interval (`1017`) and first broadcast feedback message (TPDO1). Both drives later retained `1017=1000` across a cold restart. Use a fresh baseline for the switch fixture. | Clears temporary settings and retained fault or halt states (S20/S21) and gives a fresh baseline (77 O1). |
| 19, 29 | Watch the drive's fault LED just before, during and after one read of its fault history (`1003`). | Whether that read affects the fault indication (H03/DEC-1, Q20). Camera 2026-12-09 (runs 012, 013): both LEDs stayed on through the reads; the mono camera saturates, so a colour change is not visible and the row stays open. |
| Prompt 21 | Measure DO0 through DO2 against their common terminal (DOCOM) during the reviewed `2400:0E=4` write. | Which physical output changes (P4, Q06). |
| Prompt 22 | Provide the motor's rated current and a probe that can measure the current in a motor phase. | Tuning checks against the real current and motor rating (T1/T2). |
| 27, 47, 51, 54 | Connect a PCAN-USB adapter in listen-only mode to record bus traffic independently of the controller. | Which messages reach the wire, how busy it is, and how much message timing varies (TWAI Q1/Q4, Q18, Q27, HM8). |
| 27, 78 | Use the PCAN-USB to send full-bus test traffic, including frames with unusual values in their length field (DLC 9-15). Prompt 78's levers wait for backlog S33. | ESP32 CAN-controller receive behavior, including rates above about 2,500 messages per second (TWAI Q6). |
| 28, 48 | Attach a logic analyzer to board pins GPIO17, GPIO18 and GPIO43 and the transceiver's S pin. | Whether the board starts in the expected quiet state, and whether missing console bytes were present on the wire. |
| 30, 31, 35, 57 | Observe the shaft directly during the release and stop checks. Check holding torque, actual standstill and distance traveled before stopping. | The real effects of releasing or stopping the drive (Q11, Q12). Camera 2026-12-09 ([campaign](../bench/20261209-attended/README.md)): no shaft motion at any release; quick stops from 30 to 60 rpm took under about 100 ms. Holding torque is not visible to a camera, so the row stays open. |
| Prompt 32 | Count LED flashes during a naturally occurring alarm. For the position-clear test (`2302`), mark the shaft and have the cutoff available. | Which alarm the LED indicates and whether clearing the reported position affects the physical reference (Q14). |
| 36, 58, 77 | Run the trial that simulates switch changes (77 O2), then wire the home switch and the two travel-limit switches to digital inputs DI0 through DI2 (77 O3). | Home direction and reference, travel-limit reactions and drive-side position limits (`2202`, Q05, 77 O4). See Q04, Q11, Q14 and Q21 for homing. |
| 39, 57, 61 | With someone present, take a full backup, run the settings save (`2300=2`), then power-cycle and check torque. | Which settings survive the restart and what the drive does when it comes back (Q15, 57 save proof, 61 S1-S4). **Partly done 2026-12-10/11** ([campaign](../bench/20261210-attended/README.md), runs 095 to 116, 214 to 247, 294 to 307, 517 to 530): on node 1, saves (`2300`=2) kept the released mode 1, `2201`, the ramps and `1017` 1000 across power cycles; an unsaved RPDO4 map was lost. Torque after the restart was not measured. [Node 2 retained 1017 at 1000 ms](../bench/20261216-targets/README.md#cold-readback-after-reseating-the-connector) after one save. Actual position reset to zero while the target stayed at 1000. |
| 51, 54, 61 | Node 1 exposed the RPDO2 target before SYNC. Check trigger behavior and withdrawal before attempting coordinated starts. | Whether the drives start together, by how much their starts differ, and how a stored start can be cleared (M09/Q28, a2/c, M16, R1). Prompt 61 R2: an RPDO `000B` to a released and to an enabled stationary drive, then the RPDO event-timer watch. |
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

## Completion and external blockers

Update [progress](PROGRESS.md) and `docs/reports/prompt_N.md` after each prompt.
Keep the exact remaining work visible for partial or blocked prompts. Inherited
gates restrict the affected feature independently of prompt completion.

Once every owned deliverable and check passes, move the numbered file to
`archive/v2/` with the do-not-execute banner, relocate links and set
`"archived": true` in [SEQUENCE.json](SEQUENCE.json). Move the two working
rows into one [archive row](archive/v2/README.md). Preserve its prerequisites,
state, inherited gates and report. Check the result with
`python scripts/check_promptset.py`.

Owner/adapters in 23-28 precede device-evidence readiness in 29 and motion in 30-36. Prompt 29 completes the host harness and evidence assessment; it cannot invent missing firmware facts. Affected motion behavior remains gated until resolved. Physical qualification in 47-48 requires actual fixture/authorization and remains pending or blocked when unavailable. Prompts 49-50 close as a scoped software candidate listing all inherited gates; they cannot close missing hardware qualification or silently drop blocked native features. Prompt 18 has no dependents: PDO reads belong to 38 and PDO writes stay with 18, integrated through 38's workflow when 18 resumes.

[SEQUENCE.json](SEQUENCE.json) is the machine-checked inventory of IDs, files, dependencies and original-stage ownership. The archived [split map](archive/v2/SPLIT_MAP.md) records how the original stages were first divided; `source_stages` in SEQUENCE.json is the maintained form. The [historical v1 index](archive/v1/README.md) preserves the original 00-19 assignments for traceability; do not execute both versions. [ADD_DRIVE.md](ADD_DRIVE.md) is a later extension playbook, not an extra current prompt.
