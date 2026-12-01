# Typed profiles and production contrast boundary

Lichuan C is the only compiled drive profile. Conditional reads, settings,
actions and motion contexts live in `MotorControlCAN::LICHUAN_C`. Their source,
model, firmware and physical gates remain independent of transport success.
[Coverage](coverage.md) retains those distinctions.

Common axes require no CANopen service, statusword or full-step geometry.
Profiles own native permissions, values, staging/trigger order and interpretation.
The portable core performs no I/O or scheduling; [the owner](can_owner.md) does.

## Common axis operations

Machine code holds a `MotorControlCAN::AxisSession` for each logical axis.
Its two references select a caller-owned profile instance and that type's static
`AxisProfileTable`. The table has six callbacks shared by all axes of the type.
Typed entry points call the capability check before the profile can prepare or
admit work. Native preparation checks the current binding, request, evidence
and deadlines. Construction is passive. A new drive supplies a table and
concrete storage without changing the machine's motion calls or registering a
runtime plugin.

| Common call | Intent and result | Selected profile owns |
| --- | --- | --- |
| `prepareEnable`, `prepareRelease` | Explicit state change and controller-reported outcome | Eligible starting states, native words, release behavior |
| `prepareModeSelect`, `prepareReadMode`, `getMode` | Position, velocity or homing selection and checked mode observation | Supported modes, native encoding, unknown display values |
| `prepareMoveAbsolute`, `prepareMoveRelative`, `prepareMoveAngle` | Exact target or displacement, speed, frame, rounding, angle path and tie policy | Conversion evidence, relative base, setup, trigger and completion |
| `prepareVelocity` | Exact signed rate and finite duration in microseconds | Native units, ramp, stop policy and observation |
| `prepareHome` | Exact search and creep rates for the selected homing configuration | Method, direction, qualified switch wiring, offset, ramp, reference establishment |
| `prepareStop` | Controlled halt or quick stop for the addressed axis | Eligible predecessors, escalation, fallback and uncertainty |
| `prepareReadFeedback`, `getFeedback` | Actual motor turns relative to the feedback zero and signed motor turns per second | Acquisition, native scale, provenance and validity window |

`inspect(operation, result)` distinguishes local progress, execution and
observed completion. `result.native.get<T>()` returns the typed retained record
when the type matches. Copy required evidence before replacing its native
slot. A stop has its own operation identity. A native stop can withdraw active
motion even when the drive state subsequently refuses that stop. The common stop deadline
bounds the selected sequence. An explicitly configured Lichuan fallback can have its own later cutoff.

Alarm clear, device counter zero, in-motion replacements, parameter records,
tuning, PDO mapping, commissioning and persistence remain native. Each
depends on an evidenced effect or protocol service beyond these common
requests. New profiles document which capabilities they implement and supply
their own reasons for refusal. A peer without feedback can refuse the feedback
read independently of its position command capability.

## Production type owners

| Contract | Production owner | Limit |
| --- | --- | --- |
| Motor / feedback / mode capability | Capabilities.h / requireCapability | Independent explicit facts, no implicit calibration or enabling. Mechanical holding brakes remain distinct from electrical braking. |
| Exact coordinates / rates | Units.h, Axis.h | Explicit command, feedback and gearing; no assumed encoder resolution or full-step geometry. |
| Ramp dimension / width | Native.h / convertNativeRamp, checkNativeInteger | Time cannot become acceleration. Input acceleration is an explicitly normalized rational with units; raw vendor scaling remains profile work. Width fit is not operating-range permission. |
| Execution / completion | ActionOperation.h | Native acceptance, possible TX and native completion remain distinct. |
| Optional response | ActionOperation.h / checkServiceEvidence | Pure projection of already-qualified facts; no-ack TX remains UNKNOWN execution. Native trajectory-done may have nonzero final velocity and is not standstill. |
| Request/result provenance | ReadOperation.h and concrete contexts | Concrete lifecycles validate binding, generations, supplied time and effects; a generic projection cannot qualify raw traffic. |

These bounded C++11 values introduce no runtime registry or generic service
engine. The current application owner/service implementation is CANopen-specific.
A proprietary protocol needs its own codec, service evidence and checked dispatch
integration; a common arithmetic fixture does not implement that backend. Follow
[the new-drive playbook](prompts/ADD_DRIVE.md) for a concrete additional profile.
Unknown future protocols may need additional contracts.

## Contrasts, not supported products

The registered multidrive_contract test links production directly. Its
[source review](audit/PROMPT_46_CONTRAST_SOURCES.md) reopens primary evidence,
records actual EPOS4 bytes and retains unresolved claims.

| Fixture | Production contract exercised |
| --- | --- |
| N5 stepper/BLDC and EPOS4 | No required step geometry, independent motor/feedback/modes and subaxis identity, distinct command/feedback scales, signed wide rates, float quantization. Existing wrapped-angle vectors remain unchanged. |
| N5 60A9/6097, EPOS4 rpm/s, Lichuan ms | Exact acceleration conversions with explicit factors, including non-unity6097; time/acceleration rejection. No N5 unit decoder is claimed. |
| N5 I16 6042 vs I32 60FF | Checked width rejection; 60FF is I32 in all three reviewed profiles. |
| N5 3202 | p38 example values are constrained bitfields, never Endpoint.profile or a motor enumeration. |
| VESC / ODrive / moteus | Extended data, standard RTR and empty-data alternative, FD rejection, optional acknowledgement/completion/calibration. No mixed-protocol probing. |
| Object policy | Lichuan U16 2300 persistence is separate from N5 U32 NanoJ Control, absent in EPOS4 rel13740. N5/EPOS4 1010/1011 signatures grant no Lichuan capability. |
| PDO resources | Production map validation accepts local four/eight-set policies without changing axes or installing another profile. |

## Consumption and coverage

The [FieldCore-like consumer](fieldcore_handoff.md) uses installed public APIs
without FieldCore or a stack. Package tests separately build core-header-only
and Lichuan consumers, C++11 and C++17/no-RTTI, and independent public headers.
Lichuan always builds; no selected-profile option is advertised.

The combined fixture target includes production and historical proof headers
together. Shared capability/read/action types now come from production; synthetic
work, ServiceReply and CommandOutcome live only in ProofProfile. This removes
namespace/type collisions. Nothing under experiments is installed, and its fake
marker/write objects are not manufacturer capabilities.

`python scripts/check_lichuan_operations.py` reconciles installed public
functions/overloads with implementation, registered behavioral tests and working
CLI paths or specific API-only rationale. Its evidence map references the single
object ledger without copying device facts. Descriptor, read, setting, narrow
conditional workflow, original semantic obligation and physical qualification
counts remain separate. The JSON report retains pending obligations. The
[CLI map](api_cli_mapping.md) owns route grammar and gates.
