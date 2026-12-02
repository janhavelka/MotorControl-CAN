# Prompt 75 - Runtime node table, observation and bench records

The application owns the inventory for one physical CAN interface. The portable core gains no device registry or allocation. The initial fixture has two declared CL86-C drives. A third declaration can use the S2's third compiled channel. An empty or monitor-only lane needs no motion session. Each added controlled session needs sufficient application storage.

## Source decisions

| Source | Decision |
| --- | --- |
| MotorControl-RS at `1aebb59741ae71b2376be41d5ac66e9329eafcf5`, clean | `examples/common/RtuBusOwner.cpp::beginSequence` and `invalidateProducer` bind work to the producer and its generation. `src/Axis.cpp::configureAxis` validates the complete binding before publishing it. Adopt generation checks and explicit local retirement on the CAN owner. CANopen default identifiers and late TPDO qualification remain protocol-specific. |
| FieldCore-node at `b5ab02a9a0246bd258a9c61031bf96f216e3163e`, clean | `TunnelMonitorRuntimeComposition.cpp::stageRs485RuntimeSettings` stages per-instance settings. `Rs485Task.cpp::submitDeviceCommand` checks the enabled binding. `TunnelMonitorDeviceCadence.h` separates the 5 s device cadence from the 15 s stale threshold. Adopt those independent example defaults. Runtime slot registration is a MotorControl-CAN application decision. |
| ESP-IDF 5.5.5 | S2 and S3 `soc_caps.h` declare `SOC_UART_BITRATE_MAX` as 5,000,000 bits/s. The ESP-Prog-2 uses ESP32-S3 and USB full speed. These facts bound candidates but do not qualify a host driver, cable or fixture rate. [ESP-Prog-2 guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/other/esp-prog-2/user_guide.html), [esp-usb-bridge](https://github.com/espressif/esp-usb-bridge) |

The catalogue, CL86-C object wire definitions, CAN bitrate and motor sequences carry over. No new vendor object, function value, mechanical limit or timing premise is introduced. Test readbacks are specimen observations.

## Ownership and qualification

A slot stores an expected identity independently of its wire address. Add, remove, disable, rebind and role changes are owner calls. They check retained application and native ownership, revoke route-specific observations and leave other nodes' evidence intact. Reusing an identifier does not qualify delayed TPDO samples. A native download with an unconfirmed possible effect fences structural edits even after its terminal was released. A host edit never clears this uncertainty by reconstructing the channel.

The settings reader accepts the released schema-1 two-axis record and validates schema-2 declarations before use. Roles, enabled state, observation intervals and expected product are settings. Live generations, signal timestamps, operator permission and motor arming stay in RAM. Passive observations consume no host TX turn. Explicit read polling consumes the same owner turns and bus time as other SDO work.

S2 protocol 20 retains observed rows by node and trial. The long-record UART trial checks two addressed dumps of a single retained result byte for byte, validates row counts and compares the platform counters. The [bench guide](../../examples/s2_bench/README.md) documents the commands. Raw captures always keep their actual baud.

The ESP32-S2 3-channel build measured 40 bytes per declaration, 64 per observation cache, 42,840 per placed axis session, 7,448 per motion and 1,408 per axis record store. The shared active route record is 39,816 bytes. A compact retained record costs its header and summary plus 56 bytes per terminal and 64 per frame. `memory node SLOT` reports current placements; the generic ESP composite axis also contains its named sub-blocks.

With three compiled channels, the S2 runtime ingress occupies 3,016 bytes, its motion executor 3,128 and its job executor 936. The complete bench console is 7,144 bytes, its shared command console is 21,352 and the route collector is 9,752. Two large session reservations can serve any two occupied controlled slots. Further placement depends on measured free contiguous internal memory. A refused archival allocation preserves the original record.

Review also found that the earlier NMT result had space for only two affected bindings. The adapter now reserves one witness per compiled channel in its own storage. A broadcast remains an explicit request and is refused when it would affect a protected node.

## Verification and fixture

Work started on `main` at `db6115a9`. The shared application-baud checkpoint is `3a95dca9`. The bench uses ESP-Prog-2 serial `94A990398B40` on COM15, a 1 Mbit/s CAN interface and two CL86-C drives. Prior to loading the new firmware, the protocol-19 image answered all 22 readiness reads on each node. Node 1 reported 2100=0010, 6041=0050, position -1454, velocity zero. Node 2 reported 2100=0014, 6041=4050, position 2209, velocity zero. Both reported mode 1 and zero fault. No physical LED or shaft observation was available during the owner's absence.
