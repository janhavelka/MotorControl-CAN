# Common API and ownership boundary

The installed C++11 package contains common units, axis/reference policy,
protocol values and concrete Lichuan read, settings, action, motion, discovery
and persistence APIs. Their implemented scope and firmware gates are recorded
in [coverage](coverage.md); conditional host tests do not qualify every drive.
The application owner lives in `adapters/owner`, with shared console/firmware
and Python runners above it. See [getting started](getting_started.md) and
[progress](prompts/driver/PROGRESS.md) for usable paths and pending work.
The [native ownership proof](../experiments/api_ownership/README.md) remains
test-only. The registered production contrasts use the installed capability,
ramp and outcome contracts; [the profile contract](profile_contract.md) separates
those checks from the retained prototype fixtures. The [architecture plan](architecture_plan.md)
describes the source layout and integration boundaries.

The installed `MotorControlCAN::AxisSession` routes exact requests through a
static table selected when the application binds an axis. The optional
`MotorControlCAN::CanBusOwner` build target contains the Lichuan binding and
its native session. Common feedback uses motor turns from the feedback zero and motor turns per second.
The profile validates each scale and retains the original measurements. Each profile services its own axis after the application's
single bus dispatch. [Common operations and profile responsibilities](profile_contract.md#common-axis-operations).

| Layer | Owns | Dependencies allowed |
| --- | --- | --- |
| Common values | Exact intent, logical identity, immutable binding/configuration generations, capabilities | Standard integer types only |
| Concrete profile operations | Typed native reads, checked conversion, explicit prepare/next/advance sequences and context terminal evidence | Common values and protocol work/evidence values |
| Protocol service adapter | Wire correlation, selected client lifecycle, raw protocol errors | Common descriptors and optional CANopenNode, outside the installed pure core |
| Application CAN owner | One RX dispatcher, time, reservations, queues, controller handoff, retained results and raw observations | Core plus selected protocol/controller adapters |
| Shared probe application | Explicit selection, typed operations, CLI and bounded platform I/O; firmware startup and host runners use the same owner path | Public operations and the existing application owner |

The portable operations use caller-owned contexts and have no owner, framework
or SDK dependency. The common `AxisSession` view calls the selected profile
through its immutable `AxisProfileTable`. The application supplies the profile
instance and keeps it alive while the view or its borrowed evidence is in use.

Distinct contracts own distinct facts:

- [Axis](axis_contract.md): identity, capability facts, exact units, scales and reference provenance.
- [Profile](profile_contract.md): real proof signatures, candidate publication, typed getters and terminal meanings.
- [CANopen services](canopen_services.md): one selected engine, wire evidence and adapter limits.
- [CAN owner](can_owner.md): the single capacity table, scheduling, lifetimes and retirement.

The optional [bus package](../packaging/bus/README.md) exports separate targets for CANopen services,
the bus owner with the concrete Lichuan session, and TWAI. The portable axis operations
stay with the core. Firmware components select the SDK driver, and the example owns board setup and scheduling.

The root `MotorControlCAN` target contains the installed common core and the
Lichuan C profile, always built together. Applications can build examples and
the CANopenNode adapter separately. Neither the core nor the test-only
`proof_contract` target links CANopenNode. In the [test build](../test/CMakeLists.txt),
`proof_owner` combines the prototype with the stack bridge for `api_ownership`
and `sdo_adapter`. The installed core's fixed-storage guarantee does not extend
to the test process or the application's choice of storage.

The initial frame stores eight Classical CAN bytes, including independent
standard/extended and data/RTR shape. CANopen service restrictions are enforced
by its adapter. CAN FD is explicitly rejected before admission; a future FD
backend needs a separate bounded frame/capability milestone. A proprietary
binding is representable without CANopen node-range or state fields, but this
proof implements no proprietary service. One protocol domain per interface is
the default; mixed-domain traffic requires an explicit compatibility design.

## Migration and acceptance

The retained proofs are registered in the real build. Stable status, endpoint
and frame declarations now come from installed public headers. Synthetic
`ProofProfile`, fake controller, fixtures and optional stack dependencies stay out of
installed public includes. Preserve these tests during later migration; do not install
fake N5/EPOS4 profiles or freeze struct byte layout as a binary ABI.
Keep the synthetic I32 wire bounds/capabilities and the documentary ramp fixture
dimensions profile-specific; they are not universal native representations.

The proof uses the production [units](units_status.md) and
[axis/reference API](axis_contract.md). `ProofAxisConfig` adds test capabilities
and I32 wire bounds. Applications use the production owner described below.

The [source review](reports/prompt_6_source_review.md) and
[prototype review](reports/prompt_6.md#source-refresh-and-review) distinguish
retained RS names, deliberate CAN differences, host tests and remaining
physical qualification.

## Confirmed native setting transactions

The [20/21 audit](reports/prompt_21.md#follow-up-review) adds one finite
`DriverSettingsContext` for the documented 86C parameter and DI candidates.
It reuses the existing typed group readback and SDO work/result boundary; it
adds no controller, clock, queue, node registry or motion executor. The sole
application owner supplies continuous exclusion, actual control/state evidence
where required, and current bindings. Configuration prerequisites are withdrawn
before possible transmission; only the reserved old-epoch sequence may finish
its copied downloads. Healthy idle service epoch advancement then enables
new-epoch matched readback without reopening quarantine or renewing liveness.
The [owner guide](can_owner.md#native-settings-exclusion-and-configuration-epochs)
owns integration rules; hardware qualification remains separate.

## Application scheduling and local recovery

[CanBusOwner](../adapters/owner/CanBusOwner.h) borrows the sole existing
`SdoClient` and synchronous controller callbacks. Each channel has one
reservation and one urgent request/result slot. Ordinary slots are shared.
The [capacity set](can_owner.md#capacity-set) defaults to two channels and six
ordinary slots. Logical-axis/physical-peer exclusion spans multiple operations;
cyclic producer selection and per-channel serialization permit other nodes and
passive traffic to progress. [The owner guide](can_owner.md) owns budgets,
lifetimes, actual TX reports and settings configuration epochs. The compiled
[consumer](../examples/owner_preview/README.md) and direct typed read/loop-setting
tests use this ordinary path. The owner handles cancellation, invalidation,
external-frame retirement and retained controller recovery. Local retirement
cannot establish remote SDO/PDO freshness.

The owner also maintains binding-local `Health`, interface `Stats` and
`TRACE_CAPACITY` copied diagnostic records. [The owner contract](can_owner.md#passive-communication-health)
defines projection and reset rules. Existing node/PDO provenance remains the
source of freshness; diagnostic copies neither create a receiver nor become
current node storage. Core packages acquire no lifecycle, clock or health policy.

## TWAI controller boundary

The application-only [TWAI adapter](../adapters/twai/README.md) supplies the
existing owner transport. The pinned S2/S3 node driver owns one active SDK frame
and bounded ISR copies; the owner alone routes ingress. RX precedes TX promotion,
and explicit recovery deletes old controller storage before creating a new node.
No SDK types enter installed headers; no node/service table or CANopen engine is
duplicated. [Reviewed SDK limits](adapters/twai_sdk.md) remain distinct from
firmware startup and physical qualification.

## Shared firmware composition

[The firmware assembly](firmware_examples.md) borrows the same service store and
constructs the existing owner, application and transport exactly once. Both SDK
entry points create the same pinned internal task. Clock acquisition, USB or UART
callbacks and scheduling remain application code; the installed core is unchanged.
A failed clock invalidates at the owner's last accepted time before attempting
local retirement. Compile fixtures keep CAN disabled. A configured board can
start the controller and run finite reads with `startup start` or the explicit
[checked startup option](firmware_examples.md#checked-startup-application-settings-and-reset-history).
Neither starts motion.
