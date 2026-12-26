# MotorControl-CAN architecture plan

Use this plan when deciding where a change belongs. The
[architecture contract](architecture.md) describes the implemented interfaces.
The [source map](source_map.md) links declarations to their implementations,
callers and tests. The [multi-drive decision](multidrive_decision.md) explains
which concepts stay common to all profiles.

## Product and family boundary

Build one library for **multiple manufacturers' CAN-controlled stepper and servo drives**. Common motion intent, units, evidence and ownership are independent of motor technology and CAN protocol. Classical CANopen/CiA402 is the first backend; the first implemented family is Lichuan CL/OL C, beginning with CL86-C. Treat CL86-C, OL86-C, CL57-C and OL57-C as separately tracked capability entries even where they share implementation. Model, interface variant, firmware, manual dialect and active motor/feedback configuration determine support.

Use documented Nanotec N5 stepper/BLDC configurations and maxon EPOS4 CANopen as mandatory design contrasts before API freeze. Keep proprietary CAN profiles feasible through a separate protocol boundary. These are research/contract references, not installed placeholder drivers. CL-R/CL-RX, EtherCAT E-series, other interface variants, CAN FD, torque/cyclic modes and synchronized trajectories require explicit implementation/qualification; names or CiA402 marketing do not establish them. See the [drive survey](audit/CANOPEN_DRIVE_SURVEY.md), [other protocols](audit/OTHER_CAN_PROTOCOLS.md) and [new-profile playbook](prompts/ADD_DRIVE.md).

The initial common operations use drive-generated trajectories for either motor class. Current/torque, impedance and cyclic streaming remain explicit extension scopes rather than prerequisites for servo support. Full declared profile coverage means every documented native object/function in that scope is accounted for and every confirmed supported operation has a typed API and tests. A raw accessor, an EDS catalogue, or an UNSUPPORTED stub alone does not satisfy that requirement. Unresolved documentary behavior remains a named gap that prevents a full-support claim for that feature. Only the selected Lichuan family currently has a full implementation assignment; candidates do not automatically multiply that scope.

## Source layout

| Location | Responsibility |
| --- | --- |
| [Public headers](../include/MotorControlCAN/) and [sources](../src/) | Portable C++11 core, CAN frames, CANopen values and Lichuan profile |
| [Adapters](../adapters/) and [bus package](../packaging/bus/) | Controller, CANopenNode integration and single-owner dispatch |
| [Shared application](../examples/common/) | Console, application policies, board hooks and explicit startup |
| [Examples](../examples/) | Native simulations, Arduino and ESP-IDF entry points, standalone consumers and S2 bench |
| [Tests](../test/CMakeLists.txt) and [scripts](../scripts/) | Native and offline checks, packaging, generated files and separate hardware tools |

## Ownership and dependency direction

| Concern | Reusable core | Application/adapter |
| --- | --- | --- |
| Units, scale, coordinate frames and quantization | Pure validation and exact arithmetic | Supplies explicit scales/origin/limits and provenance |
| Native objects and operations | Reviewed descriptors, typed codecs, capability checks | Selects protocol/family/firmware, logical axis and motor/feedback configuration |
| Motion/action sequences | Concrete fixed contexts; work/event/result functions | Owns contexts, drives service turns and policy |
| CANopen services | Pure frame validation/service descriptions; no second active SDO/PDO engine | Owns selected CANopenNode adapter, channel storage, callbacks and CAN controller |
| Reception | Protocol-specific decoding of validated evidence | One receiver routes the selected domain's events; CANopen includes SDO/PDO/heartbeat/boot-up/EMCY |
| Bus ownership | No I/O or scheduler | Fair admission, urgent capacity, deadlines, queue generation, cancellation |
| State and health | Typed observations, raw errors and pure projections | Caches, freshness thresholds, counters and health transitions |
| Time | Explicit supplied monotonic time/durations | Clock acquisition, wrap extension and scheduling |
| Faults/recovery | Preserves uncertain outcomes and invalidation rules | Controller recovery; reconciles nodes, never resumes motion implicitly |
| CLI and persistence | Same typed public operations as all callers | Parsing, JSONL, host config and explicit save operations |

```mermaid
flowchart TD
  App[Native or Arduino or ESP-IDF or FieldCore-like application] --> Axis[Common axis intent and exact units]
  Axis --> Profile[Selected protocol and drive profile: Lichuan first]
  Profile --> Sequence[Caller-owned operation context]
  Sequence --> Work[Bounded work request]
  Work --> Owner[Application CAN owner and chosen service adapter]
  Owner --> Driver[Platform CAN driver and transceiver]
  Driver --> Dispatch[Single receive dispatch]
  Dispatch --> Events[SDO result and PDO and heartbeat and boot-up and EMCY]
  Events --> Sequence
  Events --> Cache[Application observations and health]
```

One local owner does not prohibit other CAN nodes from transmitting. Ordinary per-axis sequence reservation does not stop processing another node's heartbeat/PDO. SDO serialization is per actual channel, with a documented bounded channel table and cross-node fairness; it is not an RTU-style global receive lock. NMT/CiA402/SDO are optional protocol-specific facts, not required common axis fields. Common identity maps to a logical axis, with node/channel/subaxis in the protocol binding. Default each physical interface to one selected protocol domain; mixed protocols require explicit route/identifier/broadcast/frame-format compatibility analysis.

