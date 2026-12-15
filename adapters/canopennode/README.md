# Optional CANopenNode service adapter

Prompt 17 adds `configurePdo`, `qualifyPdo`, `invalidatePdo` and `pdo` in this
same owner, without another receiver. Install complete actual-map evidence
from bounded SDO readback or explicitly reviewed current configuration, then
establish independent sample provenance. EDS templates and host generations
cannot qualify old same-ID/same-DLC bytes. The configured PDO wire routes (default eight) retain
complete atomic samples and call-only copy callbacks; the existing diagnostic
history remains a copy consumer. Read the [PDO contract](../../docs/canopen_services.md#observed-pdo-maps-and-passive-samples)
before supplying external retirement evidence. No remapping or SYNC is implicit.

`MotorControlCAN::CANOPEN::SdoClient` is a stationary cooperative application
adapter around the selected CANopenNode client. It stages Classical frames;
it never opens a controller or performs I/O. Read the
[service contract](../../docs/canopen_services.md) for ownership, deadlines,
effect uncertainty, initialization premises and permanent quarantine.

Prompt 16 adds one bounded explicit NMT manager request/result slot using the
actual selected native producer. `admitNmt` copies addressed or domain intent;
`nextNmtTx` yields one frame, `canTransmitNmt` checks live enqueue eligibility,
and `confirmNmtTx` records actual TX without claiming a remote acknowledgement.
`nmtResult` retains the first local terminal until `releaseNmt`. No local NMT
slave/heartbeat process is run. Configure all local network anchors before
admission; membership stays frozen until release. Broadcast never creates a
node-zero axis. See the single [service-eligibility table](../../docs/canopen_services.md#service-eligibility)
and transition/reset dependency rules before using these operations.

`setServiceAge` chooses an inclusive nonzero capture-age policy. The default
`UINT64_MAX` uses lifecycle validity only; applications requiring finite age
must select it. Exact observed NMT, SDO service evidence, producer timing,
requested state and controller TX remain independent. A reviewed non-changing
probe can establish SDO service while heartbeat is disabled, without starting
NMT or writing producer configuration automatically. Such service is not the
whole premise of `advanceConfiguration`: an NMT intent's transition stays
pending until a matching heartbeat or its own deadline, and blocks the
migration meanwhile. `configurationEligible` reports these node premises before
a settings download is admitted. Native NMT support is
generic CANopen behavior; Lichuan command-specific firmware behavior is not
hardware-qualified here.

The installed/exported core includes only portable service values and codecs.
This optional adapter and CANopenNode are excluded from that core distribution.
The current port supports explicitly checked little-endian Windows/Linux native
targets. The pinned ESP32-S2/S3 cooperative port is built by the firmware
gates; arbitrary SDK/ISR/multithreaded entry remains unsupported. A controller must not
call its native callbacks independently of the application receive owner.

Use the [bus package](../../packaging/bus/README.md) for version-matched source archives and installed targets.

## Scope of the upstream receive and error checks

The [supervision references](../../docs/reference/canopen_supervision/README.md) pair the pinned example object dictionary with the CiA guidance and local stack files for each check.

At the `9b8beed` pin, this adapter [builds](CMakeLists.txt) the SDO client, NMT/heartbeat, OD interface and FIFO sources. [The target configuration](CO_driver_target.h) sets `CO_CONFIG_EM` to zero. `Pdo.cpp` and `Network.cpp` implement the application's observed-data paths. The upstream `CO_PDO.c`, `CO_HBconsumer.c` and `CO_Emergency.c` services are outside this build. A drive's RPDO timer is implemented by the drive. The host-stack observations below establish no defect in that drive or the present client.

The 2026-12-15 host checks of [CANopenNode](https://github.com/CANopenNode/CANopenNode/tree/9b8beed8367241e96ac03f916cd5a500bcb2cf23) matter if a future adapter enables those services.

- [Receive timers](https://github.com/CANopenNode/CANopenNode/blob/9b8beed8367241e96ac03f916cd5a500bcb2cf23/301/CO_PDO.c#L888-L934) can stall at equality. Test 999 µs then 1 µs on an armed 1 ms timer. Use one monotonic deadline owner, retain per-source state, check the previous interval before replacing it and test missed SYNC. If retaining the one-based counter, advance through equality, saturate at limit plus one and use the same remaining time for scheduling.
- [Register predicates](https://github.com/CANopenNode/CANopenNode/blob/9b8beed8367241e96ac03f916cd5a500bcb2cf23/301/CO_Emergency.h#L33-L44) can omit the [required generic bit](https://www.can-cia.org/services/canopen-device-conformance-testing). Derive it from every active error, exclude information-only flags and verify that NMT control reacts to the intended causes. Keep per-peer fault attribution and raw EMCY bytes even for an inconsistent sender.
- [Heartbeat consumer entries](https://github.com/CANopenNode/CANopenNode/blob/9b8beed8367241e96ac03f916cd5a500bcb2cf23/301/CO_HBconsumer.c#L77-L215) need validation on restore and write. Treat zero time or IDs outside 1–127 as unused. Do not mask an invalid ID into a valid peer.
- Recheck a future upstream revision with the actual enabled flags, independent peer and measured driver behavior. Preserve one receive owner and the existing [passive event boundary](../../docs/canopen_services.md#passive-network-events-and-node-lifecycle). No change to the retained vendor snapshot or current dependency set is required.

## Build in a full checkout

Use CMake 3.19+, a C99/C++11 toolchain and Ninja. No SDK, Python, network or
generator is needed to compile. The exact retained upstream source pin is
`9b8beed8367241e96ac03f916cd5a500bcb2cf23`; the optional CMake path checks all
source/license hashes against the existing provenance manifest. Another
upstream revision requires an explicit reviewed adapter update.

From PowerShell at the repository root:

```powershell
$stackSource = (Resolve-Path experiments/canopen_service_fit/vendor/CANopenNode).Path
cmake -S . -B ".build/sdo adapter" -G Ninja -DBUILD_TESTING=OFF -DMOTORCONTROLCAN_BUILD_CANOPENNODE=ON "-DMOTORCONTROLCAN_CANOPENNODE_DIR=$stackSource"
cmake --build ".build/sdo adapter"
```

From a Linux shell:

```sh
cmake -S . -B '.build/sdo adapter' -G Ninja -DBUILD_TESTING=OFF -DMOTORCONTROLCAN_BUILD_CANOPENNODE=ON -DMOTORCONTROLCAN_CANOPENNODE_DIR="$PWD/experiments/canopen_service_fit/vendor/CANopenNode"
cmake --build '.build/sdo adapter'
```

Application source targets link `MotorControlCAN::CanopenNode` and include
`SdoClient.h`; the target supplies its declared stack/core dependencies. The
adapter target is deliberately not installed or exported as core support.
The retained source is Apache-2.0 with its original notices; adapter/core code
is MIT. Neither grants manufacturer capability or physical qualification.

For registered offline tests, configure the ordinary repository build and run
`ctest --test-dir <build> -R 'sdo_transfer|sdo_reconciliation' --output-on-failure`. The fake server
exercises the actual selected engine with independent literal vectors. One
configured channel uses explicit route/source/fresh-session evidence; tests
with `true` qualification flags are synthetic fixtures, never live defaults.

## Application order

1. Establish unique physical routes, fresh local/remote session premises and
   applicable non-changing confirmation; configure slots explicitly.
2. Supply copied `SdoTransfer` intent and a nonrenewable absolute deadline to
   `admit`. The profile caller must already have checked operation permission.
3. Call bounded `service(nowUs)` and offer owner-received frames to `receive`.
   Continue dispatching frames it does not consume to other ordinary handlers.
4. At the actual controller submission boundary, call `nextTx` and immediately
   submit the returned owned frame. If application staging delays submission,
   preserve its token and recheck `canTransmit(id, nowUs)` immediately before a
   one-shot enqueue serialized with cancellation/invalidation. This cannot recall
   frames already accepted by a controller. The handoff already counts as possibly
   transmitted; never replay it after cancellation or expiry. Report actual TX/ACK with
   its `SdoTxId` through `confirmTx`; this is separate from SDO success.
5. Inspect the non-consuming terminal `result`, copy needed evidence and
   explicitly `release`. Continue servicing bounded cleanup if it was staged.
   Report bus-off/reboot independently; never clear quarantine through release,
   quiet time, client abort or replacing an object on the same physical route.

The timestamp overload `receive(frame, receivedUs, nowUs)` accepts qualified
capture time in the supplied processing clock domain. Processing-time expiry
still wins over earlier capture; invalid/future capture rejects atomically.
`observation(slot)` retains the latest copied raw frame and both times separately
from the immutable terminal. It survives release; copy it for longer history.
Observed idle/duplicate/pre-handoff responses quarantine the route. `invalidate`
withdraws a binding without reopening or erasing earlier possible effects.

`SdoClient::CHANNELS` slots (two by default; see [Capacity.h](Capacity.h) and the
[capacity set](../../docs/can_owner.md#capacity-set)) mean that many explicit physical
channels, not simultaneous aliases for one reply ID. Set a different count for the whole
application build only: with CMake the cache variable `MOTORCONTROLCAN_SDO_CHANNELS`,
which `MotorControlCAN::CanopenNode` passes on as a PUBLIC definition. A unit compiled with
another count fails to link. The application owns all scheduling, controller queues and RX.
No retry, motion command, stop, fault clear or recovery action is implicit.

## Passive node evidence

Include `NetworkState.h` with `SdoClient.h`. `configureNetwork` reserves passive
routing in the same slot table, with explicit heartbeat/EMCY IDs and a
borrowed stationary `NetworkObserver` for actual cache invalidation. It can
precede SDO setup; one anchor per physical node is shared by its SDO channels.
Offer every frame once through the ordinary receive path, preserving qualified
capture time and ingress binding/epoch when available. No native HB/EM consumer
runs in parallel; the [decision correction](../../docs/decisions/canopen_stack.md#prompt-15-passive-boundary-correction)
records the source-backed boundary.

`node(slot)` exposes independent NMT, heartbeat, effective producer interval,
checked SDO and raw EMCY facts. `takeNetworkObservation` consumes copied history
from four fixed records; overflow drops newest while lifecycle invalidation
continues. Report controller recovery/bus-off separately. AVAILABLE and a new
heartbeat cannot restore an invalidated cache or reopen an SDO channel. Read
the [service guide](../../docs/canopen_services.md#passive-network-events-and-node-lifecycle)
for timestamps, generation exhaustion and callback lifetimes. Focused host
commands are `ctest --test-dir <build> -R network --output-on-failure`.
