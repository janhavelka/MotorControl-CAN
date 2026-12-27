# MotorControl-CAN documentation

Start with the [README](../README.md) for a self-contained native install,
include/link example and a compiled read/move/stop simulation. The
[0.1.0 candidate notes](releases/0.1.0.md) distinguish software scope, firmware
builds and physical evidence, and explain the descriptor migration.
The [driver handoff](prompts/driver/PROGRESS.md) tracks current CL86-C coverage,
remaining implementation work and qualification limits.

## User contracts

| Topic | Maintained guide |
| --- | --- |
| Native use and example application | [Core installation](getting_started.md), [bus and axis package](../packaging/bus/README.md), [shared application](native_application.md) |
| Exact intent and references | [Units/status](units_status.md), [axis contract](axis_contract.md), [speed and ramp units](speed_units.md) |
| Typed native observations | [Reads](reads.md), [driver settings](driver_settings.md), [I/O](io_settings.md), [tuning](tuning.md) |
| Explicit actions | [Drive state/enable](drive_actions.md), [stop](stop_actions.md), [fault/counter clear](fault_reference_actions.md) |
| Conditional finite motion | [Position and angle](position_parameters.md), [velocity](velocity.md), [homing](homing.md) |
| Discovery, changes and persistence | [Commissioning](commissioning.md) |
| CANopen services and application ownership | [Services](canopen_services.md), [owner/capacity/health](can_owner.md), [communication practice](communication_practice.md), [TWAI adapter](../adapters/twai/README.md) |
| Finite host synchronization | [SYNC producer and conditional TPDO1 type](sync.md); Q27/Q28 and RPDO-map gates remain open |
| Concurrent axes | [Independent/group stop, capacity and storage](multi_axis.md) |
| Firmware | [Arduino and ESP-IDF](firmware_examples.md), [S2 bench image](../examples/s2_bench/README.md) |
| Console and host clients | [CLI/JSONL](cli_contract.md), [API/CLI map](api_cli_mapping.md), [Python runners](runners.md), [finite scenarios](bench_scenarios.md) |
| Physical evidence and open questions | [Drive questions and examples](device_conflicts.md#questions-in-plain-language), [driver fixtures](prompts/driver/README.md), [bench facts](hardware_bench.md), [host-loss limits](host_loss.md) |

Examples use the same public operations as callers. The
[units](../examples/units_preview/README.md),
[read/move/stop](../examples/position_preview/README.md),
[angle](../examples/angle_preview/README.md),
[velocity](../examples/velocity_preview/README.md),
[discovery](../examples/discovery_preview/README.md) and
[TPDO1 subset](../examples/pdo_configuration_preview/README.md) previews are offline.
Their fake events and explicit evidence records qualify no hardware.

## Integration and maintenance

- [Architecture](architecture.md), [profile contract](profile_contract.md),
  [multi-drive decision](multidrive_decision.md) and [new-drive playbook](prompts/ADD_DRIVE.md):
  current dependency boundaries and the work a real additional profile needs.
- [Prospective FieldCore handoff](fieldcore_handoff.md): independent installed
  consumer and product integration responsibilities; no FieldCore CAN integration.
- [Source map](source_map.md): declarations, implementations, callers and tests.
- [Verification](verification.md), [contributing](../CONTRIBUTING.md),
  [security](../SECURITY.md), [license](../LICENSE) and [changelog](../CHANGELOG.md).
- [Coverage](coverage.md), [operation map](reference/lichuan_operations.json),
  [generated coverage](reference/lichuan_generated.md) and
  [reviewed ledger](reference/lichuan_objects.md): separate metadata, typed
  implementation, CLI, tests and physical qualification.
- [P7 inventory and key allocation](reports/P7.md#inventory-at-30b976e4) and [host audit corrections](reports/audit_corrections.md)
- [Host work and driver qualification](prompts/driver/README.md), [drive audit](audit/2026-12-18_cl86_drive.md), [CANopen audit](audit/2026-12-18_cl86_canopen.md)
- [Progress](prompts/driver/PROGRESS.md), [backlog](backlog.md), [roadmap](roadmap.md)
  and [promptset](prompts/README.md): current work and precise inherited gates.

## Historical and source evidence

Dated reports preserve what was checked at that revision. Maintained contracts
above own current behavior; historical claims are not silently rewritten.

- [Software candidate](reports/prompt_50.md), [owner and SYNC review](reports/audit_50_51.md)
  and [extension trials](reports/prompt_54.md).
- [Documentation/package audit](reports/prompt_49.md), [finite campaign](reports/prompt_47.md)
  and [failure/load campaign](reports/prompt_48.md).
- [Prompt 51](reports/prompt_51.md) covers finite host SYNC and the TPDO1
  experiment. The [30-minute run at 10 ms](reports/prompt_56.md#sync-10-ms-30-minutes)
  measured delivery. [P4](prompts/driver/24_sync.md) retains the separate
  sampling, buffering and synchronized start checks.
- [Motion changes](reports/prompt_52.md) and [raw motion-change analysis](reports/prompt_52_measurements.md):
  typed finite changes, initial specimen observations and remaining qualification.
- [Independent auditor disposition](audit/2026-11-15_auditor_disposition.md),
  [RS audit](audit/MOTORCONTROL_RS_AUDIT.md), [ecosystem audit](audit/ECOSYSTEM_CONVENTIONS.md)
  and [planning history](prompts/archive/v2/SPLIT_MAP.md#october-2026-planning-checks).
- [Original references](reference/README.md), [reviewed device decisions](reference/lichuan_review.md),
  [drive contrasts](reference/drive_contrasts.md) and [copied baseline](baseline/README.md).
- [Architecture plan](architecture_plan.md) and [retained ownership proof](../experiments/api_ownership/README.md):
  ownership rules and the original prototype.

For outstanding PDO remapping and timing questions, see the
[device conflicts](device_conflicts.md) and [P4 plan](prompts/driver/24_sync.md).
