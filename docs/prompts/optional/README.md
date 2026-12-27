# Work outside the CL86-C driver milestone

These assignments have no execution order here. The
[version 2 archive](../archive/v2/README.md)
links the original plans and evidence. Keep existing examples available.
A consumer chooses its own policy.

The [software queue](../software_completion/PROGRESS.md) assigns bounded
host checks of existing application and platform code in SC02–SC07.
It leaves live campaigns, new ports and machine policy with the owners below.

| v2 | Destination | What belongs there |
| --- | --- | --- |
| 47 | Consumer | Installed machine mechanics, loads and system qualification |
| 48 | Platform or separate product | System endurance, controller stress and separate OL86-C, CL57-C and OL57-C fixtures |
| 54 | Consumer | Trajectory coordination, application streaming budgets and machine stop sequencing |
| 66 | Consumer | Long mixed workloads, recovery policy and repeated system soaks |
| 67 | Platform | S3 and further board qualification |
| 70 | Consumer | MCU settings, watchdog reset classification and startup write policy |
| 71 | Consumer | Jobs, watchdog, relays, buttons, brake sequencing and machine I/O tests |
| 74 | Consumer | Automatic retries, reconciliation, scheduled restarts and fault-clear decisions |
| 76 | Platform | PSRAM placement, stack and memory optimization for a selected board |
| 78 | Platform | Saturation, receive throughput and external traffic generator trials |

Use [the driver packages](../driver/README.md) for device reactions, bounded
transport behavior and one short consumer regression. In particular P6 tests
the drive input response. Wiring a complete machine stop circuit belongs to
the consuming system.

## Separate product plans

Start with the [shared CANopen prerequisites](canopen_shared/README.md)
where applicable and the [new-drive playbook](../ADD_DRIVE.md). Each family
needs its own evidence, fixture and authorization. Follow the
[family bench requirements](canopen_shared/02_profile_integration_contract.md#family-bench-requirements)
and record missing prerequisites in that family's report and progress file.
CL86-C measurements and waivers do not transfer.

- [Nanotec](nanotec_canopen/README.md)
- [Lichuan C extensions](lichuan_c_extensions/README.md)
- [Lichuan DS2-C](lichuan_ds2_canopen/README.md)
- [maxon EPOS4](maxon_epos4_canopen/README.md)
- [MOONS'](moons_canopen/README.md)
- [MKS SERVO CAN](mks_servo_can/README.md), a separate protocol
