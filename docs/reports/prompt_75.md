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

The three-channel ESP32-S2 image at `14b10499` measured 40 bytes per declaration, 64 per observation cache, 42,840 per placed axis session, 7,448 per motion and 1,408 per axis record store. The shared active route record is 39,816 bytes. A compact retained record costs its header and summary plus 56 bytes per terminal and 64 per frame. `memory node SLOT` reports current placements; the generic ESP composite axis also contains its named sub-blocks.

With three compiled channels, the S2 runtime ingress occupies 3,016 bytes, its motion executor 3,128 and its job executor 936. At `14b10499` the complete bench console was 7,144 bytes, the shared command console 21,352 and the route collector 9,752. Freezing the addressed export increased the route collector to 9,776 bytes. Two large session reservations can serve any two occupied controlled slots. Further placement depends on measured free contiguous internal memory. A refused archival allocation preserves the original record.

Review also found that the earlier NMT result had space for only two affected bindings. The adapter now reserves one witness per compiled channel in its own storage. A broadcast remains an explicit request and is refused when it would affect a protected node.

## Verification and fixture

Work started on `main` at `db6115a9`. The shared application-baud checkpoint is `3a95dca9`. The bench uses ESP-Prog-2 serial `94A990398B40` on COM15, a 1 Mbit/s CAN interface and two CL86-C drives. Prior to loading the new firmware, the protocol-19 image answered all 22 readiness reads on each node. Node 1 reported 2100=0010, 6041=0050, position -1454, velocity zero. Node 2 reported 2100=0014, 6041=4050, position 2209, velocity zero. Both reported mode 1 and zero fault. No physical LED or shaft observation was available during the owner's absence.

The first integrated image was `14b10499`. Native tests covered 1, 2, 8, 32 and 33 channels, including a named stop for slot 32 and an eight-binding broadcast result on synthetic transport. Under saturated diagnostics and an active dump, both moves and two stops retained their own terminals until explicit release. The S2 also retained simultaneous addressed results for nodes 1 and 2. At 921600 baud two dumps of the archived node-1 result were identical (15,418 bytes each; all four console counters unchanged at zero).

A separate live record exposed an export error at 921600 baud. During the first dump the tail grew from 9 to 15 rows, and during the second it grew from 16 to 22. Heartbeats had arrived after completion and the formatter reread the live row count. The transport counters stayed at zero. `b0c397f8` freezes row limits, loss evidence and formatted summaries for the first addressed export while normal owner observation continues. Its regression injects traffic during printing and archive transfer and checks every exported byte.

On the same fixture, the host added absent node 42 in slot 2, saw no heartbeat, TPDO or EMCY, and removed it. It then changed node 2 to monitor-only with 100 ms observation cadence and a 1500 ms stale threshold. The raw readiness collector initially refused the request while an idle bench session retained its reservation. An explicit local session close allowed the collector to run. The ready check read all 30 raw objects and the limit snapshot read all 38 fields.

Node 1's enable sequence reported 6064 changing from -1454 to -1461 at controlword 7. Both controlword 7 and 15 and two independent post-enable readbacks agreed on -1461 with zero speed. The move used that enabled position as its arming input and an explicit deadline. At 1 RPM and 1000 ms ramps it requested the existing native target -1520. Node 2's fresh heartbeat advanced from 522439567 to 523442021 us **after** admission and **before** the observed move terminal at 527529200 us. Node 1 subsequently reported -1519 and zero velocity. A stationary quick stop completed with an observed terminal. Final reads found both drives released and still, no fault, and all five node-1 values (607A, 6081, 6083, 6084 and 60FF) identical to the released baseline. Node 2's local controlled role was restored. Drive-reported feedback establishes this specimen result. No physical angle, torque or completion on another firmware was measured.

On the three-channel S2 at 2,000,000 baud, both internal and 8-bit heap queries reported 213,448 bytes total, 22,640 free, a 22,640-byte low-water mark and a 9,216-byte largest block at controller start. The SDK reported three live tasks and all three stack pages were available. CanTask had 10,740 of 16,384 bytes free at its low-water mark, IDLE had 1,292 of 1,536, and Tmr Svc had 1,844 of 2,048. After both readiness runs CanTask's minimum was 10,020 bytes. The two occupied slots then each reported 42,896 placed bytes, including their sessions. The empty slot reported 56 bytes of fixed board and archive bookkeeping.

## Rate selection and checks

The repaired live-record export passed at 921600, 2,000,000 and 3,000,000 baud. At each rate two complete addressed dumps matched byte for byte, and input drops, output rejections, console drops and bench discards stayed at zero. The highest clean rate, **3,000,000 baud**, is the S2 application and host default. The ROM programmer uses 115200 baud. CAN stayed at 1 Mbit/s throughout. Historical captures retain their recorded baud. [Raw records, per-dump byte counts and timings](../bench/20261202-p75-runtime/README.md)

Each rate also passed the 22-read readiness regression on both nodes, including released state, zero velocity and zero reported fault. Native regression tests cover role and idle checks, edits while an unrelated group stop is active, delayed TPDOs on a reused route, per-slot record release and retained terminals under output saturation. Native package consumers, strict Doxygen, S3 Arduino and pinned ESP-IDF firmware builds are included in the repository verifier. The measured Xtensa stack gate covers both S2 and S3 at two optimization levels. Its maximum frame was 2,016 bytes and maximum known call chain 7,264 bytes, within the 2,048 and 8,192 byte limits.

The three-channel 3,000,000-baud specimen image used 1,021,648 bytes of the 1 MiB application partition and left 26,928 bytes free.

This short UART trial qualifies the recorded host, cable, ESP-Prog-2, firmware publication schedule and S2. Continuous line-rate throughput, a different bridge, and physical S3 USB Serial/JTAG remain unmeasured.
