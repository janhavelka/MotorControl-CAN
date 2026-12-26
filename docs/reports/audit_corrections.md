# Host audit corrections, 26 December 2026

[Assignment](https://github.com/janhavelka/MotorControl-CAN/blob/dccf454a974f3198655626e66a943965b891286b/docs/prompts/AUDIT_CORRECTIONS.md) · [Original review](../audit/2026-12-26_finding_review.md) · [Current backlog](../backlog.md)

The direct session began on clean `main` at `1347f9fc`, in sync with
`origin/main`. The [axis changes](https://github.com/janhavelka/MotorControl-CAN/commit/5cad71814aa5bf1a7e90b910a6e15a917774872c),
[record changes](https://github.com/janhavelka/MotorControl-CAN/commit/82863bca0c68036041792f92697e71e38e03b00b)
and [read changes](https://github.com/janhavelka/MotorControl-CAN/commit/f758cc8f15794834f4e6660ad125e6470b40c7e2)
were pushed in order. A fresh fetch and remote tip comparison confirmed
each checkpoint. The driver queue was unchanged.

| ID | Baseline and cause | Change and regression | Result and boundary |
| --- | --- | --- | --- |
| S03 | The direction check could accept a binary32 rounding step at zero wrapped distance. Before correction, 12 of 48 targets shifted by one increment. | [Preparation](../../src/Axis.cpp) detects exact equality before rounding and checks the effective endpoint against the integer witness. [Axis tests](../../test/axis_test.cpp) include signed references, both polarities, all paths, stale witnesses and adjacent integers above 2^53. | 24 exact and 24 atomic `AMBIGUOUS` refusals. All 48 integer controls exact. Preparation only. |
| S61 | After boot advanced node generation 11 to 12, the console rejected discard and kept the velocity record. It required live selection even for RAM cleanup. | [Record dispatch](../../examples/common/ProbeConsoleRecords.cpp) allows only the generation difference for a unique matching axis and route. [Single-axis](../../test/record_console_test.cpp), [multi-axis](../../test/multi_axis_console_test.cpp) and [disarm](../../test/bench_console_test.cpp) tests cover invalidated slots, identity conflicts and other holds. | The console returns the old ID and clears only that slot. No sends or storage calls. S62 and the attended pause005 recovery check remain open. |
| C-10 | The owner refused a field but the app exposed only `INVALIDATED`. Later fields could inherit the previous answer in the console. | [ProbeApp](../../examples/common/ProbeApp.cpp) retains the typed reason and one-based step. [Owner tests](../../test/probe_app_test.cpp) reproduce `INVALID`, `INHIBITED`, `NO_LISTENER` and `IDS_EXHAUSTED`. [Console](../../test/probe_console_test.cpp) and [parser](../../test/console_protocol_test.py) check terminal and lookup after release. | No request, abort, retry or miss for the refused field. A full result queue waits within the original deadline. The portable outcome and uncertainty stay intact. Ordinary expiry wins before admission, so no artificial `EXPIRED` case was added. |
| R-09 | At zero origin, matching numbers hid that RS defaults to relative moves and CAN to absolute targets. | [Explicit comparison vectors](../../test/position_parameters_test.cpp) exercise absolute angles and relative displacements from +7, nearest-even origin handling and signed errors at both limits. | Both intents produce +800, +2000 and −2000 with distinct endpoints. All 242 checks also passed in a scratch run with changed initial request values. No public defaults changed. |

## Source checks

- MotorControl-RS `41128bdc` was clean and one commit ahead of its upstream.
  `include/MotorControlRS/Axis.h` (`PositionRequest`), `src/Axis.cpp`
  (`preparePosition`) and `test/axis_test.cpp` (`testRounding`,
  `testFactorsAndOrigins`) establish the shared intent and rounding rules.
  CAN keeps its absolute default and rational tolerance. The existing
  [rate fixture](../../test/axis_test.cpp) sets units and error allowances
  explicitly, distinguishing RS turns per minute from CAN steps per second.
  In `examples/common/RtuBusOwner.cpp`,
  `admitUrgent` delegates local admission and `collect` copies transport results.
  The read changes keep that separation and leave RTU retry and framing policy in RS.
- FieldCore-node `92f6c4dd` had unrelated edits. In
  `src/devices/rs485_motor/Rs485MotorModule.cpp`, `startMotor` protects unread
  results and `takeMotorResult` copies before release. The CAN
  [read consumers](../native_application.md#responsibilities-and-explicit-read-flow)
  follow both rules.
  Neither sibling was edited.

## Integration and review

Three workers and a separate read-only reviewer inherited the session
model and effort. The runtime did not report individual effort settings.
The axis worker handled `Axis.cpp` and conversion tests. The records
worker handled record dispatch, console and disarm regressions, then
startup reports and tests. The reads worker handled `ProbeApp.cpp`,
acquisition tests and discovery results and tests. The lead integrated
shared types, formatting, consumers, documentation and verification.

The lead checked failure atomicity, negative and fractional targets,
same-ID ambiguity, stale identity and full queues, read history and
terminal copies across releases. The first overlapping build mixed old
and new `ProbeApp` layouts. Rebuilding the dependent objects cleared the
`readEvidence` assertion. The new S61 regression still required its own fix.

Independent review found a lost refusal when discovery released the read.
The discovery result now reports `LOCAL_REJECTION` with `INVALID`, step 1
and a current binding after a Stopped heartbeat. Startup, capture and
direct runtime read results also copy the refusal. The reviewer repeated
the discovery case and verified that an old
runtime refusal survived a successful subsequent read. The host runtime
terminal remained 136 bytes. Review parsed real console records up to
473 bytes within the 511-byte bound and checked 19,008 wrapped positions
with no shifts.

### Follow-up audit from `47e2dbd4`

The checkout was clean and synchronized on `main`. Three read-only reviewers
checked the axis, record and read paths in parallel. A fourth reviewed the
integrated diff from `1347f9fc` and rechecked the corrections. All inherited
the session model and effort. The RS and FieldCore seams above were unchanged
since the original audit.
The axis reviewer found no shifted endpoint in 8,100 more cases and the
242 position checks passed with changed request defaults.

The original S61 duplicate test passed even with the duplicate guard removed
because both slots were full. `3eb3d442` leaves a slot free, rejects malformed
discard and checks the retained result after discard.

For C-10, four [firmware reports](../firmware_examples.md#read-refusal-reports)
still omitted the refusal. Stopped heartbeats reproduced the loss in smoke,
soak and discovery. `400c1fd3` exposes the pair in all four reports.
Independent review caught a replay error after line parsing passed.
The reviewer verified all four reachable reasons at each of nine identity
steps and rejection of step ten. Older records remain readable.

The lead traced the calls through release and replay and checked the
failure cases against the diff. The commissioning test initially treated the
optional suffix as an arbitrary 64-byte string. It still checks the full
unsigned widths without a suffix. With the actual byte fields and suffix
buffer the bound is 312 bytes including newline and NUL, within 320.
Independent review found no remaining objection.

## Verification

The Windows build used Python 3.12.10, MinGW GCC 15.1.0, CMake and CTest
4.0.1, Ninja 1.12.1 and Doxygen 1.13.2. The Release build used `-Werror`.
The follow-up passed all 35 focused tests and separately checked the
commissioning grammar and soak transcript.

The [full GCC verifier](../../scripts/verify.py) passed on clean
`f758cc8f` and again on clean `400c1fd3`. Of 207 registrations, 206 ran
under CTest, including Python contracts and native examples. The package
contract ran separately and
passed the isolated consumers, relocated install and negative cases.
Strict Doxygen and the API inventory covered 58 headers, 7,253 members
and 227 free functions. The promptset, repository, object generator and
operation checks passed, as did whitespace checks.

Earlier follow-up runs under load hit the repository, planning and bench CLI
test timeouts and the serial suite's 600-second limit. A fresh build with
12 jobs, two CTest workers and a short temporary path passed the three
tests in 43.75, 71.68 and 15.40 seconds respectively. All limits stayed
unchanged. The full CTest phase took 178.61 seconds.

Compile-only checks covered the following targets in isolated output paths.
The follow-up repeated the matrix. Both OPTAK images and the S2 bench
built at `400c1fd3`. Some unaffected targets recorded earlier commits.

- PlatformIO 6.1.19 and Arduino 3.3.11 passed the S3 build and shared input
  check. ESP-IDF 5.5.5 passed the S3 and S2 probes, S2 bench, both S2
  Optak variants, the separate component and the four S2/S3 storage
  variants with and without PSRAM.
- Both isolated bus consumers passed, including rejection of the wrong
  layout and core. The IDF checks also covered the minimal build and
  both capacity extremes.
- Strict stack analysis used the S3 probe and S2 bench compile databases
  with `-Os` and `-Og`. The largest frame was 2,016 bytes against 2,048.
  The largest reported chain was 7,328 bytes against 8,192. Unknown
  callees make these chains lower bounds. Actual stack use remains unmeasured.

The [verification workflow](../../.github/workflows/verify.yml) was
manually disabled. Neither `f758cc8f` nor `400c1fd3` had a remote run.
Clang and a Linux environment were unavailable locally. When CI resumes,
verify Windows quick GCC, full Linux GCC and Clang with ASan and UBSan,
Arduino and ESP-IDF including stack analysis on the exact candidate.
No hardware, port access, flashing or physical motion was involved.
