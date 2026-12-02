# Prompt 64. Common axis interface

On `main`, starting at `c6c8228c6c4d876abfde3ecfc1bf720019f8295a`.
The [profile contract](../profile_contract.md#common-axis-operations) records
the common operations and the decision to use one immutable table per profile.
The [application guide](../native_application.md#using-the-common-axis-session)
shows how firmware binds one axis to the shared CAN owner. Lichuan C remains
the only production profile. The optional owner is available as a source
target. Prompt 65 owns separate installable components.

## Implementation and evidence

The common session accepts existing exact move and finite-velocity requests,
typed enable/release, mode, homing and stop requests, and mode and feedback
acquisitions. Feedback remains in each profile's native reported units.
Inspecting an operation yields its identity, execution, completion, outcome
and a checked view of the original profile context. The core owns no scheduler
and opens no transport. The controller, every native context, and the
admission-to-transmission preflight stay with the application and profile.

The Lichuan adapter delegates to the existing session, moved from the examples
to the optional owner target. ProbeMotion keeps its measured-record checks and
native-only extensions. Its common operations use that adapter. One client can
keep a long-lived binding and service both commands and typed reads. Every
supported stop retains its native withdrawal, escalation and uncertain-write
rules. Unsupported capabilities fail before function-table preparation.

| Source checked | Finding and disposition |
| --- | --- |
| MotorControl-RS `44e7f4f559b37fc2238f957879fc6269649c2b45`, clean local `main` | `src/Discovery.cpp::getDiscoveryCapabilities` checks a selected implemented profile and preserves output on refusal. `examples/probe_cli/ProbeApp.cpp` calls ESS `prepareMoveAbsolute`, `prepareMoveRelative`, `prepareVelocity` and `prepareHome` with caller-owned contexts. Adopted the operation names, exact request intent and separate local status. ESS's serial target and RPM width stay local to RS. |
| FieldCore-node `b5ab02a9a0246bd258a9c61031bf96f216e3163e`, clean `rodtester` | `test/host/rodtester/motor_runtime.cpp::Fixture` binds a motor and sensors to one owner. `src/devices/rs485_motor/Rs485MotorModule.cpp::startMotor`, `takeStep`, `acceptObservation` and `takeMotorResult` enforce per-binding work and correlation before publication. Adopted single-owner scheduling and retained native evidence. The serial echo and ESS command scale stay in that module. |
| CL86-C / OL86-C English manual, PDF pages 11 and 16, and `LC_StepDriverCAN_V1.1.eds` entries 6060, 6061, 6064 and 606C | Confirmed named positive modes and the two signed 32-bit reported values. The manual and EDS disagree on byte signedness and mode access. The adapter uses the existing positive mode mappings, preserves unknown raw displays and never assigns a physical feedback scale. No new device word, transition, timing or firmware qualification was inferred or measured. |
| Prompt 46 contrast fixtures and prompt 53 owner/session work | Reused N5 stepper/BLDC configured position scales and the illustrative EPOS4 increment configuration with synthetic commands. The [contrast source review](../audit/PROMPT_46_CONTRAST_SOURCES.md) records each assumption. One node's stop can finish while a second axis is still awaiting a controller observation. |

## Verification

- `lichuan_motion_parity`, `homing_owner` and `lichuan_axis_profile` exercise
  independent direct and common paths through the real owner and pinned CANopenNode
  with synthetic peer replies. They compare transmitted identifiers, payloads,
  outcomes and native evidence for motion, mode, release, enable and stop.
- `common_axis_session` runs the second test-only profile through every common
  entry point, checks refusal without queue admission or TX, and checks mixed
  stops. The Lichuan best-effort stop stays unconfirmed after the other axis
  reports completion. The same fake exercises the N5/EPOS4 scale fixtures.
- Review found that reusing a native stop slot could misattribute a prior stop
  terminal. Retrieval now checks the request's identity and session lifetime.
  A queued or transmitted read interrupted by a stop keeps its own terminal.
  Reopening an axis retires current read eligibility.
- Checks used simulated controller replies and compile-only firmware. Physical
  qualification remains at the specimen and firmware scopes recorded before this change.

An independent architecture reviewer (gpt-6.2-astra, high effort) audited the RS/FieldCore seams and
challenged stop and read lifetimes. Two coding workers owned the Lichuan binding
and its parity tests, and the synthetic profile and mixed-owner tests,
respectively. The lead integrated the public contract, examples and gates on
the existing branch.

The lead ran the strict GCC C++11 common-axis, native parity, homing-owner and
multi-drive executables against the combined source. The Lichuan profile suite
passed 1,566 checks and the homing-owner suite passed 5,526. The isolated
package gate passed its exported source, relocated install, standalone headers,
C++11/C++17 and no-RTTI consumers, native applications and IDF CMake boundary.
Pinned Doxygen
1.13.2 extracted all 40 installed headers. The compile-only Arduino 3.3.11 S3
fixture passed with its shared-input check after recreating the local PlatformIO
dependency directory. The pinned Xtensa check passed for both S2 and S3 at both
optimization levels with no stack-limit allowance. Indirect edges remain lower
bounds. The repository workflow runs the native/package suites, sanitizers,
pinned IDF/component builds and stack checks against actual firmware compile
databases on the pushed commit.

## Refusal-order regression

The Windows check on `066158a5` exposed a changed diagnostic in
`probe_records_test.cpp`. With a position record bound only to the absolute
slot, the relative request lacked both an acknowledged predecessor and
qualified move evidence. A duplicate check in the table hid the native
session's earlier controlword refusal. The table now refuses an omitted
capability and passes supplied evidence to the native validator, which checks
both prerequisites before it admits owner work. The original regression
assertion and its zero-traffic check remain in place.

The same run's IDF installer received HTTP 618 for the pinned ROM ELF archive
before compiling. Local downloads of the GitHub asset and Espressif's mirror
both matched the pin in the reviewed IDF tools manifest. A failed toolchain
installation now retries through IDF's own Espressif mirror option. Both paths
use the same reviewed checkout, tool manifest, target list and archive hashes.

## Independent audit after prompt 65

The audit compared the two original prompts with the changes from `c6c8228c`
through `d551c45f` and the installed entry points. A stronger reviewer traced
the Lichuan implementation and owner transitions. A separate coding reviewer
exercised the contrast profiles, native parity and mixed-owner cases.
The lead checked the findings against the implementation and integrated the changes.

| Source | Decision |
| --- | --- |
| MotorControl-RS `3dfa4c6f6230e77f64b8bdfc9f6bce79b4918fca`, clean `main` | `src/Discovery.cpp::getDiscoveryCapabilities` checks the selected profile before publishing facts. `examples/probe_cli/ProbeApp.cpp` prepares velocity with caller-owned inputs. Adopted the separate capability and preparation steps. |
| FieldCore-node `4e24a8559334b498483cb56fe6717cb9c010e90b`, clean `develop` | `src/devices/rs485_motor/Rs485MotorModule.cpp` correlates a step, observation and terminal through `takeStep`, `acceptObservation` and `takeMotorResult`. Retained that distinction for a rejected trigger and a lost reply. |
| CL86-C English manual pp. 3, 11 and 16 and `LC_StepDriverCAN_V1.1.eds` entries 6064/606C | The EDS identifies signed 32-bit observations. Neither source establishes both physical scale factors for an arbitrary installed axis. Common reads require explicit calibration for the current binding and node generation. No hardware experiment or new wire value was needed. |

The former common getter returned raw numbers whose physical meanings differed
between profiles. It now reports motor turns from the feedback zero and motor
turns per second. The Lichuan path checks two independent calibration factors
before admission and retains the complete calibration with the acquisition.
The profile exposes it by operation ID alongside the original raw read context. The contrast tests check exact fractional feedback, independent rate
dimensions, refusal without traffic and preservation of an interrupted operation.

A supported stop could return early when its policy or state pointer was absent,
leaving an earlier command eligible for transmission. The common adapter now
applies the native stop withdrawal before returning that refusal. The original
operation retains its execution evidence. The stop deadline applies to the
sequenced operation; a separately authorized fallback has its own cutoff.

Host regressions exercise a drive rejecting the trigger versus loss of the reply, mixed-axis
traffic while one observation is pending, exact native/common traffic and stop
refusal before a queued command can leave. The S2 and S3 examples include the
installed session header directly. Hardware and profile support claims are unchanged.

## December 2 independent audit

The host regression first read position mode, then selected velocity and observed
its confirmation through the same owner. The common getter still returned position.
The session now records the operation that admitted each `6060:00` download.
The getter requires a later acquisition and preserves the earlier terminal for
inspection. The same check applies when velocity setup changes mode and the peer
applies the write but its reply never arrives. The CL86-C English manual p11
identifies `6060` as the selector and `6061` as the display. The V1.1 EDS lists
those objects as write-only and read-only, respectively.

| Sibling checked | Decision |
| --- | --- |
| MotorControl-RS `97d61147`, clean `main` | `src/Discovery.cpp::getDiscoveryCapabilities` returns the selected profile's capabilities. `examples/probe_cli/ProbeApp.cpp` uses `ESS::prepareVelocity` with caller-owned data and checks its status before publication. Retained the separate capability and native admission checks. |
| FieldCore-node `b5ab02a9`, clean `rodtester` | `src/devices/rs485_motor/Rs485MotorModule.cpp::takeStep` and `acceptObservation` correlate pending steps and retain uncertain execution when observations disagree. Kept historical read evidence independently of current publication after a mode write. |

`common_axis_session`, `lichuan_axis_profile`, `lichuan_motion_parity`,
`homing_owner` and `multidrive_contract` passed locally. Regressions covered a
refused selection, queued write, acknowledged selection, rejected write and
lost velocity-setup reply using the real owner with a synthetic peer.