[CanBusOwner](can_owner.md) copies admitted work and retains results until
release. Ordinary and urgent capacity, route retirement and deadlines belong
to that owner. Application health, drive state and command outcomes remain
separate. A successful controller handoff cannot settle a drive operation.

## Selected service implementation

The [CANopenNode decision](decisions/canopen_stack.md) records the stack
selection and [original experiment](../experiments/canopen_service_fit/README.md).
The [service guide](canopen_services.md) describes the integrated backend,
including the SDO client and the owner’s SYNC and PDO paths. Keep one
active transaction engine. Pure frame and object decoding stays available
to consumers that supply their own observations.

## Protocol invariants

- Classical CAN frames retain 11/29-bit identifier, DLC, actual payload length, data/RTR flags and payload. An RTR frame carries no data even when its DLC requests a nonzero response length; do not equate DLC with stored payload length globally. Reject unexpected RTR/extended frames at a profile/service requiring standard data frames, not globally. FD requires a separate qualified adapter/frame capability and is not initially implemented. CAN CRC/ACK belong to the controller; do not add Modbus CRC, silent intervals or UART echo stripping.
- Match expected COB-ID/channel, node binding, command, index/subindex, size and service state before publishing SDO payload. Preserve full 32-bit abort codes. Expedited uploads may omit size indication; use the explicitly expected reviewed width then. Small object width alone does not prove the server will choose expedited upload. Implement bounded segmentation when required by exposed data or server behavior, or explicitly abort/settle an unsupported upload form discovered after the request. Keep read-side effects in the object ledger rather than assuming every upload is non-changing.
- Local correlation tokens are useful for callers but absent from SDO wire messages. Timeout followed by an identical request can be ambiguous. Define channel retirement/quarantine/reconciliation and explicit uncertain results; do not claim a local generation solves a physically indistinguishable late reply.
- PDO interpretation requires the actual reviewed map and qualified sample provenance. No default-map assumption after reboot or an uncertain remapping write. Remapping is a bounded sequence with possible partial remote effects: observe required NMT conditions, disable when required, preserve failure state and read back. A confirmed map does not identify delayed old frames on a reused ID/DLC. Follow the [transition/retirement contract](audit/LICHUAN_PUBLIC_IMPLEMENTATIONS.md#pdo-sample-provenance-after-a-route-changes); host generations, host-only flushing and arbitrary waits do not independently qualify ambiguous samples. Keep unrelated stable routes active.
- Boot-up, NMT state, heartbeat deadlines, controller bus-off, drive status/mode, EMCY and application health are separate. Observe events even when there is no active command. If the selected node's effective heartbeat producer time is zero or unknown, absence alone may prove nothing; zero is not a universal all-vendor default. Drive-side consumer/watchdog capability and reaction must be established separately.
- All TX queues, including SDK/controller pending work, participate in epoch invalidation and stop/recovery handling. Hardware arbitration and retransmission can delay a frame after software admission. Track queued/physically sent/confirmed/unknown separately.
- Reserve stop capacity and define occupied-channel interruption. Quick-stop/halt semantics must come from the actual profile and option-code behavior. NMT stop/reset, disable voltage and communication silence are not substitutes for an evidenced motor stop.

The SDO/PDO/NMT rules above apply to the first CANopen backend. Other protocols keep their own response matching, no-ack/uncertainty, feedback and watchdog semantics. Drive-generated completion need not imply zero final velocity. An explicitly leased setpoint refresh is current intent under a profile service contract, not permission to replay an uncertain discrete move. A finite onboard trajectory can also require such servicing: model the exact documented refresh, avoid restarting a relative move/trajectory, and preserve uncertainty if safe refresh cannot be established. The first release does not implement generic streaming; that does not permit disabling a required device watchdog implicitly.

## Lichuan evidence gates

Current English/Chinese manuals and EDS disagree in relevant places. The implementation must maintain explicit document/firmware dialect evidence. In particular, do not synthesize a statusword mask by OR-ing all bits described across versions. Do not assume generic CiA402 target-reached semantics or blindly copy standard examples. Verify the state graph, mode transition, trigger edges, target acknowledgement and completion behavior for the selected profile.

The manufacturer describes relevant ramp objects as **time in milliseconds**. This is not automatically physical acceleration, even where a CANopen object has a familiar acceleration name. Retain raw time units and use a separate, justified conversion if a common acceleration quantity is offered. Likewise, RS `speedRpm`, signed native RPM widths, boot scale, zero assumptions and the ESS tested envelope do not define CAN behavior.

Persistence/reset objects, node/bitrate changes and I/O function assignments are explicit typed operations. No copied factory defaults, automatic factory restore or write-to-identify probe. Full source conflicts and page references belong in [the protocol audit](audit/DEVICE_PROTOCOL_RESEARCH.md) and the ledger from prompts 2-3.

## Consumer compatibility

The [standalone consumer](../examples/fieldcore_consumer/README.md) runs
against installed public APIs with synthetic inputs. The [FieldCore
handoff](fieldcore_handoff.md) describes the remaining product integration.
Keep application message types and device policy outside installed headers.

Arduino and ESP-IDF use the same application and console. See
[firmware examples](firmware_examples.md) for SDK versions, board options and
compile checks. Native consumers require neither an SDK nor board hardware.
